// sui_views.c -- what Orvo's screen modes look like (light glass on Orvo's seafoam world).
#include "screen_ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define INK 0x13201C
#define INK_MUTED 0x46675D
#define SEAFOAM 0x8FCFB8
#define WHITE 0xFFFFFF
#define TEAL 0x2C9C83
#define BRONZE 0xD39A5B

static float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static float ease_out(float t) { t = clamp01(t); float u = 1.f - t; return 1.f - u * u * u; }

static const char *k_wday[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *k_wday3[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *k_mon[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September",
                                "October", "November", "December"};
static const char *k_mon3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static void fmt_clock(char *out, size_t n, const struct tm *tm, bool h24, char *ampm, size_t an)
{
    if (h24) { snprintf(out, n, "%d:%02d", tm->tm_hour, tm->tm_min); if (ampm) ampm[0] = 0; return; }
    int h = tm->tm_hour % 12;
    snprintf(out, n, "%d:%02d", h ? h : 12, tm->tm_min);
    if (ampm) snprintf(ampm, an, "%s", tm->tm_hour < 12 ? "AM" : "PM");
}

static void fmt_hm(char *out, size_t n, time_t t, bool h24, bool with_ampm)
{
    struct tm tm;
    localtime_r(&t, &tm);
    char ap[4];
    fmt_clock(out, n, &tm, h24, ap, sizeof(ap));
    if (!h24 && with_ampm) { size_t l = strlen(out); snprintf(out + l, n - l, " %s", ap); }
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
static void mini_orvo(sui_gfx_t *g, float x, float y, float w, float h, float a01)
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

/* ---------------------------------------------------------------- calendar */
#define CAL_L_X 22
#define CAL_L_W 300
#define CAL_R_X 338
#define CAL_R_W 440
#define PIN_CX 742
#define PIN_CY 52

bool sui_cal_pin_hit(float x, float y) { float dx = x - PIN_CX, dy = y - PIN_CY; return dx * dx + dy * dy < 40 * 40; }

static bool day_of(time_t t, struct tm *out) { return localtime_r(&t, out) != NULL; }

static int64_t local_midnight(time_t t)
{
    struct tm tm;
    localtime_r(&t, &tm);
    tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
    tm.tm_isdst = -1;
    return (int64_t)mktime(&tm);
}

static int64_t add_days(int64_t midnight, int d)
{
    time_t t = (time_t)midnight;
    struct tm tm;
    localtime_r(&t, &tm);
    tm.tm_mday += d;
    tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
    tm.tm_isdst = -1;
    return (int64_t)mktime(&tm);
}

static void event_time(char *out, size_t n, const sui_event_t *e, bool h24, int64_t day0)
{
    if (e->all_day || (e->start <= day0 && e->end >= add_days(day0, 1))) { snprintf(out, n, "All day"); return; }
    char a[16], b[16];
    struct tm ts, te;
    time_t s = (time_t)e->start, en = (time_t)e->end;
    localtime_r(&s, &ts);
    localtime_r(&en, &te);
    bool same_half = (ts.tm_hour < 12) == (te.tm_hour < 12);
    fmt_hm(a, sizeof(a), s, h24, !h24 && !same_half);
    if (e->end <= e->start) { fmt_hm(out, n, s, h24, !h24); return; }
    fmt_hm(b, sizeof(b), en, h24, !h24);
    snprintf(out, n, "%s \xE2\x80\x93 %s", a, b);
}

typedef struct { const sui_event_t *e; int day; } row_t;

static void card_event(sui_gfx_t *g, const sui_calendar_t *c, const sui_event_t *e, float x, float y, float w, float h,
                       float a01, bool now, bool h24, int64_t day0)
{
    int a = (int)(255 * a01);
    sui_glass_t st = SUI_GLASS_CARD;
    st.tint_a = (int)((now ? 150 : 96) * a01);
    st.border_a = (int)((now ? 200 : 110) * a01);
    st.shadow_a = (int)(36 * a01);
    sui_glass(g, x, y, w, h, 18, &st);
    uint32_t col = e->cal < c->n_cals ? c->cals[e->cal].color : TEAL;
    sui_rrect(g, x + 12, y + 12, 6, h - 24, 3, col, a);
    char tm[48], line[120];
    event_time(tm, sizeof(tm), e, h24, day0);
    if (e->where[0]) snprintf(line, sizeof(line), "%s  \xC2\xB7  %s", tm, e->where);
    else snprintf(line, sizeof(line), "%s", tm);
    int tx = (int)x + 32;
    int maxw = (int)w - 44 - (now ? 70 : 0);
    sui_text(g, &g_sui_font_small, tx, (int)y + 25, line, INK_MUTED, a, maxw);
    sui_text(g, &g_sui_font_body, tx, (int)y + 51, e->title, INK, a, (int)w - 44);
    if (now) {
        float px = x + w - 72, py = y + 8;
        sui_rrect(g, px, py, 60, 26, 13, col, a);
        sui_text_c(g, &g_sui_font_label, (int)(px + 30), (int)py + 19, "Now", INK, a);
    }
}

void sui_view_calendar(sui_gfx_t *g, const sui_calendar_t *c, time_t now, const sui_cal_opts_t *o)
{
    float en = o ? o->enter : 1.f;
    bool h24 = o && o->h24;
    struct tm tm;
    day_of(now, &tm);
    // ---- left: the clock card
    float e0 = ease_out(en * 1.8f);
    float ly = 22 + (1.f - e0) * 30;
    sui_glass_t st = SUI_GLASS_CARD;
    st.tint_a = (int)(80 * e0); st.border_a = (int)(130 * e0); st.shadow_a = (int)(50 * e0);
    sui_glass(g, CAL_L_X, ly, CAL_L_W, SUI_H - 44, 28, &st);
    int a = (int)(255 * e0);
    char up[24];
    snprintf(up, sizeof(up), "%s", k_wday[tm.tm_wday]);
    for (char *p = up; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
    sui_text(g, &g_sui_font_label, CAL_L_X + 26, (int)ly + 48, up, TEAL, a, 0);
    char clk[12], ap[4];
    fmt_clock(clk, sizeof(clk), &tm, h24, ap, sizeof(ap));
    int amw = h24 ? 0 : sui_text_w(&g_sui_font_label, ap) + 8;
    int cw = sui_text_w(&g_sui_font_huge, clk);
    const sui_font_t *cf = &g_sui_font_huge;
    if (cw + amw > CAL_L_W - 36) { cf = &g_sui_font_title; cw = sui_text_w(cf, clk); }   // never overflow
    sui_text(g, cf, CAL_L_X + 20, (int)ly + 140, clk, INK, a, 0);
    if (!h24) sui_text(g, &g_sui_font_label, CAL_L_X + 26 + cw, (int)ly + 140 - (cf == &g_sui_font_huge ? 44 : 0), ap, INK_MUTED, a, 0);
    char date[40];
    snprintf(date, sizeof(date), "%s %d", k_mon[tm.tm_mon], tm.tm_mday);
    sui_text(g, &g_sui_font_title, CAL_L_X + 26, (int)ly + 190, date, INK, a, CAL_L_W - 40);
    sui_fill(g, CAL_L_X + 26, (int)ly + 222, CAL_L_W - 52, 2, 0xFFFFFF, (int)(140 * e0));
    // count today's events for Orvo's little speech bubble
    int64_t d0 = local_midnight(now), d1 = add_days(d0, 1);
    int today_n = 0, left_n = 0;
    for (int i = 0; c && i < c->n_events; i++) {
        const sui_event_t *e = &c->ev[i];
        if (!c->cals[e->cal].selected) continue;
        if (e->end > d0 && e->start < d1) { today_n++; if (e->end > now) left_n++; }
    }
    float oy = ly + 250 + (1.f - ease_out(en * 1.4f - 0.2f)) * 20;
    mini_orvo(g, CAL_L_X + 24, oy, 96, 70, e0);
    char say[48];
    if (!c || !c->updated) snprintf(say, sizeof(say), "Hi there!");
    else if (today_n == 0) snprintf(say, sizeof(say), "Free day!");
    else if (left_n == 0) snprintf(say, sizeof(say), "All done today");
    else snprintf(say, sizeof(say), "%d %s left", left_n, left_n == 1 ? "thing" : "things");
    // bubble
    float bx = CAL_L_X + 134, by = oy + 8;
    int bw = sui_text_w(&g_sui_font_small, say) + 26;
    if (bw > CAL_L_W - 148) bw = CAL_L_W - 148;
    sui_rrect(g, bx, by, bw, 40, 16, 0xFFFFFF, (int)(200 * e0));
    sui_tri(g, bx + 2, by + 26, bx + 14, by + 22, bx - 8, by + 38, 0xFFFFFF, (int)(200 * e0));
    sui_text(g, &g_sui_font_small, (int)bx + 13, (int)by + 27, say, INK, a, bw - 22);
    if (c && c->updated) {
        char upd[40], hm[16];
        fmt_hm(hm, sizeof(hm), (time_t)c->updated, h24, !h24);
        snprintf(upd, sizeof(upd), "Updated %s", hm);
        sui_text(g, &g_sui_font_label, CAL_L_X + 26, (int)ly + SUI_H - 44 - 22, upd, INK_MUTED, (int)(200 * e0), CAL_L_W - 40);
    }
    // ---- right: the agenda
    float e1 = ease_out(en * 1.8f - 0.1f);
    int ha = (int)(255 * e1);
    sui_text(g, &g_sui_font_title, CAL_R_X + 4, 64 - (int)((1 - e1) * 12), "Today", INK, ha, 0);
    char sub[40];
    snprintf(sub, sizeof(sub), "%s, %s %d", k_wday3[tm.tm_wday], k_mon3[tm.tm_mon], tm.tm_mday);
    sui_text(g, &g_sui_font_small, CAL_R_X + 4 + sui_text_w(&g_sui_font_title, "Today") + 14, 62, sub, INK_MUTED, ha, 0);
    // pin button
    bool pinned = o && o->pinned;
    sui_circle(g, PIN_CX, PIN_CY, 25, pinned ? INK : 0xFFFFFF, pinned ? ha : (int)(120 * e1));
    sui_ring(g, PIN_CX, PIN_CY, 25, 1.5f, 0xFFFFFF, (int)(180 * e1));
    sui_icon(g, SUI_IC_PIN, PIN_CX, PIN_CY, 26, pinned ? SEAFOAM : INK, ha);

    float y = 86;
    const float card_h = 62, gap = 8, bottom = SUI_H - 16;
    int shown = 0, hidden = 0, idx = 0;
    if (!c || !c->updated) {
        float ea = ease_out(en * 1.6f - 0.2f);
        sui_glass_t s2 = SUI_GLASS_CARD; s2.tint_a = (int)(96 * ea); s2.border_a = (int)(110 * ea);
        sui_glass(g, CAL_R_X, y + (1 - ea) * 24, CAL_R_W, 150, 22, &s2);
        sui_icon(g, SUI_IC_CALENDAR, CAL_R_X + 50, y + 52 + (1 - ea) * 24, 44, TEAL, (int)(255 * ea));
        sui_text(g, &g_sui_font_body, CAL_R_X + 90, (int)(y + 62 + (1 - ea) * 24), "No calendar yet", INK, (int)(255 * ea), CAL_R_W - 110);
        sui_text(g, &g_sui_font_small, CAL_R_X + 28, (int)(y + 104 + (1 - ea) * 24),
                 o && o->empty_hint ? o->empty_hint : "Link one in my settings and", INK_MUTED, (int)(255 * ea), CAL_R_W - 50);
        sui_text(g, &g_sui_font_small, CAL_R_X + 28, (int)(y + 132 + (1 - ea) * 24), "your day shows up right here.",
                 INK_MUTED, (int)(255 * ea), CAL_R_W - 50);
        return;
    }
    int days = o && o->days > 0 ? o->days : 3;
    for (int d = 0; d <= days; d++) {
        int64_t a0 = add_days(d0, d), a1 = add_days(d0, d + 1);
        int cnt = 0;
        for (int i = 0; i < c->n_events; i++) {
            const sui_event_t *e = &c->ev[i];
            if (!c->cals[e->cal].selected || !(e->end > a0 && e->start < a1)) continue;
            if (d == 0 && e->end <= now && !e->all_day) continue;            // finished today: hide
            if (d > 0 && e->start < a0) continue;                            // multi-day: show once
            if (d == 0 && cnt == 0) { /* header is "Today" */ }
            if (d > 0 && cnt == 0) {
                if (y + 30 + card_h > bottom) { hidden++; cnt++; continue; }
                char lab[40];
                struct tm dt;
                time_t tt = (time_t)a0;
                localtime_r(&tt, &dt);
                if (d == 1) snprintf(lab, sizeof(lab), "TOMORROW");
                else { snprintf(lab, sizeof(lab), "%s", k_wday[dt.tm_wday]); for (char *p = lab; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32; }
                float ea = ease_out(en * 1.6f - 0.15f - idx * 0.08f);
                sui_text(g, &g_sui_font_label, CAL_R_X + 6, (int)(y + 22 + (1 - ea) * 20), lab, TEAL, (int)(255 * ea), 0);
                y += 30;
            }
            cnt++;
            if (y + card_h > bottom) { hidden++; continue; }
            float ea = ease_out(en * 1.6f - 0.15f - idx * 0.08f);
            bool is_now = d == 0 && !e->all_day && e->start <= now && e->end > now;
            card_event(g, c, e, CAL_R_X, y + (1 - ea) * 26, CAL_R_W, card_h, ea, is_now, h24, a0);
            y += card_h + gap;
            shown++;
            idx++;
        }
        if (d == 0 && cnt == 0) {
            float ea = ease_out(en * 1.6f - 0.15f);
            sui_glass_t s2 = SUI_GLASS_CARD; s2.tint_a = (int)(80 * ea); s2.border_a = (int)(110 * ea); s2.shadow_a = (int)(30 * ea);
            sui_glass(g, CAL_R_X, y + (1 - ea) * 24, CAL_R_W, card_h, 18, &s2);
            sui_icon(g, SUI_IC_SPARK, CAL_R_X + 38, y + card_h / 2 + (1 - ea) * 24, 26, BRONZE, (int)(255 * ea));
            sui_text(g, &g_sui_font_body, CAL_R_X + 66, (int)(y + 40 + (1 - ea) * 24),
                     today_n ? "That's everything for today" : "Nothing else today. Enjoy!", INK, (int)(255 * ea), CAL_R_W - 90);
            y += card_h + gap;
            idx++;
        }
    }
    if (hidden) {
        char more[24];
        snprintf(more, sizeof(more), "+%d more", hidden);
        int w = sui_text_w(&g_sui_font_label, more) + 24;
        float mx = PIN_CX - 36 - w, my = PIN_CY - 13;          // next to the pin, out of the cards' way
        sui_rrect(g, mx, my, w, 26, 13, 0xFFFFFF, (int)(160 * en));
        sui_text(g, &g_sui_font_label, (int)mx + 12, (int)my + 19, more, INK, (int)(255 * en), 0);
    }
    (void)shown;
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

#define CTRL_W 352
#define CTRL_H 76
#define CTRL_Y (SUI_H - 22 - CTRL_H)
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
                    (m == SUI_MODE_MUSIC ? SUI_IC_NOTE : SUI_IC_FACE));
    int ndots = music || m == SUI_MODE_MUSIC ? 4 : 3;
    int lw = sui_text_w(&g_sui_font_body, label);
    float w = lw + 74 + 46 + (ndots - 3) * 14 + (pinned ? 30 : 0), h = 50;
    bool bottom = m == SUI_MODE_CALENDAR;                 // the calendar's header lives at the top
    float x = (SUI_W - w) / 2, y = bottom ? SUI_H - 18 - h + (1 - a01) * 40 : 18 - (1 - a01) * 40;
    sui_glass_t s = FROST;
    s.tint_a = (int)(s.tint_a * a01); s.border_a = (int)(s.border_a * a01); s.shadow_a = (int)(s.shadow_a * a01);
    sui_glass(g, x, y, w, h, 25, &s);
    int a = (int)(255 * a01);
    sui_icon(g, ic, x + 30, y + 25, 26, INK, a);
    int px = sui_text(g, &g_sui_font_body, (int)x + 52, (int)y + 34, label, INK, a, 0);
    float dx = x + 52 + px + 16;
    for (int i = 0; i < ndots; i++) {
        int pos = i == 0 ? SUI_MODE_PHOTOS : (i == 1 ? SUI_MODE_FACE : (i == 2 ? SUI_MODE_CALENDAR : SUI_MODE_MUSIC));
        bool on = pos == (int)m;
        if (on) { sui_rrect(g, dx, y + 21, 16, 8, 4, INK, a); dx += 22; }
        else { sui_circle(g, dx + 4, y + 25, 4, INK, (int)(80 * a01)); dx += 14; }
    }
    if (pinned) sui_icon(g, SUI_IC_PIN, dx + 12, y + 25, 20, INK, a);
}

/* ---------------------------------------------------------------- quick menu */
#define MENU_W 620
#define MENU_H 318
#define MENU_X ((SUI_W - MENU_W) / 2)
#define MENU_Y 84
#define TILE_W 131
#define TILE_H 150
#define TILE_Y (MENU_Y + 74)
#define TOG_Y (MENU_Y + MENU_H - 66)
static float tile_x(int i) { return MENU_X + 25 + i * (TILE_W + 15); }

sui_menu_item_t sui_menu_hit(float x, float y)
{
    if (y >= TILE_Y && y < TILE_Y + TILE_H)
        for (int i = 0; i < 4; i++) if (x >= tile_x(i) && x < tile_x(i) + TILE_W) return (sui_menu_item_t)(SUI_MENU_FACE + i);
    if (y >= TOG_Y - 6 && y < TOG_Y + 52) {
        if (x >= MENU_X + 25 && x < MENU_X + MENU_W / 2 - 8) return SUI_MENU_PIN;
        if (x >= MENU_X + MENU_W / 2 + 8 && x < MENU_X + MENU_W - 25) return SUI_MENU_IDLE;
    }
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
