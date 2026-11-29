// screen_ui -- Orvo's screen modes (Face / Photos / Calendar / Now Playing): portable C, no ESP-IDF deps.
//
// The same files build into the firmware (component "screen_ui") and into the desktop
// mockup tool (tools/screen_sim), so the PNGs in docs/screens/ are drawn by the real code.
//
//   sui_gfx.c   drawing on the 800x480 RGB565 landscape canvas (AA rounded rects, circles,
//               lines, triangles, frosted-glass panels, text, frame blends / slides)
//   sui_fonts.c generated Nunito glyph atlases (tools/make_ui_fonts.py)
//   sui_views.c calendar view, photo overlays (clock, controls), toast, quick menu, empty states
//   sui_mode.c  mode manager: touch gestures, idle slideshow, voice interrupts, pins/timeouts,
//               on-device schedule with "manual overrides until the next boundary"
//   sui_cal.c   calendar model + parser for the JSON the home hub pushes to POST /calendar
//   sui_music.c Now Playing: cover art, track / book, progress, transport + volume controls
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

#define SUI_W 800
#define SUI_H 480

/* ================================================================== fonts */
typedef struct {
    uint16_t cp;            // unicode code point
    int16_t adv;            // advance (px)
    int16_t bx, by;         // bitmap top-left relative to (pen x, baseline); by < 0 = above baseline
    uint16_t w, h;
    uint32_t off;           // offset into px[]
} sui_glyph_t;

typedef struct {
    int size, ascent, descent, count;
    const sui_glyph_t *g;   // sorted by cp
    const uint8_t *px;      // 8-bit alpha
} sui_font_t;

extern const sui_font_t g_sui_font_label;   // 17 px bold   (kickers, small caps labels)
extern const sui_font_t g_sui_font_small;   // 21 px semibold
extern const sui_font_t g_sui_font_body;    // 26 px bold
extern const sui_font_t g_sui_font_title;   // 36 px extrabold
extern const sui_font_t g_sui_font_huge;    // 84 px extrabold, digits ":" " " A P M only (clock)

/* ================================================================== gfx */
typedef struct {
    uint16_t *fb;           // SUI_W * SUI_H RGB565 (little-endian r5g6b5)
    int clip_x0, clip_y0, clip_x1, clip_y1;   // half-open clip rect
    uint8_t *tmp;           // scratch for blur (>= sui_gfx_tmp_bytes())
} sui_gfx_t;

size_t sui_gfx_tmp_bytes(void);
void sui_gfx_init(sui_gfx_t *g, uint16_t *fb, uint8_t *tmp);
void sui_gfx_clip(sui_gfx_t *g, int x0, int y0, int x1, int y1);
void sui_gfx_noclip(sui_gfx_t *g);

static inline uint16_t sui_565(uint32_t rgb)
{
    return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// colours are 0xRRGGBB, alpha 0..255
void sui_fill(sui_gfx_t *g, int x, int y, int w, int h, uint32_t rgb, int a);
void sui_vgrad(sui_gfx_t *g, int x, int y, int w, int h, uint32_t top, uint32_t bot);
void sui_rrect(sui_gfx_t *g, float x, float y, float w, float h, float r, uint32_t rgb, int a);
void sui_rrect_stroke(sui_gfx_t *g, float x, float y, float w, float h, float r, float lw, uint32_t rgb, int a);
void sui_circle(sui_gfx_t *g, float cx, float cy, float r, uint32_t rgb, int a);
void sui_ring(sui_gfx_t *g, float cx, float cy, float r, float lw, uint32_t rgb, int a);
void sui_arc(sui_gfx_t *g, float cx, float cy, float r, float lw, float a0, float a1, uint32_t rgb, int a);   // radians, clockwise
// blit an RGB565 image (w x h) at (x,y) with rounded corners r and alpha a (0..255)
void sui_blit_round(sui_gfx_t *g, const uint16_t *img, int w, int h, int x, int y, float r, int a);
void sui_line(sui_gfx_t *g, float x0, float y0, float x1, float y1, float lw, uint32_t rgb, int a);
void sui_tri(sui_gfx_t *g, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb, int a);
void sui_ellipse(sui_gfx_t *g, float cx, float cy, float rx, float ry, uint32_t rgb, int a);
// soft radial glow / blob
void sui_glow(sui_gfx_t *g, float cx, float cy, float r, uint32_t rgb, int a);
// frosted blur of a region (downsample 4x, box blur, bilinear upsample)
void sui_blur(sui_gfx_t *g, int x, int y, int w, int h);
// soft drop shadow under a rounded rect
void sui_shadow(sui_gfx_t *g, float x, float y, float w, float h, float r, float spread, int a);

typedef struct {
    int tint_a;             // white tint alpha (light glass: ~40)
    uint32_t tint;          // tint colour (default white)
    int border_a;           // 1.5 px border alpha
    int shadow_a;           // drop shadow alpha (0 = none)
    bool blur;              // frost the background underneath
} sui_glass_t;
extern const sui_glass_t SUI_GLASS_LIGHT;    // cards on photos / face
extern const sui_glass_t SUI_GLASS_CARD;     // calendar cards
void sui_glass(sui_gfx_t *g, float x, float y, float w, float h, float r, const sui_glass_t *s);

// text (UTF-8). y = baseline. Returns the drawn width. max_w > 0 ellipsizes ("…").
int sui_text_w(const sui_font_t *f, const char *s);
int sui_text(sui_gfx_t *g, const sui_font_t *f, int x, int y, const char *s, uint32_t rgb, int a, int max_w);
int sui_text_c(sui_gfx_t *g, const sui_font_t *f, int cx, int y, const char *s, uint32_t rgb, int a);
int sui_text_r(sui_gfx_t *g, const sui_font_t *f, int rx, int y, const char *s, uint32_t rgb, int a);

// whole-frame operations (SUI_W*SUI_H buffers)
void sui_frame_copy(uint16_t *dst, const uint16_t *src);
void sui_frame_blend(uint16_t *dst, const uint16_t *a, const uint16_t *b, int t255);   // dst = a*(1-t)+b*t
// push transition: `in` slides in from the side `dir` (+1 = from the right), `out` parallaxes and dims.
void sui_frame_slide(uint16_t *dst, const uint16_t *out, const uint16_t *in, float e, int dir);
// copy an 800x480 window at (ox,oy) out of a larger image (cover-scaled photo)
void sui_frame_crop(uint16_t *dst, const uint16_t *img, int img_w, int img_h, int ox, int oy);
void sui_frame_crop_blend(uint16_t *dst, const uint16_t *img, int img_w, int img_h, int ox, int oy, int t255);

// icons (centred at cx,cy, nominal size s)
typedef enum { SUI_IC_FACE, SUI_IC_PHOTOS, SUI_IC_CALENDAR, SUI_IC_PLAY, SUI_IC_PAUSE, SUI_IC_NEXT, SUI_IC_PREV,
               SUI_IC_PIN, SUI_IC_SHUFFLE, SUI_IC_CLOCK, SUI_IC_MOON, SUI_IC_SPARK,
               SUI_IC_NOTE, SUI_IC_BOOK, SUI_IC_BACK30, SUI_IC_FWD30, SUI_IC_VOL, SUI_IC_VOL_LO } sui_icon_t;
void sui_icon(sui_gfx_t *g, sui_icon_t ic, float cx, float cy, float s, uint32_t rgb, int a);

/* ================================================================== modes + config */
typedef enum { SUI_MODE_FACE = 0, SUI_MODE_PHOTOS, SUI_MODE_CALENDAR, SUI_MODE_MUSIC, SUI_MODE_COUNT } sui_mode_t;
const char *sui_mode_name(sui_mode_t m);           // "face" / "photos" / "calendar" / "music" (API names)
const char *sui_mode_label(sui_mode_t m);          // "Orvo" / "Photos" / "Calendar" / "Now Playing" (on screen)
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
} sui_cfg_t;
void sui_cfg_defaults(sui_cfg_t *c);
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
typedef enum { SUI_CHIME_NONE = 0, SUI_CHIME_MODE, SUI_CHIME_FACE, SUI_CHIME_TAP, SUI_CHIME_PIN, SUI_CHIME_MENU, SUI_CHIME_PHOTO } sui_chime_t;
typedef enum {
    SUI_ACT_NONE = 0, SUI_ACT_NEXT_PHOTO, SUI_ACT_PREV_PHOTO, SUI_ACT_TOGGLE_PAUSE, SUI_ACT_FACE_POKE,
    SUI_ACT_TOGGLE_IDLE, SUI_ACT_TOGGLE_PIN,
    // Now Playing (the device sends them to the music player; volume = m->act_value 0..100)
    SUI_ACT_MUSIC_PLAYPAUSE, SUI_ACT_MUSIC_NEXT, SUI_ACT_MUSIC_PREV, SUI_ACT_MUSIC_BACK30, SUI_ACT_MUSIC_FWD30,
    SUI_ACT_MUSIC_VOLUME,
} sui_action_t;

typedef enum { SUI_MENU_NONE = -1, SUI_MENU_FACE = 0, SUI_MENU_PHOTOS, SUI_MENU_CAL, SUI_MENU_MUSIC, SUI_MENU_PIN, SUI_MENU_IDLE } sui_menu_item_t;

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

// on-device transcript fallback (mode switches only): "show my calendar" -> CALENDAR, ...
typedef enum { SUI_VC_NONE = 0, SUI_VC_FACE, SUI_VC_PHOTOS, SUI_VC_CALENDAR, SUI_VC_NEXT, SUI_VC_PREV, SUI_VC_PAUSE, SUI_VC_RESUME,
               SUI_VC_MUSIC } sui_vc_t;
sui_vc_t sui_voice_command(const char *transcript);

/* ================================================================== calendar */
#define SUI_CAL_MAX_CALS 12
#define SUI_CAL_MAX_EVENTS 48
typedef struct { char id[64]; char name[40]; uint32_t color; bool selected; } sui_cal_src_t;
typedef struct { int64_t start, end; bool all_day; uint8_t cal; char title[72]; char where[56]; } sui_event_t;
typedef struct {
    int n_cals;
    sui_cal_src_t cals[SUI_CAL_MAX_CALS];
    int n_events;
    sui_event_t ev[SUI_CAL_MAX_EVENTS];   // sorted by start
    int64_t updated;                      // epoch seconds of the last push (0 = never)
} sui_calendar_t;

// Parse the hub's push: {"now":<epoch>, "calendars":[{"id","name"}], "events":[{"cal","summary",
// "start","end","location"}]}; start/end are ISO 8601 ("2026-11-15T07:00:00-06:00") or dates
// ("2026-11-15" = all day, local). Needs TZ set. Returns event count or -1. *now_out = "now" or 0.
int sui_calendar_parse(sui_calendar_t *c, const char *json, int64_t *now_out);
// selection: comma-separated ids ("" = all)
void sui_calendar_select(sui_calendar_t *c, const char *csv);
int64_t sui_parse_iso(const char *s, bool *all_day);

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
sui_menu_item_t sui_menu_hit(float x, float y);
void sui_view_paused_badge(sui_gfx_t *g, float a01);
// controls bar hit test: -1 none, 0 prev, 1 play/pause, 2 next, 3 face
int sui_controls_hit(float x, float y);
bool sui_cal_pin_hit(float x, float y);


/* ================================================================== now playing */
#define SUI_ART_W 280            // cover art is decoded + cover-scaled to this square
#define SUI_ART_H 280
typedef struct {
    bool active;                 // something is loaded (else the "nothing playing" card)
    bool playing;
    bool book;                   // audiobook: chapter line + ±30 s buttons
    bool connected;              // Orvo's player is linked to the music server
    bool can_prev, can_next, can_seek;
    char title[96];              // track / chapter
    char artist[80];             // artist / author
    char album[96];              // album / book
    uint32_t pos_ms, dur_ms;     // live progress (the device interpolates it)
    uint8_t volume;              // 0..100
    bool muted;
    const uint16_t *art;         // SUI_ART_W x SUI_ART_H RGB565 or NULL
    uint32_t art_version;        // bump when the art changes
    uint32_t version;            // bump when any text / flag above changes (not pos)
} sui_music_t;
// background behind Now Playing: the cover blown up, frosted and washed light (or the default
// seafoam backdrop without art). Render once per art change.
void sui_music_backdrop(sui_gfx_t *g, const uint16_t *art);
typedef struct {
    float enter;                 // 0..1 entrance animation
    float t;                     // seconds (equaliser bars, glow)
    int press;                   // button being flashed (-1 none)
    const char *addr;            // Orvo's page, for the "not set up" hint
    float press_t;
} sui_music_opts_t;
// static layer (cover, card, text, buttons) -- redraw when sui_music_t.version / art / opts change
void sui_view_music(sui_gfx_t *g, const sui_music_t *mu, const sui_music_opts_t *o);
// live layer on top: progress bar + times, equaliser bars
void sui_view_music_live(sui_gfx_t *g, const sui_music_t *mu, const sui_music_opts_t *o);
// the two rects (x, y, w, h) the live layer paints: equaliser, progress + times
void sui_music_live_rects(int r[2][4]);
// button hit test (landscape px): returns SUI_ACT_MUSIC_* or SUI_ACT_NONE; volume taps set *vol
sui_action_t sui_music_hit(bool book, int volume, float x, float y, int *vol);

/* ================================================================== slideshow player */
#define SUI_PHOTO_W 880          // photos are decoded + cover-scaled to 110% of the screen,
#define SUI_PHOTO_H 528          // the extra 80x48 px is the Ken Burns drift room
#define SUI_SHOW_MAX 512
typedef struct {
    uint16_t *px;                // SUI_PHOTO_W * SUI_PHOTO_H RGB565
    volatile int idx;            // which photo is in here (-1 none)
    volatile bool ok;            // decoded and ready
} sui_img_t;

typedef struct {
    int n;                       // photos available
    int order[SUI_SHOW_MAX];
    int pos;                     // position in order[] of the photo on screen
    sui_img_t *cur, *nxt;        // two slots owned by the device; the loader fills nxt
    volatile int want;           // photo index the loader should put into nxt (-1 = nothing)
    float t, t_nxt;              // seconds the current / incoming photo has been up
    float xf;                    // crossfade progress 0..1, <0 none
    int kb_cur, kb_nxt;          // Ken Burns drift variant
    int jump;                    // pending manual skip (+1 / -1)
    int tpos;                    // order[] position of the photo wanted in nxt
    bool skip_now;               // fade to nxt as soon as it's decoded (manual skip)
    bool shuffle;
    uint32_t rng;
} sui_show_t;

void sui_show_init(sui_show_t *s, sui_img_t *a, sui_img_t *b, uint32_t seed);
// photo list changed (count n); keeps going from the start of a new (shuffled) order
void sui_show_reset(sui_show_t *s, int n, bool shuffle);
void sui_show_skip(sui_show_t *s, int dir);
// advance: active = photos are on screen; paused = hold the current photo
void sui_show_tick(sui_show_t *s, float dt, bool active, bool paused, float photo_s);
int sui_show_current(const sui_show_t *s);          // photo index on screen (-1 none)
// draw the slideshow (cover crop + drift + crossfade) into an 800x480 frame. false = nothing decoded yet
bool sui_show_draw(const sui_show_t *s, uint16_t *dst, bool kenburns, float photo_s);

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
    // private
    uint32_t cal_key;
    float cal_enter, photos_enter, music_enter, music_t;
    uint32_t music_key, music_art_ver, music_live_key;
    sui_mode_t last_shown;
    bool last_overlay;
} sui_ctx_t;

// Compose this frame. Returns the buffer to put on the screen; *changed=false means it is
// identical to the previous one (no flip needed). face_changed: the face renderer drew something.
const uint16_t *sui_compose(sui_mgr_t *m, sui_ctx_t *c, float dt, bool face_changed, bool *changed);

#ifdef __cplusplus
}
#endif
