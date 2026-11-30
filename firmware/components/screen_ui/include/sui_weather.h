// sui_weather.h -- the weather card: an animated full-screen scene (sun, clouds, rain, snow, storm,
// fog, wind, clear night ...) with the temperature, condition, high / low and a short forecast strip.
// It comes up when someone asks Orvo about the weather and stays while the reply plays, plus a few
// seconds; a touch closes it. The data is pushed to Orvo (POST /weather) by the smart-home server.
//   sui_weather.c    model: JSON parser, "is this a weather question?", show / linger / close
//   sui_wx_art.c     the procedural weather art (one routine: big + animated, or small for the strip)
//   sui_wx_view.c    the scene: static layer + animated area, composed into its own frame
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "sui_gfx.h"

typedef enum {
    SUI_WX_SUNNY = 0, SUI_WX_CLEAR_NIGHT, SUI_WX_PARTLY, SUI_WX_CLOUDY, SUI_WX_FOG, SUI_WX_RAIN, SUI_WX_POURING,
    SUI_WX_STORM, SUI_WX_STORM_RAIN, SUI_WX_SNOW, SUI_WX_SLEET, SUI_WX_HAIL, SUI_WX_WINDY, SUI_WX_ODD, SUI_WX_COUNT
} sui_wx_cond_t;

#define SUI_WX_ITEMS 6
#define SUI_WX_NONE (-999)            // missing number
typedef struct {
    int64_t t;              // start (unix seconds)
    uint8_t cond;           // sui_wx_cond_t
    bool night;
    int16_t temp, low;      // hourly: temp; daily: high / low (low may be SUI_WX_NONE)
    int16_t pop;            // chance of rain / snow, % (SUI_WX_NONE = unknown)
} sui_wx_item_t;

typedef struct {
    bool valid;
    uint8_t cond;           // now
    bool night;
    int16_t temp, hi, lo;   // SUI_WX_NONE when unknown
    char unit;              // 'F' / 'C'
    int16_t humidity, wind; // SUI_WX_NONE when unknown
    char wind_unit[8];
    int n_hour, n_day;
    sui_wx_item_t hour[SUI_WX_ITEMS], day[SUI_WX_ITEMS];
    int64_t updated;        // when it arrived (unix seconds; the device sets it)
} sui_weather_t;

typedef enum { SUI_WX_ASK_NONE = 0, SUI_WX_ASK_NOW, SUI_WX_ASK_WEEK, SUI_WX_ASK_TOMORROW } sui_wx_ask_t;

typedef struct sui_wx_s {
    sui_weather_t data;     // the device copies a new push in (bump version)
    uint32_t version;
    uint16_t *frame, *stat; // two SUI_W*SUI_H scratch frames (NULL = no weather card)
    // state
    bool on, closing;
    int view;               // sui_wx_ask_t
    float t, fade, linger, age;
    uint32_t key, live_key;
} sui_wx_t;

sui_wx_cond_t sui_wx_cond_parse(const char *s);       // HA condition names: "sunny", "clear-night", ...
const char *sui_wx_cond_label(sui_wx_cond_t c, bool night);
// {"cond","temp","unit","night","humidity","wind","wind_unit","hourly":[...],"daily":[...]} (forecast
// items as the server's weather.get_forecasts returns them). Returns 0, or -1 on bad JSON.
int sui_weather_parse(sui_weather_t *w, const char *json);
sui_wx_ask_t sui_wx_ask(const char *text);            // a weather question? (what to show)

void sui_wx_show(sui_wx_t *w, sui_wx_ask_t view);
void sui_wx_hide(sui_wx_t *w);
void sui_wx_tick(sui_wx_t *w, float dt, bool conversation);   // linger while Orvo talks, then fade out
bool sui_wx_touch(sui_wx_t *w);                       // true: the touch closed the card
bool sui_wx_active(const sui_wx_t *w);
// render (sui_compose): returns the card's frame (NULL = not shown); *a = opacity 0..1
const uint16_t *sui_wx_frame(sui_wx_t *w, uint8_t *tmp, time_t now, bool h24, float *a, bool *dirty);
// the art, also for tests / stills: big = animated scene at time t, else a small static icon
void sui_wx_art(sui_gfx_t *g, sui_wx_cond_t c, bool night, float cx, float cy, float s, float t, bool big);
