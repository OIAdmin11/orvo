// sui_mgr.c -- the screen-mode manager: requests, transitions, carousel and gesture handling.
#include "sui_mode_priv.h"

/* ---------------------------------------------------------------- manager */
#define TR_DUR 0.55f
#define TR_FAST 0.32f
#define AFTER_REQUEST_S 0.9f    // face shows its "after" expression this long before a requested mode
#define RESUME_S 8.f            // schedule / pinned mode comes back this long after a conversation

void sui_mgr_init(sui_mgr_t *m, const sui_cfg_t *cfg)
{
    memset(m, 0, sizeof(*m));
    m->cfg = *cfg;
    m->rule_active = -1;
    m->shown = m->from = SUI_MODE_FACE;
    m->toast_t = -1.f;
    m->ctrl_t = -1.f;
    m->after_conv_t = 1e6f;
    m->resume_delay = 0.f;
    m->mus_press = -1;
    m->why = "boot";
}

void sui_mgr_set_cfg(sui_mgr_t *m, const sui_cfg_t *cfg)
{
    m->cfg = *cfg;
    m->rule_active = -2;        // re-evaluate the schedule on the next tick (counts as a boundary)
}

void sui_mgr_request(sui_mgr_t *m, sui_mode_t mode, sui_src_t src, bool pin, float for_s)
{
    if (mode < 0 || mode >= SUI_MODE_COUNT) return;
    m->ovr_seq++;
    m->idle_s = 0.f;
    m->menu = false;
    if (mode == SUI_MODE_FACE && !pin && for_s <= 0.f) {
        // "go back to your face": explicit face override (beats the schedule until its next boundary)
        m->ovr = true;
        m->ovr_mode = SUI_MODE_FACE;
        m->ovr_src = src;
        m->ovr_pinned = false;
        m->ovr_left = 0.f;
        m->ovr_shown_t = 0.f;
        m->why = "request face";
        return;
    }
    m->ovr = true;
    m->ovr_mode = mode;
    m->ovr_src = src;
    m->ovr_pinned = pin;
    m->ovr_left = for_s > 0.f ? for_s : 0.f;
    m->ovr_shown_t = 0.f;
    if (mode == SUI_MODE_PHOTOS) m->paused = false;
    if (mode == SUI_MODE_MUSIC) m->mus_dismissed = false;
    m->why = "request";
}

void sui_mgr_clear(sui_mgr_t *m, const char *why)
{
    m->ovr = false;
    m->ovr_pinned = false;
    m->ovr_seq++;
    m->why = why;
}

void sui_mgr_activity(sui_mgr_t *m)
{
    m->idle_s = 0.f;
    m->ovr_shown_t = 0.f;
}

void sui_mgr_set_pin(sui_mgr_t *m, bool pin)
{
    if (!m->ovr && m->shown != SUI_MODE_FACE) {          // pin whatever the schedule / idle put up
        m->ovr = true;
        m->ovr_mode = m->shown;
        m->ovr_src = SUI_SRC_TOUCH;
        m->ovr_left = 0.f;
        m->ovr_seq++;
    }
    if (m->ovr) m->ovr_pinned = pin;
    m->chime = SUI_CHIME_PIN;
}

void sui_mgr_set_time(sui_mgr_t *m, bool valid, int wday, int minute)
{
    m->time_valid = valid;
    m->wday = wday;
    m->minute = minute;
}

sui_mode_t sui_mgr_desired(const sui_mgr_t *m)
{
    if (m->conv) return SUI_MODE_FACE;
    if (m->after_conv_t < m->resume_delay) return SUI_MODE_FACE;
    // setup not finished: the setup wizard (in Settings) is where Orvo starts and stays
    if (m->set.required) return SUI_MODE_SETTINGS;
    if (m->ovr && m->ovr_mode != SUI_MODE_FACE) return m->ovr_mode;
    // a manual "face" beats the schedule (until its next boundary) but not the idle slideshow
    if (!m->ovr && m->rule_active >= 0) {
        sui_mode_t r = (sui_mode_t)m->cfg.rules[m->rule_active].mode;
        if (r == SUI_MODE_SETTINGS) r = SUI_MODE_FACE;          // not a schedule target
        if (r == SUI_MODE_PHOTOS && m->photo_count <= 0) return SUI_MODE_FACE;
        // a "music" rule shows Now Playing while something plays, else falls through to idle / face
        if (r != SUI_MODE_MUSIC) return r;
        if (m->mus_session && !m->mus_dismissed) return SUI_MODE_MUSIC;
    }
    if (m->cfg.idle_photos && m->photo_count > 0 && !m->hold && m->idle_s >= m->cfg.idle_s) return SUI_MODE_PHOTOS;
    return SUI_MODE_FACE;
}

// carousel: Photos <- Orvo -> Calendar -> Now Playing (only while music is loaded) -> Settings
static int carousel_pos(sui_mode_t md)
{
    return md == SUI_MODE_PHOTOS ? 0 : (md == SUI_MODE_FACE ? 1 : (md == SUI_MODE_CALENDAR ? 2 :
           (md == SUI_MODE_MUSIC ? 3 : 4)));
}

void sui_mgr_set_music(sui_mgr_t *m, bool active, bool playing, bool book, int volume)
{
    m->mus_active = active;
    m->mus_playing = active && playing;
    m->mus_book = book;
    m->mus_volume = (uint8_t)(volume < 0 ? 0 : (volume > 100 ? 100 : volume));
}

static void start_tr(sui_mgr_t *m, sui_mode_t to, float dur)
{
    m->from = m->in_tr ? m->shown : m->shown;
    int d = carousel_pos(to) - carousel_pos(m->shown);
    m->tr_dir = d > 0 ? 1 : (d < 0 ? -1 : 0);
    m->shown = to;
    m->in_tr = true;
    m->tr_t = 0.f;
    m->tr_dur = dur;
    // Settings shows its own big title: a "Settings" toast on top of its cards only gets in the way
    m->toast_t = to == SUI_MODE_SETTINGS ? -1.f : 0.f;
    m->toast_mode = to;
    m->ctrl_t = -1.f;
    m->menu = false;
    if (to == SUI_MODE_SETTINGS) sui_set_enter(m);
    if (m->chime == SUI_CHIME_NONE) m->chime = to == SUI_MODE_FACE ? SUI_CHIME_FACE : SUI_CHIME_MODE;
}

void sui_mgr_tick(sui_mgr_t *m, float dt, bool conversation, bool hold, int photo_count)
{
    m->photo_count = photo_count;
    m->hold = hold;
    // ---- voice conversation edges
    if (conversation && !m->conv) {
        m->conv = true;
        m->conv_seq0 = m->ovr_seq;
        m->idle_s = 0.f;
        m->menu = false;
    } else if (!conversation && m->conv) {
        m->conv = false;
        m->after_conv_t = 0.f;
        if (m->ovr_seq != m->conv_seq0) {
            m->resume_delay = AFTER_REQUEST_S;               // "show my calendar" -> after the reply
        } else {
            // the wake word interrupted whatever was up: unpinned photos / calendar end here,
            // pinned ones and the schedule come back after a short pause on the face
            // (Now Playing stays: the music resumes after the reply)
            // (and Settings stays: someone may be halfway through typing a password)
            if (m->ovr && !m->ovr_pinned && m->ovr_mode != SUI_MODE_FACE && m->ovr_mode != SUI_MODE_MUSIC &&
                m->ovr_mode != SUI_MODE_SETTINGS)
                sui_mgr_clear(m, "voice interrupt");
            m->resume_delay = RESUME_S;
        }
    }
    if (!m->conv) m->after_conv_t += dt;
    // ---- music sessions: start = it starts playing; end = stopped / paused for music_linger_s
    if (m->mus_playing) m->mus_quiet_t = 0.f;
    else m->mus_quiet_t += dt;
    if (!m->mus_session && m->mus_playing) {
        m->mus_session = true;
        m->mus_dismissed = false;
        bool busy = m->ovr && (m->ovr_pinned || m->ovr_mode == SUI_MODE_MUSIC || m->ovr_mode == SUI_MODE_SETTINGS);
        if (m->cfg.music_auto && !busy && !m->hold) {
            sui_mgr_request(m, SUI_MODE_MUSIC, SUI_SRC_MUSIC, false, 0.f);   // during a reply: shown right after it
            m->why = "music started";
        }
    } else if (m->mus_session && (!m->mus_active || m->mus_quiet_t > (m->cfg.music_linger_s ? m->cfg.music_linger_s : 120))) {
        m->mus_session = false;
        if (m->ovr && m->ovr_mode == SUI_MODE_MUSIC && !m->ovr_pinned) sui_mgr_clear(m, "music stopped");
    }
    // ---- schedule boundaries
    int r = m->time_valid ? sui_sched_active(&m->cfg, m->wday, m->minute) : -1;
    if (r != m->rule_active) {
        bool real = m->rule_active != -2;
        m->rule_active = r;
        // manual choices last until here (Settings excepted: never pulled away mid-typing)
        if (real && m->ovr && m->ovr_mode != SUI_MODE_SETTINGS) sui_mgr_clear(m, "schedule boundary");
        m->why = "schedule";
    }
    // ---- override timers
    if (m->ovr) {
        if (m->shown == m->ovr_mode && !m->in_tr && !m->conv) m->ovr_shown_t += dt;
        if (m->ovr_left > 0.f) {
            m->ovr_left -= dt;
            if (m->ovr_left <= 0.f) sui_mgr_clear(m, "time up");
        }
        if (m->ovr && m->ovr_mode == SUI_MODE_CALENDAR && !m->ovr_pinned && m->cfg.cal_timeout_s &&
            m->ovr_shown_t > m->cfg.cal_timeout_s) sui_mgr_clear(m, "calendar timeout");
        if (m->ovr && m->ovr_mode == SUI_MODE_PHOTOS && photo_count <= 0 && m->ovr_shown_t > 25.f)
            sui_mgr_clear(m, "no photos");
        if (m->ovr && m->ovr_mode == SUI_MODE_MUSIC && !m->mus_session && !m->ovr_pinned && m->ovr_shown_t > 20.f)
            sui_mgr_clear(m, "nothing playing");
        // Settings closes by itself after a while untouched (longer while typing / joining)
        if (m->ovr && m->ovr_mode == SUI_MODE_SETTINGS && !m->ovr_pinned && !m->set.required) {
            float lim = m->set.page == SUI_SET_HOME && !m->set.sub ? 90.f : 300.f;
            if (m->ovr_shown_t > lim) sui_mgr_clear(m, "settings timeout");
        }
    }
    if (m->shown == SUI_MODE_SETTINGS || (m->in_tr && m->from == SUI_MODE_SETTINGS)) sui_set_tick(m, dt);
    // ---- idle
    if (m->shown == SUI_MODE_FACE && !m->conv && !hold && !m->menu) m->idle_s += dt;
    // ---- transitions
    if (m->in_tr) {
        m->tr_t += dt;
        if (m->tr_t >= m->tr_dur) m->in_tr = false;
    }
    sui_mode_t want = sui_mgr_desired(m);
    if (want != m->shown && (!m->in_tr || m->tr_t > m->tr_dur * 0.6f))
        start_tr(m, want, (m->conv || want == SUI_MODE_FACE) ? TR_FAST : TR_DUR);
    // ---- overlays
    if (m->toast_t >= 0.f) { m->toast_t += dt; if (m->toast_t > 2.2f) m->toast_t = -1.f; }
    if (m->ctrl_t >= 0.f) { m->ctrl_t += dt; if (m->ctrl_t > 4.5f) m->ctrl_t = -1.f; }
    if (m->menu) { m->menu_t += dt; m->menu_idle += dt; if (m->menu_idle > 7.f) m->menu = false; }
    if (m->mus_press >= 0) { m->mus_press_t += dt; if (m->mus_press_t > 0.35f) m->mus_press = -1; }
}

float sui_mgr_tr_ease(const sui_mgr_t *m)
{
    if (!m->in_tr) return 1.f;
    float t = m->tr_t / m->tr_dur;
    if (t >= 1.f) return 1.f;
    // easeOutBack-lite: quick start, soft settle with a hint of overshoot clipped at 1
    float u = 1.f - t;
    float e = 1.f - u * u * u * (1.f + 1.2f * t);
    return e > 1.f ? 1.f : (e < 0.f ? 0.f : e);
}

uint32_t sui_mgr_take_wifi_req(sui_mgr_t *m)
{
    uint32_t r = m->set.req;
    m->set.req = 0;
    return r;
}

sui_chime_t sui_mgr_take_chime(sui_mgr_t *m)
{
    sui_chime_t c = m->chime;
    m->chime = SUI_CHIME_NONE;
    return c;
}

static void open_menu(sui_mgr_t *m)
{
    m->menu = true;
    m->menu_t = 0.f;
    m->menu_idle = 0.f;
    m->chime = SUI_CHIME_MENU;
}

static void swipe_mode(sui_mgr_t *m, int step)
{
    int p = carousel_pos(m->shown) + step;
    if (p == 3 && !m->mus_active) p += step;                      // Now Playing only while music is loaded
    if (p < 0 || p > 4) { m->chime = SUI_CHIME_TAP; return; }    // end of the carousel: tiny tick
    sui_mode_t to = p == 0 ? SUI_MODE_PHOTOS : (p == 1 ? SUI_MODE_FACE : (p == 2 ? SUI_MODE_CALENDAR :
                    (p == 3 ? SUI_MODE_MUSIC : SUI_MODE_SETTINGS)));
    sui_mgr_request(m, to, SUI_SRC_TOUCH, false, 0.f);
}

sui_action_t sui_mgr_gesture(sui_mgr_t *m, const sui_gesture_t *g)
{
    if (!g || g->kind == SUI_G_NONE) return SUI_ACT_NONE;
    sui_mgr_activity(m);
    if (m->menu) {
        m->menu_idle = 0.f;
        if (g->kind != SUI_G_TAP) { if (g->kind == SUI_G_SWIPE_D) m->menu = false; return SUI_ACT_NONE; }
        sui_menu_item_t it = sui_menu_hit(g->x, g->y);
        if ((int)it == 99) return SUI_ACT_NONE;              // inside the sheet, not on an item
        switch (it) {
        case SUI_MENU_FACE: sui_mgr_request(m, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0.f); return SUI_ACT_NONE;
        case SUI_MENU_PHOTOS: sui_mgr_request(m, SUI_MODE_PHOTOS, SUI_SRC_TOUCH, false, 0.f); return SUI_ACT_NONE;
        case SUI_MENU_CAL: sui_mgr_request(m, SUI_MODE_CALENDAR, SUI_SRC_TOUCH, false, 0.f); return SUI_ACT_NONE;
        case SUI_MENU_MUSIC: sui_mgr_request(m, SUI_MODE_MUSIC, SUI_SRC_TOUCH, false, 0.f); return SUI_ACT_NONE;
        case SUI_MENU_SETTINGS: sui_mgr_request(m, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0.f); return SUI_ACT_NONE;
        case SUI_MENU_PIN:
            if (m->shown == SUI_MODE_FACE) { m->chime = SUI_CHIME_TAP; return SUI_ACT_NONE; }
            sui_mgr_set_pin(m, !(m->ovr && m->ovr_pinned));
            return SUI_ACT_TOGGLE_PIN;
        case SUI_MENU_IDLE:
            m->cfg.idle_photos = !m->cfg.idle_photos;
            m->chime = SUI_CHIME_TAP;
            return SUI_ACT_TOGGLE_IDLE;
        default: m->menu = false; m->chime = SUI_CHIME_TAP; return SUI_ACT_NONE;
        }
    }
    if (m->shown == SUI_MODE_SETTINGS) {
        // the page uses taps, long presses (keys) and vertical swipes (list); right swipes go back
        if (sui_set_gesture(m, g)) return SUI_ACT_NONE;
        if (g->kind == SUI_G_SWIPE_R) { swipe_mode(m, -1); return SUI_ACT_NONE; }
        if (g->kind == SUI_G_SWIPE_L) { m->chime = SUI_CHIME_TAP; return SUI_ACT_NONE; }   // end of the carousel
        return SUI_ACT_NONE;
    }
    if (g->kind == SUI_G_LONG || g->kind == SUI_G_SWIPE_U) { open_menu(m); return SUI_ACT_NONE; }
    if (m->shown == SUI_MODE_MUSIC && g->kind == SUI_G_SWIPE_L) {   // Settings is one more to the right
        sui_mgr_request(m, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0.f);
        return SUI_ACT_NONE;
    }
    if (m->shown == SUI_MODE_MUSIC && (g->kind == SUI_G_SWIPE_R || g->kind == SUI_G_SWIPE_D)) {
        // swipe Now Playing away: back to whatever the schedule / idle rules show; the music keeps
        // playing and Now Playing stays one swipe left of the calendar (or in the menu)
        m->mus_dismissed = true;
        if (m->ovr) sui_mgr_clear(m, "music swiped away");
        m->chime = SUI_CHIME_MODE;
        return SUI_ACT_NONE;
    }
    if (g->kind == SUI_G_SWIPE_D) {
        if (m->shown != SUI_MODE_FACE) sui_mgr_request(m, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0.f);
        return SUI_ACT_NONE;
    }
    switch (m->shown) {
    case SUI_MODE_PHOTOS:
        if (g->kind == SUI_G_SWIPE_L) { m->chime = SUI_CHIME_PHOTO; return SUI_ACT_NEXT_PHOTO; }
        if (g->kind == SUI_G_SWIPE_R) { m->chime = SUI_CHIME_PHOTO; return SUI_ACT_PREV_PHOTO; }
        if (g->kind == SUI_G_TAP) {
            if (m->ctrl_t >= 0.f) {
                int b = sui_controls_hit(g->x, g->y);
                m->ctrl_t = 0.f;
                if (b == 0) { m->chime = SUI_CHIME_PHOTO; return SUI_ACT_PREV_PHOTO; }
                if (b == 1) { m->paused = !m->paused; m->chime = SUI_CHIME_TAP; return SUI_ACT_TOGGLE_PAUSE; }
                if (b == 2) { m->chime = SUI_CHIME_PHOTO; return SUI_ACT_NEXT_PHOTO; }
                if (b == 3) { sui_mgr_request(m, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0.f); return SUI_ACT_NONE; }
                m->ctrl_t = -1.f;                         // tap outside the bar hides it
                return SUI_ACT_NONE;
            }
            if (g->x < SUI_W * 0.22f) { m->chime = SUI_CHIME_PHOTO; return SUI_ACT_PREV_PHOTO; }
            if (g->x > SUI_W * 0.78f) { m->chime = SUI_CHIME_PHOTO; return SUI_ACT_NEXT_PHOTO; }
            m->ctrl_t = 0.f;
            m->chime = SUI_CHIME_TAP;
            if (!m->ovr) {                                   // touched an idle slideshow: it's "theirs" now
                m->ovr = true; m->ovr_mode = SUI_MODE_PHOTOS; m->ovr_src = SUI_SRC_TOUCH; m->ovr_left = 0.f;
                m->ovr_pinned = false; m->ovr_seq++;
            }
        }
        return SUI_ACT_NONE;
    case SUI_MODE_MUSIC:
        if (g->kind == SUI_G_TAP) {
            int vol = m->mus_volume;
            sui_action_t a = sui_music_hit(m->mus_book, m->mus_volume, g->x, g->y, &vol);
            if (a == SUI_ACT_NONE || !m->mus_active) return SUI_ACT_NONE;
            m->mus_press = (int)a;
            m->mus_press_t = 0.f;
            m->act_value = vol;
            if (a == SUI_ACT_MUSIC_VOLUME) m->mus_volume = (uint8_t)vol;
            m->chime = SUI_CHIME_TAP;
            return a;
        }
        return SUI_ACT_NONE;
    case SUI_MODE_CALENDAR:
        if (g->kind == SUI_G_SWIPE_R) { swipe_mode(m, -1); return SUI_ACT_NONE; }
        if (g->kind == SUI_G_SWIPE_L) { swipe_mode(m, +1); return SUI_ACT_NONE; }
        if (g->kind == SUI_G_TAP && sui_cal_pin_hit(g->x, g->y)) {
            sui_mgr_set_pin(m, !(m->ovr && m->ovr_pinned));
            return SUI_ACT_TOGGLE_PIN;
        }
        return SUI_ACT_NONE;
    default:                                                 // face
        if (g->kind == SUI_G_SWIPE_L) { swipe_mode(m, +1); return SUI_ACT_NONE; }
        if (g->kind == SUI_G_SWIPE_R) { swipe_mode(m, -1); return SUI_ACT_NONE; }
        if (g->kind == SUI_G_TAP && sui_quiet_hit(g->x, g->y)) {     // the speaker button: quiet mode on / off
            m->cfg.quiet = !m->cfg.quiet;
            m->chime = m->cfg.quiet ? SUI_CHIME_NONE : SUI_CHIME_TAP;
            return SUI_ACT_TOGGLE_QUIET;
        }
        if (g->kind == SUI_G_TAP) { m->chime = SUI_CHIME_TAP; return SUI_ACT_FACE_POKE; }
        return SUI_ACT_NONE;
    }
}
