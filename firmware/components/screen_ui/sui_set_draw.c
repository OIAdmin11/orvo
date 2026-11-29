// sui_set_draw.c -- drawing the Settings pages: tabs, header, rows card, toggles, buttons, reset pages.
#include "sui_settings_priv.h"

#define TAB_W 50
#define SW_H 38

void sset_pill_button(sui_gfx_t *g, float x, float y, float w, float h, const char *label, sui_icon_t ic, bool dark,
                        bool pressed, int a, uint32_t col)
{
    if (pressed) { x += 2; y += 2; w -= 4; h -= 4; }
    if (dark) {
        sui_shadow(g, x, y + 3, w, h, h / 2, 8, a / 5);
        sui_rrect(g, x, y, w, h, h / 2, col, a);
    } else {
        sui_rrect(g, x, y, w, h, h / 2, 0xFFFFFF, (int)(a * (pressed ? 0.95f : 0.62f)));
        sui_rrect_stroke(g, x, y, w, h, h / 2, 1.5f, 0xFFFFFF, a);
    }
    uint32_t fg = dark ? 0xFFFFFF : col;            // light buttons: label in col (INK, or ALERT for Delete)
    int tw = sui_text_w(&g_sui_font_small, label);
    float iw = (int)ic >= 0 ? 26 : 0;
    float x0 = x + (w - tw - iw) / 2;
    if ((int)ic >= 0) sui_icon(g, ic, x0 + 10, y + h / 2, 20, fg, a);
    sui_text(g, &g_sui_font_small, (int)(x0 + iw), (int)(y + h / 2 + 7), label, fg, a, (int)(w - 16 - iw));
}

static const char *k_sec_title[SUI_SEC_COUNT] = {"Wi-Fi", "Sound", "Display", "Voice", "Time", "Home Assistant", "About", "Reset"};
static const sui_icon_t k_sec_icon[SUI_SEC_COUNT] = {SUI_IC_WIFI, SUI_IC_SPEAKER, SUI_IC_SUN, SUI_IC_MIC, SUI_IC_CLOCK,
                                                     SUI_IC_HOME, SUI_IC_INFO, SUI_IC_RESET};

static void toggle_sw(sui_gfx_t *g, float x, float y, bool on, bool dim, int a)
{
    int aa = dim ? a / 2 : a;
    if (on) {
        sui_rrect(g, x, y, SW_W, SW_H, SW_H / 2, TEAL, aa);
        sui_circle(g, x + SW_W - SW_H / 2, y + SW_H / 2, SW_H / 2 - 4, 0xFFFFFF, aa);
    } else {
        sui_rrect(g, x, y, SW_W, SW_H, SW_H / 2, 0xFFFFFF, (int)(aa * 0.55f));
        sui_rrect_stroke(g, x, y, SW_W, SW_H, SW_H / 2, 1.5f, 0xFFFFFF, aa);
        sui_shadow(g, x + 4, y + 5, SW_H - 8, SW_H - 8, SW_H / 2 - 4, 4, aa / 5);
        sui_circle(g, x + SW_H / 2, y + SW_H / 2, SW_H / 2 - 4, 0xFFFFFF, aa);
    }
}

static void round_btn(sui_gfx_t *g, float cx, float cy, float r, sui_icon_t ic, bool pressed, int a)
{
    if (pressed) r -= 2;
    sui_circle(g, cx, cy, r, 0xFFFFFF, (int)(a * 0.62f));
    sui_ring(g, cx, cy, r, 1.5f, 0xFFFFFF, a);
    sui_icon(g, ic, cx, cy, 20, INK, a);
}

void sset_draw_row(sui_gfx_t *g, const sui_set_t *s, const row_t *r, int idx, float x0, float y, float w, float h, int a)
{
    bool pressed = s->press == B_RROW + idx;
    int la = r->dim ? a / 2 : a;
    if (pressed && (r->k == R_NAV || r->k == R_PICK || (r->k == R_TOGGLE && r->edit)))
        sui_rrect(g, x0 + 8, y + 4, w - 16, h - 8, 16, 0xFFFFFF, (int)(a * 0.7f));
    float lx = x0 + 24;
    float right = x0 + w - 24;
    float ctl_l = right;                                   // the control decides how much room the label gets
    switch (r->k) {
    case R_TOGGLE:
        ctl_l = right - SW_W;
        toggle_sw(g, ctl_l, y + (h - SW_H) / 2, r->on, r->dim, a);
        break;
    case R_SLIDER: {
        float cy = y + h / 2;
        round_btn(g, SL_MINUS, cy, 22, SUI_IC_MINUS, s->press == B_RROW + idx + 50, la);
        round_btn(g, SL_PLUS, cy, 22, SUI_IC_PLUS, s->press == B_RROW + idx + 60, la);
        float f = r->hi > r->lo ? (float)(r->v - r->lo) / (r->hi - r->lo) : 0.f;
        sui_rrect(g, SL_T0, cy - 4, SL_T1 - SL_T0, 8, 4, 0xFFFFFF, (int)(la * 0.7f));
        if (f > 0.f) sui_rrect(g, SL_T0, cy - 4, (SL_T1 - SL_T0) * f, 8, 4, TEAL, la);
        float kx = SL_T0 + (SL_T1 - SL_T0) * f;
        sui_shadow(g, kx - 13, cy - 11, 26, 26, 13, 5, la / 5);
        sui_circle(g, kx, cy, 13, 0xFFFFFF, la);
        sui_ring(g, kx, cy, 13, 2.f, TEAL, la);
        sui_text_r(g, &g_sui_font_small, (int)right, (int)(cy + 7), r->val, INK, la);
        ctl_l = SL_MINUS - 28;
        break;
    }
    case R_SEG: {
        float xs[5], ws[5];
        sset_seg_geom(r, xs, ws);
        for (int i = 0; i < r->n_opts; i++) {
            bool sel = i == r->sel;
            float by = y + (h - 44) / 2;
            if (sel) { sui_shadow(g, xs[i], by + 3, ws[i], 44, 22, 6, la / 5); sui_rrect(g, xs[i], by, ws[i], 44, 22, INK, la); }
            else { sui_rrect(g, xs[i], by, ws[i], 44, 22, 0xFFFFFF, (int)(la * 0.55f)); sui_rrect_stroke(g, xs[i], by, ws[i], 44, 22, 1.5f, 0xFFFFFF, la); }
            sui_text_c(g, &g_sui_font_small, (int)(xs[i] + ws[i] / 2), (int)(by + 29), r->opts[i], sel ? 0xFFFFFF : INK, la);
        }
        ctl_l = r->n_opts ? xs[0] : right;
        break;
    }
    case R_NAV: {
        sui_icon(g, SUI_IC_CHEVRON, right - 8, y + h / 2, 20, INK_MUTED, la);
        int vw = sui_text_w(&g_sui_font_small, r->val);
        if (vw > 330) vw = 330;
        sui_text(g, &g_sui_font_small, (int)(right - 26 - vw), (int)(y + h / 2 + 7), r->val, INK_MUTED, la, 330);
        ctl_l = right - 26 - vw;
        break;
    }
    case R_INFO: {
        int vw = sui_text_w(&g_sui_font_small, r->val);
        int maxw = (int)(w * 0.6f);
        if (vw > maxw) vw = maxw;
        float vx = right - vw;
        if (r->id == RID_HA_STATUS) sui_circle(g, vx - 16, y + h / 2, 6, r->on ? GOOD : BRONZE, la);
        sui_text(g, &g_sui_font_small, (int)vx, (int)(y + h / 2 + 7), r->val, s->sub == SUI_SUB_LICENSE ? INK_MUTED : INK, la, maxw);
        ctl_l = vx - (r->id == RID_HA_STATUS ? 30 : 0);
        break;
    }
    case R_STEP: {
        float cy = y + h / 2;
        round_btn(g, STP_MINUS, cy, 22, SUI_IC_MINUS, s->press == B_RROW + idx + 50, la);
        round_btn(g, STP_PLUS, cy, 22, SUI_IC_PLUS, s->press == B_RROW + idx + 60, la);
        sui_text_c(g, &g_sui_font_body, (STP_MINUS + STP_PLUS) / 2, (int)(cy + 9), r->val, INK, la);
        ctl_l = STP_MINUS - 28;
        break;
    }
    case R_DAYS: {
        static const char *dn[7] = {"S", "M", "T", "W", "T", "F", "S"};
        for (int i = 0; i < 7; i++) {
            bool on = r->v & (1 << i);
            float dx = DAY_X0 + i * (DAY_W + DAY_GAP), dy = y + (h - 44) / 2;
            if (on) sui_rrect(g, dx, dy, DAY_W, 44, 14, TEAL, la);
            else { sui_rrect(g, dx, dy, DAY_W, 44, 14, 0xFFFFFF, (int)(la * 0.55f)); sui_rrect_stroke(g, dx, dy, DAY_W, 44, 14, 1.5f, 0xFFFFFF, la); }
            sui_text_c(g, &g_sui_font_small, (int)(dx + DAY_W / 2), (int)(dy + 29), dn[i], on ? 0xFFFFFF : INK, la);
        }
        ctl_l = DAY_X0;
        break;
    }
    case R_PICK:
        if (r->on) {
            sui_rrect(g, x0 + 8, y + 4, w - 16, h - 8, 16, SEAFOAM, (int)(a * 0.6f));
            sui_icon(g, SUI_IC_CHECK, right - 10, y + h / 2, 20, TEAL, a);
        }
        ctl_l = right - 30;
        break;
    }
    int lw = (int)(ctl_l - lx - 14);
    const sui_font_t *lf = s->sub == SUI_SUB_LICENSE || r->k == R_PICK ? &g_sui_font_small : &g_sui_font_body;
    if (r->sub[0]) {
        sui_text(g, lf, (int)lx, (int)(y + h / 2 - 3), r->label, INK, la, lw);
        sui_text(g, &g_sui_font_label, (int)lx, (int)(y + h / 2 + 20), r->sub, INK_MUTED, la, lw);
    } else {
        sui_text(g, lf, (int)lx, (int)(y + h / 2 + (lf == &g_sui_font_body ? 9 : 7)), r->label, INK, la, lw);
    }
}

void sset_card(sui_gfx_t *g, float x, float y, float w, float h, float e)
{
    sui_glass_t st = SUI_GLASS_CARD;
    st.tint_a = (int)(96 * e); st.border_a = (int)(150 * e); st.shadow_a = (int)(50 * e);
    sui_glass(g, x, y, w, h, 28, &st);
}

void sset_scroll_bar(sui_gfx_t *g, float x, float y, float h, int first, int vis, int total, int a)
{
    if (total <= vis) return;
    float th = h * vis / total;
    float ty = y + (h - th) * first / (float)(total - vis);
    sui_rrect(g, x, y, 4, h, 2, INK, a * 30 / 255);
    sui_rrect(g, x, ty, 4, th, 2, INK, a * 120 / 255);
}

static const char *sub_title(const sui_set_t *s)
{
    switch (s->sub) {
    case SUI_SUB_TZ: return "Time zone";
    case SUI_SUB_SCHED: return "Screen schedule";
    case SUI_SUB_RULE: return "Edit time";
    case SUI_SUB_LICENSE: return "Open-source licenses";
    case SUI_SUB_PRIVACY: return "What Orvo sends";
    default: return "";
    }
}

// word-wrapped paragraph; returns the y after the last line
float sset_para(sui_gfx_t *g, const sui_font_t *f, float x, float y, int w, float lh, const char *txt, uint32_t col, int a)
{
    char line[200];
    const char *p = txt;
    while (*p) {
        int best = 0, i = 0;
        for (;;) {
            while (p[i] && p[i] != ' ') i++;
            if (i >= (int)sizeof(line)) break;
            memcpy(line, p, i); line[i] = 0;
            if (sui_text_w(f, line) > w && best) break;
            best = i;
            if (!p[i]) break;
            i++;
        }
        if (!best) best = (int)strlen(p) < (int)sizeof(line) - 1 ? (int)strlen(p) : (int)sizeof(line) - 1;
        memcpy(line, p, best); line[best] = 0;
        sui_text(g, f, (int)x, (int)y, line, col, a, w);
        y += lh;
        p += best;
        while (*p == ' ') p++;
    }
    return y;
}

// shared by Settings > Voice > What Orvo sends and the setup step
void sset_privacy_body(sui_gfx_t *g, float x, float y, int w, int a)
{
    static const struct { sui_icon_t ic; const char *t, *d; } k[3] = {
        {SUI_IC_MIC, "Orvo's microphone streams to your Home Assistant",
         "Only to the Home Assistant you pair with, on your own network. It listens for the wake word and works out what you asked."},
        {SUI_IC_SHIELD, "Nothing goes to Orvo's makers",
         "No account and no cloud of ours. Home Assistant may use voice or AI services that you set up there."},
        {SUI_IC_MIC_OFF, "You're in control",
         "Turn the mic off or use privacy mode in Settings > Voice. A red badge shows whenever the mic is off."},
    };
    for (int i = 0; i < 3; i++) {
        sui_circle(g, x + 24, y - 4, 22, i == 2 ? ALERT : TEAL, a);
        sui_icon(g, k[i].ic, x + 24, y - 4, 22, 0xFFFFFF, a);
        sui_text(g, &g_sui_font_small, (int)(x + 62), (int)(y + 3), k[i].t, INK, a, w - 62);
        y = sset_para(g, &g_sui_font_label, x + 62, y + 28, w - 62, 21, k[i].d, INK_MUTED, a) + 22;
    }
}

/* ---------------------------------------------------------------- settings: drawing */
static void draw_tabs(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    int a = (int)(255 * e);
    float dy = (1 - e) * -16;
    for (int i = 0; i < SUI_SEC_COUNT; i++) {
        float x = TAB_X0 + i * TAB_PITCH, y = TAB_Y + dy;
        bool sel = s->sec == i;
        float ins = s->press == B_TAB + i ? 2.f : 0.f;
        if (sel) { sui_shadow(g, x, y + 3, TAB_W, TAB_H, 18, 6, a / 5); sui_rrect(g, x + ins, y + ins, TAB_W - 2 * ins, TAB_H - 2 * ins, 18, INK, a); }
        else { sui_rrect(g, x + ins, y + ins, TAB_W - 2 * ins, TAB_H - 2 * ins, 18, 0xFFFFFF, (int)(a * 0.5f)); sui_rrect_stroke(g, x, y, TAB_W, TAB_H, 18, 1.5f, 0xFFFFFF, a); }
        sui_icon_t ic = k_sec_icon[i];
        bool mic_off = i == SUI_SEC_VOICE && (m->cfg.mic_off || m->cfg.privacy);
        if (mic_off) ic = SUI_IC_MIC_OFF;
        sui_icon(g, ic, x + TAB_W / 2, y + TAB_H / 2, 22, sel ? 0xFFFFFF : (i == SUI_SEC_RESET ? ALERT : INK), a);
        if (mic_off) sui_circle(g, x + TAB_W - 8, y + 8, 6, ALERT, a);
        if (i == SUI_SEC_HA && m->wifi && m->wifi->ha_paired) sui_circle(g, x + TAB_W - 8, y + 8, 5, GOOD, a);
    }
}

void sset_settings_header(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    int a = (int)(255 * e);
    float dy = (1 - e) * -16;
    sui_text(g, &g_sui_font_label, 36, (int)(46 + dy), "SETTINGS", TEAL, a, 0);
    const char *t = k_sec_title[s->sec];
    const sui_font_t *f = sui_text_w(&g_sui_font_title, t) > TAB_X0 - 46 ? &g_sui_font_body : &g_sui_font_title;
    sui_text(g, f, 34, (int)(84 + dy), t, INK, a, TAB_X0 - 44);
    draw_tabs(g, m, e);
    float r = s->press == B_CLOSE ? 24 : 26;
    sui_circle(g, CLOSE_CX, CLOSE_CY + dy, r, 0xFFFFFF, (int)(150 * e));
    sui_ring(g, CLOSE_CX, CLOSE_CY + dy, r, 1.5f, 0xFFFFFF, (int)(230 * e));
    sui_icon(g, SUI_IC_CLOSE, CLOSE_CX, CLOSE_CY + dy, 22, INK, a);
}

void sset_draw_rows_card(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float e)
{
    const sui_set_t *s = &m->set;
    float ce = ease_out(s->sec_t / 0.35f) * e;
    float dy = (1 - ce) * 24;
    sset_card(g, CD_X, CD_Y + dy, CD_W, CD_H, ce);
    int a = (int)(255 * ce);
    if (s->sub) {
        sset_pill_button(g, CD_X + 14, CD_Y + 10 + dy, 112, 48, "Back", SUI_IC_CHEVRON_L, false, s->press == B_SUBBACK, a, INK);
        sui_text(g, &g_sui_font_body, CD_X + 144, (int)(CD_Y + 44 + dy), sub_title(s), INK, a, 420);
        if (s->sub == SUI_SUB_RULE)
            sset_pill_button(g, CD_X + CD_W - 14 - 120, CD_Y + 10 + dy, 120, 48, "Delete", (sui_icon_t)-1, false, s->press == B_SUBDEL, a, ALERT);
        sui_fill(g, CD_X + 20, (int)(CD_Y + SUBHDR - 2 + dy), CD_W - 40, 1, 0xFFFFFF, (int)(160 * ce));
    }
    if (s->sub == SUI_SUB_PRIVACY) { sset_privacy_body(g, CD_X + 30, CD_Y + SUBHDR + 36 + dy, CD_W - 60, a); return; }
    row_t *rows = s_rows;
    int n = sset_build_rows(m, w, rows, ROWS_MAX);
    int vis = sset_sub_rows_vis(s);
    float rh = row_h(s), y0 = rows_y0(s) + dy;
    bool two = s->sub == SUI_SUB_TZ;
    float so = s->sec_scroll_t < 0.3f ? (1.f - ease_out(s->sec_scroll_t / 0.3f)) * 36.f * s->sec_scroll_dir : 0.f;
    sui_gfx_t gc = *g;
    sui_gfx_clip(&gc, CD_X + 2, (int)y0 - 2, CD_X + CD_W - 2, (int)(CD_Y + CD_H + dy - 4));
    for (int i = 0; i < vis && s->sec_scroll + i < n; i++) {
        int ri = s->sec_scroll + i;
        float re = ease_out(clamp01(s->sec_t / 0.35f * 1.4f - i * 0.08f)) * e;
        int ra = (int)(255 * re);
        float rx = CD_X, rw = CD_W, ry;
        if (two) { rx = CD_X + (i / 5) * (CD_W / 2); rw = CD_W / 2; ry = y0 + (i % 5) * rh; }
        else ry = y0 + i * rh;
        ry += so + (1 - re) * 14;
        sset_draw_row(&gc, s, &rows[ri], ri, rx, ry, rw, rh, ra);
        bool last_in_col = two ? (i % 5 == 4) : (i == vis - 1);
        if (!last_in_col && ri + 1 < n) sui_fill(&gc, (int)rx + 24, (int)(ry + rh - 1), (int)rw - 48, 1, 0xFFFFFF, (int)(150 * re));
    }
    sset_scroll_bar(g, CD_X + CD_W - 10, y0 + 6, CD_H - (y0 - CD_Y - dy) - 18, s->sec_scroll, vis, n, a);
}

void sset_draw_reset(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    float ce = ease_out(s->sec_t / 0.35f) * e;
    float dy = (1 - ce) * 24;
    sset_card(g, CD_X, CD_Y + dy, CD_W, CD_H, ce);
    int a = (int)(255 * ce);
    float cx = SUI_W / 2.f, y = CD_Y + dy;
    sui_circle(g, cx, y + 76, 44, ALERT, (int)(a * 0.9f));
    sui_icon(g, SUI_IC_RESET, cx, y + 76, 44, 0xFFFFFF, a);
    sui_text_c(g, &g_sui_font_title, (int)cx, (int)(y + 168), "Factory reset", INK, a);
    sui_text_c(g, &g_sui_font_small, (int)cx, (int)(y + 206), "Erases Wi-Fi, pairing and every setting, then Orvo starts setup again.", INK_MUTED, a);
    sui_text_c(g, &g_sui_font_label, (int)cx, (int)(y + 234), "Your photos stay on Orvo.", INK_MUTED, a);
    sset_pill_button(g, cx - 130, y + 266, 260, 56, "Factory reset\xE2\x80\xA6", SUI_IC_RESET, true, s->press == B_RESET_BTN, a, ALERT);
}

void sset_draw_reset_confirm(sui_gfx_t *g, const sui_mgr_t *m)
{
    const sui_set_t *s = &m->set;
    float e = ease_out(s->sec_t / 0.3f);
    float y;
    sset_modal_card(g, e, &y);
    int a = (int)(255 * e);
    float cx = SUI_W / 2.f;
    sui_circle(g, cx, y + 72, 40, ALERT, a);
    sui_icon(g, SUI_IC_RESET, cx, y + 72, 40, 0xFFFFFF, a);
    sui_text_c(g, &g_sui_font_title, (int)cx, (int)(y + 160), "Erase everything?", INK, a);
    sui_text_c(g, &g_sui_font_small, (int)cx, (int)(y + 198), "Orvo restarts and asks to be set up again.", INK_MUTED, a);
    sset_modal_buttons(g, y, "Cancel", "Erase", ALERT, s, a);
}
