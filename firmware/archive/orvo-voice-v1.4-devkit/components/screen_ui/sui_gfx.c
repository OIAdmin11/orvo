// sui_gfx.c -- small anti-aliased 2D renderer for Orvo's screen modes (RGB565, 800x480).
// Shapes are drawn from signed distance functions (1 px AA), glass panels are a frosted blur
// (downsample 4x + box blur + bilinear upsample) with a white tint, border and soft shadow.
#include "screen_ui.h"
#include <math.h>
#include <string.h>

#define CORNER_MAX 48
#define SMALL_W (SUI_W / 4 + 2)
#define SMALL_H (SUI_H / 4 + 2)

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

/* ---------------------------------------------------------------- pixel blending */
static inline uint16_t mix565(uint16_t d, uint16_t s, int a256)
{
    // classic packed blend: 5-bit alpha on the g-spread word
    uint32_t a5 = (uint32_t)(a256 + 4) >> 3;           // 0..32
    if (a5 >= 32) return s;
    if (a5 == 0) return d;
    uint32_t dw = (d | ((uint32_t)d << 16)) & 0x07E0F81Fu;
    uint32_t sw = (s | ((uint32_t)s << 16)) & 0x07E0F81Fu;
    uint32_t r = ((((sw - dw) * a5) >> 5) + dw) & 0x07E0F81Fu;
    return (uint16_t)(r | (r >> 16));
}

static inline uint16_t mix565_fine(uint16_t d, int sr, int sg, int sb, int a256)
{
    int dr = (d >> 11) & 31, dg = (d >> 5) & 63, db = d & 31;
    dr = (dr * (256 - a256) + sr * a256) >> 8;
    dg = (dg * (256 - a256) + sg * a256) >> 8;
    db = (db * (256 - a256) + sb * a256) >> 8;
    return (uint16_t)((dr << 11) | (dg << 5) | db);
}

typedef struct { int r5, g6, b5; uint16_t c; int a; } paint_t;
static inline paint_t paint(uint32_t rgb, int a)
{
    paint_t p = {(int)((rgb >> 19) & 31), (int)((rgb >> 10) & 63), (int)((rgb >> 3) & 31), sui_565(rgb), a < 0 ? 0 : (a > 255 ? 255 : a)};
    return p;
}

static inline void put(sui_gfx_t *g, int x, int y, const paint_t *p, float cov)
{
    if (cov <= 0.f) return;
    int a = (int)(cov * p->a + 0.5f);
    if (a <= 0) return;
    a += a >> 7;                                        // 255 -> 256
    uint16_t *d = &g->fb[y * SUI_W + x];
    *d = a >= 256 ? p->c : mix565_fine(*d, p->r5, p->g6, p->b5, a);
}

static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

// bounding box clipped to the clip rect; false if empty
static bool bbox(const sui_gfx_t *g, float x0, float y0, float x1, float y1, int *ix0, int *iy0, int *ix1, int *iy1)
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

static inline float sd_rrect(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
    if (qx > 0.f && qy > 0.f) return sqrtf(qx * qx + qy * qy) - r;
    return (qx > qy ? qx : qy) - r;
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

void sui_glow(sui_gfx_t *g, float cx, float cy, float r, uint32_t rgb, int a)
{
    int x0, y0, x1, y1;
    if (!bbox(g, cx - r, cy - r, cx + r, cy + r, &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(rgb, a);
    float ir2 = 1.f / (r * r);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float dx = xx + .5f - cx, dy = yy + .5f - cy, q = 1.f - (dx * dx + dy * dy) * ir2;
            if (q > 0) put(g, xx, yy, &p, q * q);
        }
}

void sui_shadow(sui_gfx_t *g, float x, float y, float w, float h, float r, float spread, int a)
{
    int x0, y0, x1, y1;
    if (spread < 1) spread = 1;
    if (!bbox(g, x - spread, y - spread * 0.5f, x + w + spread, y + h + spread * 1.5f, &x0, &y0, &x1, &y1)) return;
    paint_t p = paint(0x06201B, a);
    float cx = x + w / 2, cy = y + h / 2 + spread * 0.35f, hw = w / 2, hh = h / 2;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            float d = sd_rrect(xx + .5f, yy + .5f, cx, cy, hw, hh, r);
            if (d <= -2.f) continue;                   // under the panel itself: leave it to the glass
            float q = clamp01(1.f - d / spread);
            put(g, xx, yy, &p, q * q * 0.9f);
        }
}

/* ---------------------------------------------------------------- frosted blur */
static void box_h(const uint8_t *src, uint8_t *dst, int w, int h, int r)
{
    for (int y = 0; y < h; y++) {
        const uint8_t *s = src + y * w * 3;
        uint8_t *d = dst + y * w * 3;
        for (int c = 0; c < 3; c++) {
            int acc = 0, n = 2 * r + 1;
            for (int i = -r; i <= r; i++) { int xi = i < 0 ? 0 : (i >= w ? w - 1 : i); acc += s[xi * 3 + c]; }
            for (int x = 0; x < w; x++) {
                d[x * 3 + c] = (uint8_t)(acc / n);
                int xo = x - r, xn = x + r + 1;
                xo = xo < 0 ? 0 : xo; xn = xn >= w ? w - 1 : xn;
                acc += s[xn * 3 + c] - s[xo * 3 + c];
            }
        }
    }
}

static void box_v(const uint8_t *src, uint8_t *dst, int w, int h, int r)
{
    for (int x = 0; x < w; x++)
        for (int c = 0; c < 3; c++) {
            int acc = 0, n = 2 * r + 1;
            for (int i = -r; i <= r; i++) { int yi = i < 0 ? 0 : (i >= h ? h - 1 : i); acc += src[(yi * w + x) * 3 + c]; }
            for (int y = 0; y < h; y++) {
                dst[(y * w + x) * 3 + c] = (uint8_t)(acc / n);
                int yo = y - r, yn = y + r + 1;
                yo = yo < 0 ? 0 : yo; yn = yn >= h ? h - 1 : yn;
                acc += src[(yn * w + x) * 3 + c] - src[(yo * w + x) * 3 + c];
            }
        }
}

void sui_blur(sui_gfx_t *g, int x, int y, int w, int h)
{
    int x0, y0, x1, y1;
    if (!g->tmp || !bbox(g, x, y, x + w, y + h, &x0, &y0, &x1, &y1)) return;
    w = x1 - x0; h = y1 - y0;
    int sw = (w + 3) / 4, sh = (h + 3) / 4;
    uint8_t *A = g->tmp, *B = g->tmp + SMALL_W * SMALL_H * 3;
    for (int sy = 0; sy < sh; sy++)
        for (int sx = 0; sx < sw; sx++) {
            int r = 0, gg = 0, b = 0, n = 0;
            for (int yy = y0 + sy * 4; yy < y0 + sy * 4 + 4 && yy < y1; yy++)
                for (int xx = x0 + sx * 4; xx < x0 + sx * 4 + 4 && xx < x1; xx++) {
                    uint16_t c = g->fb[yy * SUI_W + xx];
                    r += (c >> 11) << 3; gg += ((c >> 5) & 63) << 2; b += (c & 31) << 3; n++;
                }
            uint8_t *o = A + (sy * sw + sx) * 3;
            o[0] = (uint8_t)(r / n); o[1] = (uint8_t)(gg / n); o[2] = (uint8_t)(b / n);
        }
    for (int pass = 0; pass < 2; pass++) { box_h(A, B, sw, sh, 2); box_v(B, A, sw, sh, 2); }
    // bilinear upsample back into the frame
    for (int yy = y0; yy < y1; yy++) {
        float fy = (yy - y0 + 0.5f) / 4.f - 0.5f;
        int iy = (int)floorf(fy);
        float ty = fy - iy;
        int ya = iy < 0 ? 0 : (iy >= sh ? sh - 1 : iy), yb = iy + 1 >= sh ? sh - 1 : (iy + 1 < 0 ? 0 : iy + 1);
        int wy = (int)(ty * 256);
        for (int xx = x0; xx < x1; xx++) {
            float fx = (xx - x0 + 0.5f) / 4.f - 0.5f;
            int ix = (int)floorf(fx);
            int wx = (int)((fx - ix) * 256);
            int xa = ix < 0 ? 0 : (ix >= sw ? sw - 1 : ix), xb = ix + 1 >= sw ? sw - 1 : (ix + 1 < 0 ? 0 : ix + 1);
            const uint8_t *p00 = A + (ya * sw + xa) * 3, *p01 = A + (ya * sw + xb) * 3;
            const uint8_t *p10 = A + (yb * sw + xa) * 3, *p11 = A + (yb * sw + xb) * 3;
            int c[3];
            for (int k = 0; k < 3; k++) {
                int top = p00[k] * (256 - wx) + p01[k] * wx, bot = p10[k] * (256 - wx) + p11[k] * wx;
                c[k] = (top * (256 - wy) + bot * wy) >> 16;
            }
            g->fb[yy * SUI_W + xx] = (uint16_t)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3));
        }
    }
}

const sui_glass_t SUI_GLASS_LIGHT = {.tint_a = 46, .tint = 0xFFFFFF, .border_a = 92, .shadow_a = 70, .blur = true};
const sui_glass_t SUI_GLASS_CARD = {.tint_a = 58, .tint = 0xFFFFFF, .border_a = 80, .shadow_a = 40, .blur = false};

void sui_glass(sui_gfx_t *g, float x, float y, float w, float h, float r, const sui_glass_t *s)
{
    if (s->shadow_a) sui_shadow(g, x, y, w, h, r, 18, s->shadow_a);
    if (s->blur && g->tmp) {
        // keep the original pixels in the 4 corner squares so the blur stays inside the rounded shape
        int rc = (int)ceilf(r) + 1;
        if (rc > CORNER_MAX) rc = CORNER_MAX;
        uint16_t *save = (uint16_t *)(g->tmp + (size_t)SMALL_W * SMALL_H * 3 * 2);
        int bx0 = (int)floorf(x), by0 = (int)floorf(y), bx1 = (int)ceilf(x + w), by1 = (int)ceilf(y + h);
        int cxs[4] = {bx0, bx1 - rc, bx0, bx1 - rc}, cys[4] = {by0, by0, by1 - rc, by1 - rc};
        for (int k = 0; k < 4; k++)
            for (int j = 0; j < rc; j++)
                for (int i = 0; i < rc; i++) {
                    int px = cxs[k] + i, py = cys[k] + j;
                    save[(k * CORNER_MAX + j) * CORNER_MAX + i] =
                        (px >= 0 && px < SUI_W && py >= 0 && py < SUI_H) ? g->fb[py * SUI_W + px] : 0;
                }
        sui_blur(g, bx0, by0, bx1 - bx0, by1 - by0);
        float cx = x + w / 2, cy = y + h / 2;
        for (int k = 0; k < 4; k++)
            for (int j = 0; j < rc; j++)
                for (int i = 0; i < rc; i++) {
                    int px = cxs[k] + i, py = cys[k] + j;
                    if (px < g->clip_x0 || px >= g->clip_x1 || py < g->clip_y0 || py >= g->clip_y1) continue;
                    float cov = clamp01(0.5f - sd_rrect(px + .5f, py + .5f, cx, cy, w / 2, h / 2, r));
                    if (cov >= 1.f) continue;
                    uint16_t orig = save[(k * CORNER_MAX + j) * CORNER_MAX + i];
                    uint16_t *d = &g->fb[py * SUI_W + px];
                    *d = mix565(*d, orig, (int)((1.f - cov) * 256));
                }
    }
    sui_rrect(g, x, y, w, h, r, s->tint, s->tint_a);
    // light from above: brighter top half
    sui_gfx_t g2 = *g;
    sui_gfx_clip(&g2, (int)x, (int)y, (int)(x + w), (int)(y + h * 0.45f));
    if (g2.clip_x0 < g->clip_x0) g2.clip_x0 = g->clip_x0;
    if (g2.clip_x1 > g->clip_x1) g2.clip_x1 = g->clip_x1;
    if (g2.clip_y0 < g->clip_y0) g2.clip_y0 = g->clip_y0;
    if (g2.clip_y1 > g->clip_y1) g2.clip_y1 = g->clip_y1;
    sui_rrect(&g2, x, y, w, h, r, 0xFFFFFF, s->tint_a / 3);
    sui_rrect_stroke(g, x, y, w, h, r, 1.5f, 0xFFFFFF, s->border_a);
}

/* ---------------------------------------------------------------- text */
static int utf8_next(const char **ps)
{
    const unsigned char *s = (const unsigned char *)*ps;
    int c = s[0];
    if (!c) return 0;
    if (c < 0x80) { *ps += 1; return c; }
    if ((c & 0xE0) == 0xC0 && s[1]) { *ps += 2; return ((c & 0x1F) << 6) | (s[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && s[1] && s[2]) { *ps += 3; return ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); }
    if ((c & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) { *ps += 4; return '?'; }
    *ps += 1;
    return '?';
}

static const sui_glyph_t *glyph(const sui_font_t *f, int cp)
{
    int lo = 0, hi = f->count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->g[mid].cp == cp) return &f->g[mid];
        if (f->g[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    if (cp == 0x2019 || cp == 0x2018) return glyph(f, '\'');
    if (cp != '?' && cp != ' ') return glyph(f, cp > 0x2000 && cp < 0x2100 ? ' ' : '?');
    return NULL;
}

int sui_text_w(const sui_font_t *f, const char *s)
{
    int w = 0, cp;
    while (s && (cp = utf8_next(&s))) { const sui_glyph_t *gl = glyph(f, cp); if (gl) w += gl->adv; }
    return w;
}

static void draw_glyph(sui_gfx_t *g, const sui_font_t *f, const sui_glyph_t *gl, int x, int y, const paint_t *p)
{
    int gx = x + gl->bx, gy = y + gl->by;
    for (int j = 0; j < gl->h; j++) {
        int py = gy + j;
        if (py < g->clip_y0 || py >= g->clip_y1) continue;
        const uint8_t *src = f->px + gl->off + j * gl->w;
        for (int i = 0; i < gl->w; i++) {
            int px = gx + i;
            if (px < g->clip_x0 || px >= g->clip_x1 || !src[i]) continue;
            put(g, px, py, p, src[i] / 255.f);
        }
    }
}

int sui_text(sui_gfx_t *g, const sui_font_t *f, int x, int y, const char *s, uint32_t rgb, int a, int max_w)
{
    if (!s) return 0;
    paint_t p = paint(rgb, a);
    int total = sui_text_w(f, s);
    const sui_glyph_t *ell = glyph(f, 0x2026);
    int ell_w = ell ? ell->adv : 0;
    bool cut = max_w > 0 && total > max_w;
    int pen = x, cp;
    while ((cp = utf8_next(&s))) {
        const sui_glyph_t *gl = glyph(f, cp);
        if (!gl) continue;
        if (cut && pen - x + gl->adv + ell_w > max_w) {
            if (ell) { draw_glyph(g, f, ell, pen, y, &p); pen += ell_w; }
            break;
        }
        if (gl->w) draw_glyph(g, f, gl, pen, y, &p);
        pen += gl->adv;
    }
    return pen - x;
}

int sui_text_c(sui_gfx_t *g, const sui_font_t *f, int cx, int y, const char *s, uint32_t rgb, int a)
{
    int w = sui_text_w(f, s);
    return sui_text(g, f, cx - w / 2, y, s, rgb, a, 0);
}

int sui_text_r(sui_gfx_t *g, const sui_font_t *f, int rx, int y, const char *s, uint32_t rgb, int a)
{
    int w = sui_text_w(f, s);
    return sui_text(g, f, rx - w, y, s, rgb, a, 0);
}

/* ---------------------------------------------------------------- frames */
void sui_frame_copy(uint16_t *dst, const uint16_t *src) { if (dst != src) memcpy(dst, src, SUI_W * SUI_H * 2); }

void sui_frame_blend(uint16_t *dst, const uint16_t *a, const uint16_t *b, int t255)
{
    int t = t255 + (t255 >> 7);
    if (t <= 0) { sui_frame_copy(dst, a); return; }
    if (t >= 256) { sui_frame_copy(dst, b); return; }
    for (int i = 0; i < SUI_W * SUI_H; i++) dst[i] = mix565(a[i], b[i], t);
}

static inline uint16_t dim565(uint16_t c, int keep256)
{
    return mix565(0, c, keep256);
}

void sui_frame_slide(uint16_t *dst, const uint16_t *out, const uint16_t *in, float e, int dir)
{
    if (e <= 0.f) { sui_frame_copy(dst, out); return; }
    if (e >= 1.f) { sui_frame_copy(dst, in); return; }
    if (dir == 0) { sui_frame_blend(dst, out, in, (int)(e * 255)); return; }
    int in_off = (int)lroundf((1.f - e) * SUI_W);          // how far `in` still is off-screen
    int out_off = (int)lroundf(e * SUI_W * 0.3f);          // parallax of `out`
    int keep = (int)(256 - 120 * e);                       // dim `out`
    for (int y = 0; y < SUI_H; y++) {
        uint16_t *d = dst + y * SUI_W;
        const uint16_t *o = out + y * SUI_W, *n = in + y * SUI_W;
        if (dir > 0) {                                     // in enters from the right
            int edge = in_off;
            for (int x = 0; x < edge; x++) {
                int sx = x + out_off;
                uint16_t c = sx < SUI_W ? o[sx] : 0;
                int sh = edge - x < 28 ? (28 - (edge - x)) * 3 : 0;   // contact shadow
                d[x] = dim565(c, keep - sh);
            }
            memcpy(d + edge, n, (size_t)(SUI_W - edge) * 2);
        } else {                                           // in enters from the left
            int edge = SUI_W - in_off;
            memcpy(d, n + in_off, (size_t)edge * 2);
            for (int x = edge; x < SUI_W; x++) {
                int sx = x - out_off;
                uint16_t c = sx >= 0 ? o[sx] : 0;
                int sh = x - edge < 28 ? (28 - (x - edge)) * 3 : 0;
                d[x] = dim565(c, keep - sh);
            }
        }
    }
}

void sui_frame_crop(uint16_t *dst, const uint16_t *img, int img_w, int img_h, int ox, int oy)
{
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    if (ox > img_w - SUI_W) ox = img_w - SUI_W;
    if (oy > img_h - SUI_H) oy = img_h - SUI_H;
    for (int y = 0; y < SUI_H; y++) memcpy(dst + y * SUI_W, img + (size_t)(y + oy) * img_w + ox, SUI_W * 2);
}

void sui_frame_crop_blend(uint16_t *dst, const uint16_t *img, int img_w, int img_h, int ox, int oy, int t255)
{
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    if (ox > img_w - SUI_W) ox = img_w - SUI_W;
    if (oy > img_h - SUI_H) oy = img_h - SUI_H;
    int t = t255 + (t255 >> 7);
    for (int y = 0; y < SUI_H; y++) {
        uint16_t *d = dst + y * SUI_W;
        const uint16_t *s = img + (size_t)(y + oy) * img_w + ox;
        for (int x = 0; x < SUI_W; x++) d[x] = mix565(d[x], s[x], t);
    }
}

/* ---------------------------------------------------------------- icons */
void sui_icon(sui_gfx_t *g, sui_icon_t ic, float cx, float cy, float s, uint32_t c, int a)
{
    float u = s / 24.f;                                    // icons are designed on a 24-unit grid
#define X(v) (cx + ((v) - 12) * u)
#define Y(v) (cy + ((v) - 12) * u)
    switch (ic) {
    case SUI_IC_FACE:                                      // Orvo's little screen face
        sui_rrect_stroke(g, X(2), Y(4), 20 * u, 16 * u, 4.5f * u, 2.2f * u, c, a);
        sui_ellipse(g, X(8.5f), Y(10.5f), 1.4f * u, 2.4f * u, c, a);
        sui_ellipse(g, X(15.5f), Y(10.5f), 1.4f * u, 2.4f * u, c, a);
        sui_line(g, X(9), Y(15), X(12), Y(16.6f), 1.8f * u, c, a);
        sui_line(g, X(12), Y(16.6f), X(15), Y(15), 1.8f * u, c, a);
        break;
    case SUI_IC_PHOTOS:
        sui_rrect_stroke(g, X(2), Y(4), 20 * u, 16 * u, 3.5f * u, 2.2f * u, c, a);
        sui_circle(g, X(16), Y(9), 2.0f * u, c, a);
        sui_tri(g, X(4), Y(18.5f), X(10), Y(10.5f), X(15), Y(18.5f), c, a);
        sui_tri(g, X(11), Y(18.5f), X(15.5f), Y(13), X(20), Y(18.5f), c, a);
        break;
    case SUI_IC_CALENDAR:
        sui_rrect_stroke(g, X(3), Y(5), 18 * u, 16 * u, 3.5f * u, 2.2f * u, c, a);
        sui_rrect(g, X(3), Y(5), 18 * u, 5 * u, 3 * u, c, a);
        sui_line(g, X(8), Y(3), X(8), Y(6.5f), 2.2f * u, c, a);
        sui_line(g, X(16), Y(3), X(16), Y(6.5f), 2.2f * u, c, a);
        for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) sui_circle(g, X(7.5f + i * 4.5f), Y(13.5f + j * 3.8f), 1.2f * u, c, a);
        break;
    case SUI_IC_PLAY: sui_tri(g, X(7), Y(4), X(7), Y(20), X(20), Y(12), c, a); break;
    case SUI_IC_PAUSE:
        sui_rrect(g, X(6), Y(4), 4.5f * u, 16 * u, 1.6f * u, c, a);
        sui_rrect(g, X(13.5f), Y(4), 4.5f * u, 16 * u, 1.6f * u, c, a);
        break;
    case SUI_IC_NEXT:
        sui_tri(g, X(4), Y(5), X(4), Y(19), X(15), Y(12), c, a);
        sui_rrect(g, X(16), Y(5), 3.5f * u, 14 * u, 1.4f * u, c, a);
        break;
    case SUI_IC_PREV:
        sui_tri(g, X(20), Y(5), X(20), Y(19), X(9), Y(12), c, a);
        sui_rrect(g, X(4.5f), Y(5), 3.5f * u, 14 * u, 1.4f * u, c, a);
        break;
    case SUI_IC_PIN:
        sui_line(g, X(12), Y(13), X(12), Y(21), 2.2f * u, c, a);
        sui_rrect(g, X(6.5f), Y(11), 11 * u, 3 * u, 1.5f * u, c, a);
        sui_tri(g, X(8.5f), Y(12), X(15.5f), Y(12), X(12), Y(5), c, a);
        sui_circle(g, X(12), Y(5), 3.2f * u, c, a);
        break;
    case SUI_IC_SHUFFLE:
        sui_line(g, X(3), Y(7), X(16), Y(17), 2.2f * u, c, a);
        sui_line(g, X(3), Y(17), X(16), Y(7), 2.2f * u, c, a);
        sui_tri(g, X(15), Y(3.5f), X(15), Y(10.5f), X(21), Y(7), c, a);
        sui_tri(g, X(15), Y(13.5f), X(15), Y(20.5f), X(21), Y(17), c, a);
        break;
    case SUI_IC_CLOCK:
        sui_ring(g, X(12), Y(12), 9 * u, 2.2f * u, c, a);
        sui_line(g, X(12), Y(12), X(12), Y(7), 2.2f * u, c, a);
        sui_line(g, X(12), Y(12), X(15.5f), Y(14), 2.2f * u, c, a);
        break;
    case SUI_IC_MOON:
        sui_ring(g, X(12), Y(12), 8 * u, 2.2f * u, c, a);
        sui_circle(g, X(9), Y(10), 2 * u, c, a);
        break;
    case SUI_IC_NOTE:                                      // two beamed eighth notes
        sui_ellipse(g, X(6.5f), Y(18), 3.2f * u, 2.5f * u, c, a);
        sui_ellipse(g, X(16.5f), Y(16), 3.2f * u, 2.5f * u, c, a);
        sui_line(g, X(9.2f), Y(18), X(9.2f), Y(5.5f), 2.0f * u, c, a);
        sui_line(g, X(19.2f), Y(16), X(19.2f), Y(3.5f), 2.0f * u, c, a);
        sui_line(g, X(9.2f), Y(5.5f), X(19.2f), Y(3.5f), 3.2f * u, c, a);
        break;
    case SUI_IC_BOOK:                                      // open book
        sui_line(g, X(12), Y(6), X(12), Y(20), 2.0f * u, c, a);
        sui_line(g, X(12), Y(6), X(3), Y(4.5f), 2.0f * u, c, a);
        sui_line(g, X(12), Y(6), X(21), Y(4.5f), 2.0f * u, c, a);
        sui_line(g, X(3), Y(4.5f), X(3), Y(18.5f), 2.0f * u, c, a);
        sui_line(g, X(21), Y(4.5f), X(21), Y(18.5f), 2.0f * u, c, a);
        sui_line(g, X(3), Y(18.5f), X(12), Y(20), 2.0f * u, c, a);
        sui_line(g, X(21), Y(18.5f), X(12), Y(20), 2.0f * u, c, a);
        break;
    case SUI_IC_BACK30:
    case SUI_IC_FWD30: {                                   // circular arrow with "30"
        bool fw = ic == SUI_IC_FWD30;
        // gap at the top; the arrowhead sits at the gap end on the side of travel
        float ga = -1.5708f, gap = 0.75f;
        sui_arc(g, X(12), Y(12.5f), 9.f * u, 2.0f * u, ga + gap, ga + 6.2832f - gap * 0.35f, c, a);
        float hx = fw ? X(14.6f) : X(9.4f), hy = Y(3.5f);
        if (fw) sui_tri(g, hx + 3.6f * u, hy, hx - 1.2f * u, hy - 3.4f * u, hx - 1.2f * u, hy + 3.4f * u, c, a);
        else sui_tri(g, hx - 3.6f * u, hy, hx + 1.2f * u, hy - 3.4f * u, hx + 1.2f * u, hy + 3.4f * u, c, a);
        const sui_font_t *f = s >= 40 ? &g_sui_font_small : &g_sui_font_label;
        sui_text_c(g, f, (int)X(12), (int)(Y(12.5f) + f->ascent * 0.36f), "30", c, a);
        break;
    }
    case SUI_IC_VOL:
    case SUI_IC_VOL_LO:
        sui_rrect(g, X(3), Y(9), 4.5f * u, 6 * u, 1.2f * u, c, a);
        sui_tri(g, X(6), Y(9.2f), X(12.5f), Y(3.5f), X(12.5f), Y(12), c, a);
        sui_tri(g, X(6), Y(14.8f), X(12.5f), Y(20.5f), X(12.5f), Y(12), c, a);
        sui_arc(g, X(12.5f), Y(12), 4.2f * u, 2.0f * u, -0.8f, 0.8f, c, a);
        if (ic == SUI_IC_VOL) sui_arc(g, X(12.5f), Y(12), 8.4f * u, 2.0f * u, -0.85f, 0.85f, c, a);
        break;
    case SUI_IC_SPARK:
        sui_ellipse(g, X(12), Y(12), 1.8f * u, 9 * u, c, a);
        sui_ellipse(g, X(12), Y(12), 9 * u, 1.8f * u, c, a);
        sui_circle(g, X(12), Y(12), 2.6f * u, c, a);
        break;
    }
#undef X
#undef Y
}
