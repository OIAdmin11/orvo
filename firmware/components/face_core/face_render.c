// face_render.c -- face renderer front end: dirty-rect tracking and the per-frame render pass.
#include "face_render_priv.h"

#define MAX_RECTS (SCENE_MAX_PRIMS * 2 + 4)
static inline face_rect_t rect_union(face_rect_t a, face_rect_t b)
{
    if (rect_empty(a)) return b;
    if (rect_empty(b)) return a;
    face_rect_t r = {imin(a.x0, b.x0), imin(a.y0, b.y0), imax(a.x1, b.x1), imax(a.y1, b.y1)};
    return r;
}
static inline int rect_area(face_rect_t r) { return rect_empty(r) ? 0 : (r.x1 - r.x0) * (r.y1 - r.y0); }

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
