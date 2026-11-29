// sui_view_cal.c -- the calendar view: agenda cards for today and the coming days.
#include "sui_views_priv.h"

/* ---------------------------------------------------------------- calendar */
#define CAL_L_X 22
#define CAL_L_W 300
#define CAL_R_X 338
#define CAL_R_W 440
#define PIN_CX 742
#define PIN_CY 52

static const char *k_wday[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *k_mon[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September",
                                "October", "November", "December"};

static void fmt_hm(char *out, size_t n, time_t t, bool h24, bool with_ampm)
{
    struct tm tm;
    localtime_r(&t, &tm);
    char ap[4];
    fmt_clock(out, n, &tm, h24, ap, sizeof(ap));
    if (!h24 && with_ampm) { size_t l = strlen(out); snprintf(out + l, n - l, " %s", ap); }
}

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
