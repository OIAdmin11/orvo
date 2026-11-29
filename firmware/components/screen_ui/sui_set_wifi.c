// sui_set_wifi.c -- Settings > Wi-Fi logic: scan list, join / forget flow, password entry, pairing.
#include "sui_settings_priv.h"

int sset_signal_level(int rssi)
{
    if (rssi == 0) return 0;
    return rssi >= -55 ? 3 : (rssi >= -67 ? 2 : (rssi >= -78 ? 1 : 0));
}
const char *sset_signal_word(int rssi)
{
    static const char *w[4] = {"Weak", "Fair", "Good", "Excellent"};
    return w[sset_signal_level(rssi)];
}

bool sset_pw_ok(const sui_set_t *s)
{
    size_t n = strlen(s->text);
    if (s->field == 1) return n > 0;                       // network name
    return n == 0 ? s->hidden : (n >= 8 && n <= 64);        // empty only for a hidden open network
}
// the Wi-Fi page is on screen (its section, or its step of the setup wizard)
static bool on_wifi(const sui_mgr_t *m)
{
    return m->set.required ? m->set.wiz == SUI_WIZ_WIFI : m->set.sec == SUI_SEC_WIFI;
}

void sset_go(sui_mgr_t *m, sui_set_page_t p)
{
    sui_set_t *s = &m->set;
    s->page = p;
    s->page_t = 0.f;
    s->press = B_NONE;
    touch(s);
}

void sset_wifi_enter(sui_mgr_t *m)
{
    sui_set_t *s = &m->set;
    // back from a voice conversation in the middle of typing / joining: keep the page
    bool resume = s->page != SUI_SET_HOME && m->conv_seq0 == m->ovr_seq && m->after_conv_t < 30.f;
    if (!resume) {
        s->page = SUI_SET_HOME;
        s->scroll = 0;
        s->text[0] = 0;
        s->show_pw = false;
    }
    s->page_t = 0.f;
    s->press = B_NONE;
    s->req |= SUI_WIFI_REQ_SCAN;
    s->scan_age = 0.f;
    touch(s);
}

static void open_kb(sui_mgr_t *m, const char *ssid, bool hidden)
{
    sui_set_t *s = &m->set;
    snprintf(s->kb_ssid, sizeof(s->kb_ssid), "%s", ssid ? ssid : "");
    s->hidden = hidden;
    s->field = hidden ? 1 : 0;
    s->text[0] = 0;
    s->layer = 0;
    s->show_pw = false;
    s->last_key_t = 9.f;
    if (hidden) s->layer = 1;                              // names usually start with a capital
    sset_go(m, SUI_SET_KB);
}

static void join(sui_mgr_t *m, const char *ssid, const char *pass)
{
    sui_set_t *s = &m->set;
    snprintf(s->join_ssid, sizeof(s->join_ssid), "%s", ssid);
    snprintf(s->join_pass, sizeof(s->join_pass), "%s", pass ? pass : "");
    s->join_t = 0.f;
    s->join_state = 0;
    s->join_saw_down = false;
    s->req |= SUI_WIFI_REQ_CONNECT;
    sset_go(m, SUI_SET_JOIN);
    m->chime = SUI_CHIME_TAP;
}

void sset_wifi_tick(sui_mgr_t *m, float dt)
{
    sui_set_t *s = &m->set;
    const sui_wifi_t *w = m->wifi;
    s->page_t += dt;
    s->caret_t += dt;
    s->scroll_t += dt;
    s->scan_age += dt;
    if (s->last_key_t < 5.f) s->last_key_t += dt;
    if (s->press >= 0) { s->press_t += dt; if (s->press_t > 0.3f) { s->press = B_NONE; touch(s); } }
    if (s->page_t > 30.f) s->page_t = 30.f;
    if (s->caret_t > 3600.f) s->caret_t = 0.f;
    // keep the list fresh while it's on screen
    // (not while a saved network is still being joined: a scan interrupts the attempt)
    if (s->page == SUI_SET_HOME && on_wifi(m) && w && w->available && !w->scanning && s->scan_age > 30.f && m->shown == SUI_MODE_SETTINGS &&
        (w->connected || !w->ssid[0])) {
        s->req |= SUI_WIFI_REQ_SCAN;
        s->scan_age = 0.f;
    }
    int rows = list_rows(w);
    int max_scroll = rows > ROWS_VIS ? rows - ROWS_VIS : 0;
    if (s->scroll > max_scroll) { s->scroll = max_scroll; touch(s); }
    if (s->page != SUI_SET_JOIN || !w) return;
    s->join_t += dt;
    bool mine = !strcmp(w->ssid, s->join_ssid);
    if (!w->connected) s->join_saw_down = true;
    if (s->join_state == 0) {
        if (w->connected && mine && (s->join_saw_down || s->join_t > 4.f) && s->join_t > 0.8f) {
            s->join_state = 1; s->join_t = 0.f; m->chime = SUI_CHIME_OK; touch(s);
        } else if (s->join_t > 2.f && mine && !w->connected && (w->reason == 15 || w->reason == 202 || w->reason == 204)) {
            s->join_state = 2; m->chime = SUI_CHIME_ERR; touch(s);
        } else if ((s->join_t > 9.f && w->reason == 201) || s->join_t > 35.f) {
            s->join_state = 3; m->chime = SUI_CHIME_ERR; touch(s);
        }
    } else if (s->join_state == 1) {
        // online: next comes the Home Assistant pairing sset_card (unless it's already paired)
        if (s->join_t > 2.6f) {
            if (s->required) { sset_go(m, SUI_SET_HOME); sset_wiz_go(m, SUI_WIZ_TIME); }   // setup: on to the time zone
            else sset_go(m, w->ha_paired ? SUI_SET_HOME : SUI_SET_PAIR);
        }
    } else if (w->connected && mine) {                      // it got there after all
        s->join_state = 1; s->join_t = 0.f; m->chime = SUI_CHIME_OK; touch(s);
    }
}

static void kb_submit(sui_mgr_t *m)
{
    sui_set_t *s = &m->set;
    if (!sset_pw_ok(s)) { m->chime = SUI_CHIME_ERR; press(s, B_JOIN); return; }
    if (s->field == 1) {                                   // hidden network: name done, now the password
        snprintf(s->kb_ssid, sizeof(s->kb_ssid), "%.32s", s->text);
        s->text[0] = 0;
        s->field = 0;
        s->layer = 0;
        s->last_key_t = 9.f;
        sset_go(m, SUI_SET_KB);
        s->page_t = 1.f;                                   // no slide-in again
        m->chime = SUI_CHIME_TAP;
        return;
    }
    join(m, s->kb_ssid, s->text);
}

bool sset_wifi_gesture(sui_mgr_t *m, const sui_gesture_t *g)
{
    sui_set_t *s = &m->set;
    const sui_wifi_t *w = m->wifi;
    float x = g->x, y = g->y;
    bool tap = g->kind == SUI_G_TAP;
    switch (s->page) {
    case SUI_SET_KB: {
        if (g->kind != SUI_G_TAP && g->kind != SUI_G_LONG) return true;   // no swiping away mid-typing
        if (in_rect(x, y, CANCEL_X, CANCEL_Y, CANCEL_W, CANCEL_H) && tap) {
            sset_go(m, SUI_SET_HOME); m->chime = SUI_CHIME_TAP; return true;
        }
        if (in_rect(x, y, JOIN_X, FLD_Y, JOIN_W, FLD_H) && tap) { press(s, B_JOIN); kb_submit(m); return true; }
        if (in_circle(x, y, FLD_X + FLD_W - 34, FLD_Y + FLD_H / 2.f, 30) && s->field == 0 && tap) {
            s->show_pw = !s->show_pw; press(s, B_EYE); m->chime = SUI_CHIME_TAP; return true;
        }
        int k = sset_kb_hit(s->layer, x, y);
        if (k >= 0) {
            key_t_ keys[48];
            sset_kb_keys(s->layer, keys);
            int code = keys[k].code;
            if (g->kind == SUI_G_LONG && (code == K_SHIFT || code == K_LAYER)) return true;
            press(s, B_KEY + k);
            sset_type_key(m, code, g->kind == SUI_G_LONG);
        }
        return true;
    }
    case SUI_SET_JOIN: {
        if (!tap) return true;
        if (s->join_state == 0 || s->join_state == 1) {       // tap = back to the list (it keeps connecting)
            if (in_rect(x, y, MC_X, MC_Y, MC_W, MC_H)) return true;
            sset_go(m, SUI_SET_HOME); m->chime = SUI_CHIME_TAP; return true;
        }
        float bw = (MC_W - 72) / 2.f;
        if (in_rect(x, y, MC_X + 24, MB_Y, bw, MB_H)) {          // Back
            press(s, B_MB_LEFT); sset_go(m, SUI_SET_HOME); m->chime = SUI_CHIME_TAP; return true;
        }
        if (in_rect(x, y, MC_X + 48 + bw, MB_Y, bw, MB_H)) {     // Try again: retype the password
            bool hidden = s->hidden;
            open_kb(m, s->join_ssid, false);
            s->hidden = hidden;
            snprintf(s->text, sizeof(s->text), "%s", s->join_pass);
            m->chime = SUI_CHIME_TAP;
            return true;
        }
        return true;
    }
    case SUI_SET_PAIR: {
        if (!tap) return true;
        if (in_rect(x, y, MC_X + 24, MB_Y, MC_W - 48, MB_H) || !in_rect(x, y, MC_X, MC_Y, MC_W, MC_H)) {
            press(s, B_MB_RIGHT); sset_go(m, SUI_SET_HOME); m->chime = SUI_CHIME_TAP;
        }
        return true;
    }
    case SUI_SET_FORGET: {
        if (!tap) return true;
        float bw = (MC_W - 72) / 2.f;
        if (in_rect(x, y, MC_X + 48 + bw, MB_Y, bw, MB_H)) {
            s->req |= SUI_WIFI_REQ_FORGET;
            sset_go(m, SUI_SET_HOME);
            m->chime = SUI_CHIME_ERR;
            return true;
        }
        sset_go(m, SUI_SET_HOME);                                     // Cancel, or a tap outside
        m->chime = SUI_CHIME_TAP;
        return true;
    }
    default: break;
    }
    // ---- home
    int rows = list_rows(w);
    int max_scroll = rows > ROWS_VIS ? rows - ROWS_VIS : 0;
    if (g->kind == SUI_G_SWIPE_U || g->kind == SUI_G_SWIPE_D) {
        int to = s->scroll + (g->kind == SUI_G_SWIPE_U ? ROWS_VIS - 1 : -(ROWS_VIS - 1));
        if (to < 0) to = 0;
        if (to > max_scroll) to = max_scroll;
        if (to != s->scroll) { s->scroll_dir = to > s->scroll ? 1 : -1; s->scroll = to; s->scroll_t = 0.f; touch(s); }
        m->chime = SUI_CHIME_TAP;
        return true;
    }
    if (g->kind == SUI_G_LONG) return true;
    if (!tap) return false;                                       // left / right swipes: the carousel
    if (in_circle(x, y, CLOSE_CX, CLOSE_CY, 34)) {
        press(s, B_CLOSE);
        sui_mgr_request(m, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0.f);
        return true;
    }
    if (!w || !w->available) return true;
    if (in_circle(x, y, REFRESH_CX, REFRESH_CY, 30)) {
        press(s, B_REFRESH);
        s->req |= SUI_WIFI_REQ_SCAN;
        s->scan_age = 0.f;
        m->chime = SUI_CHIME_TAP;
        return true;
    }
    bool saved = w->ssid[0] != 0;
    if (saved && in_rect(x, y, ST_X + 20, BTN_Y, 124, BTN_H)) {
        press(s, B_FORGET); sset_go(m, SUI_SET_FORGET); m->chime = SUI_CHIME_TAP; return true;
    }
    if (saved && in_rect(x, y, ST_X + 156, BTN_Y, 124, BTN_H)) {
        press(s, B_PAIR); sset_go(m, SUI_SET_PAIR); m->chime = SUI_CHIME_TAP; return true;
    }
    if (in_rect(x, y, LS_X, ROW_Y0, LS_W, ROW_H * ROWS_VIS)) {
        int r = s->scroll + (int)((y - ROW_Y0) / ROW_H);
        if (r < 0 || r >= rows) return true;
        press(s, B_ROW + r);
        if (r == w->n) { open_kb(m, "", true); m->chime = SUI_CHIME_TAP; return true; }
        const sui_net_t *n = &w->nets[r];
        if (!n->secure) join(m, n->ssid, "");
        else { open_kb(m, n->ssid, false); m->chime = SUI_CHIME_TAP; }
        return true;
    }
    return true;
}
