// sui_set_input.c -- touch handling for the Settings rows: taps, sliders, scrolling, sub pages, schedule rules.
#include "sui_settings_priv.h"

/* ---------------------------------------------------------------- state changes */
void sset_sec_go(sui_mgr_t *m, int sec)
{
    sui_set_t *s = &m->set;
    s->sec_t = 0.f;
    s->sec = sec;
    s->sub = SUI_SUB_NONE;
    s->sec_scroll = 0;
    s->page = SUI_SET_HOME;
    s->page_t = 1.f;
    if (sec == SUI_SEC_WIFI) { s->req |= SUI_WIFI_REQ_SCAN; s->scan_age = 0.f; }
    touch(s);
}

void sset_sub_go(sui_mgr_t *m, int sub)
{
    sui_set_t *s = &m->set;
    s->sub = sub;
    s->sec_t = 0.f;
    s->sec_scroll = 0;
    if (sub == SUI_SUB_TZ) {                                     // open at the page holding the current zone
        int z = sui_tz_find(m->cfg.tz);
        if (z >= 10) s->sec_scroll = (z / 10) * 10;
    }
    touch(s);
}

void sset_cfg_changed(sui_mgr_t *m)
{
    m->set.req |= SUI_WIFI_REQ_CFG;
    if (m->chime == SUI_CHIME_NONE) m->chime = SUI_CHIME_TAP;
    touch(&m->set);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void rule_step(sui_rule_t *r, bool from, int d)
{
    int v = (from ? r->start_min : r->end_min) + d;
    v = ((v % 1440) + 1440) % 1440;
    if (from) r->start_min = (uint16_t)v; else r->end_min = (uint16_t)v;
}

static void rule_delete(sui_mgr_t *m, int i)
{
    sui_cfg_t *c = &m->cfg;
    if (i < 0 || i >= c->n_rules) return;
    for (int k = i; k < c->n_rules - 1; k++) c->rules[k] = c->rules[k + 1];
    c->n_rules--;
}

// a tap on row ri at x (row left rx, width rw)
static void row_tap(sui_mgr_t *m, const row_t *r, int ri, float x, float rx, float rw)
{
    sui_set_t *s = &m->set;
    sui_cfg_t *c = &m->cfg;
    float right = rx + rw - 24;
    switch (r->k) {
    case R_TOGGLE:
        if (r->edit && x < right - SW_W - 10) {                 // schedule rule: open the editor
            s->rule = r->id - RID_RULE0;
            press(s, B_RROW + ri);
            sset_sub_go(m, SUI_SUB_RULE);
            m->chime = SUI_CHIME_TAP;
            return;
        }
        if (r->dim) { m->chime = SUI_CHIME_ERR; return; }
        switch (r->id) {
        case RID_SOUNDS: c->sounds = !c->sounds; break;
        case RID_IDLE: c->idle_photos = !c->idle_photos; break;
        case RID_PCLOCK: c->photo_clock = !c->photo_clock; break;
        case RID_SCHED_ON: c->schedule_on = !c->schedule_on; break;
        case RID_MIC: c->mic_off = !c->mic_off; break;
        case RID_WAKE: c->wake_on = !c->wake_on; break;
        case RID_PRIV: c->privacy = !c->privacy; break;
        case RID_H24: c->h24 = !c->h24; break;
        case RID_RAMBLE_QUIET: c->ramble_quiet = !c->ramble_quiet; break;
        case RID_QUIET: c->quiet = !c->quiet; break;
        default:
            if (r->id >= RID_RULE0 && r->id < RID_RULE0 + SUI_MAX_RULES) c->rules[r->id - RID_RULE0].on = !c->rules[r->id - RID_RULE0].on;
            break;
        }
        sset_cfg_changed(m);
        return;
    case R_SLIDER: {
        int v = r->v;
        if (fabsf(x - SL_MINUS) < 30) { v -= r->step; press(s, B_RROW + ri + 50); }
        else if (fabsf(x - SL_PLUS) < 30) { v += r->step; press(s, B_RROW + ri + 60); }
        else if (x >= SL_T0 - 16 && x <= SL_T1 + 16) {
            float f = clamp01((x - SL_T0) / (SL_T1 - SL_T0));
            v = r->lo + (int)(f * (r->hi - r->lo) / r->step + 0.5f) * r->step;
        } else return;
        v = clampi(v, r->lo, r->hi);
        if (r->id == RID_VOLUME) { c->volume = (uint8_t)v; s->req |= SUI_WIFI_REQ_VOL_TEST; }
        if (r->id == RID_BRIGHT) c->brightness = (uint8_t)v;
        sset_cfg_changed(m);
        return;
    }
    case R_SEG: {
        if (r->dim) { m->chime = SUI_CHIME_ERR; return; }
        float xs[5], ws[5];
        sset_seg_geom(r, xs, ws);
        for (int i = 0; i < r->n_opts; i++) if (x >= xs[i] - 3 && x < xs[i] + ws[i] + 3) {
            if (r->id == RID_IDLE_AFTER) c->idle_s = k_idle_opts[i];
            if (r->id == RID_RAMBLE) c->ramble = (uint8_t)i;
            if (r->id == RID_LISTEN) c->listen_wait = (uint8_t)i;
            if (r->id == RID_R_MODE) {
                static const uint8_t md[4] = {SUI_MODE_FACE, SUI_MODE_PHOTOS, SUI_MODE_CALENDAR, SUI_MODE_MUSIC};
                c->rules[s->rule].mode = md[i];
            }
            sset_cfg_changed(m);
            return;
        }
        return;
    }
    case R_STEP: {
        int d = 0;
        if (fabsf(x - STP_MINUS) < 32) { d = -30; press(s, B_RROW + ri + 50); }
        else if (fabsf(x - STP_PLUS) < 32) { d = 30; press(s, B_RROW + ri + 60); }
        if (!d) return;
        rule_step(&c->rules[s->rule], r->id == RID_R_FROM, d);
        sset_cfg_changed(m);
        return;
    }
    case R_DAYS: {
        if (x < DAY_X0 - 4) return;
        int i = (int)((x - DAY_X0 + DAY_GAP / 2) / (DAY_W + DAY_GAP));
        if (i < 0 || i > 6) return;
        c->rules[s->rule].days ^= (uint8_t)(1u << i);
        sset_cfg_changed(m);
        return;
    }
    case R_PICK:
        if (r->id >= RID_TZ0 && r->id < RID_TZ0 + sui_tz_count()) {
            snprintf(c->tz, sizeof(c->tz), "%s", k_tz[r->id - RID_TZ0].id);
            press(s, B_RROW + ri);
            sset_cfg_changed(m);
            sset_sub_go(m, SUI_SUB_NONE);
        }
        return;
    case R_NAV:
        if (r->dim && r->id == RID_RAMBLE_NOW) { m->chime = SUI_CHIME_ERR; return; }   // quiet mode: no story
        press(s, B_RROW + ri);
        m->chime = SUI_CHIME_TAP;
        switch (r->id) {
        case RID_TEST: s->req |= SUI_WIFI_REQ_VOL_TEST; break;
        case RID_RAMBLE_NOW: s->req |= SUI_WIFI_REQ_RAMBLE; break;
        case RID_SCHED_EDIT: sset_sub_go(m, SUI_SUB_SCHED); break;
        case RID_PRIV_INFO: sset_sub_go(m, SUI_SUB_PRIVACY); break;
        case RID_TZ: sset_sub_go(m, SUI_SUB_TZ); break;
        case RID_AB_LIC: sset_sub_go(m, SUI_SUB_LICENSE); break;
        case RID_HA_HOW: sset_go(m, SUI_SET_PAIR); break;
        case RID_RULE_ADD:
            if (c->n_rules < SUI_MAX_RULES) {
                sui_rule_t nr = {.on = true, .days = 0x7F, .start_min = 21 * 60, .end_min = 7 * 60, .mode = SUI_MODE_PHOTOS};
                c->rules[c->n_rules] = nr;
                s->rule = c->n_rules++;
                sset_cfg_changed(m);
                sset_sub_go(m, SUI_SUB_RULE);
            }
            break;
        }
        return;
    default: return;
    }
}

void sset_scroll_by(sui_set_t *s, int n, int vis, int dir)
{
    int max = n > vis ? n - vis : 0;
    if (vis == 10 && max) max = ((n - 1) / 10) * 10;             // two-column pages
    int stepn = vis == 10 ? 10 : (vis > 1 ? vis - 1 : 1);
    int to = clampi(s->sec_scroll + dir * stepn, 0, max);
    if (to != s->sec_scroll) { s->sec_scroll_dir = to > s->sec_scroll ? 1 : -1; s->sec_scroll = to; s->sec_scroll_t = 0.f; touch(s); }
}

void sset_sub_back(sui_mgr_t *m)
{
    sui_set_t *s = &m->set;
    if (s->sub == SUI_SUB_RULE) {
        if (s->rule < m->cfg.n_rules && !(m->cfg.rules[s->rule].days & 0x7F)) { rule_delete(m, s->rule); sset_cfg_changed(m); }
        sset_sub_go(m, SUI_SUB_SCHED);
    } else sset_sub_go(m, SUI_SUB_NONE);
    m->chime = SUI_CHIME_TAP;
}

bool sset_rows_gesture(sui_mgr_t *m, const sui_gesture_t *g)
{
    sui_set_t *s = &m->set;
    const sui_wifi_t *w = m->wifi;
    float x = g->x, y = g->y;
    row_t *rows = s_rows;
    int n = sset_build_rows(m, w, rows, ROWS_MAX);
    int vis = sset_sub_rows_vis(s);
    if (g->kind == SUI_G_SWIPE_U || g->kind == SUI_G_SWIPE_D) {
        sset_scroll_by(s, n, vis, g->kind == SUI_G_SWIPE_U ? 1 : -1);
        m->chime = SUI_CHIME_TAP;
        return true;
    }
    if (g->kind != SUI_G_TAP) return true;
    if (s->sub && in_rect(x, y, CD_X + 8, CD_Y + 4, 130, 60)) { press(s, B_SUBBACK); sset_sub_back(m); return true; }
    if (s->sub == SUI_SUB_RULE && in_rect(x, y, CD_X + CD_W - 140, CD_Y + 4, 130, 60)) {
        press(s, B_SUBDEL);
        rule_delete(m, s->rule);
        sset_cfg_changed(m);
        m->chime = SUI_CHIME_ERR;
        sset_sub_go(m, SUI_SUB_SCHED);
        return true;
    }
    if (s->sub == SUI_SUB_PRIVACY) return true;
    float rh = row_h(s), y0 = rows_y0(s);
    if (y < y0 || !in_rect(x, y, CD_X, CD_Y, CD_W, CD_H)) return true;
    int i;
    float rx = CD_X, rw = CD_W;
    if (s->sub == SUI_SUB_TZ) {
        int col = x >= CD_X + CD_W / 2 ? 1 : 0, rr = (int)((y - y0) / rh);
        if (rr > 4) return true;
        i = col * 5 + rr;
        rx = CD_X + col * (CD_W / 2); rw = CD_W / 2;
    } else i = (int)((y - y0) / rh);
    if (i < 0 || i >= vis) return true;
    int ri = s->sec_scroll + i;
    if (ri >= n) return true;
    row_tap(m, &rows[ri], ri, x, rx, rw);
    return true;
}
