// sui_gfx_priv.h -- internals shared by the modules below
//   sui_gfx.c          RGB565 drawing primitives for the screen modes: clipping, blending, fills, gradients, rounded rects, circles, arcs, lines.
//   sui_gfx_fx.c       screen effects: glow, shadow, box blur, frosted glass and whole-frame copy/blend/slide/crop.
//   sui_text.c         UTF-8 text rendering with the anti-aliased bitmap fonts in sui_fonts.c.
//   sui_icons.c        vector icons drawn from primitives (no bitmaps).
#pragma once
#include "screen_ui.h"
#include <math.h>
#include <string.h>
#include "sui_style.h"

#define CORNER_MAX 48
#define SMALL_W (SUI_W / 4 + 2)
#define SMALL_H (SUI_H / 4 + 2)

typedef struct { int r5, g6, b5; uint16_t c; int a; } paint_t;

// shared between the modules (were file-static before the split)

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
bool bbox(const sui_gfx_t *g, float x0, float y0, float x1, float y1, int *ix0, int *iy0, int *ix1, int *iy1);

static inline float sd_rrect(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
    if (qx > 0.f && qy > 0.f) return sqrtf(qx * qx + qy * qy) - r;
    return (qx > qy ? qx : qy) - r;
}
