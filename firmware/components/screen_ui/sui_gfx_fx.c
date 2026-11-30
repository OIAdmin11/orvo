// sui_gfx_fx.c -- screen effects: glow, shadow, box blur, frosted glass and whole-frame copy/blend/slide/crop.
#include "sui_gfx_priv.h"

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

/* ---------------------------------------------------------------- frames */
void sui_frame_copy(uint16_t *dst, const uint16_t *src) { if (dst != src) memcpy(dst, src, SUI_W * SUI_H * 2); }

void sui_frame_copy_rect(uint16_t *dst, const uint16_t *src, int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SUI_W) w = SUI_W - x;
    if (y + h > SUI_H) h = SUI_H - y;
    for (int r = 0; r < h; r++) memcpy(dst + (size_t)(y + r) * SUI_W + x, src + (size_t)(y + r) * SUI_W + x, (size_t)w * 2);
}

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
