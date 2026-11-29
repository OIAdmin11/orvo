// sui_views.c -- what Orvo's screen modes look like (light glass on Orvo's seafoam world): backdrop, photo clock/controls, toast, menu, badges.
#include "sui_views_priv.h"

#define CTRL_W 352
#define CTRL_H 76
#define CTRL_Y (SUI_H - 22 - CTRL_H)

/* ---------------------------------------------------------------- quick menu */
#define MENU_W 620
#define MENU_H 318
#define MENU_X ((SUI_W - MENU_W) / 2)
#define MENU_Y 84
#define TILE_W 131
#define TILE_H 150
#define TILE_Y (MENU_Y + 74)
#define TOG_Y (MENU_Y + MENU_H - 66)
const char *k_wday3[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char *k_mon3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

void fmt_clock(char *out, size_t n, const struct tm *tm, bool h24, char *ampm, size_t an)
{
    if (h24) { snprintf(out, n, "%d:%02d", tm->tm_hour, tm->tm_min); if (ampm) ampm[0] = 0; return; }
    int h = tm->tm_hour % 12;
    snprintf(out, n, "%d:%02d", h ? h : 12, tm->tm_min);
    if (ampm) snprintf(ampm, an, "%s", tm->tm_hour < 12 ? "AM" : "PM");
}

/* ---------------------------------------------------------------- backdrop */
void sui_view_backdrop(sui_gfx_t *g, float t)
{
    // float RGB, then a 4x4 ordered dither into RGB565: no banding in the big soft glows
    static const uint8_t bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    float s = sinf(t * 0.21f), c = cosf(t * 0.17f);
    const struct { float x, y, r; uint32_t col; float a; } gl[4] = {
        {120 + 30 * s, 60 + 20 * c, 330, 0xFFFFFF, .47f}, {700 - 40 * c, 420 + 20 * s, 360, 0x3FB497, .43f},
        {90 + 30 * c, 470, 260, BRONZE, .27f}, {620 + 20 * s, 40, 220, 0xD8FFF0, .35f}};
    for (int y = g->clip_y0; y < g->clip_y1; y++) {
        float ty = (y + .5f) / SUI_H;
        float br = 0xB4 + (0x80 - 0xB4) * ty, bg = 0xE6 + (0xC7 - 0xE6) * ty, bb = 0xD3 + (0xAE - 0xD3) * ty;
        for (int x = g->clip_x0; x < g->clip_x1; x++) {
            float r = br, gg = bg, b = bb;
            for (int k = 0; k < 4; k++) {
                float dx = x + .5f - gl[k].x, dy = y + .5f - gl[k].y, q = 1.f - (dx * dx + dy * dy) / (gl[k].r * gl[k].r);
                if (q <= 0.f) continue;
                float w = q * q * gl[k].a;
                r += (((gl[k].col >> 16) & 255) - r) * w;
                gg += (((gl[k].col >> 8) & 255) - gg) * w;
                b += ((gl[k].col & 255) - b) * w;
            }
            float d = (bayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.f;
            int R = (int)(r / 8.f + d), G = (int)(gg / 4.f + d), B = (int)(b / 8.f + d);
            R = R > 31 ? 31 : R; G = G > 63 ? 63 : G; B = B > 31 ? 31 : B;
            g->fb[y * SUI_W + x] = (uint16_t)((R << 11) | (G << 5) | B);
        }
    }
}

/* ---------------------------------------------------------------- mini Orvo */
void mini_orvo(sui_gfx_t *g, float x, float y, float w, float h, float a01)
{
    int a = (int)(255 * a01);
    sui_shadow(g, x, y, w, h, h * 0.22f, 12, (int)(60 * a01));
    sui_rrect(g, x, y, w, h, h * 0.22f, 0x5DB89C, a);
    sui_rrect(g, x + 7, y + 7, w - 14, h - 14, h * 0.17f, SEAFOAM, a);
    sui_rrect(g, x + 9, y + 9, w - 18, (h - 18) * 0.4f, h * 0.15f, 0xFFFFFF, (int)(40 * a01));
    float ex = w * 0.17f, ey = y + h * 0.45f;
    sui_ellipse(g, x + w / 2 - ex, ey, w * 0.035f + 1, h * 0.12f, 0x1A221F, a);
    sui_ellipse(g, x + w / 2 + ex, ey, w * 0.035f + 1, h * 0.12f, 0x1A221F, a);
    float my = y + h * 0.7f;
    for (int i = 0; i < 6; i++) {           // smile arc
        float t0 = i / 6.f, t1 = (i + 1) / 6.f;
        float ax = x + w / 2 - w * 0.12f + w * 0.24f * t0, bx = x + w / 2 - w * 0.12f + w * 0.24f * t1;
        float ay = my + sinf(t0 * 3.14159f) * h * 0.07f, by = my + sinf(t1 * 3.14159f) * h * 0.07f;
        sui_line(g, ax, ay, bx, by, 3.2f, 0x1A221F, a);
    }
}

/* ---------------------------------------------------------------- photo overlays */
static const sui_glass_t FROST = {.tint_a = 120, .tint = 0xFFFFFF, .border_a = 150, .shadow_a = 60, .blur = true};

void sui_view_photo_clock(sui_gfx_t *g, time_t now, bool h24, float a01)
{
    if (a01 <= 0.01f) return;
    struct tm tm;
    localtime_r(&now, &tm);
    char clk[12], ap[4], date[32];
    fmt_clock(clk, sizeof(clk), &tm, h24, ap, sizeof(ap));
    snprintf(date, sizeof(date), "%s, %s %d", k_wday3[tm.tm_wday], k_mon3[tm.tm_mon], tm.tm_mday);
    int tw = sui_text_w(&g_sui_font_title, clk) + (h24 ? 0 : sui_text_w(&g_sui_font_small, ap) + 6);
    int dw = sui_text_w(&g_sui_font_small, date);
    int w = tw + dw + 58;
    float x = 22, y = SUI_H - 22 - 60 + (1 - a01) * 20;
    sui_glass_t s = FROST;
    s.tint_a = (int)(s.tint_a * a01); s.border_a = (int)(s.border_a * a01); s.shadow_a = (int)(s.shadow_a * a01);
    sui_glass(g, x, y, w, 60, 22, &s);
    int a = (int)(255 * a01);
    int px = sui_text(g, &g_sui_font_title, (int)x + 20, (int)y + 43, clk, INK, a, 0);
    if (!h24) sui_text(g, &g_sui_font_small, (int)x + 24 + px, (int)y + 42, ap, INK_MUTED, a, 0);
    sui_fill(g, (int)x + 20 + tw + 12, (int)y + 16, 2, 28, INK, (int)(60 * a01));
    sui_text(g, &g_sui_font_small, (int)x + 20 + tw + 26, (int)y + 39, date, INK, a, 0);
}
static float ctrl_cx(int i) { return SUI_W / 2.f - 123 + i * 82; }

int sui_controls_hit(float x, float y)
{
    if (y < CTRL_Y - 12 || y > CTRL_Y + CTRL_H + 12) return -1;
    for (int i = 0; i < 4; i++) if (fabsf(x - ctrl_cx(i)) < 41) return i;
    return -1;
}

void sui_view_photo_controls(sui_gfx_t *g, bool paused, int idx, int n, float a01)
{
    if (a01 <= 0.01f) return;
    float y = CTRL_Y + (1 - a01) * 30;
    sui_glass_t s = FROST;
    s.tint_a = (int)(s.tint_a * a01); s.border_a = (int)(s.border_a * a01); s.shadow_a = (int)(s.shadow_a * a01);
    sui_glass(g, SUI_W / 2.f - CTRL_W / 2.f, y, CTRL_W, CTRL_H, CTRL_H / 2.f, &s);
    int a = (int)(255 * a01);
    float cy = y + CTRL_H / 2.f;
    sui_icon(g, SUI_IC_PREV, ctrl_cx(0), cy, 30, INK, a);
    sui_circle(g, ctrl_cx(1), cy, 27, INK, a);
    sui_icon(g, paused ? SUI_IC_PLAY : SUI_IC_PAUSE, ctrl_cx(1) + (paused ? 2 : 0), cy, 26, SEAFOAM, a);
    sui_icon(g, SUI_IC_NEXT, ctrl_cx(2), cy, 30, INK, a);
    sui_fill(g, (int)(ctrl_cx(2) + 41), (int)cy - 18, 2, 36, INK, (int)(50 * a01));
    sui_icon(g, SUI_IC_FACE, ctrl_cx(3), cy, 34, INK, a);
    if (n > 0) {
        char t[32];
        snprintf(t, sizeof(t), "%d of %d", idx + 1, n);
        int w = sui_text_w(&g_sui_font_label, t) + 26;
        float py = y - 40;
        sui_glass_t s2 = FROST; s2.tint_a = (int)(110 * a01); s2.border_a = (int)(140 * a01); s2.shadow_a = (int)(40 * a01);
        sui_glass(g, SUI_W / 2.f - w / 2.f, py, w, 30, 15, &s2);
        sui_text_c(g, &g_sui_font_label, SUI_W / 2, (int)py + 21, t, INK, a);
    }
}

void sui_view_paused_badge(sui_gfx_t *g, float a01)
{
    if (a01 <= 0.01f) return;
    sui_glass_t s = FROST;
    s.tint_a = (int)(s.tint_a * a01); s.border_a = (int)(s.border_a * a01); s.shadow_a = (int)(s.shadow_a * a01);
    float w = 132, x = SUI_W - 22 - w, y = 22;
    sui_glass(g, x, y, w, 44, 22, &s);
    sui_icon(g, SUI_IC_PAUSE, x + 28, y + 22, 18, INK, (int)(255 * a01));
    sui_text(g, &g_sui_font_small, (int)x + 46, (int)y + 30, "Paused", INK, (int)(255 * a01), 0);
}

void sui_view_photo_empty(sui_gfx_t *g, const char *addr, float t)
{
    float e = ease_out(t * 1.6f);
    sui_glass_t s = SUI_GLASS_CARD;
    s.tint_a = (int)(96 * e); s.border_a = (int)(140 * e); s.shadow_a = (int)(50 * e);
    float w = 520, h = 250, x = (SUI_W - w) / 2, y = (SUI_H - h) / 2 + (1 - e) * 30;
    sui_glass(g, x, y, w, h, 30, &s);
    int a = (int)(255 * e);
    sui_circle(g, SUI_W / 2.f, y + 62, 36, 0xFFFFFF, (int)(170 * e));
    sui_icon(g, SUI_IC_PHOTOS, SUI_W / 2.f, y + 62, 42, TEAL, a);
    sui_text_c(g, &g_sui_font_title, SUI_W / 2, (int)y + 142, "No photos yet", INK, a);
    sui_text_c(g, &g_sui_font_small, SUI_W / 2, (int)y + 180, "Add some from my page on your phone:", INK_MUTED, a);
    sui_text_c(g, &g_sui_font_body, SUI_W / 2, (int)y + 218, addr && *addr ? addr : "http://orvo.local", TEAL, a);
}

/* ---------------------------------------------------------------- toast */
void sui_view_toast(sui_gfx_t *g, sui_mode_t m, bool pinned, float t, bool music)
{
    if (t < 0.f || t > 2.2f) return;
    float a01 = t < 0.35f ? ease_out(t / 0.35f) : (t > 1.8f ? 1.f - (t - 1.8f) / 0.4f : 1.f);
    a01 = clamp01(a01);
    if (a01 <= 0.01f) return;
    const char *label = sui_mode_label(m);
    sui_icon_t ic = m == SUI_MODE_PHOTOS ? SUI_IC_PHOTOS : (m == SUI_MODE_CALENDAR ? SUI_IC_CALENDAR :
                    (m == SUI_MODE_MUSIC ? SUI_IC_NOTE : (m == SUI_MODE_SETTINGS ? SUI_IC_GEAR : SUI_IC_FACE)));
    // carousel dots: Photos, Orvo, Calendar, (Now Playing), Settings
    bool mus = music || m == SUI_MODE_MUSIC;
    int ndots = mus ? 5 : 4;
    const sui_mode_t order[5] = {SUI_MODE_PHOTOS, SUI_MODE_FACE, SUI_MODE_CALENDAR, mus ? SUI_MODE_MUSIC : SUI_MODE_SETTINGS,
                                 SUI_MODE_SETTINGS};
    int lw = sui_text_w(&g_sui_font_body, label);
    float w = lw + 74 + 46 + (ndots - 3) * 14 + (pinned ? 30 : 0), h = 50;
    bool bottom = m == SUI_MODE_CALENDAR || m == SUI_MODE_SETTINGS;   // their headers live at the top
    float x = (SUI_W - w) / 2, y = bottom ? SUI_H - 18 - h + (1 - a01) * 40 : 18 - (1 - a01) * 40;
    sui_glass_t s = FROST;
    s.tint_a = (int)(s.tint_a * a01); s.border_a = (int)(s.border_a * a01); s.shadow_a = (int)(s.shadow_a * a01);
    sui_glass(g, x, y, w, h, 25, &s);
    int a = (int)(255 * a01);
    sui_icon(g, ic, x + 30, y + 25, 26, INK, a);
    int px = sui_text(g, &g_sui_font_body, (int)x + 52, (int)y + 34, label, INK, a, 0);
    float dx = x + 52 + px + 16;
    for (int i = 0; i < ndots; i++) {
        bool on = order[i] == m;
        if (on) { sui_rrect(g, dx, y + 21, 16, 8, 4, INK, a); dx += 22; }
        else { sui_circle(g, dx + 4, y + 25, 4, INK, (int)(80 * a01)); dx += 14; }
    }
    if (pinned) sui_icon(g, SUI_IC_PIN, dx + 12, y + 25, 20, INK, a);
}
static float tile_x(int i) { return MENU_X + 25 + i * (TILE_W + 15); }

sui_menu_item_t sui_menu_hit(float x, float y)
{
    if (y >= TILE_Y && y < TILE_Y + TILE_H)
        for (int i = 0; i < 4; i++) if (x >= tile_x(i) && x < tile_x(i) + TILE_W) return (sui_menu_item_t)(SUI_MENU_FACE + i);
    if (y >= TOG_Y - 6 && y < TOG_Y + 52) {
        if (x >= MENU_X + 25 && x < MENU_X + MENU_W / 2 - 8) return SUI_MENU_PIN;
        if (x >= MENU_X + MENU_W / 2 + 8 && x < MENU_X + MENU_W - 25) return SUI_MENU_IDLE;
    }
    { float dx = x - (MENU_X + MENU_W - 52), dy = y - (MENU_Y + 40); if (dx * dx + dy * dy < 34 * 34) return SUI_MENU_SETTINGS; }
    if (x >= MENU_X && x < MENU_X + MENU_W && y >= MENU_Y && y < MENU_Y + MENU_H) return (sui_menu_item_t)99;   // inside, no item
    return SUI_MENU_NONE;
}

void sui_view_menu(sui_gfx_t *g, const sui_mgr_t *m, float a01)
{
    if (a01 <= 0.01f) return;
    float e = ease_out(a01);
    sui_fill(g, 0, 0, SUI_W, SUI_H, 0x0B1F1A, (int)(70 * e));
    float dy = (1 - e) * 40;
    sui_glass_t s = {.tint_a = (int)(120 * e), .tint = 0xFFFFFF, .border_a = (int)(170 * e), .shadow_a = (int)(80 * e), .blur = true};
    sui_glass(g, MENU_X, MENU_Y + dy, MENU_W, MENU_H, 32, &s);
    int a = (int)(255 * e);
    sui_text(g, &g_sui_font_title, MENU_X + 28, (int)(MENU_Y + 52 + dy), "What should I show?", INK, a, 0);
    {   // Settings (gear) in the corner
        bool on = m && m->shown == SUI_MODE_SETTINGS;
        float gx = MENU_X + MENU_W - 52, gy = MENU_Y + 40 + dy;
        sui_circle(g, gx, gy, 24, on ? SEAFOAM : 0xFFFFFF, (int)((on ? 230 : 150) * e));
        sui_ring(g, gx, gy, 24, 1.5f, on ? TEAL : 0xFFFFFF, (int)(200 * e));
        sui_icon(g, SUI_IC_GEAR, gx, gy, 26, INK, a);
    }
    static const sui_icon_t ics[4] = {SUI_IC_FACE, SUI_IC_PHOTOS, SUI_IC_CALENDAR, SUI_IC_NOTE};
    static const sui_mode_t md[4] = {SUI_MODE_FACE, SUI_MODE_PHOTOS, SUI_MODE_CALENDAR, SUI_MODE_MUSIC};
    static const char *lbl[4] = {"Orvo", "Photos", "Calendar", "Music"};
    for (int i = 0; i < 4; i++) {
        float te = ease_out(a01 * 1.5f - i * 0.12f);
        float x = tile_x(i), y = TILE_Y + dy + (1 - te) * 20;
        bool on = m && m->shown == md[i];
        sui_rrect(g, x, y, TILE_W, TILE_H, 24, on ? SEAFOAM : 0xFFFFFF, (int)((on ? 230 : 120) * te));
        sui_rrect_stroke(g, x, y, TILE_W, TILE_H, 24, on ? 3.f : 1.5f, on ? TEAL : 0xFFFFFF, (int)((on ? 255 : 180) * te));
        bool dim = md[i] == SUI_MODE_MUSIC && m && !m->mus_active;   // nothing playing: still opens the card
        sui_icon(g, ics[i], x + TILE_W / 2, y + 62, 52, INK, (int)((dim ? 150 : 255) * te));
        sui_text_c(g, &g_sui_font_body, (int)(x + TILE_W / 2), (int)(y + 124), lbl[i], INK, (int)((dim ? 150 : 255) * te));
    }
    // toggles
    bool pinned = m && m->ovr && m->ovr_pinned;
    bool idle = m && m->cfg.idle_photos;
    float ty = TOG_Y + dy;
    float w2 = MENU_W / 2 - 33;
    for (int i = 0; i < 2; i++) {
        float x = i == 0 ? MENU_X + 25 : MENU_X + MENU_W / 2 + 8;
        bool on = i == 0 ? pinned : idle;
        sui_rrect(g, x, ty, w2, 46, 23, on ? INK : 0xFFFFFF, (int)((on ? 230 : 110) * e));
        sui_icon(g, i == 0 ? SUI_IC_PIN : SUI_IC_SHUFFLE, x + 28, ty + 23, 22, on ? SEAFOAM : INK, a);
        sui_text(g, &g_sui_font_small, (int)x + 50, (int)ty + 30, i == 0 ? (pinned ? "Pinned" : "Keep it up") : "Photos when idle",
                 on ? 0xFFFFFF : INK, a, (int)w2 - 110);
        // switch knob
        float kx = x + w2 - 52, ky = ty + 11;
        sui_rrect(g, kx, ky, 40, 24, 12, on ? 0x3FD3A6 : 0xB7C9C2, a);
        sui_circle(g, on ? kx + 28 : kx + 12, ky + 12, 9, 0xFFFFFF, a);
    }
}

/* ---------------------------------------------------------------- mic-off badge */
// A clear, always-there reminder that Orvo can't hear: red mic-off dot + words, frosted pill
// in the top-right corner (the mode toast uses the top centre).
void sui_view_mic_badge(sui_gfx_t *g, bool mic, bool privacy, bool quiet, float a01)
{
    int a = (int)(255 * (a01 < 0.f ? 0.f : (a01 > 1.f ? 1.f : a01)));
    const char *txt = privacy ? (quiet ? "Privacy, quiet" : "Privacy mode")
                    : mic ? (quiet ? "Mic off, quiet" : "Mic off") : "Quiet mode";
    int tw = sui_text_w(&g_sui_font_small, txt);
    float w = tw + 70, h = 42, x = SUI_W - 16 - w, y = 14;
    sui_glass_t st = SUI_GLASS_LIGHT;
    st.tint_a = 170; st.border_a = 220; st.shadow_a = 40; st.blur = false;
    sui_glass(g, x, y, w, h, h / 2, &st);
    sui_circle(g, x + 22, y + h / 2, 15, 0xC8553D, a);
    sui_icon(g, privacy ? SUI_IC_SHIELD : mic ? SUI_IC_MIC_OFF : SUI_IC_MUTE, x + 22, y + h / 2, 18, 0xFFFFFF, a);
    sui_text(g, &g_sui_font_small, (int)(x + 46), (int)(y + h / 2 + 7), txt, 0x13201C, a, 0);
}
