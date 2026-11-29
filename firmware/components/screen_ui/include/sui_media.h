// sui_media.h -- data models the screen modes draw: calendar, now playing, slideshow.
// Part of screen_ui (include "screen_ui.h").
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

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

/* ================================================================== now playing */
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
typedef struct {
    float enter;                 // 0..1 entrance animation
    float t;                     // seconds (equaliser bars, glow)
    int press;                   // button being flashed (-1 none)
    const char *addr;            // Orvo's page, for the "not set up" hint
    float press_t;
} sui_music_opts_t;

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

#ifdef __cplusplus
}
#endif
