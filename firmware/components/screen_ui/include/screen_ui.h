// screen_ui -- Orvo's screen modes (Face / Photos / Calendar / Now Playing / Settings): portable C,
// no ESP-IDF deps.
//
// The same files build into the firmware (component "screen_ui") and into the desktop
// mockup tool (tools/screen_sim), so the PNGs in docs/screens/ are drawn by the real code.
//
//   sui_gfx.h / sui_gfx.c, sui_gfx_fx.c, sui_text.c, sui_icons.c   drawing on the 800x480 RGB565 canvas
//   sui_fonts.c        generated Nunito glyph atlases (tools/make_ui_fonts.py)
//   sui_media.h        data models: calendar, now playing, slideshow
//   sui_views.c, sui_view_cal.c   calendar view, photo overlays (clock, controls), toast, quick menu
//   sui_mode.c, sui_mgr.c         mode manager: gestures, idle slideshow, voice interrupts, schedule
//   sui_cal.c          calendar model + parser for the JSON the home hub pushes to POST /calendar
//   sui_show.c         slideshow player (cover crop, Ken Burns drift, crossfade)
//   sui_music.c        Now Playing: cover art, track / book, progress, transport + volume
//   sui_settings*.c    Settings: Wi-Fi, display, sound, schedule, language, about
//   sui_compose.c      per-frame composition of the layers above
//
// User-facing strings only ever say "Orvo".
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "sui_gfx.h"     // canvas, fonts, drawing primitives, icons
#include "sui_media.h"   // calendar / now-playing / slideshow data models
#include "sui_ramble.h"  // when Orvo tells a story on his own
#include "sui_timer.h"   // voice timers: countdown pill, "Time's up!" card

/* ================================================================== modes + config */
typedef enum { SUI_MODE_FACE = 0, SUI_MODE_PHOTOS, SUI_MODE_CALENDAR, SUI_MODE_MUSIC, SUI_MODE_SETTINGS, SUI_MODE_COUNT } sui_mode_t;
const char *sui_mode_name(sui_mode_t m);           // "face" / "photos" / "calendar" / "music" / "settings" (API names)
const char *sui_mode_label(sui_mode_t m);          // "Orvo" / "Photos" / "Calendar" / "Now Playing" / "Settings" (on screen)
bool sui_mode_parse(const char *s, sui_mode_t *out);

typedef enum { SUI_SRC_NONE = 0, SUI_SRC_TOUCH, SUI_SRC_VOICE, SUI_SRC_REMOTE, SUI_SRC_SCHEDULE, SUI_SRC_IDLE, SUI_SRC_MUSIC } sui_src_t;
const char *sui_src_name(sui_src_t s);

#define SUI_MAX_RULES 8
typedef struct {
    bool on;
    uint8_t days;           // bit0 = Sunday ... bit6 = Saturday
    uint16_t start_min;     // minutes after local midnight
    uint16_t end_min;       // end (exclusive); end < start crosses midnight; end == start = all day
    uint8_t mode;           // sui_mode_t
} sui_rule_t;

typedef struct {
    bool idle_photos;       // slideshow when nobody is using Orvo
    uint16_t idle_s;        // ... after this many seconds on the face
    uint16_t photo_s;       // seconds per photo
    bool shuffle;
    bool kenburns;          // slow drift on each photo (else static)
    bool photo_clock;       // small glass clock pill on photos
    uint16_t cal_timeout_s; // calendar returns to the face after this unless pinned (0 = never)
    uint16_t cal_days;      // days of upcoming events listed after today
    bool h24;               // 24-hour clock
    bool sounds;            // UI chimes
    bool voice_local;       // also switch modes from the transcript on the device
    bool schedule_on;
    int n_rules;
    sui_rule_t rules[SUI_MAX_RULES];
    uint8_t brightness;     // backlight percent (applied by the device)
    bool music_auto;        // Now Playing comes up by itself when music / a book starts
    uint16_t music_linger_s;// ... and stays this long after it is paused / stopped
    // Settings > Sound / Voice / Time (applied by the device)
    uint8_t volume;         // speaker volume for Orvo's voice + chimes, percent
    bool wake_on;           // listen for the wake word (off: tap Orvo's face to talk)
    bool mic_off;           // microphone muted (nothing heard, nothing sent)
    bool privacy;           // privacy mode: mic off + no captions / transcripts kept
    char tz[40];            // time zone id ("America/Chicago"), see sui_tz_*; "" = custom (device's TZ string)
    uint8_t lang;           // index into sui_langs (0 = English)
    // Settings > Voice > Stories: Orvo now and then tells a story on his own (sui_ramble.h)
    uint8_t ramble;         // sui_ramble_freq_t
    bool ramble_quiet;      // ... but never during quiet hours
    uint16_t quiet_start_min, quiet_end_min;
    bool quiet;             // quiet mode: no voice, chimes or stories (speaker button on the face)
    uint8_t listen_wait;    // sui_listen_wait_t: time to start talking after the wake word
} sui_cfg_t;
void sui_cfg_defaults(sui_cfg_t *c);

// Settings > Voice > Time to speak
typedef enum { SUI_LISTEN_OFF = 0, SUI_LISTEN_SHORT, SUI_LISTEN_NORMAL, SUI_LISTEN_PATIENT, SUI_LISTEN_COUNT } sui_listen_wait_t;
const char *sui_listen_name(int v);            // "off" / "short" / "normal" / "patient"
const char *sui_listen_label(int v);           // "Off" / "Short" / "Normal" / "Patient"
bool sui_listen_parse(const char *s, uint8_t *out);

// time zones Orvo offers on screen (id, label, POSIX TZ rule)
typedef struct { const char *id, *label, *posix; } sui_tz_t;
int sui_tz_count(void);
const sui_tz_t *sui_tz_get(int i);
int sui_tz_find(const char *id);                   // -1 if unknown
// languages (English only for now; strings are English in the code, the choice is stored)
typedef struct { const char *code, *name; } sui_lang_t;
int sui_lang_count(void);
const sui_lang_t *sui_lang_get(int i);
// open-source notices shown in Settings > About (component, license)
typedef struct { const char *name, *license; } sui_notice_t;
int sui_notice_count(void);
const sui_notice_t *sui_notice_get(int i);
// index of the first active rule at local time (wday 0=Sun, minute of day), -1 none
int sui_sched_active(const sui_cfg_t *c, int wday, int minute);
// minutes until the active rule set next changes (for status), <0 unknown
int sui_sched_next_change(const sui_cfg_t *c, int wday, int minute);

/* ================================================================== gestures */
typedef enum { SUI_G_NONE = 0, SUI_G_TAP, SUI_G_LONG, SUI_G_SWIPE_L, SUI_G_SWIPE_R, SUI_G_SWIPE_U, SUI_G_SWIPE_D } sui_gkind_t;
typedef struct { sui_gkind_t kind; float x, y; } sui_gesture_t;
typedef struct {
    bool down, long_fired, moved;
    float x0, y0, x, y, t0, t;
} sui_touch_t;
// Feed one touch sample (landscape coordinates, seconds). Returns a gesture when one completes.
sui_gesture_t sui_touch_feed(sui_touch_t *t, bool pressed, float x, float y, float now);
const char *sui_gesture_name(sui_gkind_t k);

/* ================================================================== mode manager */
typedef enum { SUI_CHIME_NONE = 0, SUI_CHIME_MODE, SUI_CHIME_FACE, SUI_CHIME_TAP, SUI_CHIME_PIN, SUI_CHIME_MENU, SUI_CHIME_PHOTO,
               SUI_CHIME_KEY, SUI_CHIME_OK, SUI_CHIME_ERR } sui_chime_t;
typedef enum {
    SUI_ACT_NONE = 0, SUI_ACT_NEXT_PHOTO, SUI_ACT_PREV_PHOTO, SUI_ACT_TOGGLE_PAUSE, SUI_ACT_FACE_POKE,
    SUI_ACT_TOGGLE_IDLE, SUI_ACT_TOGGLE_PIN,
    // Now Playing (the device sends them to the music player; volume = m->act_value 0..100)
    SUI_ACT_MUSIC_PLAYPAUSE, SUI_ACT_MUSIC_NEXT, SUI_ACT_MUSIC_PREV, SUI_ACT_MUSIC_BACK30, SUI_ACT_MUSIC_FWD30,
    SUI_ACT_MUSIC_VOLUME,
    SUI_ACT_TOGGLE_QUIET,   // the face's speaker button (m->cfg.quiet flipped; the device saves + applies it)
} sui_action_t;
// the speaker button drawn with the face (bottom-left; landscape px); taps within SUI_QUIET_HIT_R toggle quiet mode
#define SUI_QUIET_X 46.f
#define SUI_QUIET_Y 434.f
#define SUI_QUIET_R 26.f
#define SUI_QUIET_HIT_R 44.f
static inline bool sui_quiet_hit(float x, float y)
{ float dx = x - SUI_QUIET_X, dy = y - SUI_QUIET_Y; return dx * dx + dy * dy <= SUI_QUIET_HIT_R * SUI_QUIET_HIT_R; }

typedef enum { SUI_MENU_NONE = -1, SUI_MENU_FACE = 0, SUI_MENU_PHOTOS, SUI_MENU_CAL, SUI_MENU_MUSIC, SUI_MENU_PIN, SUI_MENU_IDLE,
               SUI_MENU_SETTINGS } sui_menu_item_t;

/* ================================================================== settings > Wi-Fi */
#define SUI_WIFI_MAX 24
typedef struct { char ssid[33]; int8_t rssi; bool secure; } sui_net_t;
// What the device knows about Wi-Fi (the device fills it, bumps version on any change).
typedef struct {
    bool available;             // built with Wi-Fi (false: Ethernet build, the page says so)
    bool connected;             // has an IP on the saved network
    bool connecting;            // a network is saved, not connected yet
    char ssid[33];              // saved network ("" = none)
    char ip[20];
    int rssi;                   // dBm while connected
    int reason;                 // last disconnect reason (0 = none) + a short human text
    const char *reason_text;
    char host[40];              // "orvo.local"
    int port;                   // Wyoming port Home Assistant pairs with (10700)
    bool ha_paired;             // Home Assistant is connected to Orvo
    // Settings > About
    char mac[20];               // "AA:BB:CC:DD:EE:FF" ("" unknown)
    char fw[32];                // firmware version
    char source_url[80];        // where the source code lives
    bool scanning;
    bool scanned;               // at least one scan finished
    bool scan_failed;
    int n;                      // nearby networks, strongest first
    sui_net_t nets[SUI_WIFI_MAX];
    uint32_t version;
} sui_wifi_t;

typedef enum { SUI_SET_HOME = 0, SUI_SET_KB, SUI_SET_JOIN, SUI_SET_FORGET, SUI_SET_PAIR } sui_set_page_t;
// Settings sections (icon tabs along the top)
typedef enum { SUI_SEC_WIFI = 0, SUI_SEC_SOUND, SUI_SEC_DISPLAY, SUI_SEC_VOICE, SUI_SEC_TIME, SUI_SEC_HA, SUI_SEC_ABOUT,
               SUI_SEC_RESET, SUI_SEC_COUNT } sui_sec_t;
// sub pages inside a section
typedef enum { SUI_SUB_NONE = 0, SUI_SUB_TZ, SUI_SUB_SCHED, SUI_SUB_RULE, SUI_SUB_LICENSE, SUI_SUB_PRIVACY,
               SUI_SUB_RESET } sui_sub_t;
// first-run setup wizard steps
typedef enum { SUI_WIZ_WELCOME = 0, SUI_WIZ_LANG, SUI_WIZ_WIFI, SUI_WIZ_TIME, SUI_WIZ_HA, SUI_WIZ_PRIVACY, SUI_WIZ_DONE,
               SUI_WIZ_COUNT } sui_wiz_t;
// requests the settings page makes of the device (sui_mgr_take_wifi_req)
#define SUI_WIFI_REQ_SCAN    (1u << 0)
#define SUI_WIFI_REQ_CONNECT (1u << 1)    // join set.join_ssid / set.join_pass (save + connect)
#define SUI_WIFI_REQ_FORGET  (1u << 2)
#define SUI_WIFI_REQ_CFG     (1u << 3)    // m->cfg changed on screen: apply + save it
#define SUI_WIFI_REQ_RESET   (1u << 4)    // factory reset (erase NVS, restart into setup)
#define SUI_WIFI_REQ_SETUP_DONE (1u << 5) // setup wizard finished: remember it
#define SUI_WIFI_REQ_VOL_TEST (1u << 6)   // play a sound at the new volume
#define SUI_WIFI_REQ_RAMBLE  (1u << 7)    // "Tell one now": ask for a story
typedef struct {
    sui_set_page_t page;
    float page_t;               // seconds on this page (entrance animations)
    int scroll;                 // first visible row of the network list
    float scroll_t;             // seconds since the list scrolled (slide animation)
    int scroll_dir;
    // keyboard
    int field;                  // 0 = password, 1 = network name (hidden network)
    bool hidden;                // joining a network that isn't in the list
    char kb_ssid[33];           // network being joined
    char text[65];              // field being typed
    int layer;                  // 0 abc, 1 ABC (one shot), 2 ABC (caps lock), 3 symbols
    float shift_tap_t;          // for double-tap caps lock
    bool show_pw;
    float last_key_t;           // the last typed character stays visible this long (password)
    int press;                  // flashed key / button id (-1 none)
    float press_t;
    float caret_t;
    // join
    char join_ssid[33], join_pass[65];
    float join_t;               // seconds since Join was tapped
    int join_state;             // 0 connecting, 1 connected, 2 wrong password, 3 not found / still trying
    bool join_saw_down;         // the old connection dropped since Join (so "connected" is the new one)
    // misc
    float scan_age;             // seconds since the last scan request
    bool required;              // setup not finished: the setup wizard is where Orvo starts
    uint32_t req;               // SUI_WIFI_REQ_* bits for the device
    // sections
    int sec;                    // sui_sec_t
    int sub;                    // sui_sub_t
    float sec_t;                // seconds since the section / sub page changed
    int sec_scroll;             // first visible row (section rows, pickers, notices)
    float sec_scroll_t;
    int sec_scroll_dir;
    int rule;                   // schedule rule being edited
    // setup wizard (while required)
    int wiz;                    // sui_wiz_t
    float wiz_t;                // seconds on this step
    int wiz_dir;                // +1 forward, -1 back (slide direction)
    float ha_t;                 // seconds Home Assistant has been connected on the pairing step
    uint32_t version;           // bumps on any visible change
} sui_set_t;

typedef struct {
    sui_cfg_t cfg;
    // manual override (touch / voice / remote): lasts until the next schedule boundary
    bool ovr;
    sui_mode_t ovr_mode;
    sui_src_t ovr_src;
    bool ovr_pinned;
    float ovr_left;         // >0: seconds until it expires ("for" requests); <=0 no limit
    float ovr_shown_t;      // seconds shown (calendar timeout), reset by touches
    uint32_t ovr_seq;       // bumps on every request
    // schedule
    int rule_active;        // -1 none
    bool time_valid;
    int wday, minute;
    // idle + voice
    float idle_s;
    bool conv, hold;        // voice conversation running / voice "after" face held (e.g. asleep)
    uint32_t conv_seq0;     // ovr_seq when the conversation started
    float after_conv_t;     // seconds since the conversation ended
    float resume_delay;     // how long the face stays after a conversation before going back
    // shown + transition
    sui_mode_t shown, from;
    bool in_tr;
    float tr_t, tr_dur;
    int tr_dir;
    // overlays
    float toast_t;          // <0 none
    sui_mode_t toast_mode;
    bool menu;
    float menu_t, menu_idle;
    float ctrl_t;           // photo controls visible (seconds since shown, <0 hidden)
    bool paused;            // slideshow paused
    int photo_count;
    sui_chime_t chime;      // set by tick/gesture, consumed by the device
    // music (sui_mgr_set_music every frame)
    bool mus_active;        // a track / book is loaded on Orvo's player
    bool mus_playing;       // ... and it is playing
    bool mus_book;          // audiobook layout (±30 s)
    uint8_t mus_volume;
    bool mus_session;       // playing (or paused < music_linger_s) since it last started
    bool mus_dismissed;     // swiped away: no auto Now Playing until the next session
    float mus_quiet_t;      // seconds since it last played
    int act_value;          // argument of the last action (volume)
    int mus_press;          // Now Playing button flash (-1 none), see sui_music_hit()
    float mus_press_t;
    // settings (Wi-Fi)
    const sui_wifi_t *wifi; // the device's Wi-Fi model (NULL = none)
    sui_set_t set;
    const char *why;        // last reason for a change (logs)
} sui_mgr_t;

void sui_mgr_init(sui_mgr_t *m, const sui_cfg_t *cfg);
void sui_mgr_set_cfg(sui_mgr_t *m, const sui_cfg_t *cfg);
// mode request from touch / voice / remote; pin keeps the calendar up; for_s > 0 = temporary
void sui_mgr_request(sui_mgr_t *m, sui_mode_t mode, sui_src_t src, bool pin, float for_s);
// back to normal behaviour (schedule / idle slideshow); same as request(face) without the override
void sui_mgr_clear(sui_mgr_t *m, const char *why);
void sui_mgr_activity(sui_mgr_t *m);   // someone is using Orvo: idle timer restarts
void sui_mgr_set_pin(sui_mgr_t *m, bool pin);
// time: valid=false until NTP / the hub has set the clock
void sui_mgr_set_time(sui_mgr_t *m, bool valid, int wday, int minute);
// per frame: dt seconds, conversation = wake word .. reply finished, hold = voice "after" face
void sui_mgr_tick(sui_mgr_t *m, float dt, bool conversation, bool hold, int photo_count);
// touch gesture -> internal mode/menu changes, plus an action for the device
sui_action_t sui_mgr_gesture(sui_mgr_t *m, const sui_gesture_t *g);
// what to show this frame
sui_mode_t sui_mgr_desired(const sui_mgr_t *m);
float sui_mgr_tr_ease(const sui_mgr_t *m);        // eased transition progress 0..1
// music player state (call before tick): active = something loaded, book = audiobook controls
void sui_mgr_set_music(sui_mgr_t *m, bool active, bool playing, bool book, int volume);
sui_chime_t sui_mgr_take_chime(sui_mgr_t *m);
// Settings > Wi-Fi: requests for the device (SUI_WIFI_REQ_*), cleared when taken
uint32_t sui_mgr_take_wifi_req(sui_mgr_t *m);
// settings page logic (sui_settings.c; called by the manager)
void sui_set_enter(sui_mgr_t *m);
void sui_set_tick(sui_mgr_t *m, float dt);
// returns true when the gesture was used by the settings page
bool sui_set_gesture(sui_mgr_t *m, const sui_gesture_t *g);

// on-device transcript fallback (mode switches only): "show my calendar" -> CALENDAR, ...
typedef enum { SUI_VC_NONE = 0, SUI_VC_FACE, SUI_VC_PHOTOS, SUI_VC_CALENDAR, SUI_VC_NEXT, SUI_VC_PREV, SUI_VC_PAUSE, SUI_VC_RESUME,
               SUI_VC_MUSIC, SUI_VC_SETTINGS, SUI_VC_QUIET, SUI_VC_UNQUIET } sui_vc_t;
sui_vc_t sui_voice_command(const char *transcript);

/* ================================================================== views */
typedef struct {
    bool h24;
    bool pinned;
    int days;               // upcoming days after today
    float enter;            // 0..1 entrance animation (1 = settled)
    const char *empty_hint; // optional
} sui_cal_opts_t;
// background for calendar / empty states (soft mint gradient with blobs)
void sui_view_backdrop(sui_gfx_t *g, float t);
void sui_view_calendar(sui_gfx_t *g, const sui_calendar_t *c, time_t now, const sui_cal_opts_t *o);
void sui_view_photo_clock(sui_gfx_t *g, time_t now, bool h24, float a01);
void sui_view_photo_controls(sui_gfx_t *g, bool paused, int idx, int n, float a01);
void sui_view_photo_empty(sui_gfx_t *g, const char *addr, float t);
void sui_view_toast(sui_gfx_t *g, sui_mode_t m, bool pinned, float t, bool music);
void sui_view_menu(sui_gfx_t *g, const sui_mgr_t *m, float a01);
// "Mic off" / "Privacy mode" / "Quiet mode" pill (top right, every screen but Settings)
void sui_view_mic_badge(sui_gfx_t *g, bool mic, bool privacy, bool quiet, float a01);
sui_menu_item_t sui_menu_hit(float x, float y);
void sui_view_paused_badge(sui_gfx_t *g, float a01);
// controls bar hit test: -1 none, 0 prev, 1 play/pause, 2 next, 3 face
int sui_controls_hit(float x, float y);
bool sui_cal_pin_hit(float x, float y);

/* ================================================================== now playing */
// background behind Now Playing: the cover blown up, frosted and washed light (or the default
// seafoam backdrop without art). Render once per art change.
void sui_music_backdrop(sui_gfx_t *g, const uint16_t *art);
// static layer (cover, card, text, buttons) -- redraw when sui_music_t.version / art / opts change
void sui_view_music(sui_gfx_t *g, const sui_music_t *mu, const sui_music_opts_t *o);
// live layer on top: progress bar + times, equaliser bars
void sui_view_music_live(sui_gfx_t *g, const sui_music_t *mu, const sui_music_opts_t *o);
// the two rects (x, y, w, h) the live layer paints: equaliser, progress + times
void sui_music_live_rects(int r[2][4]);
// button hit test (landscape px): returns SUI_ACT_MUSIC_* or SUI_ACT_NONE; volume taps set *vol
sui_action_t sui_music_hit(bool book, int volume, float x, float y, int *vol);

/* ================================================================== settings view */
// background layer (backdrop + glass cards / keyboard plate) and the page on top
void sui_view_settings(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float enter, float t);
// live bits drawn on a copy each frame (spinners, caret); false = nothing animating
bool sui_view_settings_live(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float t);
// key for caching the static layer (changes whenever it must be redrawn)
uint32_t sui_settings_key(const sui_mgr_t *m, const sui_wifi_t *w);
// rects (x, y, w, h) the live layer paints; returns how many (<= 4)
int sui_settings_live_rects(const sui_mgr_t *m, const sui_wifi_t *w, int r[4][4]);
// keyboard key centre for a character / special code (1 shift, 2 layer, 8 delete) on a layer (simulator)
bool sui_settings_key_pos(int layer, int code, float *x, float *y);

/* ================================================================== composition */
typedef struct {
    const uint16_t *face;        // live face frame (face_core renders it every frame)
    uint16_t *photo_frame;       // scratch frames (SUI_W*SUI_H each)
    uint16_t *cal_frame;
    uint16_t *out;               // composed output when two layers or overlays are involved
    const uint16_t *backdrop;    // sui_view_backdrop() rendered once
    uint8_t *tmp;                // sui_gfx_tmp_bytes()
    const sui_calendar_t *cal;
    uint32_t cal_version;        // bump when the calendar data / selection changes
    sui_show_t *show;
    time_t now;
    const char *addr;            // "http://orvo.local" for the empty photos card
    const sui_music_t *music;    // NULL = no music player
    uint16_t *music_frame;       // scratch frames for Now Playing (SUI_W*SUI_H each)
    uint16_t *music_static;
    uint16_t *music_bg;
    const sui_wifi_t *wifi;      // Settings > Wi-Fi model (NULL = Settings shows "not available")
    uint16_t *set_frame;         // scratch frames for Settings (SUI_W*SUI_H each; NULL = no Settings)
    uint16_t *set_static;
    const sui_timer_t *timer;    // voice timers (NULL = none)
    // private
    uint32_t cal_key;
    float cal_enter, photos_enter, music_enter, music_t;
    uint32_t music_key, music_art_ver, music_live_key;
    float set_enter, set_t;
    uint32_t set_key, set_live_key;
    sui_mode_t last_shown;
    bool last_overlay;
    bool last_mic;              // the mic-off badge was drawn on the last frame
    uint32_t timer_key;         // the timer layer drawn on the last frame (0 = none)
} sui_ctx_t;

// Compose this frame. Returns the buffer to put on the screen; *changed=false means it is
// identical to the previous one (no flip needed). face_changed: the face renderer drew something.
const uint16_t *sui_compose(sui_mgr_t *m, sui_ctx_t *c, float dt, bool face_changed, bool *changed);

#ifdef __cplusplus
}
#endif
