// sui_wx_art.c -- procedural weather art: sun, moon + stars, clouds, rain, snow, hail, lightning, fog
// and wind, all from the canvas primitives (no bitmaps). One routine draws both the big animated
// scene (big = true, time t, area 380x300 * s around cx,cy) and the small icons of the forecast strip.
#include "screen_ui.h"
#include <math.h>
#include "sui_style.h"

#define SUN_C 0xFFC94A
#define SUN_HI 0xFFE38F
#define MOON_C 0xF4ECCF
#define DROP_C 0x4E9FE0
#define BOLT_C 0xFFD23F

static float hash01(int i) { uint32_t h = (uint32_t)i * 2654435761u; h ^= h >> 15; return (h & 0xFFFF) / 65535.f; }

static uint32_t px_rgb(const sui_gfx_t *g, float x, float y)
{
    int ix = (int)x, iy = (int)y;
    if (ix < 0 || iy < 0 || ix >= SUI_W || iy >= SUI_H) return 0x1B2A4A;
    uint16_t c = g->fb[iy * SUI_W + ix];
    return ((uint32_t)(c >> 11) << 19) | ((uint32_t)((c >> 5) & 63) << 10) | ((uint32_t)(c & 31) << 3);
}

static void sun(sui_gfx_t *g, float x, float y, float r, float t, bool big)
{
    if (big) sui_glow(g, x, y, r * 2.1f, SUN_C, 55 + (int)(15 * sinf(t * 1.7f)));
    for (int i = 0; i < 10; i++) {
        float an = i * 0.6283185f + t * 0.35f;
        float r0 = r * 1.28f, r1 = r * (1.58f + (big ? 0.09f * sinf(t * 2.2f + i) : 0.f));
        sui_line(g, x + cosf(an) * r0, y + sinf(an) * r0, x + cosf(an) * r1, y + sinf(an) * r1, fmaxf(2.f, r * 0.13f), SUN_C, 255);
    }
    sui_circle(g, x, y, r, SUN_C, 255);
    sui_circle(g, x - r * 0.22f, y - r * 0.22f, r * 0.55f, SUN_HI, 150);
}

static void moon(sui_gfx_t *g, float x, float y, float r, float t, bool big)
{
    float sx = x + r * 0.48f, sy = y - r * 0.28f;
    uint32_t sky = px_rgb(g, sx, sy);              // the crescent's shadow is the sky behind it
    sui_circle(g, x, y, r, MOON_C, 255);
    sui_circle(g, x - r * 0.35f, y + r * 0.3f, r * 0.14f, 0xE2D7B0, 200);
    sui_circle(g, x - r * 0.05f, y + r * 0.62f, r * 0.09f, 0xE2D7B0, 200);
    sui_circle(g, sx, sy, r * 0.86f, sky, 255);
    if (big) sui_glow(g, x, y, r * 2.f, MOON_C, 34 + (int)(8 * sinf(t)));   // over both: no seam
}

static void stars(sui_gfx_t *g, float cx, float cy, float s, float t)
{
    for (int i = 0; i < 11; i++) {
        float x = cx + (hash01(i * 3 + 1) - 0.5f) * 360 * s, y = cy + (hash01(i * 7 + 2) - 0.6f) * 260 * s;
        float tw = 0.5f + 0.5f * sinf(t * (1.3f + hash01(i) * 1.5f) + i * 1.7f);
        sui_circle(g, x, y, (1.6f + 1.4f * hash01(i * 5)) * s + tw, 0xFFFFFF, 90 + (int)(150 * tw));
    }
}

// a puffy cloud centred at x,y; s = scale (1 = about 130 px wide)
static void cloud(sui_gfx_t *g, float x, float y, float s, uint32_t col, uint32_t shade, int a)
{
    for (int pass = 0; pass < 2; pass++) {
        float o = pass ? 0.f : 5.f * s;
        uint32_t c = pass ? col : shade;
        sui_circle(g, x - 32 * s, y + 4 * s + o, 28 * s, c, a);
        sui_circle(g, x + 4 * s, y - 16 * s + o, 38 * s, c, a);
        sui_circle(g, x + 40 * s, y + 6 * s + o, 26 * s, c, a);
        sui_rrect(g, x - 60 * s, y + o, 126 * s, 34 * s, 17 * s, c, a);
    }
    sui_circle(g, x - 6 * s, y - 28 * s, 16 * s, 0xFFFFFF, a / 10);
}

// falling things under a cloud: kind 0 rain, 1 snow, 2 hail; n of them
static void fall(sui_gfx_t *g, float x, float y, float s, float t, int kind, int n, float speed, bool big)
{
    float span = big ? 130.f * s : 34.f * s, w = 120.f * s;
    for (int i = 0; i < n; i++) {
        float ph = hash01(i * 13 + kind), px = x - w / 2 + (i + 0.5f) * w / n + (hash01(i * 31) - 0.5f) * 10 * s;
        float d = big ? fmodf(t * speed * s + ph * span, span) : ph * span;
        float py = y + d, fade = big ? 1.f - d / span : 1.f;
        int a = (int)(255 * fminf(1.f, fade * 1.6f));
        if (kind == 0) sui_line(g, px, py, px - 5 * s, py + 16 * s, fmaxf(1.5f, 3.2f * s), DROP_C, a);
        else if (kind == 1) sui_circle(g, px + sinf(t * 1.8f + i) * 7 * s, py, fmaxf(1.5f, 4.5f * s), big ? 0xFFFFFF : 0x8DB8DA, a);
        else { sui_circle(g, px, py, fmaxf(1.5f, 4.f * s), 0xF4FBFF, a); sui_ring(g, px, py, fmaxf(1.5f, 4.f * s), 1.f, 0x9FB8C8, a); }
    }
}

static void bolt(sui_gfx_t *g, float x, float y, float s, int a)
{
    sui_tri(g, x + 10 * s, y - 26 * s, x - 16 * s, y + 8 * s, x + 2 * s, y + 8 * s, BOLT_C, a);
    sui_tri(g, x - 4 * s, y + 2 * s, x + 14 * s, y + 2 * s, x - 10 * s, y + 40 * s, BOLT_C, a);
}

static void fog(sui_gfx_t *g, float x, float y, float s, float t, bool big)
{
    for (int i = 0; i < 4; i++) {
        float dx = big ? sinf(t * 0.6f + i * 1.9f) * 24 * s : 0.f, w = (170 - (i % 2) * 40) * s;
        sui_rrect(g, x - w / 2 + dx + (i % 2 ? 16 : -10) * s, y + (i * 26 - 30) * s, w, 13 * s, 6.5f * s, big ? 0xEEF3F4 : 0xA9BAC4, 210);
    }
}

static void wind(sui_gfx_t *g, float x, float y, float s, float t, bool big)
{
    uint32_t col = big ? 0xFFFFFF : 0x8FA6B3;      // the strip is white: grey lines there
    for (int k = 0; k < 3; k++) {
        float y0 = y + (k * 36 - 36) * s, len = (190 - k * 30) * s, x0 = x - len / 2 + (k == 1 ? 20 * s : 0);
        float px = x0, py = y0;
        for (int i = 1; i <= 16; i++) {
            float u = i / 16.f, nx = x0 + u * len;
            float ny = y0 + sinf(u * 6.f + (big ? t * 3.f : 0.f) + k) * 7 * s;
            sui_line(g, px, py, nx, ny, fmaxf(2.f, 5.f * s), col, 220);
            px = nx; py = ny;
        }
        sui_arc(g, px - 2 * s, py - 12 * s, 12 * s, fmaxf(2.f, 5.f * s), -1.6f, 1.6f, col, 220);
    }
    if (big) {                                     // a leaf blowing past
        float u = fmodf(t * 0.45f, 1.f), lx = x - 190 * s + u * 380 * s, ly = y - 90 * s + sinf(u * 9.f) * 30 * s;
        sui_ellipse(g, lx, ly, 11 * s, 6 * s, 0x7BBF5A, (int)(255 * sinf(u * 3.14159f)));
    }
}

void sui_wx_art(sui_gfx_t *g, sui_wx_cond_t c, bool night, float cx, float cy, float s, float t, bool big)
{
    float drift = big ? sinf(t * 0.45f) * 10 * s : 0.f;
    float ft = big ? t : 0.f;
    if (c == SUI_WX_SUNNY && night) c = SUI_WX_CLEAR_NIGHT;
    switch (c) {
    case SUI_WX_SUNNY: sun(g, cx, cy, 70 * s, ft, big); break;
    case SUI_WX_CLEAR_NIGHT:
        if (big) stars(g, cx, cy, s, t);
        moon(g, cx, cy, 64 * s, ft, big);
        break;
    case SUI_WX_PARTLY:
        if (night) moon(g, cx - 34 * s, cy - 40 * s, 46 * s, ft, big);
        else sun(g, cx - 34 * s, cy - 40 * s, 46 * s, ft, big);
        cloud(g, cx + 22 * s + drift, cy + 26 * s, 1.0f * s, 0xFFFFFF, 0xD5E2EA, 255);
        break;
    case SUI_WX_CLOUDY: case SUI_WX_ODD:
        cloud(g, cx - 42 * s - drift, cy - 26 * s, 0.8f * s, 0xE4EBF0, 0xC3CFD8, 255);
        cloud(g, cx + 22 * s + drift, cy + 16 * s, 1.05f * s, 0xFFFFFF, 0xD5E2EA, 255);
        if (c == SUI_WX_ODD) bolt(g, cx + 70 * s, cy - 50 * s, 0.6f * s, 255);
        break;
    case SUI_WX_FOG:
        cloud(g, cx + drift, cy - 40 * s, 0.9f * s, 0xEDF2F5, 0xCBD6DD, 200);
        fog(g, cx, cy + 40 * s, s, ft, big);
        break;
    case SUI_WX_WINDY:
        if (big) cloud(g, cx + 80 * s - drift, cy - 80 * s, 0.6f * s, 0xFFFFFF, 0xD5E2EA, 230);
        wind(g, cx, cy + 10 * s, s, ft, big);
        break;
    default: {                                     // something falls out of the cloud
        bool dark = c == SUI_WX_POURING || c == SUI_WX_STORM || c == SUI_WX_STORM_RAIN;
        float ccy = cy - 40 * s;
        if (c == SUI_WX_STORM || c == SUI_WX_STORM_RAIN) {
            float ph = fmodf(t, 2.6f);                // a double flash, then the bolt fades
            bool flash = big && (ph < 0.12f || (ph > 0.22f && ph < 0.3f));
            int ba = !big ? 255 : ph < 0.3f ? 255 : ph < 0.7f ? (int)(255 * (0.7f - ph) / 0.4f) : 0;
            if (flash) sui_glow(g, cx, ccy + 30 * s, 145 * s, 0xFFFFFF, 120);
            if (ba > 0) bolt(g, cx + 6 * s, ccy + 62 * s, 1.2f * s, ba);
        }
        if (c == SUI_WX_RAIN || c == SUI_WX_POURING || c == SUI_WX_STORM_RAIN || c == SUI_WX_SLEET)
            fall(g, cx + drift * 0.5f, ccy + 40 * s, s, ft, 0, c == SUI_WX_POURING ? (big ? 16 : 5) : (big ? 9 : 3),
                 c == SUI_WX_POURING ? 330.f : 220.f, big);
        if (c == SUI_WX_SNOW || c == SUI_WX_SLEET) fall(g, cx + drift * 0.5f, ccy + 44 * s, s, ft, 1, big ? 10 : 3, 60.f, big);
        if (c == SUI_WX_HAIL) fall(g, cx, ccy + 44 * s, s, ft, 2, big ? 10 : 3, 260.f, big);
        cloud(g, cx + drift, ccy, 1.1f * s, dark ? 0xA9B5C1 : 0xF2F6F8, dark ? 0x8794A3 : 0xCBD6DD, 255);
        break;
    }
    }
}
