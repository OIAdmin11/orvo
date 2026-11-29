// sui_mode.c -- which screen Orvo shows, and why.
//
// Priority (highest first):
//   1. a voice conversation (wake word .. reply played)        -> Orvo's face, always
//   2. a manual choice (touch, voice command, remote/routine)  -> until the next schedule boundary,
//      the calendar's timeout (unless pinned) or its "for" time. Music starting counts as a choice
//      ("auto Now Playing"): it lasts until the music stops, a schedule boundary or a swipe away
//   3. the on-device schedule (first matching rule)            -> calendar / photos / face / music
//   4. idle slideshow (no one has used Orvo for idle_s)        -> photos
//   5. Orvo's face
#include "screen_ui.h"
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <strings.h>

static const char *k_mode_names[SUI_MODE_COUNT] = {"face", "photos", "calendar", "music"};
static const char *k_mode_labels[SUI_MODE_COUNT] = {"Orvo", "Photos", "Calendar", "Now Playing"};

const char *sui_mode_name(sui_mode_t m) { return m >= 0 && m < SUI_MODE_COUNT ? k_mode_names[m] : "face"; }
const char *sui_mode_label(sui_mode_t m) { return m >= 0 && m < SUI_MODE_COUNT ? k_mode_labels[m] : "Orvo"; }

bool sui_mode_parse(const char *s, sui_mode_t *out)
{
    if (!s) return false;
    static const struct { const char *n; sui_mode_t m; } k[] = {
        {"face", SUI_MODE_FACE}, {"orvo", SUI_MODE_FACE}, {"home", SUI_MODE_FACE}, {"idle", SUI_MODE_FACE},
        {"photos", SUI_MODE_PHOTOS}, {"photo", SUI_MODE_PHOTOS}, {"slideshow", SUI_MODE_PHOTOS}, {"pictures", SUI_MODE_PHOTOS},
        {"calendar", SUI_MODE_CALENDAR}, {"agenda", SUI_MODE_CALENDAR}, {"schedule", SUI_MODE_CALENDAR},
        {"music", SUI_MODE_MUSIC}, {"nowplaying", SUI_MODE_MUSIC}, {"now-playing", SUI_MODE_MUSIC},
        {"now_playing", SUI_MODE_MUSIC}, {"player", SUI_MODE_MUSIC}, {"audiobook", SUI_MODE_MUSIC}, {"book", SUI_MODE_MUSIC},
    };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (!strcasecmp(s, k[i].n)) { *out = k[i].m; return true; }
    if (s[0] >= '0' && s[0] <= '3' && !s[1]) { *out = (sui_mode_t)(s[0] - '0'); return true; }
    return false;
}

const char *sui_src_name(sui_src_t s)
{
    static const char *n[] = {"none", "touch", "voice", "remote", "schedule", "idle", "music"};
    return s >= 0 && s <= SUI_SRC_MUSIC ? n[s] : "none";
}

void sui_cfg_defaults(sui_cfg_t *c)
{
    memset(c, 0, sizeof(*c));
    c->idle_photos = true;
    c->idle_s = 300;            // 5 minutes
    c->photo_s = 12;
    c->shuffle = true;
    c->kenburns = true;
    c->photo_clock = true;
    c->cal_timeout_s = 60;
    c->cal_days = 3;
    c->h24 = false;
    c->sounds = true;
    c->voice_local = true;
    c->schedule_on = true;
    c->brightness = 80;
    c->music_auto = true;
    c->music_linger_s = 120;
    c->n_rules = 0;
}

/* ---------------------------------------------------------------- schedule */
static bool rule_hits(const sui_rule_t *r, int wday, int minute)
{
    if (!r->on) return false;
    int s = r->start_min, e = r->end_min;
    if (s == e) return (r->days >> wday) & 1;                         // all day
    if (s < e) return ((r->days >> wday) & 1) && minute >= s && minute < e;
    // crosses midnight: the part after midnight belongs to the previous day's rule
    if (minute >= s) return (r->days >> wday) & 1;
    int prev = (wday + 6) % 7;
    return ((r->days >> prev) & 1) && minute < e;
}

int sui_sched_active(const sui_cfg_t *c, int wday, int minute)
{
    if (!c->schedule_on) return -1;
    for (int i = 0; i < c->n_rules && i < SUI_MAX_RULES; i++)
        if (rule_hits(&c->rules[i], wday, minute)) return i;
    return -1;
}

int sui_sched_next_change(const sui_cfg_t *c, int wday, int minute)
{
    int now = sui_sched_active(c, wday, minute);
    for (int step = 1; step <= 7 * 24 * 60; step++) {
        int m = minute + step;
        int wd = (wday + m / 1440) % 7;
        if (sui_sched_active(c, wd, m % 1440) != now) return step;
    }
    return -1;
}

/* ---------------------------------------------------------------- gestures */
#define SWIPE_MIN 70.f        // px
#define TAP_MAX_MOVE 18.f
#define LONG_S 0.65f

const char *sui_gesture_name(sui_gkind_t k)
{
    static const char *n[] = {"none", "tap", "long-press", "swipe-left", "swipe-right", "swipe-up", "swipe-down"};
    return k >= 0 && k <= SUI_G_SWIPE_D ? n[k] : "?";
}

sui_gesture_t sui_touch_feed(sui_touch_t *t, bool pressed, float x, float y, float now)
{
    sui_gesture_t g = {SUI_G_NONE, x, y};
    if (pressed && !t->down) {
        t->down = true; t->long_fired = false; t->moved = false;
        t->x0 = t->x = x; t->y0 = t->y = y; t->t0 = t->t = now;
        return g;
    }
    if (pressed && t->down) {
        t->x = x; t->y = y; t->t = now;
        float dx = x - t->x0, dy = y - t->y0;
        if (dx * dx + dy * dy > TAP_MAX_MOVE * TAP_MAX_MOVE) t->moved = true;
        if (!t->moved && !t->long_fired && now - t->t0 >= LONG_S) {
            t->long_fired = true;
            g.kind = SUI_G_LONG; g.x = t->x0; g.y = t->y0;
        }
        return g;
    }
    if (!pressed && t->down) {
        t->down = false;
        g.x = t->x0; g.y = t->y0;
        if (t->long_fired) return g;
        float dx = t->x - t->x0, dy = t->y - t->y0, dt = t->t - t->t0;
        if (fabsf(dx) >= SWIPE_MIN && fabsf(dx) > fabsf(dy) * 1.3f && dt < 1.2f) g.kind = dx < 0 ? SUI_G_SWIPE_L : SUI_G_SWIPE_R;
        else if (fabsf(dy) >= SWIPE_MIN && fabsf(dy) > fabsf(dx) * 1.3f && dt < 1.2f) g.kind = dy < 0 ? SUI_G_SWIPE_U : SUI_G_SWIPE_D;
        else if (!t->moved) g.kind = SUI_G_TAP;
    }
    return g;
}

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
    if (m->ovr && m->ovr_mode != SUI_MODE_FACE) return m->ovr_mode;
    // a manual "face" beats the schedule (until its next boundary) but not the idle slideshow
    if (!m->ovr && m->rule_active >= 0) {
        sui_mode_t r = (sui_mode_t)m->cfg.rules[m->rule_active].mode;
        if (r == SUI_MODE_PHOTOS && m->photo_count <= 0) return SUI_MODE_FACE;
        // a "music" rule shows Now Playing while something plays, else falls through to idle / face
        if (r != SUI_MODE_MUSIC) return r;
        if (m->mus_session && !m->mus_dismissed) return SUI_MODE_MUSIC;
    }
    if (m->cfg.idle_photos && m->photo_count > 0 && !m->hold && m->idle_s >= m->cfg.idle_s) return SUI_MODE_PHOTOS;
    return SUI_MODE_FACE;
}

// carousel: Photos <- Orvo -> Calendar -> Now Playing (the last one only while music is loaded)
static int carousel_pos(sui_mode_t md)
{
    return md == SUI_MODE_PHOTOS ? 0 : (md == SUI_MODE_FACE ? 1 : (md == SUI_MODE_CALENDAR ? 2 : 3));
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
    m->toast_t = 0.f;
    m->toast_mode = to;
    m->ctrl_t = -1.f;
    m->menu = false;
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
            if (m->ovr && !m->ovr_pinned && m->ovr_mode != SUI_MODE_FACE && m->ovr_mode != SUI_MODE_MUSIC)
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
        bool busy = m->ovr && (m->ovr_pinned || m->ovr_mode == SUI_MODE_MUSIC);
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
        if (real && m->ovr) sui_mgr_clear(m, "schedule boundary");   // manual choices last until here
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
    }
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
    int last = m->mus_active ? 3 : 2;
    if (p < 0 || p > last) { m->chime = SUI_CHIME_TAP; return; }    // end of the carousel: tiny tick
    sui_mode_t to = p == 0 ? SUI_MODE_PHOTOS : (p == 1 ? SUI_MODE_FACE : (p == 2 ? SUI_MODE_CALENDAR : SUI_MODE_MUSIC));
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
    if (g->kind == SUI_G_LONG || g->kind == SUI_G_SWIPE_U) { open_menu(m); return SUI_ACT_NONE; }
    if (m->shown == SUI_MODE_MUSIC && (g->kind == SUI_G_SWIPE_L || g->kind == SUI_G_SWIPE_R || g->kind == SUI_G_SWIPE_D)) {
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
        if (g->kind == SUI_G_TAP) { m->chime = SUI_CHIME_TAP; return SUI_ACT_FACE_POKE; }
        return SUI_ACT_NONE;
    }
}

/* ---------------------------------------------------------------- transcript fallback */
static bool has(const char *t, const char *alts)
{
    char lower[200];
    size_t n = strlen(t);
    if (n >= sizeof(lower)) n = sizeof(lower) - 1;
    for (size_t i = 0; i < n; i++) lower[i] = (char)tolower((unsigned char)t[i]);
    lower[n] = 0;
    const char *p = alts;
    while (*p) {
        const char *bar = strchr(p, '|');
        size_t l = bar ? (size_t)(bar - p) : strlen(p);
        char needle[64];
        if (l >= sizeof(needle)) l = sizeof(needle) - 1;
        memcpy(needle, p, l);
        needle[l] = 0;
        if (l && strstr(lower, needle)) return true;
        if (!bar) break;
        p = bar + 1;
    }
    return false;
}

sui_vc_t sui_voice_command(const char *t)
{
    if (!t || !*t) return SUI_VC_NONE;
    if (has(t, "next photo|next picture|next slide|skip this photo|skip photo")) return SUI_VC_NEXT;
    if (has(t, "previous photo|previous picture|last photo|go back a photo|previous slide")) return SUI_VC_PREV;
    if (has(t, "pause the slide|pause slide|pause the photo|pause photos|hold this photo")) return SUI_VC_PAUSE;
    if (has(t, "resume the slide|resume slide|continue the slide|resume photos|unpause")) return SUI_VC_RESUME;
    if (has(t, "what's playing|what is playing|now playing|show the music|show my music|show the player|"
               "show what's playing|what song is this|show the song|show my book|show the audiobook"))
        return SUI_VC_MUSIC;
    if (has(t, "your face|back to face|stop the slide|stop slide|close the calendar|hide the calendar|"
               "stop the photos|end the slide|exit the slide|close photos")) return SUI_VC_FACE;
    if (has(t, "show my calendar|show the calendar|show me my calendar|open my calendar|open the calendar|"
               "my schedule|my agenda|pull up my calendar|on my calendar|calendar on the screen|show calendar"))
        return SUI_VC_CALENDAR;
    if (has(t, "slideshow|slide show|show my photos|show my pictures|show me my photos|show photos|play my photos|"
               "show the photos|photo frame|picture frame|show me pictures|show me photos"))
        return SUI_VC_PHOTOS;
    return SUI_VC_NONE;
}
