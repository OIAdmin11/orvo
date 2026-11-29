// sui_text.c -- UTF-8 text rendering with the anti-aliased bitmap fonts in sui_fonts.c.
#include "sui_gfx_priv.h"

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
