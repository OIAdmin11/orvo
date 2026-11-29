// face_render.c -- tiny antialiased RGB565 rasterizer with dirty-rectangle updates.
// Shared verbatim by the ESP32-P4 firmware and the desktop preview tool.
#include <math.h>
#include <string.h>
#include "face_core.h"
#include "can_sprite.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MAX_RECTS (SCENE_MAX_PRIMS * 2 + 4)

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// classic 5-bit alpha blend on packed 565
static inline uint16_t blend565(uint16_t bg, uint16_t fg, uint32_t a8)
{
    if (a8 >= 252) return fg;
    if (a8 < 4) return bg;
    uint32_t a = (a8 + 4) >> 3;
    uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81Fu;
    uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81Fu;
    uint32_t r = ((((f - b) * a) >> 5) + b) & 0x07E0F81Fu;
    return (uint16_t)(r | (r >> 16));
}

/* ------------------------------------------------------------------ bounding boxes */
static face_rect_t prim_bbox(const face_prim_t *p)
{
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    switch (p->kind) {
    case PRIM_ELLIPSE: {
        float rr = p->angle_deg != 0.f ? fmaxf(p->rx, p->ry) : 0.f;
        float ex = rr ? rr : p->rx, ey = rr ? rr : p->ry;
        x0 = p->cx - ex; x1 = p->cx + ex; y0 = p->cy - ey; y1 = p->cy + ey;
        break;
    }
    case PRIM_STROKE:
    case PRIM_POLYGON: {
        for (int i = 0; i < p->npts; i++) {
            x0 = fminf(x0, p->pts[i][0]); x1 = fmaxf(x1, p->pts[i][0]);
            y0 = fminf(y0, p->pts[i][1]); y1 = fmaxf(y1, p->pts[i][1]);
        }
        if (p->kind == PRIM_STROKE) {
            float r = p->width * 0.5f;
            x0 -= r; y0 -= r; x1 += r; y1 += r;
        }
        break;
    }
    case PRIM_SPRITE: {
        float a = p->angle_deg * (float)M_PI / 180.f, c = cosf(a), s = sinf(a);
        float cxs[4] = {0, (float)CAN_SPRITE_W, (float)CAN_SPRITE_W, 0};
        float cys[4] = {0, 0, (float)CAN_SPRITE_H, (float)CAN_SPRITE_H};
        for (int i = 0; i < 4; i++) {
            float dx = cxs[i] - CAN_SPRITE_ANCHOR_X, dy = cys[i] - CAN_SPRITE_ANCHOR_Y;
            float X = p->cx + dx * c - dy * s, Y = p->cy + dx * s + dy * c;
            x0 = fminf(x0, X); x1 = fmaxf(x1, X); y0 = fminf(y0, Y); y1 = fmaxf(y1, Y);
        }
        break;
    }
    default:
        break;
    }
    face_rect_t r = {(int)floorf(x0) - 2, (int)floorf(y0) - 2, (int)ceilf(x1) + 3, (int)ceilf(y1) + 3};
    r.x0 = imax(r.x0, 0); r.y0 = imax(r.y0, 0);
    r.x1 = imin(r.x1, FACE_W); r.y1 = imin(r.y1, FACE_H);
    if (r.x1 < r.x0) r.x1 = r.x0;
    if (r.y1 < r.y0) r.y1 = r.y0;
    return r;
}

static inline bool rect_empty(face_rect_t r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }
static inline face_rect_t rect_isect(face_rect_t a, face_rect_t b)
{
    face_rect_t r = {imax(a.x0, b.x0), imax(a.y0, b.y0), imin(a.x1, b.x1), imin(a.y1, b.y1)};
    return r;
}
static inline face_rect_t rect_union(face_rect_t a, face_rect_t b)
{
    if (rect_empty(a)) return b;
    if (rect_empty(b)) return a;
    face_rect_t r = {imin(a.x0, b.x0), imin(a.y0, b.y0), imax(a.x1, b.x1), imax(a.y1, b.y1)};
    return r;
}
static inline int rect_area(face_rect_t r) { return rect_empty(r) ? 0 : (r.x1 - r.x0) * (r.y1 - r.y0); }

/* ------------------------------------------------------------------ primitives */
static void fill_rect(uint16_t *fb, face_rect_t r, uint16_t c)
{
    uint32_t c2 = c | ((uint32_t)c << 16);
    for (int y = r.y0; y < r.y1; y++) {
        uint16_t *row = fb + y * FACE_W;
        int x = r.x0;
        if ((x & 1) && x < r.x1) row[x++] = c;
        uint32_t *w = (uint32_t *)(row + x);
        int n2 = (r.x1 - x) >> 1;
        for (int i = 0; i < n2; i++) w[i] = c2;
        x += n2 * 2;
        if (x < r.x1) row[x] = c;
    }
}

static void draw_ellipse(face_renderer_t *R, const face_prim_t *p, face_rect_t clip)
{
    face_rect_t bb = rect_isect(prim_bbox(p), clip);
    if (rect_empty(bb) || p->rx <= 0.25f || p->ry <= 0.25f) return;
    uint16_t *fb = R->fb;
    const float rx = p->rx, ry = p->ry, irx2 = 1.f / (rx * rx), iry2 = 1.f / (ry * ry);
    const bool rot = p->angle_deg != 0.f;
    const float a = -p->angle_deg * (float)M_PI / 180.f, ca = cosf(a), sa = sinf(a);
    const float alpha = p->alpha;
    for (int y = bb.y0; y < bb.y1; y++) {
        float py = y + 0.5f - p->cy;
        int xs = bb.x0, xe = bb.x1;
        float in_l = 1e9f, in_r = -1e9f;     // fully-inside span (local x), no rotation only
        if (!rot) {
            float ryo = ry + 1.f, t = 1.f - (py * py) / (ryo * ryo);
            if (t <= 0.f) continue;
            float hw = (rx + 1.f) * sqrtf(t);
            xs = imax(xs, (int)floorf(p->cx - hw));
            xe = imin(xe, (int)ceilf(p->cx + hw) + 1);
            if (rx > 2.f && ry > 2.f && fabsf(py) < ry - 1.5f) {
                float ryi = ry - 1.5f, ti = 1.f - (py * py) / (ryi * ryi);
                if (ti > 0.f) { float hi = (rx - 1.5f) * sqrtf(ti); in_l = -hi; in_r = hi; }
            }
        }
        uint16_t *row = fb + y * FACE_W;
        for (int x = xs; x < xe; x++) {
            float px = x + 0.5f - p->cx, lx = px, ly = py;
            float cov;
            if (lx > in_l && lx < in_r) {
                cov = 1.f;
            } else {
                if (rot) { lx = px * ca - py * sa; ly = px * sa + py * ca; }
                float f = lx * lx * irx2 + ly * ly * iry2;
                if (f > 2.2f) continue;
                float gx = lx * irx2, gy = ly * iry2;
                float g = 2.f * sqrtf(gx * gx + gy * gy) + 1e-6f;
                float d = (f - 1.f) / g;
                cov = clampf(0.5f - d, 0.f, 1.f);
                if (cov <= 0.f) continue;
            }
            if (p->has_cut) {
                float dc = p->cut_nx * (x + 0.5f) + p->cut_ny * (y + 0.5f) - p->cut_c;
                cov *= clampf(0.5f - dc, 0.f, 1.f);
                if (cov <= 0.f) continue;
            }
            row[x] = blend565(row[x], p->color, (uint32_t)(cov * alpha));
        }
    }
}

static void draw_stroke(face_renderer_t *R, const face_prim_t *p, face_rect_t clip)
{
    face_rect_t bb = rect_isect(prim_bbox(p), clip);
    if (rect_empty(bb) || p->npts < 1) return;
    const int bw = bb.x1 - bb.x0;
    uint8_t *sc = R->scratch;
    for (int y = bb.y0; y < bb.y1; y++) memset(sc + (y - bb.y0) * bw, 0, bw);
    const float r = p->width * 0.5f, rout = r + 0.5f, rout2 = rout * rout;
    const int nseg = p->npts > 1 ? p->npts - 1 : 1;
    for (int i = 0; i < nseg; i++) {
        float ax = p->pts[i][0], ay = p->pts[i][1];
        float bx = p->pts[p->npts > 1 ? i + 1 : i][0], by = p->pts[p->npts > 1 ? i + 1 : i][1];
        float dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy, iL2 = L2 > 1e-6f ? 1.f / L2 : 0.f;
        face_rect_t sb = {(int)floorf(fminf(ax, bx) - r - 1), (int)floorf(fminf(ay, by) - r - 1),
                          (int)ceilf(fmaxf(ax, bx) + r + 2), (int)ceilf(fmaxf(ay, by) + r + 2)};
        sb = rect_isect(sb, bb);
        for (int y = sb.y0; y < sb.y1; y++) {
            float py = y + 0.5f;
            uint8_t *srow = sc + (y - bb.y0) * bw - bb.x0;
            for (int x = sb.x0; x < sb.x1; x++) {
                float px = x + 0.5f;
                float t = ((px - ax) * dx + (py - ay) * dy) * iL2;
                t = clampf(t, 0.f, 1.f);
                float qx = ax + t * dx - px, qy = ay + t * dy - py;
                float d2 = qx * qx + qy * qy;
                if (d2 >= rout2) continue;
                float cov = rout - sqrtf(d2);
                if (cov <= 0.f) continue;
                uint8_t c = cov >= 1.f ? 255 : (uint8_t)(cov * 255.f);
                if (c > srow[x]) srow[x] = c;
            }
        }
    }
    const uint32_t alpha = p->alpha;
    for (int y = bb.y0; y < bb.y1; y++) {
        uint8_t *srow = sc + (y - bb.y0) * bw;
        uint16_t *row = R->fb + y * FACE_W + bb.x0;
        for (int x = 0; x < bw; x++) {
            uint32_t c = srow[x];
            if (c) row[x] = blend565(row[x], p->color, (c * alpha + 127) / 255);
        }
    }
}

#define POLY_SS 5
static void draw_polygon(face_renderer_t *R, const face_prim_t *p, face_rect_t clip)
{
    face_rect_t bb = rect_isect(prim_bbox(p), clip);
    if (rect_empty(bb) || p->npts < 3) return;
    float *acc = R->rowcov;
    float xs[PRIM_MAX_PTS + 2];
    const int n = p->npts;
    const float w = 1.f / POLY_SS;
    for (int y = bb.y0; y < bb.y1; y++) {
        for (int x = bb.x0; x <= bb.x1; x++) acc[x] = 0.f;
        bool any = false;
        for (int s = 0; s < POLY_SS; s++) {
            float sy = y + (s + 0.5f) * w;
            int k = 0;
            for (int i = 0, j = n - 1; i < n; j = i++) {
                float yi = p->pts[i][1], yj = p->pts[j][1];
                if ((yi <= sy && yj > sy) || (yj <= sy && yi > sy)) {
                    float xi = p->pts[i][0], xj = p->pts[j][0];
                    xs[k++] = xi + (sy - yi) * (xj - xi) / (yj - yi);
                }
            }
            // insertion sort
            for (int i = 1; i < k; i++) {
                float v = xs[i]; int j = i - 1;
                while (j >= 0 && xs[j] > v) { xs[j + 1] = xs[j]; j--; }
                xs[j + 1] = v;
            }
            for (int i = 0; i + 1 < k; i += 2) {
                float xa = fmaxf(xs[i], (float)bb.x0), xb = fminf(xs[i + 1], (float)bb.x1);
                if (xb <= xa) continue;
                any = true;
                int ia = (int)xa, ib = (int)xb;
                if (ia == ib) { acc[ia] += (xb - xa) * w; continue; }
                acc[ia] += (ia + 1 - xa) * w;
                for (int q = ia + 1; q < ib; q++) acc[q] += w;
                if (ib < bb.x1) acc[ib] += (xb - ib) * w;
            }
        }
        if (!any) continue;
        uint16_t *row = R->fb + y * FACE_W;
        for (int x = bb.x0; x < bb.x1; x++) {
            float c = acc[x];
            if (c <= 0.002f) continue;
            if (c > 1.f) c = 1.f;
            row[x] = blend565(row[x], p->color, (uint32_t)(c * p->alpha));
        }
    }
}

/* ---- sprite sampling */
static inline void unpack565(uint16_t c, float *r, float *g, float *b)
{
    *r = (float)(c >> 11); *g = (float)((c >> 5) & 63); *b = (float)(c & 31);
}

// bilinear sample of the upright can at sprite coords (sx,sy) (pixel centres at +0.5)
static bool sample_can(float sx, float sy, uint16_t *out, float *out_a)
{
    sx -= 0.5f; sy -= 0.5f;
    int x0 = (int)floorf(sx), y0 = (int)floorf(sy);
    if (x0 < -1 || y0 < -1 || x0 >= CAN_SPRITE_W || y0 >= CAN_SPRITE_H) return false;
    float fx = sx - x0, fy = sy - y0;
    float R = 0, G = 0, B = 0, A = 0;
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < 2; i++) {
            int X = x0 + i, Y = y0 + j;
            if (X < 0 || Y < 0 || X >= CAN_SPRITE_W || Y >= CAN_SPRITE_H) continue;
            float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            int idx = Y * CAN_SPRITE_W + X;
            float a = CAN_SPRITE_A8[idx] * (1.f / 255.f) * wgt;
            if (a <= 0) continue;
            float r, g, b;
            unpack565(CAN_SPRITE_RGB565[idx], &r, &g, &b);
            R += r * a; G += g * a; B += b * a; A += a;
        }
    }
    if (A < 1.f / 255.f) return false;
    R /= A; G /= A; B /= A;
    *out = (uint16_t)(((int)(R + 0.5f) << 11) | ((int)(G + 0.5f) << 5) | (int)(B + 0.5f));
    *out_a = A;
    return true;
}

static void rotated_extent(float angle_deg, int *w, int *h, float *ox, float *oy)
{
    float a = angle_deg * (float)M_PI / 180.f, c = cosf(a), s = sinf(a);
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    float cxs[4] = {0, (float)CAN_SPRITE_W, (float)CAN_SPRITE_W, 0};
    float cys[4] = {0, 0, (float)CAN_SPRITE_H, (float)CAN_SPRITE_H};
    for (int i = 0; i < 4; i++) {
        float dx = cxs[i] - CAN_SPRITE_ANCHOR_X, dy = cys[i] - CAN_SPRITE_ANCHOR_Y;
        float X = dx * c - dy * s, Y = dx * s + dy * c;
        minx = fminf(minx, X); maxx = fmaxf(maxx, X); miny = fminf(miny, Y); maxy = fmaxf(maxy, Y);
    }
    *w = (int)ceilf(maxx - minx) + 3; *h = (int)ceilf(maxy - miny) + 3;
    *ox = -floorf(minx) + 1; *oy = -floorf(miny) + 1;
}

static inline float cache_angle(int i) { return -(float)(i * FACE_CAN_ANGLE_STEP); }

size_t face_can_cache_bytes(void)
{
    size_t total = 0;
    for (int i = 0; i < FACE_CAN_ANGLES; i++) {
        int w, h; float ox, oy;
        rotated_extent(cache_angle(i), &w, &h, &ox, &oy);
        total += (size_t)w * h * 3 + 8;
    }
    return total;
}

static void build_can_cache(face_renderer_t *R, uint8_t *pool, size_t bytes)
{
    size_t off = 0;
    for (int i = 0; i < FACE_CAN_ANGLES; i++) {
        int w, h; float ox, oy;
        float ang = cache_angle(i);
        rotated_extent(ang, &w, &h, &ox, &oy);
        size_t need = (size_t)w * h * 3 + 8;
        if (!pool || off + need > bytes) { R->can[i].w = 0; continue; }
        uint8_t *base = pool + off;
        base += ((uintptr_t)base & 1);                     // 2-byte align rgb
        uint16_t *rgb = (uint16_t *)base;
        uint8_t *al = base + (size_t)w * h * 2;
        off += need;
        float a = ang * (float)M_PI / 180.f, c = cosf(a), s = sinf(a);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                float dx = x + 0.5f - ox, dy = y + 0.5f - oy;
                float sx = dx * c + dy * s + CAN_SPRITE_ANCHOR_X;
                float sy = -dx * s + dy * c + CAN_SPRITE_ANCHOR_Y;
                uint16_t col; float alp;
                int idx = y * w + x;
                if (sample_can(sx, sy, &col, &alp)) { rgb[idx] = col; al[idx] = (uint8_t)(alp * 255.f + 0.5f); }
                else { rgb[idx] = 0; al[idx] = 0; }
            }
        }
        R->can[i].rgb = rgb; R->can[i].a = al; R->can[i].w = w; R->can[i].h = h;
        R->can[i].ox = ox; R->can[i].oy = oy;
    }
}

static void draw_sprite(face_renderer_t *R, const face_prim_t *p, face_rect_t clip)
{
    face_rect_t bb = rect_isect(prim_bbox(p), clip);
    if (rect_empty(bb)) return;
    const float ga = p->alpha * (1.f / 255.f);
    // fast path: cached rotation, integer placement
    float fi = -p->angle_deg / FACE_CAN_ANGLE_STEP;
    int ci = (int)floorf(fi + 0.5f);
    if (ci >= 0 && ci < FACE_CAN_ANGLES && fabsf(fi - ci) < 0.001f && R->can[ci].w > 0 &&
        p->cx == floorf(p->cx) && p->cy == floorf(p->cy)) {
        const uint16_t *crgb = R->can[ci].rgb;
        const uint8_t *ca = R->can[ci].a;
        const int cw = R->can[ci].w;
        int ox = (int)p->cx - (int)R->can[ci].ox, oy = (int)p->cy - (int)R->can[ci].oy;
        face_rect_t cb = {ox, oy, ox + cw, oy + R->can[ci].h};
        cb = rect_isect(cb, clip);
        uint32_t gai = p->alpha;
        for (int y = cb.y0; y < cb.y1; y++) {
            const uint16_t *srgb = crgb + (y - oy) * cw - ox;
            const uint8_t *sa = ca + (y - oy) * cw - ox;
            uint16_t *row = R->fb + y * FACE_W;
            for (int x = cb.x0; x < cb.x1; x++) {
                uint32_t a = sa[x];
                if (!a) continue;
                if (gai < 255) a = a * gai / 255;
                row[x] = blend565(row[x], srgb[x], a);
            }
        }
        return;
    }
    float a = p->angle_deg * (float)M_PI / 180.f, c = cosf(a), s = sinf(a);
    for (int y = bb.y0; y < bb.y1; y++) {
        uint16_t *row = R->fb + y * FACE_W;
        for (int x = bb.x0; x < bb.x1; x++) {
            float dx = x + 0.5f - p->cx, dy = y + 0.5f - p->cy;
            float sx = dx * c + dy * s + CAN_SPRITE_ANCHOR_X;
            float sy = -dx * s + dy * c + CAN_SPRITE_ANCHOR_Y;
            uint16_t col; float al;
            if (!sample_can(sx, sy, &col, &al)) continue;
            row[x] = blend565(row[x], col, (uint32_t)(al * ga * 255.f));
        }
    }
}

static void draw_prim(face_renderer_t *R, const face_prim_t *p, face_rect_t clip)
{
    if (p->alpha == 0) return;
    switch (p->kind) {
    case PRIM_ELLIPSE: draw_ellipse(R, p, clip); break;
    case PRIM_STROKE: draw_stroke(R, p, clip); break;
    case PRIM_POLYGON: draw_polygon(R, p, clip); break;
    case PRIM_SPRITE: draw_sprite(R, p, clip); break;
    default: break;
    }
}

/* ------------------------------------------------------------------ public */
void face_renderer_init(face_renderer_t *r, uint16_t *fb, uint8_t *scratch, float *rowcov,
                        void *can_pool, size_t can_pool_bytes)
{
    memset(r, 0, sizeof(*r));
    r->fb = fb; r->scratch = scratch; r->rowcov = rowcov;
    build_can_cache(r, (uint8_t *)can_pool, can_pool_bytes);
}

void face_render_invalidate(face_renderer_t *r) { r->have_prev = false; }

static int add_rect(face_rect_t *rects, int n, face_rect_t r)
{
    if (rect_empty(r) || n >= MAX_RECTS) {
        if (n >= MAX_RECTS && !rect_empty(r)) rects[n - 1] = rect_union(rects[n - 1], r);
        return n;
    }
    rects[n] = r;
    return n + 1;
}

static int merge_rects(face_rect_t *rects, int n)
{
    bool merged = true;
    while (merged) {
        merged = false;
        for (int i = 0; i < n && !merged; i++) {
            for (int j = i + 1; j < n; j++) {
                face_rect_t u = rect_union(rects[i], rects[j]);
                face_rect_t g = {rects[i].x0 - 8, rects[i].y0 - 8, rects[i].x1 + 8, rects[i].y1 + 8};
                bool touch = !rect_empty(rect_isect(g, rects[j]));
                if (touch || rect_area(u) <= (rect_area(rects[i]) + rect_area(rects[j])) * 5 / 4) {
                    rects[i] = u;
                    rects[j] = rects[--n];
                    merged = true;
                    break;
                }
            }
        }
    }
    return n;
}

bool face_render(face_renderer_t *R, const face_scene_t *s, face_rect_t *dirty)
{
    face_rect_t rects[MAX_RECTS];
    int n = 0;
    const face_rect_t full = {0, 0, FACE_W, FACE_H};
    if (!R->have_prev || R->prev.bg != s->bg) {
        rects[n++] = full;
    } else {
        int m = s->count > R->prev.count ? s->count : R->prev.count;
        for (int i = 0; i < m; i++) {
            const face_prim_t *a = i < R->prev.count ? &R->prev.prims[i] : NULL;
            const face_prim_t *b = i < s->count ? &s->prims[i] : NULL;
            if (a && b && memcmp(a, b, sizeof(*a)) == 0) continue;
            if (a && a->alpha) n = add_rect(rects, n, prim_bbox(a));
            if (b && b->alpha) n = add_rect(rects, n, prim_bbox(b));
        }
        n = merge_rects(rects, n);
    }
    face_rect_t u = {0, 0, 0, 0};
    int px = 0;
    for (int k = 0; k < n; k++) {
        face_rect_t c = rect_isect(rects[k], full);
        if (rect_empty(c)) continue;
        fill_rect(R->fb, c, s->bg);
        for (int i = 0; i < s->count; i++) {
            const face_prim_t *p = &s->prims[i];
            if (rect_empty(rect_isect(prim_bbox(p), c))) continue;
            draw_prim(R, p, c);
        }
        u = rect_union(u, c);
        px += rect_area(c);
    }
    memcpy(&R->prev, s, sizeof(*s));
    R->have_prev = true;
    R->last_dirty_px = px;
    R->last_rect_count = n;
    if (dirty) *dirty = u;
    return px > 0;
}
