// sui_gfx.h -- the 800x480 RGB565 canvas: fonts, AA shapes, frosted glass, text, frame ops, icons.
// Part of screen_ui (include "screen_ui.h").
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_W 800
#define SUI_H 480

/* ================================================================== fonts */
typedef struct {
    uint16_t cp;            // unicode code point
    int16_t adv;            // advance (px)
    int16_t bx, by;         // bitmap top-left relative to (pen x, baseline); by < 0 = above baseline
    uint16_t w, h;
    uint32_t off;           // offset into px[]
} sui_glyph_t;

typedef struct {
    int size, ascent, descent, count;
    const sui_glyph_t *g;   // sorted by cp
    const uint8_t *px;      // 8-bit alpha
} sui_font_t;

extern const sui_font_t g_sui_font_label;   // 17 px bold   (kickers, small caps labels)
extern const sui_font_t g_sui_font_small;   // 21 px semibold
extern const sui_font_t g_sui_font_body;    // 26 px bold
extern const sui_font_t g_sui_font_title;   // 36 px extrabold
extern const sui_font_t g_sui_font_huge;    // 84 px extrabold, digits ":" " " A P M only (clock)

/* ================================================================== gfx */
typedef struct {
    uint16_t *fb;           // SUI_W * SUI_H RGB565 (little-endian r5g6b5)
    int clip_x0, clip_y0, clip_x1, clip_y1;   // half-open clip rect
    uint8_t *tmp;           // scratch for blur (>= sui_gfx_tmp_bytes())
} sui_gfx_t;

size_t sui_gfx_tmp_bytes(void);
void sui_gfx_init(sui_gfx_t *g, uint16_t *fb, uint8_t *tmp);
void sui_gfx_clip(sui_gfx_t *g, int x0, int y0, int x1, int y1);
void sui_gfx_noclip(sui_gfx_t *g);

static inline uint16_t sui_565(uint32_t rgb)
{
    return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// colours are 0xRRGGBB, alpha 0..255
void sui_fill(sui_gfx_t *g, int x, int y, int w, int h, uint32_t rgb, int a);
void sui_vgrad(sui_gfx_t *g, int x, int y, int w, int h, uint32_t top, uint32_t bot);
void sui_rrect(sui_gfx_t *g, float x, float y, float w, float h, float r, uint32_t rgb, int a);
void sui_rrect_stroke(sui_gfx_t *g, float x, float y, float w, float h, float r, float lw, uint32_t rgb, int a);
void sui_circle(sui_gfx_t *g, float cx, float cy, float r, uint32_t rgb, int a);
void sui_ring(sui_gfx_t *g, float cx, float cy, float r, float lw, uint32_t rgb, int a);
void sui_arc(sui_gfx_t *g, float cx, float cy, float r, float lw, float a0, float a1, uint32_t rgb, int a);   // radians, clockwise
// blit an RGB565 image (w x h) at (x,y) with rounded corners r and alpha a (0..255)
void sui_blit_round(sui_gfx_t *g, const uint16_t *img, int w, int h, int x, int y, float r, int a);
void sui_line(sui_gfx_t *g, float x0, float y0, float x1, float y1, float lw, uint32_t rgb, int a);
void sui_tri(sui_gfx_t *g, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb, int a);
void sui_ellipse(sui_gfx_t *g, float cx, float cy, float rx, float ry, uint32_t rgb, int a);
// soft radial glow / blob
void sui_glow(sui_gfx_t *g, float cx, float cy, float r, uint32_t rgb, int a);
// frosted blur of a region (downsample 4x, box blur, bilinear upsample)
void sui_blur(sui_gfx_t *g, int x, int y, int w, int h);
// soft drop shadow under a rounded rect
void sui_shadow(sui_gfx_t *g, float x, float y, float w, float h, float r, float spread, int a);

typedef struct {
    int tint_a;             // white tint alpha (light glass: ~40)
    uint32_t tint;          // tint colour (default white)
    int border_a;           // 1.5 px border alpha
    int shadow_a;           // drop shadow alpha (0 = none)
    bool blur;              // frost the background underneath
} sui_glass_t;
extern const sui_glass_t SUI_GLASS_LIGHT;    // cards on photos / face
extern const sui_glass_t SUI_GLASS_CARD;     // calendar cards
void sui_glass(sui_gfx_t *g, float x, float y, float w, float h, float r, const sui_glass_t *s);

// text (UTF-8). y = baseline. Returns the drawn width. max_w > 0 ellipsizes ("…").
int sui_text_w(const sui_font_t *f, const char *s);
int sui_text(sui_gfx_t *g, const sui_font_t *f, int x, int y, const char *s, uint32_t rgb, int a, int max_w);
int sui_text_c(sui_gfx_t *g, const sui_font_t *f, int cx, int y, const char *s, uint32_t rgb, int a);
int sui_text_r(sui_gfx_t *g, const sui_font_t *f, int rx, int y, const char *s, uint32_t rgb, int a);

// whole-frame operations (SUI_W*SUI_H buffers)
void sui_frame_copy(uint16_t *dst, const uint16_t *src);
void sui_frame_copy_rect(uint16_t *dst, const uint16_t *src, int x, int y, int w, int h);   // clipped
void sui_frame_blend(uint16_t *dst, const uint16_t *a, const uint16_t *b, int t255);   // dst = a*(1-t)+b*t
// push transition: `in` slides in from the side `dir` (+1 = from the right), `out` parallaxes and dims.
void sui_frame_slide(uint16_t *dst, const uint16_t *out, const uint16_t *in, float e, int dir);
// copy an 800x480 window at (ox,oy) out of a larger image (cover-scaled photo)
void sui_frame_crop(uint16_t *dst, const uint16_t *img, int img_w, int img_h, int ox, int oy);
void sui_frame_crop_blend(uint16_t *dst, const uint16_t *img, int img_w, int img_h, int ox, int oy, int t255);

// icons (centred at cx,cy, nominal size s)
typedef enum { SUI_IC_FACE, SUI_IC_PHOTOS, SUI_IC_CALENDAR, SUI_IC_PLAY, SUI_IC_PAUSE, SUI_IC_NEXT, SUI_IC_PREV,
               SUI_IC_PIN, SUI_IC_SHUFFLE, SUI_IC_CLOCK, SUI_IC_MOON, SUI_IC_SPARK,
               SUI_IC_NOTE, SUI_IC_BOOK, SUI_IC_BACK30, SUI_IC_FWD30, SUI_IC_VOL, SUI_IC_VOL_LO,
               SUI_IC_GEAR, SUI_IC_WIFI, SUI_IC_LOCK, SUI_IC_REFRESH, SUI_IC_CLOSE, SUI_IC_CHECK, SUI_IC_BACKSPACE,
               SUI_IC_SHIFT, SUI_IC_EYE, SUI_IC_EYE_OFF, SUI_IC_PLUS, SUI_IC_MIC, SUI_IC_MIC_OFF, SUI_IC_SUN,
               SUI_IC_GLOBE, SUI_IC_HOME, SUI_IC_INFO, SUI_IC_RESET, SUI_IC_SHIELD, SUI_IC_CHEVRON, SUI_IC_CHEVRON_L,
               SUI_IC_MINUS, SUI_IC_SPEAKER, SUI_IC_MUTE } sui_icon_t;
void sui_icon(sui_gfx_t *g, sui_icon_t ic, float cx, float cy, float s, uint32_t rgb, int a);

#ifdef __cplusplus
}
#endif
