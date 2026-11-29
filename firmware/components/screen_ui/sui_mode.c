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
// (split: screen-mode names, config defaults, schedules, touch gesture recognition and voice commands.)
#include "sui_mode_priv.h"

/* ---------------------------------------------------------------- gestures */
#define SWIPE_MIN 70.f        // px
#define TAP_MAX_MOVE 18.f
#define LONG_S 0.65f

static const char *k_mode_names[SUI_MODE_COUNT] = {"face", "photos", "calendar", "music", "settings"};
static const char *k_mode_labels[SUI_MODE_COUNT] = {"Orvo", "Photos", "Calendar", "Now Playing", "Settings"};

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
        {"settings", SUI_MODE_SETTINGS}, {"setting", SUI_MODE_SETTINGS}, {"wifi", SUI_MODE_SETTINGS},
        {"wi-fi", SUI_MODE_SETTINGS}, {"network", SUI_MODE_SETTINGS}, {"networks", SUI_MODE_SETTINGS},
    };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (!strcasecmp(s, k[i].n)) { *out = k[i].m; return true; }
    if (s[0] >= '0' && s[0] <= '4' && !s[1]) { *out = (sui_mode_t)(s[0] - '0'); return true; }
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
    c->volume = 70;
    c->wake_on = true;
    c->mic_off = false;
    c->privacy = false;
    snprintf(c->tz, sizeof(c->tz), "America/Chicago");
    c->lang = 0;
    c->ramble = SUI_RAMBLE_SOMETIMES;
    c->ramble_quiet = true;
    c->quiet_start_min = 22 * 60;
    c->quiet_end_min = 8 * 60;
    c->listen_wait = SUI_LISTEN_OFF;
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
    // quiet mode (no voice / chimes / stories): checked first so "be quiet" never reads as anything else
    if (has(t, "unmute|un-mute|quiet mode off|off quiet mode|stop being quiet|you can talk again|you can speak again|end quiet mode"))
        return SUI_VC_UNQUIET;
    if (has(t, "be quiet|quiet mode|mute yourself|go quiet|hush|stay quiet|shush|silent mode|mute orvo"))
        return SUI_VC_QUIET;
    if (has(t, "next photo|next picture|next slide|skip this photo|skip photo")) return SUI_VC_NEXT;
    if (has(t, "previous photo|previous picture|last photo|go back a photo|previous slide")) return SUI_VC_PREV;
    if (has(t, "pause the slide|pause slide|pause the photo|pause photos|hold this photo")) return SUI_VC_PAUSE;
    if (has(t, "resume the slide|resume slide|continue the slide|resume photos|unpause")) return SUI_VC_RESUME;
    if (has(t, "what's playing|what is playing|now playing|show the music|show my music|show the player|"
               "show what's playing|what song is this|show the song|show my book|show the audiobook"))
        return SUI_VC_MUSIC;
    if (has(t, "wi-fi settings|wifi settings|open settings|show settings|show the settings|open the settings|"
               "network settings|change the wi-fi|change the wifi|change wi-fi|change wifi|connect to wi-fi|"
               "connect to wifi|settings page|show me settings|go to settings"))
        return SUI_VC_SETTINGS;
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

/* ---------------------------------------------------------------- Settings > Voice > Time to speak */
static const char *k_listen_name[SUI_LISTEN_COUNT] = { "off", "short", "normal", "patient" };
static const char *k_listen_label[SUI_LISTEN_COUNT] = { "Off", "Short", "Normal", "Patient" };

static int listen_clamp(int v) { return v < 0 ? 0 : (v >= SUI_LISTEN_COUNT ? SUI_LISTEN_OFF : v); }

const char *sui_listen_name(int v) { return k_listen_name[listen_clamp(v)]; }
const char *sui_listen_label(int v) { return k_listen_label[listen_clamp(v)]; }

bool sui_listen_parse(const char *s, uint8_t *out)
{
    if (!s || !out) return false;
    for (int i = 0; i < SUI_LISTEN_COUNT; i++)
        if (!strcasecmp(s, k_listen_name[i]) || !strcasecmp(s, k_listen_label[i])) { *out = (uint8_t)i; return true; }
    return false;
}
