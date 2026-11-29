// sui_gfx.c -- small anti-aliased 2D renderer for Orvo's screen modes (RGB565, 800x480).
// Shapes are drawn from signed distance functions (1 px AA), glass panels are a frosted blur
// (downsample 4x + box blur + bilinear upsample) with a white tint, border and soft shadow.
// (split: RGB565 drawing primitives for the screen modes: clipping, blending, fills, gradients, rounded rects, circles, arcs, lines.)
#include "sui_gfx_priv.h"

size_t sui_gfx_tmp_bytes(void) { return (size_t)SMALL_W * SMALL_H * 3 * 2 + 4 * CORNER_MAX * CORNER_MAX * 2 + 64; }

void sui_gfx_init(sui_gfx_t *g, uint16_t *fb, uint8_t *tmp)
{
    g->fb = fb;
    g->tmp = tmp;
    sui_gfx_noclip(g);
}

void sui_gfx_clip(sui_gfx_t *g, int x0, int y0, int x1, int y1)
{
    g->clip_x0 = x0 < 0 ? 0 : x0;
    g->clip_y0 = y0 < 0 ? 0 : y0;
    g->clip_x1 = x1 > SUI_W ? SUI_W : x1;
    g->clip_y1 = y1 > SUI_H ? SUI_H : y1;
}

void sui_gfx_noclip(sui_gfx_t *g) { g->clip_x0 = g->clip_y0 = 0; g->clip_x1 = SUI_W; g->clip_y1 = SUI_H; }

// bounding box clipped to the clip rect; false if empty
bool bbox(const sui_gfx_t *g, float x0, float y0, float x1, float y1, int *ix0, int *iy0, int *ix1, int *iy1)
{
    *ix0 = (int)floorf(x0); *iy0 = (int)floorf(y0); *ix1 = (int)ceilf(x1); *iy1 = (int)ceilf(y1);
    if (*ix0 < g->clip_x0) *ix0 = g->clip_x0;
    if (*iy0 < g->clip_y0) *iy0 = g->clip_y0;
    if (*ix1 > g->clip_x1) *ix1 = g->clip_x1;
    if (*iy1 > g->clip_y1) *iy1 = g->clip_y1;
    return *ix0 < *ix1 && *iy0 < *iy1;
}

/* ---------------------------------------------------------------- fills */
void sui_fill(sui_gfx_t *g, int x, int y, int w, int h, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    if (!bbox(g, x, y, x + w, y + h, &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(rgb, a);
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = g->fb + yy * SUI_W;
        if (p.a >= 255) for (int xx = x0; xx < x1; xx++) row[xx] = p.c;
        else for (int xx = x0; xx < x1; xx++) row[xx] = mix565(row[xx], p.c, p.a + (p.a >> 7));
    }
}

void sui_vgrad(sui_gfx_t *g, int x, int y, int w, int h, uint32_t top, uint32_t bot)
{
    int x0, y0, x1, y1;
    if (h <= 0 || !bbox(g, x, y, x + w, y + h, &x0, &y0, &x1, &y1)) return;
    for (int yy = y0; yy < y1; yy++) {
        float t = (yy - y + 0.5f) / h;
        int r = (int)(((top >> 16) & 255) * (1 - t) + ((bot >> 16) & 255) * t);
        int gg = (int)(((top >> 8) & 255) * (1 - t) + ((bot >> 8) & 255) * t);
        int b = (int)((top & 255) * (1 - t) + (bot & 255) * t);
        // 2x2 ordered dither keeps the gradient smooth in 565
        uint16_t *row = g->fb + yy * SUI_W;
        for (int xx = x0; xx < x1; xx++) {
            int dth = ((xx & 1) ^ ((yy & 1) << 1)) * 2 - 3;   // -3,-1,1,3
            int rr = r + dth, g2 = gg + dth / 2, bb = b + dth;
            rr = rr < 0 ? 0 : rr > 255 ? 255 : rr; g2 = g2 < 0 ? 0 : g2 > 255 ? 255 : g2; bb = bb < 0 ? 0 : bb > 255 ? 255 : bb;
            row[xx] = sui_565(((uint32_t)rr << 16) | ((uint32_t)g2 << 8) | (uint32_t)bb);
        }
    }
}

void sui_rrect(sui_gfx_t *g, float x, float y, float w, float h, float r, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    if (w <= 0 || h <= 0 || !bbox(g, x - 1, y - 1, x + w + 1, y + h + 1, &x0, &y0, &x1, &y1)) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    paint_t p = paint(rgb, a);
    float cx = x + w / 2, cy = y + h / 2, hw = w / 2, hh = h / 2;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) put(g, xx, yy, &p, clamp01(0.5f - sd_rrect(xx + .5f, yy + .5f, cx, cy, hw, hh, r)));
}

void sui_rrect_stroke(sui_gfx_t *g, float x, float y, float w, float h, float r, float lw, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    if (w <= 0 || h <= 0 || !bbox(g, x - 1, y - 1, x + w + 1, y + h + 1, &x0, &y0, &x1, &y1)) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    paint_t p = paint(rgb, a);
    float cx = x + w / 2, cy = y + h / 2, hw = w / 2, hh = h / 2, hl = lw / 2;
    for (int yy = y0; yy < y1; yy++) {
        bool edge_row = yy < y + lw + r + 2 || yy > y + h - lw - r - 2;
        for (int xx = x0; xx < x1; xx++) {
            if (!edge_row && xx > x + lw + 2 && xx < x + w - lw - 2) { xx = (int)(x + w - lw - 2); continue; }
            float d = sd_rrect(xx + .5f, yy + .5f, cx, cy, hw, hh, r);
            put(g, xx, yy, &p, clamp01(hl + 0.5f - fabsf(d + hl)));
        }
    }
}

void sui_circle(sui_gfx_t *g, float cx, float cy, float r, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    if (!bbox(g, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(rgb, a);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float dx = xx + .5f - cx, dy = yy + .5f - cy;
            put(g, xx, yy, &p, clamp01(0.5f - (sqrtf(dx * dx + dy * dy) - r)));
        }
}

void sui_ring(sui_gfx_t *g, float cx, float cy, float r, float lw, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    float ro = r + lw / 2 + 1;
    if (!bbox(g, cx - ro, cy - ro, cx + ro, cy + ro, &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(rgb, a);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float dx = xx + .5f - cx, dy = yy + .5f - cy;
            put(g, xx, yy, &p, clamp01(lw / 2 + 0.5f - fabsf(sqrtf(dx * dx + dy * dy) - r)));
        }
}

void sui_ellipse(sui_gfx_t *g, float cx, float cy, float rx, float ry, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    if (rx <= 0 || ry <= 0 || !bbox(g, cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1, &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(rgb, a);
    float m = rx < ry ? rx : ry;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float dx = (xx + .5f - cx) / rx, dy = (yy + .5f - cy) / ry;
            put(g, xx, yy, &p, clamp01(0.5f - (sqrtf(dx * dx + dy * dy) - 1.f) * m));
        }
}

void sui_line(sui_gfx_t *g, float x0f, float y0f, float x1f, float y1f, float lw, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    float hl = lw / 2;
    if (!bbox(g, fminf(x0f, x1f) - hl - 1, fminf(y0f, y1f) - hl - 1, fmaxf(x0f, x1f) + hl + 1, fmaxf(y0f, y1f) + hl + 1,
              &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(rgb, a);
    float vx = x1f - x0f, vy = y1f - y0f, vv = vx * vx + vy * vy;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float px = xx + .5f - x0f, py = yy + .5f - y0f;
            float t = vv > 0 ? clamp01((px * vx + py * vy) / vv) : 0.f;
            float dx = px - vx * t, dy = py - vy * t;
            put(g, xx, yy, &p, clamp01(hl + 0.5f - sqrtf(dx * dx + dy * dy)));
        }
}

void sui_blit_round(sui_gfx_t *g, const uint16_t *img, int w, int h, int x, int y, float r, int a)
{
    int x0, y0, x1, y1;
    if (!img || a <= 0 || !bbox(g, x, y, x + w, y + h, &x0, &y0, &x1, &y1)) return;
    int a256 = a + (a >> 7);
    for (int yy = y0; yy < y1; yy++) {
        const uint16_t *s = img + (size_t)(yy - y) * w - x;
        uint16_t *d = g->fb + (size_t)yy * SUI_W;
        float py = yy + .5f - y;
        float cy = py < r ? r - py : (py > h - r ? py - (h - r) : 0.f);
        for (int xx = x0; xx < x1; xx++) {
            float px = xx + .5f - x;
            float cx = px < r ? r - px : (px > w - r ? px - (w - r) : 0.f);
            int k = a256;
            if (cx > 0.f && cy > 0.f) {
                float cov = clamp01(r + 0.5f - sqrtf(cx * cx + cy * cy));
                if (cov <= 0.f) continue;
                k = (int)(cov * a256);
            }
            d[xx] = k >= 256 ? s[xx] : mix565(d[xx], s[xx], k);
        }
    }
}

// arc of a ring (screen angles: 0 = +x, clockwise positive), round caps, single blend per pixel
void sui_arc(sui_gfx_t *g, float cx, float cy, float r, float lw, float a0, float a1, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    float hl = lw / 2;
    if (a1 < a0) { float t = a0; a0 = a1; a1 = t; }
    if (!bbox(g, cx - r - hl - 1, cy - r - hl - 1, cx + r + hl + 1, cy + r + hl + 1, &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(rgb, a);
    const float TAU = 6.2831853f;
    float e0x = cx + r * cosf(a0), e0y = cy + r * sinf(a0), e1x = cx + r * cosf(a1), e1y = cy + r * sinf(a1);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float px = xx + .5f, py = yy + .5f, dx = px - cx, dy = py - cy;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = clamp01(hl + 0.5f - fabsf(d - r));
            if (cov <= 0.f) continue;
            float ang = atan2f(dy, dx);
            while (ang < a0) ang += TAU;
            while (ang >= a0 + TAU) ang -= TAU;
            if (ang > a1) {
                float c0 = clamp01(hl + 0.5f - sqrtf((px - e0x) * (px - e0x) + (py - e0y) * (py - e0y)));
                float c1 = clamp01(hl + 0.5f - sqrtf((px - e1x) * (px - e1x) + (py - e1y) * (py - e1y)));
                cov = c0 > c1 ? c0 : c1;
                if (cov <= 0.f) continue;
            }
            put(g, xx, yy, &p, cov);
        }
}

void sui_tri(sui_gfx_t *g, float ax, float ay, float bx, float by, float cx, float cy, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    if (!bbox(g, fminf(ax, fminf(bx, cx)) - 1, fminf(ay, fminf(by, cy)) - 1, fmaxf(ax, fmaxf(bx, cx)) + 1,
              fmaxf(ay, fmaxf(by, cy)) + 1, &x0, &y0, &x1, &y1)) return;
    // orient counter-clockwise
    float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (area < 0) { float tx = bx, ty = by; bx = cx; by = cy; cx = tx; cy = ty; }
    float ex[3][3];
    float P[3][2] = {{ax, ay}, {bx, by}, {cx, cy}};
    for (int i = 0; i < 3; i++) {
        float x_0 = P[i][0], y_0 = P[i][1], x_1 = P[(i + 1) % 3][0], y_1 = P[(i + 1) % 3][1];
        float nx = y_1 - y_0, ny = -(x_1 - x_0), l = sqrtf(nx * nx + ny * ny);
        if (l <= 0) return;
        ex[i][0] = -nx / l; ex[i][1] = -ny / l; ex[i][2] = -(ex[i][0] * x_0 + ex[i][1] * y_0);
    }
    paint_t p = paint(rgb, a);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float px = xx + .5f, py = yy + .5f, d = -1e9f;
            for (int i = 0; i < 3; i++) {
                float s = -(ex[i][0] * px + ex[i][1] * py + ex[i][2]);
                if (s > d) d = s;
            }
            put(g, xx, yy, &p, clamp01(0.5f - d));
        }
}

const sui_glass_t SUI_GLASS_LIGHT = {.tint_a = 46, .tint = 0xFFFFFF, .border_a = 92, .shadow_a = 70, .blur = true};
const sui_glass_t SUI_GLASS_CARD = {.tint_a = 58, .tint = 0xFFFFFF, .border_a = 80, .shadow_a = 40, .blur = false};
