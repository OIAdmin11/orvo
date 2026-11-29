// face_render_priv.h -- internals shared by the modules below
//   face_render.c      face renderer front end: dirty-rect tracking and the per-frame render pass.
//   face_raster.c      RGB565 rasterizers for face primitives (ellipse, stroke, polygon) and the rotated can sprite cache.
#pragma once
// Shared verbatim by the ESP32-P4 firmware and the desktop preview tool.
#include <math.h>
#include <string.h>
#include "face_core.h"
#include "can_sprite.h"

// shared between the modules (were file-static before the split)

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
face_rect_t prim_bbox(const face_prim_t *p);

static inline bool rect_empty(face_rect_t r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }
static inline face_rect_t rect_isect(face_rect_t a, face_rect_t b)
{
    face_rect_t r = {imax(a.x0, b.x0), imax(a.y0, b.y0), imin(a.x1, b.x1), imin(a.y1, b.y1)};
    return r;
}
void fill_rect(uint16_t *fb, face_rect_t r, uint16_t c);
void build_can_cache(face_renderer_t *R, uint8_t *pool, size_t bytes);
void draw_prim(face_renderer_t *R, const face_prim_t *p, face_rect_t clip);
