// sui_music.c -- Orvo's Now Playing screen: cover art on a frosted, washed-out blow-up of itself,
// a light glass card with the track (or audiobook chapter), progress and transport controls,
// and a volume pill under the cover. Same light-glass look as the calendar and photo overlays.
//
//   +-----------+  +---------------------------+
//   |           |  | ||| NOW PLAYING            |
//   |   cover   |  | Title that may wrap onto  |
//   |   280px   |  | two lines                 |
//   |           |  | Artist / author           |
//   +-----------+  | Album / book              |
//   ( -  ====  + ) | ======o----------  times  |
//                  |   |<   (30)  (>)  (30)  >| |
//                  +---------------------------+
#include "screen_ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define INK 0x13201C
#define INK_MUTED 0x46675D
#define SEAFOAM 0x8FCFB8
#define TEAL 0x2C9C83

// layout (landscape 800x480)
#define ART_X 56
#define ART_Y 60
#define VOL_Y 364
#define VOL_H 56
#define VOL_TX0 110.f
#define VOL_TX1 282.f
#define CARD_X 392
#define CARD_Y 60
#define CARD_W 356
#define CARD_H 360
#define TX (CARD_X + 30)
#define TW (CARD_W - 60)
#define BAR_Y 300
#define CTRL_CY 372.f
#define CARD_CX (CARD_X + CARD_W / 2.f)

static float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static float ease_out(float t) { t = clamp01(t); float u = 1.f - t; return 1.f - u * u * u; }

/* ---------------------------------------------------------------- backdrop */
static inline uint16_t px_lerp(const uint16_t *img, float fx, float fy)
{
    int x0 = (int)fx, y0 = (int)fy;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 > SUI_ART_W - 2) x0 = SUI_ART_W - 2;
    if (y0 > SUI_ART_H - 2) y0 = SUI_ART_H - 2;
    float wx = clamp01(fx - x0), wy = clamp01(fy - y0);
    const uint16_t *p = img + y0 * SUI_ART_W + x0;
    uint16_t a = p[0], b = p[1], c = p[SUI_ART_W], d = p[SUI_ART_W + 1];
    float r = ((a >> 11) * (1 - wx) + (b >> 11) * wx) * (1 - wy) + ((c >> 11) * (1 - wx) + (d >> 11) * wx) * wy;
    float g = (((a >> 5) & 63) * (1 - wx) + ((b >> 5) & 63) * wx) * (1 - wy) + (((c >> 5) & 63) * (1 - wx) + ((d >> 5) & 63) * wx) * wy;
    float bl = ((a & 31) * (1 - wx) + (b & 31) * wx) * (1 - wy) + ((c & 31) * (1 - wx) + (d & 31) * wx) * wy;
    return (uint16_t)(((int)(r + .5f) << 11) | ((int)(g + .5f) << 5) | (int)(bl + .5f));
}

void sui_music_backdrop(sui_gfx_t *g, const uint16_t *art)
{
    if (!art) { sui_view_backdrop(g, 0.f); return; }
    // blow the cover up to fill the screen (cover crop), frost it twice, then wash it light so the
    // glass card and the dark text stay readable whatever the colours of the cover are
    float s = (float)SUI_ART_W / SUI_W;                   // art px per screen px
    float oy = (SUI_ART_H - SUI_H * s) / 2.f;
    for (int y = 0; y < SUI_H; y++) {
        uint16_t *d = g->fb + y * SUI_W;
        float fy = oy + (y + .5f) * s - .5f;
        for (int x = 0; x < SUI_W; x++) d[x] = px_lerp(art, (x + .5f) * s - .5f, fy);
    }
    sui_blur(g, 0, 0, SUI_W, SUI_H);
    sui_blur(g, 0, 0, SUI_W, SUI_H);
    sui_fill(g, 0, 0, SUI_W, SUI_H, 0xF4FBF8, 128);
    sui_glow(g, 140, 70, 360, 0xFFFFFF, 120);
    sui_glow(g, 700, 440, 340, 0x8FCFB8, 70);
}

/* ---------------------------------------------------------------- helpers */
static void fmt_time(char *out, size_t n, uint32_t ms)
{
    uint32_t s = ms / 1000, h = s / 3600, m = (s / 60) % 60;
    if (h) snprintf(out, n, "%u:%02u:%02u", (unsigned)h, (unsigned)m, (unsigned)(s % 60));
    else snprintf(out, n, "%u:%02u", (unsigned)m, (unsigned)(s % 60));
}

// split s into a first line that fits max_w (at a space) and the rest; false = fits on one line
static bool wrap2(const sui_font_t *f, const char *s, int max_w, char *l1, size_t n1, const char **rest)
{
    if (sui_text_w(f, s) <= max_w) return false;
    size_t best = 0, len = strlen(s);
    for (size_t i = 1; i < len && i < n1 - 1; i++) {
        if (s[i] != ' ') continue;
        memcpy(l1, s, i);
        l1[i] = 0;
        if (sui_text_w(f, l1) <= max_w) best = i;
        else break;
    }
    if (!best) return false;                              // one long word: ellipsize instead
    memcpy(l1, s, best);
    l1[best] = 0;
    *rest = s + best + 1;
    return true;
}

static float btn_cx(bool book, int i)
{
    // music: prev, play, next  |  book: prev, -30, play, +30, next
    return book ? CARD_CX + (i - 2) * 64.f : CARD_CX + (i - 1) * 78.f;
}

static sui_action_t btn_act(bool book, int i)
{
    static const sui_action_t mus[3] = {SUI_ACT_MUSIC_PREV, SUI_ACT_MUSIC_PLAYPAUSE, SUI_ACT_MUSIC_NEXT};
    static const sui_action_t bk[5] = {SUI_ACT_MUSIC_PREV, SUI_ACT_MUSIC_BACK30, SUI_ACT_MUSIC_PLAYPAUSE,
                                       SUI_ACT_MUSIC_FWD30, SUI_ACT_MUSIC_NEXT};
    return book ? bk[i] : mus[i];
}

sui_action_t sui_music_hit(bool book, int volume, float x, float y, int *vol)
{
    int n = book ? 5 : 3;
    if (fabsf(y - CTRL_CY) < 36.f)
        for (int i = 0; i < n; i++)
            if (fabsf(x - btn_cx(book, i)) < (book ? 32.f : 38.f)) return btn_act(book, i);
    if (y >= VOL_Y - 8 && y < VOL_Y + VOL_H + 8 && x >= ART_X - 8 && x < ART_X + SUI_ART_W + 8) {
        int v = volume;
        if (x < VOL_TX0 - 6) v -= 10;
        else if (x > VOL_TX1 + 6) v += 10;
        else v = (int)lroundf((x - VOL_TX0) / (VOL_TX1 - VOL_TX0) * 100.f);
        *vol = v < 0 ? 0 : (v > 100 ? 100 : v);
        return SUI_ACT_MUSIC_VOLUME;
    }
    return SUI_ACT_NONE;
}

static void art_placeholder(sui_gfx_t *g, float x, float y, bool book, int a)
{
    sui_rrect(g, x, y, SUI_ART_W, SUI_ART_H, 26, 0xFFFFFF, (int)(0.55f * a));
    sui_glow(g, x + 90, y + 80, 190, SEAFOAM, (int)(0.9f * a));
    sui_glow(g, x + 210, y + 220, 170, 0xD39A5B, (int)(0.35f * a));
    sui_rrect_stroke(g, x, y, SUI_ART_W, SUI_ART_H, 26, 1.5f, 0xFFFFFF, (int)(0.8f * a));
    sui_icon(g, book ? SUI_IC_BOOK : SUI_IC_NOTE, x + SUI_ART_W / 2.f, y + SUI_ART_H / 2.f, 96, INK, (int)(0.75f * a));
}

/* ---------------------------------------------------------------- static layer */
void sui_view_music(sui_gfx_t *g, const sui_music_t *mu, const sui_music_opts_t *o)
{
    float e = ease_out(o->enter * 1.25f);
    float e2 = ease_out(o->enter * 1.25f - 0.15f);
    if (!mu || !mu->active) {
        // nothing playing
        sui_glass_t s = SUI_GLASS_CARD;
        s.tint_a = (int)(96 * e); s.border_a = (int)(140 * e); s.shadow_a = (int)(50 * e);
        float w = 560, h = 250, x = (SUI_W - w) / 2, y = (SUI_H - h) / 2 + (1 - e) * 30;
        sui_glass(g, x, y, w, h, 30, &s);
        int a = (int)(255 * e);
        sui_circle(g, SUI_W / 2.f, y + 62, 36, 0xFFFFFF, (int)(170 * e));
        sui_icon(g, SUI_IC_NOTE, SUI_W / 2.f, y + 62, 40, TEAL, a);
        sui_text_c(g, &g_sui_font_title, SUI_W / 2, (int)y + 142, "Nothing playing", INK, a);
        if (mu && mu->connected) {
            sui_text_c(g, &g_sui_font_small, SUI_W / 2, (int)y + 182, "Ask me to play a playlist, an artist", INK_MUTED, a);
            sui_text_c(g, &g_sui_font_small, SUI_W / 2, (int)y + 210, "or to pick up your audiobook.", INK_MUTED, a);
        } else {
            sui_text_c(g, &g_sui_font_small, SUI_W / 2, (int)y + 182, "My music isn't linked yet. Set it up from", INK_MUTED, a);
            sui_text_c(g, &g_sui_font_body, SUI_W / 2, (int)y + 218, o->addr && *o->addr ? o->addr : "http://orvo.local", TEAL, a);
        }
        return;
    }
    // ---- cover + its shadow
    float ax = ART_X - (1 - e) * 40, ay = ART_Y;
    int aa = (int)(255 * e);
    sui_shadow(g, ax, ay - 22 * 0.35f + 1.f, SUI_ART_W, SUI_ART_H, 26, 22, (int)(80 * e));   // (its cut-out sits under the cover)
    if (mu->art) sui_blit_round(g, mu->art, SUI_ART_W, SUI_ART_H, (int)ax, (int)ay, 26, aa);
    else art_placeholder(g, ax, ay, mu->book, aa);
    sui_rrect_stroke(g, ax, ay, SUI_ART_W, SUI_ART_H, 26, 1.5f, 0xFFFFFF, (int)(110 * e));

    // ---- volume pill
    {
        sui_glass_t s = {.tint_a = (int)(105 * e2), .tint = 0xFFFFFF, .border_a = (int)(150 * e2), .shadow_a = (int)(40 * e2), .blur = false};
        float y = VOL_Y + (1 - e2) * 24;
        sui_glass(g, ART_X, y, SUI_ART_W, VOL_H, VOL_H / 2.f, &s);
        int a = (int)(255 * e2);
        float cy = y + VOL_H / 2.f;
        bool pv = o->press == SUI_ACT_MUSIC_VOLUME && o->press_t < 0.35f;
        sui_icon(g, SUI_IC_VOL_LO, ART_X + 30, cy, 24, INK, a);
        sui_icon(g, SUI_IC_VOL, VOL_TX1 + 26, cy, 26, INK, a);
        float v = mu->muted ? 0.f : mu->volume / 100.f;
        sui_rrect(g, VOL_TX0, cy - 4, VOL_TX1 - VOL_TX0, 8, 4, INK, (int)(40 * e2));
        if (v > 0.f) sui_rrect(g, VOL_TX0, cy - 4, (VOL_TX1 - VOL_TX0) * v, 8, 4, TEAL, a);
        float kx = VOL_TX0 + (VOL_TX1 - VOL_TX0) * v;
        sui_circle(g, kx, cy, pv ? 12.f : 10.f, 0xFFFFFF, a);
        sui_ring(g, kx, cy, pv ? 12.f : 10.f, 1.5f, TEAL, (int)(200 * e2));
    }

    // ---- glass card
    float cy0 = CARD_Y + (1 - e2) * 30;
    float dy = cy0 - CARD_Y;
    sui_glass_t s = {.tint_a = (int)(110 * e2), .tint = 0xFFFFFF, .border_a = (int)(160 * e2), .shadow_a = (int)(55 * e2), .blur = false};
    sui_glass(g, CARD_X, cy0, CARD_W, CARD_H, 30, &s);
    int a = (int)(255 * e2);
    const char *kick = mu->book ? (mu->playing ? "AUDIOBOOK" : "AUDIOBOOK \xC2\xB7 PAUSED") : (mu->playing ? "NOW PLAYING" : "PAUSED");
    sui_text(g, &g_sui_font_label, TX + 34, (int)(104 + dy), kick, TEAL, a, TW - 34);

    // title (up to two lines), artist / author, album / book
    const char *title = mu->title[0] ? mu->title : (mu->book ? "Audiobook" : "Unknown track");
    char l1[96];
    const char *rest = NULL;
    int y = (int)(150 + dy);
    if (wrap2(&g_sui_font_title, title, TW, l1, sizeof(l1), &rest)) {
        sui_text(g, &g_sui_font_title, TX, y, l1, INK, a, TW);
        y += 40;
        sui_text(g, &g_sui_font_title, TX, y, rest, INK, a, TW);
    } else {
        sui_text(g, &g_sui_font_title, TX, y, title, INK, a, TW);
    }
    y += 36;
    if (mu->artist[0]) {
        char by[100];
        if (mu->book) snprintf(by, sizeof(by), "by %s", mu->artist);
        sui_text(g, &g_sui_font_body, TX, y, mu->book ? by : mu->artist, INK_MUTED, a, TW);
        y += 30;
    }
    if (mu->album[0] && strcmp(mu->album, mu->title) && y < BAR_Y - 16)
        sui_text(g, &g_sui_font_small, TX, y, mu->album, INK_MUTED, (int)(200 * e2), TW);

    // transport buttons
    int n = mu->book ? 5 : 3;
    for (int i = 0; i < n; i++) {
        sui_action_t act = btn_act(mu->book, i);
        float x = btn_cx(mu->book, i), cy = CTRL_CY + dy;
        bool pressed = o->press == (int)act && o->press_t < 0.35f;
        float pk = pressed ? 1.f - o->press_t / 0.35f : 0.f;
        bool en = act == SUI_ACT_MUSIC_PLAYPAUSE || (act == SUI_ACT_MUSIC_NEXT && mu->can_next) ||
                  (act == SUI_ACT_MUSIC_PREV && mu->can_prev) ||
                  ((act == SUI_ACT_MUSIC_BACK30 || act == SUI_ACT_MUSIC_FWD30) && mu->can_seek);
        int ia = en ? a : (int)(a * 0.35f);
        if (act == SUI_ACT_MUSIC_PLAYPAUSE) {
            float r = 31.f - 3.f * pk;
            sui_shadow(g, x - r, cy - r + 4, 2 * r, 2 * r, r, 10, (int)(60 * e2));
            sui_circle(g, x, cy, r, INK, a);
            sui_icon(g, mu->playing ? SUI_IC_PAUSE : SUI_IC_PLAY, x + (mu->playing ? 0 : 2), cy, 28, SEAFOAM, a);
        } else {
            if (pressed) sui_circle(g, x, cy, 26, 0xFFFFFF, (int)(170 * pk * e2));
            sui_icon_t ic = act == SUI_ACT_MUSIC_PREV ? SUI_IC_PREV : act == SUI_ACT_MUSIC_NEXT ? SUI_IC_NEXT :
                            act == SUI_ACT_MUSIC_BACK30 ? SUI_IC_BACK30 : SUI_IC_FWD30;
            float sz = (ic == SUI_IC_PREV || ic == SUI_IC_NEXT) ? (mu->book ? 24.f : 30.f) : 34.f;
            sui_icon(g, ic, x, cy, sz, INK, ia);
        }
    }
}

/* ---------------------------------------------------------------- live layer */
// rects the live layer draws into (the device / composer refreshes only these)
void sui_music_live_rects(int r[2][4])
{
    int a[2][4] = {{TX - 2, 82, 30, 28}, {TX - 14, BAR_Y - 14, TW + 28, 50}};
    memcpy(r, a, sizeof(a));
}

void sui_view_music_live(sui_gfx_t *g, const sui_music_t *mu, const sui_music_opts_t *o)
{
    if (!mu || !mu->active || o->enter < 0.2f) return;
    float e2 = ease_out(o->enter * 1.25f - 0.15f);
    if (e2 < 0.98f) return;                               // drawn once the card has settled
    int a = 255;
    // equaliser: three bars bouncing while it plays, resting low when paused
    for (int i = 0; i < 3; i++) {
        float h = mu->playing ? 7.f + 9.f * (0.5f + 0.5f * sinf(o->t * (6.1f + i * 1.7f) + i * 1.9f)) * (0.6f + 0.4f * sinf(o->t * 2.3f + i)) : 5.f;
        sui_rrect(g, TX + i * 9, 104 - h - 1, 5, h, 2.5f, TEAL, a);
    }
    // progress
    float bx = TX, bw = TW, by = BAR_Y;
    sui_rrect(g, bx, by, bw, 6, 3, INK, 40);
    float f = mu->dur_ms ? clamp01((float)mu->pos_ms / mu->dur_ms) : 0.f;
    if (mu->dur_ms) {
        if (f > 0.f) sui_rrect(g, bx, by, bw * f, 6, 3, TEAL, a);
        sui_circle(g, bx + bw * f, by + 3, 7, 0xFFFFFF, a);
        sui_ring(g, bx + bw * f, by + 3, 7, 1.5f, TEAL, 220);
    }
    char t0[16], t1[20];
    fmt_time(t0, sizeof(t0), mu->pos_ms);
    if (mu->dur_ms) {
        if (mu->book) {
            char rem[16];
            fmt_time(rem, sizeof(rem), mu->dur_ms > mu->pos_ms ? mu->dur_ms - mu->pos_ms : 0);
            snprintf(t1, sizeof(t1), "-%s", rem);
        } else fmt_time(t1, sizeof(t1), mu->dur_ms);
    } else snprintf(t1, sizeof(t1), "Live");
    sui_text(g, &g_sui_font_label, (int)bx, by + 30, t0, INK_MUTED, a, 0);
    sui_text_r(g, &g_sui_font_label, (int)(bx + bw), by + 30, t1, INK_MUTED, a);
}
