// sui_set_wifi_draw.c -- Settings > Wi-Fi drawing: status card, network list, join / forget / pair cards, live layer.
#include "sui_settings_priv.h"

/* ---------------------------------------------------------------- drawing helpers */
// Wi-Fi strength: dot + 3 arcs, the first `level` arcs solid
static void wifi_bars(sui_gfx_t *g, float cx, float cy, float s, int level, uint32_t c, int a)
{
    float u = s / 24.f;
    float by = cy + 7.f * u;
    sui_circle(g, cx, by, 2.0f * u, c, a);
    for (int i = 0; i < 3; i++) {
        bool on = i < level;
        sui_arc(g, cx, by, (5.f + i * 4.6f) * u, 2.3f * u, -2.36f, -0.785f, c, on ? a : a / 4);
    }
}

// text fitted to a width by dropping characters from the front ("…tail")
void sset_tail_fit(const sui_font_t *f, const char *in, char *out, size_t on, int max_w)
{
    snprintf(out, on, "%s", in);
    if (sui_text_w(f, out) <= max_w) return;
    const char *p = in;
    char buf[200];
    while (*p) {
        p++;
        snprintf(buf, sizeof(buf), "\xE2\x80\xA6%s", p);
        if (sui_text_w(f, buf) <= max_w) break;
    }
    snprintf(out, on, "%s", buf);
}

/* ---------------------------------------------------------------- home page */
static void draw_status(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float e)
{
    const sui_set_t *s = &m->set;
    float dy = (1 - e) * 30;
    sui_glass_t st = SUI_GLASS_CARD;
    st.tint_a = (int)(96 * e); st.border_a = (int)(150 * e); st.shadow_a = (int)(50 * e);
    sui_glass(g, ST_X, ST_Y + dy, ST_W, ST_H, 28, &st);
    int a = (int)(255 * e);
    float y0 = ST_Y + dy;
    bool avail = w && w->available;
    bool conn = avail && w->connected, saved = avail && w->ssid[0];
    // badge
    float bx = ST_X + 62, by = y0 + 66;
    sui_circle(g, bx, by, 40, conn ? SEAFOAM : 0xFFFFFF, (int)((conn ? 220 : 160) * e));
    sui_ring(g, bx, by, 40, 1.5f, 0xFFFFFF, (int)(220 * e));
    if (conn) wifi_bars(g, bx, by - 2, 46, sset_signal_level(w->rssi) + (sset_signal_level(w->rssi) < 3 ? 1 : 0), INK, a);
    else if (!(saved && w->connecting) || s->page != SUI_SET_HOME) wifi_bars(g, bx, by - 2, 46, 0, INK_MUTED, a);   // connecting: live layer pulses
    // status pill
    const char *st_txt = !avail ? "Wired" : conn ? "Connected" : (saved ? "Connecting\xE2\x80\xA6" : "Not connected");
    uint32_t dot = conn ? GOOD : (saved ? BRONZE : ALERT);
    int tw = sui_text_w(&g_sui_font_small, st_txt);
    float px = ST_X + 112, py = y0 + 46;
    sui_rrect(g, px, py, tw + 40, 38, 19, 0xFFFFFF, (int)(170 * e));
    sui_circle(g, px + 18, py + 19, 6, dot, a);
    sui_text(g, &g_sui_font_small, (int)px + 30, (int)py + 26, st_txt, INK, a, 160);
    // network name
    const char *name = !avail ? "Orvo is wired" : (saved ? w->ssid : "Not set up yet");
    sui_text(g, &g_sui_font_body, ST_X + 22, (int)(y0 + 150), name, INK, a, ST_W - 44);
    sui_fill(g, ST_X + 22, (int)(y0 + 166), ST_W - 44, 2, 0xFFFFFF, (int)(150 * e));
    // two facts
    char v1[96], v2[96];
    const char *l1, *l2;
    if (!avail) { l1 = "WI-FI"; snprintf(v1, sizeof(v1), "Not on this build"); l2 = "ADDRESS"; snprintf(v2, sizeof(v2), "%s", w && w->host[0] ? w->host : "orvo.local"); }
    else if (conn) {
        l1 = "IP ADDRESS"; snprintf(v1, sizeof(v1), "%s", w->ip);
        l2 = "SIGNAL"; snprintf(v2, sizeof(v2), "%s \xC2\xB7 %d dBm", sset_signal_word(w->rssi), w->rssi);
    } else if (saved) {
        l1 = "LAST PROBLEM";
        snprintf(v1, sizeof(v1), "%s", w->reason && w->reason_text && w->reason_text[0] ? w->reason_text : "None yet, still trying");
        l2 = "TIP"; snprintf(v2, sizeof(v2), "Tap a network to change it");
    } else {
        l1 = "STEP 1"; snprintf(v1, sizeof(v1), "Pick one on the right");
        l2 = "STEP 2"; snprintf(v2, sizeof(v2), "Pair with Home Assistant");
    }
    sui_text(g, &g_sui_font_label, ST_X + 22, (int)(y0 + 192), l1, INK_MUTED, a, 0);
    sui_text(g, &g_sui_font_small, ST_X + 22, (int)(y0 + 216), v1, INK, a, ST_W - 44);
    sui_text(g, &g_sui_font_label, ST_X + 22, (int)(y0 + 244), l2, INK_MUTED, a, 0);
    sui_text(g, &g_sui_font_small, ST_X + 22, (int)(y0 + 268), v2, INK, a, ST_W - 44);
    if (!avail) return;
    // buttons
    float byb = BTN_Y + dy;
    if (!saved) return;
    sset_pill_button(g, ST_X + 20, byb, 124, BTN_H, "Forget", (sui_icon_t)-1, false, s->press == B_FORGET, a, INK);
    sset_pill_button(g, ST_X + 156, byb, 124, BTN_H, w->ha_paired ? "Paired" : "Pair", w->ha_paired ? SUI_IC_CHECK : SUI_IC_SPARK,
                !w->ha_paired && conn, s->press == B_PAIR, a, TEAL);
}

static void draw_list(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float e)
{
    const sui_set_t *s = &m->set;
    float e2 = ease_out(clamp01(e * 1.2f - 0.1f));
    float dy = (1 - e2) * 30;
    sui_glass_t st = SUI_GLASS_CARD;
    st.tint_a = (int)(96 * e2); st.border_a = (int)(150 * e2); st.shadow_a = (int)(50 * e2);
    sui_glass(g, LS_X, LS_Y + dy, LS_W, LS_H, 28, &st);
    int a = (int)(255 * e2);
    float y0 = LS_Y + dy;
    sui_text(g, &g_sui_font_body, LS_X + 24, (int)(y0 + 45), "Networks nearby", INK, a, 300);
    // refresh button (its spin is in the live layer)
    float rr = s->press == B_REFRESH ? 22 : 24;
    sui_circle(g, REFRESH_CX, REFRESH_CY + dy, rr, 0xFFFFFF, (int)(150 * e2));
    sui_ring(g, REFRESH_CX, REFRESH_CY + dy, rr, 1.5f, 0xFFFFFF, (int)(220 * e2));
    if (!(w && w->scanning)) sui_icon(g, SUI_IC_REFRESH, REFRESH_CX, REFRESH_CY + dy, 22, INK, a);
    if (!w || !w->available) {
        sui_text_c(g, &g_sui_font_small, LS_X + LS_W / 2, (int)(y0 + 190), "Wi-Fi isn't part of this build.", INK_MUTED, a);
        return;
    }
    int rows = list_rows(w);
    if (w->n == 0) {
        const char *msg = w->scanning || !w->scanned ? "Looking for networks\xE2\x80\xA6" :
                          (w->scan_failed ? "Couldn't look just now. Tap refresh to try again." : "No networks found nearby.");
        sui_text_c(g, &g_sui_font_small, LS_X + LS_W / 2, (int)(y0 + 150), msg, INK_MUTED, a);
    }
    // slide the rows a little when the list scrolls
    float so = s->scroll_t < 0.3f ? (1.f - ease_out(s->scroll_t / 0.3f)) * 40.f * s->scroll_dir : 0.f;
    sui_gfx_t gc = *g;
    sui_gfx_clip(&gc, LS_X + 2, (int)(ROW_Y0 + dy) - 2, LS_X + LS_W - 2, (int)(ROW_Y0 + dy + ROW_H * ROWS_VIS));
    int first = w->n == 0 ? w->n : s->scroll;              // empty: only "Other network..."
    int shown = 0;
    for (int r = first; r < rows && shown < ROWS_VIS; r++, shown++) {
        float re = ease_out(clamp01(e * 1.6f - 0.25f - shown * 0.08f));
        int ra = (int)(255 * re * e2);
        float ry = ROW_Y0 + dy + (w->n == 0 ? ROW_H * 1.6f : shown * ROW_H) + so + (1 - re) * 16;
        bool pressed = s->press == B_ROW + r;
        if (r == w->n) {                                     // other / hidden network
            if (pressed) sui_rrect(&gc, LS_X + 10, ry + 4, LS_W - 20, ROW_H - 8, 16, 0xFFFFFF, (int)(160 * re));
            sui_circle(&gc, LS_X + 40, ry + ROW_H / 2, 14, 0xFFFFFF, (int)(150 * re));
            sui_icon(&gc, SUI_IC_PLUS, LS_X + 40, ry + ROW_H / 2, 18, TEAL, ra);
            sui_text(&gc, &g_sui_font_small, LS_X + 72, (int)(ry + ROW_H / 2 + 7), "Other network\xE2\x80\xA6", TEAL, ra, LS_W - 100);
            continue;
        }
        const sui_net_t *n = &w->nets[r];
        bool cur = w->ssid[0] && !strcmp(n->ssid, w->ssid);
        if (cur || pressed)
            sui_rrect(&gc, LS_X + 10, ry + 4, LS_W - 20, ROW_H - 8, 16, pressed ? 0xFFFFFF : SEAFOAM, (int)((pressed ? 190 : 150) * re));
        wifi_bars(&gc, LS_X + 40, ry + ROW_H / 2 - 2, 30, sset_signal_level(n->rssi) + 1 > 3 ? 3 : sset_signal_level(n->rssi) + 1, INK, ra);
        int right = LS_X + LS_W - 26;
        if (n->secure) { sui_icon(&gc, SUI_IC_LOCK, right - 8, ry + ROW_H / 2, 18, INK_MUTED, ra); right -= 30; }
        if (cur) {
            const char *tag = w->connected ? "CONNECTED" : "SAVED";
            int tw = sui_text_w(&g_sui_font_label, tag);
            sui_text(&gc, &g_sui_font_label, right - tw, (int)(ry + ROW_H / 2 + 6), tag, TEAL, ra, 0);
            right -= tw + 14;
        }
        sui_text(&gc, &g_sui_font_body, LS_X + 72, (int)(ry + ROW_H / 2 + 9), n->ssid, INK, ra, right - (LS_X + 72) - 6);
        if (shown < ROWS_VIS - 1 && r + 1 < rows)
            sui_fill(&gc, LS_X + 72, (int)(ry + ROW_H - 1), LS_W - 96, 1, 0xFFFFFF, (int)(150 * re));
    }
    // scroll hint
    if (rows > ROWS_VIS) {
        float track = ROW_H * ROWS_VIS - 16, th = track * ROWS_VIS / rows;
        float ty = ROW_Y0 + dy + 8 + (track - th) * s->scroll / (float)(rows - ROWS_VIS);
        sui_rrect(g, LS_X + LS_W - 9, ROW_Y0 + dy + 8, 4, track, 2, INK, (int)(30 * e2));
        sui_rrect(g, LS_X + LS_W - 9, ty, 4, th, 2, INK, (int)(120 * e2));
    }
}

/* ---------------------------------------------------------------- modal cards */
void sset_modal_card(sui_gfx_t *g, float e, float *y_out)
{
    sui_fill(g, 0, 0, SUI_W, SUI_H, 0x0B1F1A, (int)(60 * e));
    float y = MC_Y + (1 - sset_ease_back(e)) * 40;
    sui_glass_t s = {.tint_a = (int)(185 * e), .tint = 0xFFFFFF, .border_a = (int)(200 * e), .shadow_a = (int)(80 * e), .blur = true};
    sui_glass(g, MC_X, y, MC_W, MC_H, 32, &s);
    *y_out = y;
}

void sset_modal_buttons(sui_gfx_t *g, float y, const char *l, const char *r, uint32_t rcol, const sui_set_t *s, int a)
{
    float bw = (MC_W - 72) / 2.f;
    float by = y + MC_H - 74;
    sset_pill_button(g, MC_X + 24, by, bw, MB_H, l, (sui_icon_t)-1, false, s->press == B_MB_LEFT, a, INK);
    sset_pill_button(g, MC_X + 48 + bw, by, bw, MB_H, r, (sui_icon_t)-1, true, s->press == B_MB_RIGHT, a, rcol);
}

static void draw_join(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w)
{
    const sui_set_t *s = &m->set;
    float e = ease_out(s->join_state == 1 ? 1.f : s->page_t / 0.35f);
    float y;
    sset_modal_card(g, e, &y);
    int a = (int)(255 * e);
    float cx = SUI_W / 2.f, by = y + 78;
    char l1[96], l2[120];
    if (s->join_state == 1) {
        float pe = sset_ease_back(s->join_t / 0.45f);
        sui_circle(g, cx, by, 44 * pe, GOOD, a);
        sui_icon(g, SUI_IC_CHECK, cx, by, 46 * pe, 0xFFFFFF, a);
        snprintf(l1, sizeof(l1), "Connected!");
        snprintf(l2, sizeof(l2), "%s  \xC2\xB7  %s", s->join_ssid, w ? w->ip : "");
        sui_text_c(g, &g_sui_font_title, (int)cx, (int)(y + 176), l1, INK, a);
        sui_text_c(g, &g_sui_font_small, (int)cx, (int)(y + 214), l2, INK_MUTED, a);
        sui_text_c(g, &g_sui_font_small, (int)cx, (int)(y + 246), w && w->ha_paired ? "Orvo is online." : "Orvo is online. Next: Home Assistant", TEAL, a);
        return;
    }
    if (s->join_state == 0) {
        sui_circle(g, cx, by, 44, 0xFFFFFF, (int)(170 * e));       // pulsing bars: live layer
        snprintf(l1, sizeof(l1), "Connecting\xE2\x80\xA6");
        sui_text_c(g, &g_sui_font_title, (int)cx, (int)(y + 176), l1, INK, a);
        snprintf(l2, sizeof(l2), "Joining \xE2\x80\x9C%s\xE2\x80\x9D", s->join_ssid);
        sui_text_c(g, &g_sui_font_small, (int)cx, (int)(y + 214), l2, INK_MUTED, a);
        sui_text_c(g, &g_sui_font_label, (int)cx, (int)(y + 252), "This takes a few seconds. Tap outside to keep browsing.", INK_MUTED, a);
        return;
    }
    // trouble
    sui_circle(g, cx, by, 44, s->join_state == 2 ? ALERT : BRONZE, a);
    if (s->join_state == 2) sui_icon(g, SUI_IC_LOCK, cx, by, 40, 0xFFFFFF, a);
    else wifi_bars(g, cx, by - 2, 50, 0, 0xFFFFFF, a);
    if (s->join_state == 2) {
        snprintf(l1, sizeof(l1), "That password didn't work");
        snprintf(l2, sizeof(l2), "Check the capitals and symbols, then try again.");
    } else {
        snprintf(l1, sizeof(l1), "Still trying to connect");
        snprintf(l2, sizeof(l2), "%s", w && w->reason && w->reason_text && w->reason_text[0] ? w->reason_text :
                                        "The network isn't answering. Is it 2.4 or 5 GHz Wi-Fi nearby?");
    }
    sui_text_c(g, &g_sui_font_title, (int)cx, (int)(y + 166), l1, INK, a);
    sui_gfx_t gc = *g;
    sui_gfx_clip(&gc, MC_X + 20, (int)y, MC_X + MC_W - 20, (int)(y + MC_H));
    sui_text_c(&gc, &g_sui_font_small, (int)cx, (int)(y + 202), l2, INK_MUTED, a);
    sset_modal_buttons(g, y, "Back", s->join_state == 2 ? "Try again" : "Change password", TEAL, s, a);
}

static void draw_forget(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w)
{
    const sui_set_t *s = &m->set;
    float e = ease_out(s->page_t / 0.3f);
    float y;
    sset_modal_card(g, e, &y);
    int a = (int)(255 * e);
    float cx = SUI_W / 2.f;
    sui_circle(g, cx, y + 72, 40, 0xFFFFFF, (int)(180 * e));
    wifi_bars(g, cx, y + 70, 44, 3, ALERT, a);
    char l1[96];
    snprintf(l1, sizeof(l1), "Forget \xE2\x80\x9C%s\xE2\x80\x9D?", w ? w->ssid : "");
    sui_gfx_t gc = *g;
    sui_gfx_clip(&gc, MC_X + 20, (int)y, MC_X + MC_W - 20, (int)(y + MC_H));
    sui_text_c(&gc, &g_sui_font_title, (int)cx, (int)(y + 160), l1, INK, a);
    sui_text_c(g, &g_sui_font_small, (int)cx, (int)(y + 198), "Orvo goes offline until you pick a network here.", INK_MUTED, a);
    sset_modal_buttons(g, y, "Cancel", "Forget", ALERT, s, a);
}

// Home Assistant pairing: where to add Orvo, with the IP + port big enough to read across a desk
void sset_draw_pair(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w)
{
    const sui_set_t *s = &m->set;
    float e = ease_out(s->page_t / 0.35f);
    float y;
    sset_modal_card(g, e, &y);
    int a = (int)(255 * e);
    float cx = SUI_W / 2.f;
    bool conn = w && w->connected;
    sui_text(g, &g_sui_font_label, MC_X + 30, (int)(y + 42), w && w->ha_paired ? "PAIRED" : "LAST STEP", TEAL, a, 0);
    sui_text(g, &g_sui_font_title, MC_X + 28, (int)(y + 80), "Add to Home Assistant", INK, a, MC_W - 56);
    sui_text(g, &g_sui_font_small, MC_X + 30, (int)(y + 114), "Settings > Devices & services: Configure Orvo", INK_MUTED, a, MC_W - 60);
    sui_text(g, &g_sui_font_small, MC_X + 30, (int)(y + 140), "(or Add integration > Wyoming Protocol):", INK_MUTED, a, MC_W - 60);
    // host + port pills
    char host[24], port[12];
    snprintf(host, sizeof(host), "%s", conn ? w->ip : "not online");
    snprintf(port, sizeof(port), "%d", w && w->port ? w->port : 10700);
    float py = y + 158, ph = 52;
    float hw = 300, pw = MC_W - 60 - hw - 14;
    sui_rrect(g, MC_X + 30, py, hw, ph, 18, 0xFFFFFF, (int)(220 * e));
    sui_text(g, &g_sui_font_label, MC_X + 46, (int)(py + 33), "HOST", INK_MUTED, a, 0);
    sui_text(g, &g_sui_font_body, MC_X + 98, (int)(py + 36), host, INK, a, (int)hw - 80);
    sui_rrect(g, MC_X + 30 + hw + 14, py, pw, ph, 18, 0xFFFFFF, (int)(220 * e));
    sui_text(g, &g_sui_font_label, MC_X + 46 + hw + 14, (int)(py + 33), "PORT", INK_MUTED, a, 0);
    sui_text(g, &g_sui_font_body, MC_X + 98 + hw + 14, (int)(py + 36), port, INK, a, (int)pw - 80);
    (void)cx;
    float by = y + MC_H - 74;
    sset_pill_button(g, MC_X + 24, by, MC_W - 48, MB_H, w && w->ha_paired ? "Done, it's paired" : "Done", (sui_icon_t)-1, true,
                s->press == B_MB_RIGHT, a, INK);
}

/* ---------------------------------------------------------------- public */
void sset_wifi_view(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float enter, float t)
{
    const sui_set_t *s = &m->set;
    float e = ease_out(enter * 1.25f);
    (void)t;
    if (s->page == SUI_SET_KB) { sset_draw_kb(g, m, e); return; }
    draw_status(g, m, w, ease_out(enter * 1.5f));
    draw_list(g, m, w, enter);
    if (s->page == SUI_SET_JOIN) draw_join(g, m, w);
    else if (s->page == SUI_SET_FORGET) draw_forget(g, m, w);
    else if (s->page == SUI_SET_PAIR) sset_draw_pair(g, m, w);
}

int sset_live_rects(const sui_mgr_t *m, const sui_wifi_t *w, int r[][4])
{
    const sui_set_t *s = &m->set;
    int n = 0;
    if (s->page == SUI_SET_KB) {
        r[n][0] = FLD_X + 10; r[n][1] = FLD_Y + 8; r[n][2] = FLD_W - 70; r[n][3] = FLD_H - 16; n++;
        return n;
    }
    if (s->page == SUI_SET_HOME || s->page == SUI_SET_FORGET || s->page == SUI_SET_JOIN) {
        if (s->page == SUI_SET_HOME && w && w->scanning) {
            r[n][0] = REFRESH_CX - 20; r[n][1] = REFRESH_CY - 20; r[n][2] = 40; r[n][3] = 40; n++;
        }
        if (s->page == SUI_SET_HOME && w && w->available && w->ssid[0] && !w->connected) {
            r[n][0] = ST_X + 62 - 34; r[n][1] = ST_Y + 66 - 34; r[n][2] = 68; r[n][3] = 68; n++;
        }
    }
    if (s->page == SUI_SET_JOIN && s->join_state == 0) {
        r[n][0] = SUI_W / 2 - 40; r[n][1] = MC_Y + 78 - 40; r[n][2] = 80; r[n][3] = 80; n++;
    }
    return n;
}

bool sset_wifi_live(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float t)
{
    const sui_set_t *s = &m->set;
    bool any = false;
    if (s->page == SUI_SET_KB) {
        if (fmodf(s->caret_t, 1.05f) < 0.6f) sui_rrect(g, sset_caret_x(s), FLD_Y + 16, 3, FLD_H - 32, 1.5f, TEAL, 255);
        return true;
    }
    if (s->page == SUI_SET_HOME && w && w->scanning) {
        // the refresh arrow turns while Orvo looks around
        float a0 = t * 5.5f;
        sui_arc(g, REFRESH_CX, REFRESH_CY, 8.5f, 2.6f, a0, a0 + 4.4f, INK, 255);
        float hx = REFRESH_CX + 8.5f * cosf(a0 + 4.4f), hy = REFRESH_CY + 8.5f * sinf(a0 + 4.4f);
        sui_circle(g, hx, hy, 2.6f, INK, 255);
        any = true;
    }
    if (s->page == SUI_SET_HOME && w && w->available && w->ssid[0] && !w->connected) {
        int lv = ((int)(t * 2.5f)) % 4;                         // bars fill up one by one
        wifi_bars(g, ST_X + 62, ST_Y + 66 - 2, 46, lv, INK, 255);
        any = true;
    }
    if (s->page == SUI_SET_JOIN && s->join_state == 0) {
        int lv = ((int)(t * 3.f)) % 4;
        wifi_bars(g, SUI_W / 2.f, MC_Y + 78 - 2, 50, lv, TEAL, 255);
        any = true;
    }
    return any;
}

uint32_t sset_wifi_key(const sui_mgr_t *m, const sui_wifi_t *w)
{
    const sui_set_t *s = &m->set;
    uint32_t k = s->version * 2654435761u;
    k = k * 31u + (w ? w->version : 7u);
    k = k * 31u + (uint32_t)s->page * 5u + (uint32_t)s->layer;
    k = k * 31u + (uint32_t)(s->press + 3);
    if (s->press >= 0) k = k * 31u + (uint32_t)(s->press_t * 30.f);
    if (s->page == SUI_SET_KB && s->field == 0 && !s->show_pw) k = k * 31u + (s->last_key_t < 1.0f ? 1u : 0u);
    if (s->page_t < 0.5f) k = k * 31u + (uint32_t)(s->page_t * 60.f) + 1u;           // entrance animations
    if (s->scroll_t < 0.35f) k = k * 31u + (uint32_t)(s->scroll_t * 60.f) + 7u;
    if (s->page == SUI_SET_JOIN && s->join_state == 1 && s->join_t < 0.6f) k = k * 31u + (uint32_t)(s->join_t * 60.f);
    k = k * 31u + (uint32_t)s->scroll + (s->required ? 1000u : 0u);
    return k;
}
