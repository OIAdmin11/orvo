// sui_set_wizard.c -- the first-run setup wizard: welcome, language, Wi-Fi, time zone, Home Assistant, privacy.
#include "sui_settings_priv.h"

// wizard header buttons
#define WB_Y 30
#define WB_H 50
#define WBACK_X 512
#define WBACK_W 120
#define WNEXT_X 644
#define WNEXT_W 132

#define WT_LIST_X 340
#define WT_LIST_W 436
#define WT_ROWH 64

/* ---------------------------------------------------------------- setup wizard: drawing */
static const char *k_wiz_title[SUI_WIZ_COUNT] = {"", "Pick a language", "Connect to Wi-Fi", "Where are you?",
                                                 "Pair with Home Assistant", "Your privacy", ""};

static const char *wiz_next_label(const sui_mgr_t *m)
{
    const sui_wifi_t *w = m->wifi;
    switch (m->set.wiz) {
    case SUI_WIZ_WIFI: return w && w->connected ? "Next" : "Skip";
    case SUI_WIZ_HA: return w && w->ha_paired ? "Next" : "Skip";
    case SUI_WIZ_PRIVACY: return "I agree";
    default: return "Next";
    }
}

void sset_wiz_header(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    int a = (int)(255 * e);
    float dy = (1 - e) * -16;
    for (int i = 0; i < 5; i++) {                          // progress: five little segments
        bool lit = s->wiz - 1 >= i;
        sui_rrect(g, 36 + i * 34, 20 + dy, 28, 6, 3, lit ? TEAL : 0xFFFFFF, lit ? a : (int)(a * 0.7f));
    }
    char kick[40];
    snprintf(kick, sizeof(kick), "SET UP ORVO \xC2\xB7 STEP %d OF 5", s->wiz);
    sui_text(g, &g_sui_font_label, 36, (int)(52 + dy), kick, TEAL, a, 0);
    sui_text(g, &g_sui_font_title, 34, (int)(88 + dy), k_wiz_title[s->wiz], INK, a, WBACK_X - 50);
    sset_pill_button(g, WBACK_X, WB_Y + dy, WBACK_W, WB_H, "Back", SUI_IC_CHEVRON_L, false, s->press == B_WBACK, a, INK);
    sset_pill_button(g, WNEXT_X, WB_Y + dy, WNEXT_W, WB_H, wiz_next_label(m), (sui_icon_t)-1, true, s->press == B_WNEXT, a, TEAL);
}

// Orvo's little screen face (drawn by the live layer so it can blink, glance and bob)
void sset_mascot(sui_gfx_t *g, float cx, float cy, float s, float t, int a)
{
    cy += sinf(t * 1.8f) * 6.f * s;
    sui_glow(g, cx, cy + 10 * s, 150 * s, SEAFOAM, a / 2);
    float w = 176 * s, h = 140 * s;
    sui_shadow(g, cx - w / 2, cy - h / 2 + 8 * s, w, h, 44 * s, 18 * s, a / 4);
    sui_rrect(g, cx - w / 2, cy - h / 2, w, h, 44 * s, 0x1B2A26, a);
    sui_rrect_stroke(g, cx - w / 2 + 6 * s, cy - h / 2 + 6 * s, w - 12 * s, h - 12 * s, 38 * s, 2.f, 0x3D5A52, a);
    float ph = fmodf(t, 3.6f);
    float blink = ph > 3.45f ? fabsf(ph - 3.525f) / 0.075f : 1.f;
    float eh = 44 * s * (0.12f + 0.88f * blink);
    float look = sinf(t * 0.7f) * 6 * s;
    for (int i = -1; i <= 1; i += 2) {
        float ex = cx + i * 36 * s + look;
        sui_glow(g, ex, cy - 6 * s, 30 * s, 0x7FF5D2, a / 3);
        sui_rrect(g, ex - 15 * s, cy - 6 * s - eh / 2, 30 * s, eh, 14 * s, 0x9FF7DC, a);
    }
    sui_arc(g, cx + look, cy + 26 * s, 18 * s, 4 * s, 0.5f, 2.64f, 0x9FF7DC, a);
}

void sset_wiz_welcome(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    float ce = ease_out(s->wiz_t / 0.6f) * e;
    int a = (int)(255 * ce);
    float cx = SUI_W / 2.f, dy = (1 - ce) * 20;
    sui_text_c(g, &g_sui_font_title, (int)cx, (int)(314 + dy), "Hi, I'm Orvo", INK, a);
    sui_text_c(g, &g_sui_font_small, (int)cx, (int)(350 + dy), "Let's get me set up. It only takes a couple of minutes.", INK_MUTED, a);
    float be = sset_ease_back(clamp01((s->wiz_t - 0.35f) / 0.5f)) * e;
    float bw = 240 * (0.6f + 0.4f * be), bh = 58;
    sset_pill_button(g, cx - bw / 2, 374 + dy, bw, bh, "Get started", (sui_icon_t)-1, true, s->press == B_START, (int)(255 * clamp01(be)), TEAL);
    sui_text_c(g, &g_sui_font_label, (int)cx, (int)(462 + dy), "Everything happens right here on my screen.", INK_MUTED, (int)(a * 0.9f));
}

void sset_wiz_lang(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    float ce = ease_out(s->wiz_t / 0.4f) * e;
    float dx = (1 - ce) * 40 * s->wiz_dir;
    int a = (int)(255 * ce);
    float x = 160 + dx, w = 480;
    sset_card(g, x, CD_Y + 12, w, 300, ce);
    for (int i = 0; i < sui_lang_count(); i++) {
        float y = CD_Y + 32 + i * 66;
        bool sel = m->cfg.lang == i, pr = s->press == B_RROW + i;
        if (sel || pr) sui_rrect(g, x + 14, y, w - 28, 58, 18, pr ? 0xFFFFFF : SEAFOAM, (int)(a * 0.6f));
        sui_circle(g, x + 50, y + 29, 18, 0xFFFFFF, (int)(a * 0.7f));
        sui_icon(g, SUI_IC_GLOBE, x + 50, y + 29, 22, TEAL, a);
        sui_text(g, &g_sui_font_body, (int)(x + 82), (int)(y + 38), k_lang[i].name, INK, a, 300);
        if (sel) sui_icon(g, SUI_IC_CHECK, x + w - 46, y + 29, 22, TEAL, a);
    }
    sui_text_c(g, &g_sui_font_small, (int)(x + w / 2), (int)(CD_Y + 270), "More languages are on the way.", INK_MUTED, a);
}

static void tz_list(sui_gfx_t *g, const sui_mgr_t *m, float x, float y, float w, int vis, float rh, float e)
{
    const sui_set_t *s = &m->set;
    int a = (int)(255 * e);
    int n = sui_tz_count();
    sui_gfx_t gc = *g;
    sui_gfx_clip(&gc, (int)x, (int)y - 2, (int)(x + w), (int)(y + vis * rh + 2));
    float so = s->sec_scroll_t < 0.3f ? (1.f - ease_out(s->sec_scroll_t / 0.3f)) * 36.f * s->sec_scroll_dir : 0.f;
    sui_set_t fake = *s;
    fake.sub = SUI_SUB_TZ;
    for (int i = 0; i < vis && s->sec_scroll + i < n; i++) {
        int zi = s->sec_scroll + i;
        row_t r;
        memset(&r, 0, sizeof(r));
        r.k = R_PICK; r.id = RID_TZ0 + zi; r.label = k_tz[zi].label; r.on = !strcmp(m->cfg.tz, k_tz[zi].id);
        sset_draw_row(&gc, &fake, &r, zi, x, y + i * rh + so, w, rh, a);
        if (i < vis - 1 && zi + 1 < n) sui_fill(&gc, (int)x + 24, (int)(y + (i + 1) * rh - 1 + so), (int)w - 48, 1, 0xFFFFFF, (int)(150 * e));
    }
    sset_scroll_bar(g, x + w - 10, y + 4, vis * rh - 8, s->sec_scroll, vis, n, a);
}

void sset_wiz_time(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    float ce = ease_out(s->wiz_t / 0.4f) * e;
    float dx = (1 - ce) * 40 * s->wiz_dir;
    int a = (int)(255 * ce);
    sset_card(g, ST_X + dx, ST_Y, ST_W, ST_H, ce);
    sui_text(g, &g_sui_font_label, (int)(ST_X + 24 + dx), ST_Y + 44, "IT'S NOW", INK_MUTED, a, 0);
    char t[16];
    if (m->time_valid) sset_fmt_hm(t, sizeof(t), m->minute, m->cfg.h24);
    else snprintf(t, sizeof(t), "--:--");
    char *sp = strchr(t, ' ');
    if (sp) *sp = 0;
    if (m->time_valid) sui_text(g, &g_sui_font_huge, (int)(ST_X + 20 + dx), ST_Y + 132, t, INK, a, ST_W - 40);
    else sui_text(g, &g_sui_font_title, (int)(ST_X + 24 + dx), ST_Y + 120, "--:--", INK_MUTED, a, ST_W - 40);
    if (sp) sui_text(g, &g_sui_font_body, (int)(ST_X + 24 + dx), ST_Y + 166, sp + 1, INK, a, 80);
    int z = sui_tz_find(m->cfg.tz);
    sui_text(g, &g_sui_font_small, (int)(ST_X + 24 + dx), ST_Y + 206, z >= 0 ? k_tz[z].label : "Custom", INK, a, ST_W - 48);
    sui_text(g, &g_sui_font_label, (int)(ST_X + 24 + dx), ST_Y + 232,
             m->time_valid ? "Set from the internet" : "Waiting for the internet\xE2\x80\xA6", INK_MUTED, a, ST_W - 48);
    const char *o[2] = {"12-hour", "24-hour"};
    for (int i = 0; i < 2; i++) {
        bool sel = (i == 1) == m->cfg.h24;
        float bx = ST_X + 20 + i * 134 + dx, by = ST_Y + ST_H - 70;
        if (sel) sui_rrect(g, bx, by, 126, 48, 24, INK, a);
        else { sui_rrect(g, bx, by, 126, 48, 24, 0xFFFFFF, (int)(a * 0.55f)); sui_rrect_stroke(g, bx, by, 126, 48, 24, 1.5f, 0xFFFFFF, a); }
        sui_text_c(g, &g_sui_font_small, (int)(bx + 63), (int)(by + 31), o[i], sel ? 0xFFFFFF : INK, a);
    }
    sset_card(g, WT_LIST_X + dx, LS_Y, WT_LIST_W, LS_H, ce);
    tz_list(g, m, WT_LIST_X + dx, LS_Y + 16, WT_LIST_W, 5, WT_ROWH, ce);
}

void sset_wiz_ha(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    const sui_wifi_t *w = m->wifi;
    float ce = ease_out(s->wiz_t / 0.4f) * e;
    float dx = (1 - ce) * 40 * s->wiz_dir;
    int a = (int)(255 * ce);
    bool paired = w && w->ha_paired, conn = w && w->connected;
    sset_card(g, ST_X + dx, ST_Y, ST_W, ST_H, ce);
    float bx = WH_BADGE_X + dx, by = WH_BADGE_Y;
    if (paired) {
        float pe = sset_ease_back(clamp01(s->ha_t / 0.45f));
        sui_circle(g, bx, by, 54 * pe, GOOD, a);
        sui_icon(g, SUI_IC_CHECK, bx, by, 54 * pe, 0xFFFFFF, a);
    } else {
        sui_circle(g, bx, by, 54, 0xFFFFFF, (int)(a * 0.7f));
        sui_icon(g, SUI_IC_HOME, bx, by, 50, TEAL, a);              // the spinner ring is the live layer
    }
    sui_text_c(g, &g_sui_font_body, (int)bx, ST_Y + 196, paired ? "Paired!" : (conn ? "Waiting for" : "Orvo is offline"), INK, a);
    if (!paired && conn) sui_text_c(g, &g_sui_font_body, (int)bx, ST_Y + 228, "Home Assistant\xE2\x80\xA6", INK, a);
    sset_para(g, &g_sui_font_label, ST_X + 26 + dx, ST_Y + 270, ST_W - 52, 21,
         paired ? "Home Assistant is talking to Orvo." :
         (conn ? "I'll move on by myself as soon as it connects." : "Go back a step to join Wi-Fi first."), INK_MUTED, a);
    float x = LS_X + dx, y = LS_Y;
    sset_card(g, x, y, LS_W, LS_H, ce);
    static const char *st[3] = {"In Home Assistant open Settings > Devices & services.",
                                "Orvo shows up under Discovered: tap Configure. Not there? Add integration > Wyoming Protocol.",
                                "Type in this host and port, then Submit."};
    float ty = y + 40;
    for (int i = 0; i < 3; i++) {
        char num[4];
        snprintf(num, sizeof(num), "%d", i + 1);
        sui_circle(g, x + 36, ty - 7, 14, TEAL, a);
        sui_text_c(g, &g_sui_font_label, (int)(x + 36), (int)(ty - 1), num, 0xFFFFFF, a);
        ty = sset_para(g, &g_sui_font_small, x + 62, ty, LS_W - 86, 25, st[i], INK, a) + 8;
    }
    char host[24], port[12];
    snprintf(host, sizeof(host), "%s", conn ? w->ip : "\xE2\x80\x94");
    snprintf(port, sizeof(port), "%d", w && w->port ? w->port : 10700);
    float py = y + LS_H - 124, hw = 250, pw = LS_W - 48 - hw - 12;
    sui_rrect(g, x + 24, py, hw, 66, 20, 0xFFFFFF, (int)(a * 0.85f));
    sui_text(g, &g_sui_font_label, (int)(x + 40), (int)(py + 24), "HOST", INK_MUTED, a, 0);
    sui_text(g, &g_sui_font_body, (int)(x + 40), (int)(py + 54), host, INK, a, (int)hw - 30);
    sui_rrect(g, x + 24 + hw + 12, py, pw, 66, 20, 0xFFFFFF, (int)(a * 0.85f));
    sui_text(g, &g_sui_font_label, (int)(x + 40 + hw + 12), (int)(py + 24), "PORT", INK_MUTED, a, 0);
    sui_text(g, &g_sui_font_body, (int)(x + 40 + hw + 12), (int)(py + 54), port, INK, a, (int)pw - 30);
    char nm[64];
    snprintf(nm, sizeof(nm), "Or use the name  %s", w && w->host[0] ? w->host : "orvo.local");
    sui_text(g, &g_sui_font_label, (int)(x + 26), (int)(y + LS_H - 26), nm, INK_MUTED, a, LS_W - 50);
}

void sset_wiz_privacy(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    float ce = ease_out(s->wiz_t / 0.4f) * e;
    float dx = (1 - ce) * 40 * s->wiz_dir;
    sset_card(g, CD_X + dx, CD_Y, CD_W, CD_H, ce);
    sset_privacy_body(g, CD_X + 30 + dx, CD_Y + 52, CD_W - 60, (int)(255 * ce));
}

void sset_wiz_done(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    float ce = ease_out(s->wiz_t / 0.5f) * e;
    int a = (int)(255 * ce);
    float cx = SUI_W / 2.f;
    float pe = sset_ease_back(clamp01(s->wiz_t / 0.55f));
    sui_glow(g, cx, 100, 110 * pe, SEAFOAM, a / 2);
    sui_circle(g, cx, 100, 52 * pe, GOOD, a);
    sui_icon(g, SUI_IC_CHECK, cx, 100, 54 * pe, 0xFFFFFF, a);
    sui_text_c(g, &g_sui_font_title, (int)cx, 200, "You're all set!", INK, a);
    sset_card(g, 130, 222, 540, 164, ce);
    static const struct { sui_icon_t ic; const char *t; } tip[3] = {
        {SUI_IC_FACE, "Swipe left and right to move between screens."},
        {SUI_IC_GEAR, "Settings is the last screen on the right."},
        {SUI_IC_SPARK, "Press and hold anywhere for the quick menu."},
    };
    for (int i = 0; i < 3; i++) {
        float y = 266 + i * 44;
        float te = ease_out(clamp01((s->wiz_t - 0.3f - i * 0.12f) / 0.4f)) * e;
        int ta = (int)(255 * te);
        sui_icon(g, tip[i].ic, 172, y - 7 + (1 - te) * 10, 24, TEAL, ta);
        sui_text(g, &g_sui_font_small, 200, (int)(y + (1 - te) * 10), tip[i].t, INK, ta, 450);
    }
    sset_pill_button(g, cx - 140, 402, 280, 58, "Start using Orvo", (sui_icon_t)-1, true, s->press == B_START, a, TEAL);
}

void sset_wiz_go(sui_mgr_t *m, int step)
{
    sui_set_t *s = &m->set;
    if (step < 0) step = 0;
    if (step >= SUI_WIZ_COUNT) step = SUI_WIZ_COUNT - 1;
    s->wiz_dir = step >= s->wiz ? 1 : -1;
    s->wiz = step;
    s->wiz_t = 0.f;
    s->ha_t = 0.f;
    s->page = SUI_SET_HOME;
    s->sec_scroll = 0;
    if (step == SUI_WIZ_WIFI) { s->req |= SUI_WIFI_REQ_SCAN; s->scan_age = 0.f; s->page_t = 0.f; s->scroll = 0; }
    if (step == SUI_WIZ_TIME) {
        int z = sui_tz_find(m->cfg.tz), n = sui_tz_count();
        if (z >= 5) s->sec_scroll = z - 2 > n - 5 ? n - 5 : z - 2;
    }
    m->chime = step == SUI_WIZ_DONE ? SUI_CHIME_OK : SUI_CHIME_MODE;
    touch(s);
}

static void wiz_next(sui_mgr_t *m)
{
    sui_set_t *s = &m->set;
    if (s->wiz == SUI_WIZ_DONE) {
        s->required = false;
        s->req |= SUI_WIFI_REQ_SETUP_DONE | SUI_WIFI_REQ_CFG;
        s->sec = SUI_SEC_WIFI;
        s->sub = SUI_SUB_NONE;
        sui_mgr_clear(m, "setup finished");
        m->chime = SUI_CHIME_OK;
        touch(s);
        return;
    }
    sset_wiz_go(m, s->wiz + 1);
}

bool sset_wiz_gesture(sui_mgr_t *m, const sui_gesture_t *g)
{
    sui_set_t *s = &m->set;
    float x = g->x, y = g->y;
    bool tap = g->kind == SUI_G_TAP;
    // the Wi-Fi keyboard / join / pairing sheets own the screen
    if (s->wiz == SUI_WIZ_WIFI && s->page != SUI_SET_HOME) { sset_wifi_gesture(m, g); return true; }
    if (s->wiz == SUI_WIZ_WELCOME || s->wiz == SUI_WIZ_DONE) {
        float by = s->wiz == SUI_WIZ_WELCOME ? 366 : 394;
        if (g->kind == SUI_G_SWIPE_L || (tap && in_rect(x, y, 240, by, 320, 74))) { press(s, B_START); wiz_next(m); }
        else if (g->kind == SUI_G_SWIPE_R && s->wiz == SUI_WIZ_DONE) sset_wiz_go(m, s->wiz - 1);
        return true;
    }
    if (tap && in_rect(x, y, WBACK_X - 4, WB_Y - 8, WBACK_W + 8, WB_H + 16)) { press(s, B_WBACK); sset_wiz_go(m, s->wiz - 1); return true; }
    if (tap && in_rect(x, y, WNEXT_X - 4, WB_Y - 8, WNEXT_W + 8, WB_H + 16)) { press(s, B_WNEXT); wiz_next(m); return true; }
    if (g->kind == SUI_G_SWIPE_R) { sset_wiz_go(m, s->wiz - 1); return true; }
    if (g->kind == SUI_G_SWIPE_L) { wiz_next(m); return true; }
    switch (s->wiz) {
    case SUI_WIZ_LANG:
        if (tap) for (int i = 0; i < sui_lang_count(); i++)
            if (in_rect(x, y, 174, CD_Y + 32 + i * 66, 452, 58)) { press(s, B_RROW + i); m->cfg.lang = (uint8_t)i; sset_cfg_changed(m); }
        return true;
    case SUI_WIZ_WIFI:
        if (tap && in_circle(x, y, CLOSE_CX, CLOSE_CY, 34)) return true;   // (no close button during setup)
        sset_wifi_gesture(m, g);
        return true;
    case SUI_WIZ_TIME:
        if (g->kind == SUI_G_SWIPE_U || g->kind == SUI_G_SWIPE_D) {
            sset_scroll_by(s, sui_tz_count(), 5, g->kind == SUI_G_SWIPE_U ? 1 : -1);
            m->chime = SUI_CHIME_TAP;
            return true;
        }
        if (!tap) return true;
        for (int i = 0; i < 2; i++)
            if (in_rect(x, y, ST_X + 20 + i * 134, ST_Y + ST_H - 76, 126, 60)) { m->cfg.h24 = i == 1; sset_cfg_changed(m); return true; }
        if (in_rect(x, y, WT_LIST_X, LS_Y + 16, WT_LIST_W, 5 * WT_ROWH)) {
            int zi = s->sec_scroll + (int)((y - LS_Y - 16) / WT_ROWH);
            if (zi >= 0 && zi < sui_tz_count()) {
                snprintf(m->cfg.tz, sizeof(m->cfg.tz), "%s", k_tz[zi].id);
                press(s, B_RROW + zi);
                sset_cfg_changed(m);
            }
        }
        return true;
    default: return true;
    }
}
