// sui_settings.c -- Settings > Wi-Fi on Orvo's touch screen: what Orvo is connected to, the
// networks nearby (tap one to join), an on-screen keyboard for the password, a "joining" card
// that follows the connection live, a forget button, and the Home Assistant pairing sset_card (IP +
// port). This is the only way to set Orvo up (no hotspot / web setup). Light glass on Orvo's
// seafoam backdrop like the other pages. Portable (also drawn by tools/screen_sim).
//
// The device owns the radio: it fills sui_wifi_t and carries out SUI_WIFI_REQ_* requests
// (scan, save + connect, forget); this file only decides and draws.
// (split: Settings entry points: enter / tick / gesture dispatch, view + live layer, cache key.)
#include "sui_settings_priv.h"

#define MASCOT_CX 400
#define MASCOT_CY 150
#define MASCOT_R_X (MASCOT_CX - 170)
#define MASCOT_R_Y 0
#define MASCOT_R_W 340
#define MASCOT_R_H 280

float sset_ease_back(float t)
{
    t = clamp01(t);
    const float c1 = 1.70158f, c3 = c1 + 1.f;
    float u = t - 1.f;
    return 1.f + c3 * u * u * u + c1 * u * u;
}

const uint16_t k_idle_opts[4] = {60, 300, 900, 1800};
EXT_RAM_BSS_ATTR row_t s_rows[ROWS_MAX];   // 11.5 KB: PSRAM, internal RAM is for Wi-Fi DMA

/* ---------------------------------------------------------------- public: enter / tick / gesture */
void sui_set_enter(sui_mgr_t *m)
{
    sui_set_t *s = &m->set;
    bool resume = (s->page != SUI_SET_HOME || s->sub) && m->conv_seq0 == m->ovr_seq && m->after_conv_t < 30.f;
    s->sec_t = 0.f;
    if (s->required) {
        s->wiz_t = 0.f;
        if (s->wiz == SUI_WIZ_WIFI) sset_wifi_enter(m);
        else { s->page = SUI_SET_HOME; s->page_t = 0.f; s->press = B_NONE; touch(s); }
        return;
    }
    if (!resume) { s->sub = SUI_SUB_NONE; s->sec_scroll = 0; }
    if (s->sec == SUI_SEC_WIFI) sset_wifi_enter(m);
    else { if (!resume) s->page = SUI_SET_HOME; s->page_t = 0.f; s->press = B_NONE; touch(s); }
}

void sui_set_tick(sui_mgr_t *m, float dt)
{
    sui_set_t *s = &m->set;
    const sui_wifi_t *w = m->wifi;
    sset_wifi_tick(m, dt);
    s->sec_t += dt;
    if (s->sec_t > 30.f) s->sec_t = 30.f;
    s->sec_scroll_t += dt;
    if (s->sec_scroll_t > 30.f) s->sec_scroll_t = 30.f;
    if (!s->required) return;
    s->wiz_t += dt;
    if (s->wiz_t > 3600.f) s->wiz_t = 3600.f;
    if (s->wiz == SUI_WIZ_HA && w && w->ha_paired) {
        if (s->ha_t == 0.f) { m->chime = SUI_CHIME_OK; touch(s); }
        s->ha_t += dt;
        if (s->ha_t > 2.6f) sset_wiz_go(m, SUI_WIZ_PRIVACY);         // found: carry on by itself
    } else if (s->ha_t != 0.f) { s->ha_t = 0.f; touch(s); }
}

bool sui_set_gesture(sui_mgr_t *m, const sui_gesture_t *g)
{
    sui_set_t *s = &m->set;
    float x = g->x, y = g->y;
    bool tap = g->kind == SUI_G_TAP;
    if (s->required) return sset_wiz_gesture(m, g);
    if (s->page != SUI_SET_HOME) return sset_wifi_gesture(m, g);     // keyboard / join / forget / pairing sheets
    if (s->sub == SUI_SUB_RESET) {
        if (!tap) return true;
        float bw = (MC_W - 72) / 2.f;
        if (in_rect(x, y, MC_X + 48 + bw, MB_Y, bw, MB_H)) { press(s, B_MB_RIGHT); s->req |= SUI_WIFI_REQ_RESET; m->chime = SUI_CHIME_ERR; return true; }
        sset_sub_go(m, SUI_SUB_NONE);
        m->chime = SUI_CHIME_TAP;
        return true;
    }
    if (tap) {
        for (int i = 0; i < SUI_SEC_COUNT; i++)
            if (in_rect(x, y, TAB_X0 + i * TAB_PITCH - 2, TAB_Y - 10, TAB_PITCH, TAB_H + 20)) {
                press(s, B_TAB + i);
                if (s->sec != i || s->sub) sset_sec_go(m, i);
                m->chime = SUI_CHIME_TAP;
                return true;
            }
        if (in_circle(x, y, CLOSE_CX, CLOSE_CY, 34)) {
            press(s, B_CLOSE);
            sui_mgr_request(m, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0.f);
            return true;
        }
    }
    if (s->sec == SUI_SEC_WIFI) return sset_wifi_gesture(m, g);
    if (s->sub && g->kind == SUI_G_SWIPE_R) { sset_sub_back(m); return true; }   // swipe right = back out of a sub page
    if (g->kind == SUI_G_SWIPE_L || g->kind == SUI_G_SWIPE_R) return false; // the carousel
    if (s->sec == SUI_SEC_RESET) {
        if (tap && in_rect(x, y, SUI_W / 2.f - 136, CD_Y + 260, 272, 68)) { press(s, B_RESET_BTN); sset_sub_go(m, SUI_SUB_RESET); m->chime = SUI_CHIME_TAP; }
        return true;
    }
    return sset_rows_gesture(m, g);
}

/* ---------------------------------------------------------------- public: drawing */
void sui_view_settings(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float enter, float t)
{
    const sui_set_t *s = &m->set;
    float e = ease_out(enter * 1.25f);
    if (s->required) {
        switch (s->wiz) {
        case SUI_WIZ_WELCOME: sset_wiz_welcome(g, m, e); return;
        case SUI_WIZ_DONE: sset_wiz_done(g, m, e); return;
        case SUI_WIZ_WIFI:
            if (s->page != SUI_SET_KB) sset_wiz_header(g, m, e);
            sset_wifi_view(g, m, w, enter, t);
            return;
        default: break;
        }
        sset_wiz_header(g, m, e);
        if (s->wiz == SUI_WIZ_LANG) sset_wiz_lang(g, m, e);
        else if (s->wiz == SUI_WIZ_TIME) sset_wiz_time(g, m, e);
        else if (s->wiz == SUI_WIZ_HA) sset_wiz_ha(g, m, e);
        else if (s->wiz == SUI_WIZ_PRIVACY) sset_wiz_privacy(g, m, e);
        return;
    }
    if (s->sec == SUI_SEC_WIFI) {
        if (s->page != SUI_SET_KB) sset_settings_header(g, m, e);
        sset_wifi_view(g, m, w, enter, t);
        return;
    }
    sset_settings_header(g, m, e);
    if (s->sec == SUI_SEC_RESET) {
        sset_draw_reset(g, m, e);
        if (s->sub == SUI_SUB_RESET) sset_draw_reset_confirm(g, m);
        return;
    }
    sset_draw_rows_card(g, m, w, e);
    if (s->page == SUI_SET_PAIR) sset_draw_pair(g, m, w);
}

int sui_settings_live_rects(const sui_mgr_t *m, const sui_wifi_t *w, int r[4][4])
{
    const sui_set_t *s = &m->set;
    if (s->required) {
        if (s->wiz == SUI_WIZ_WELCOME) { r[0][0] = MASCOT_R_X; r[0][1] = MASCOT_R_Y; r[0][2] = MASCOT_R_W; r[0][3] = MASCOT_R_H; return 1; }
        if (s->wiz == SUI_WIZ_HA) {
            if (w && w->connected && !w->ha_paired && s->wiz_t > 0.45f) {
                r[0][0] = WH_BADGE_X - 68; r[0][1] = WH_BADGE_Y - 68; r[0][2] = 136; r[0][3] = 136; return 1;
            }
            return 0;
        }
        if (s->wiz != SUI_WIZ_WIFI) return 0;
    } else if (s->sec != SUI_SEC_WIFI) return 0;
    return sset_live_rects(m, w, r);
}

bool sui_view_settings_live(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float t)
{
    const sui_set_t *s = &m->set;
    if (s->required) {
        if (s->wiz == SUI_WIZ_WELCOME) {
            float e = ease_out(s->wiz_t / 0.6f);
            sset_mascot(g, MASCOT_CX, MASCOT_CY + (1 - e) * 30, 0.6f + 0.4f * sset_ease_back(clamp01(s->wiz_t / 0.7f)), t, (int)(255 * e));
            return true;
        }
        if (s->wiz == SUI_WIZ_HA) {
            if (w && w->connected && !w->ha_paired && s->wiz_t > 0.45f) {
                float a0 = t * 3.2f;
                sui_arc(g, WH_BADGE_X, WH_BADGE_Y, 62, 4.f, a0, a0 + 1.6f, TEAL, 255);
                sui_arc(g, WH_BADGE_X, WH_BADGE_Y, 62, 4.f, a0 + 3.14f, a0 + 4.0f, TEAL, 120);
                return true;
            }
            return false;
        }
        if (s->wiz != SUI_WIZ_WIFI) return false;
    } else if (s->sec != SUI_SEC_WIFI) return false;
    return sset_wifi_live(g, m, w, t);
}

uint32_t sui_settings_key(const sui_mgr_t *m, const sui_wifi_t *w)
{
    const sui_set_t *s = &m->set;
    const sui_cfg_t *c = &m->cfg;
    uint32_t k = sset_wifi_key(m, w);
    k = k * 31u + (uint32_t)s->sec * 7u + (uint32_t)s->sub * 131u + (uint32_t)s->sec_scroll * 17u;
    if (s->sec_t < 0.7f) k = k * 31u + (uint32_t)(s->sec_t * 60.f) + 3u;
    if (s->sec_scroll_t < 0.35f) k = k * 31u + (uint32_t)(s->sec_scroll_t * 60.f) + 5u;
    if (s->required) {
        k = k * 31u + (uint32_t)s->wiz * 977u + 11u;
        float lim = s->wiz == SUI_WIZ_DONE ? 1.3f : 0.9f;
        if (s->wiz_t < lim) k = k * 31u + (uint32_t)(s->wiz_t * 60.f) + 13u;
        if (s->ha_t > 0.f && s->ha_t < 0.6f) k = k * 31u + (uint32_t)(s->ha_t * 60.f) + 17u;
        k = k * 31u + (s->ha_t > 0.f ? 1u : 0u);
    }
    k = k * 31u + c->volume + c->brightness * 101u + c->idle_s * 7u + (uint32_t)c->n_rules * 1009u;
    k = k * 31u + (c->sounds ? 1u : 0u) + (c->idle_photos ? 2u : 0u) + (c->photo_clock ? 4u : 0u) + (c->schedule_on ? 8u : 0u) +
        (c->mic_off ? 16u : 0u) + (c->wake_on ? 32u : 0u) + (c->privacy ? 64u : 0u) + (c->h24 ? 128u : 0u) + c->lang * 256u +
        c->ramble * 4096u + (c->ramble_quiet ? 32768u : 0u) + (c->quiet ? 1u << 30 : 0u) + c->listen_wait * 10007u +
        c->quiet_start_min * 65536u + c->quiet_end_min * 7919u;
    for (const char *p = c->tz; *p; p++) k = k * 33u + (uint8_t)*p;
    for (int i = 0; i < c->n_rules; i++)
        k = k * 31u + c->rules[i].start_min + c->rules[i].end_min * 3u + c->rules[i].days * 7u + c->rules[i].mode * 11u + (c->rules[i].on ? 13u : 0u);
    k = k * 31u + (m->time_valid ? (uint32_t)m->minute + 1u : 0u);
    return k | 1u;
}
