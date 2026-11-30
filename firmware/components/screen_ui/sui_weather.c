// sui_weather.c -- the weather card's model: the pushed JSON, "is this a weather question?", and
// when the card shows, lingers and closes (see sui_weather.h). Portable; drawing is in sui_wx_*.c.
#include "screen_ui.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"

#define LINGER_S 12.f       // after the reply ends
#define MAX_S 120.f         // never longer than this
#define FADE_S 0.35f

static const struct { const char *name; sui_wx_cond_t c; } k_conds[] = {
    {"sunny", SUI_WX_SUNNY}, {"clear-night", SUI_WX_CLEAR_NIGHT}, {"partlycloudy", SUI_WX_PARTLY},
    {"cloudy", SUI_WX_CLOUDY}, {"fog", SUI_WX_FOG}, {"rainy", SUI_WX_RAIN}, {"pouring", SUI_WX_POURING},
    {"lightning", SUI_WX_STORM}, {"lightning-rainy", SUI_WX_STORM_RAIN}, {"snowy", SUI_WX_SNOW},
    {"snowy-rainy", SUI_WX_SLEET}, {"hail", SUI_WX_HAIL}, {"windy", SUI_WX_WINDY}, {"windy-variant", SUI_WX_WINDY},
    {"exceptional", SUI_WX_ODD},
};

sui_wx_cond_t sui_wx_cond_parse(const char *s)
{
    for (unsigned i = 0; s && i < sizeof(k_conds) / sizeof(k_conds[0]); i++)
        if (!strcmp(s, k_conds[i].name)) return k_conds[i].c;
    return SUI_WX_CLOUDY;                          // unknown / unavailable: neutral clouds
}

const char *sui_wx_cond_label(sui_wx_cond_t c, bool night)
{
    static const char *const l[SUI_WX_COUNT] = {"Sunny", "Clear", "Partly cloudy", "Cloudy", "Foggy", "Rainy", "Pouring",
                                                "Thunder", "Thunderstorms", "Snowy", "Sleet", "Hail", "Windy", "Wild weather"};
    if (c == SUI_WX_SUNNY && night) return "Clear";
    return c < SUI_WX_COUNT ? l[c] : "Cloudy";
}

/* ------------------------------------------------------------------ JSON */
static int16_t num(const cJSON *o, const char *k)
{
    const cJSON *j = cJSON_GetObjectItemCaseSensitive(o, k);
    if (!cJSON_IsNumber(j) || !isfinite(j->valuedouble) || fabs(j->valuedouble) > 9999) return SUI_WX_NONE;
    return (int16_t)lround(j->valuedouble);
}

static bool hour_is_night(int64_t t)
{
    time_t tt = (time_t)t;
    struct tm tm;
    localtime_r(&tt, &tm);
    return tm.tm_hour < 6 || tm.tm_hour >= 19;
}

static int items(sui_wx_item_t *out, const cJSON *arr, bool daily)
{
    int n = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, arr) {
        if (n >= SUI_WX_ITEMS) break;
        const cJSON *dt = cJSON_GetObjectItemCaseSensitive(it, "datetime");
        sui_wx_item_t *o = &out[n];
        o->t = cJSON_IsString(dt) ? sui_parse_iso(dt->valuestring, NULL) : 0;
        if (!o->t) continue;
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(it, "condition");
        o->cond = (uint8_t)sui_wx_cond_parse(cJSON_IsString(c) ? c->valuestring : NULL);
        o->temp = num(it, "temperature");
        o->low = daily ? num(it, "templow") : SUI_WX_NONE;
        o->pop = num(it, "precipitation_probability");
        const cJSON *day = cJSON_GetObjectItemCaseSensitive(it, "is_daytime");
        o->night = !daily && (cJSON_IsBool(day) ? !cJSON_IsTrue(day) : hour_is_night(o->t));
        if (o->cond == SUI_WX_CLEAR_NIGHT && daily) o->cond = SUI_WX_SUNNY;
        if (o->temp == SUI_WX_NONE) continue;
        n++;
    }
    return n;
}

int sui_weather_parse(sui_weather_t *w, const char *json)
{
    cJSON *r = json ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsObject(r)) { cJSON_Delete(r); return -1; }
    sui_weather_t n;
    memset(&n, 0, sizeof(n));
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(r, "cond");
    n.cond = (uint8_t)sui_wx_cond_parse(cJSON_IsString(c) ? c->valuestring : NULL);
    n.night = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "night")) || n.cond == SUI_WX_CLEAR_NIGHT;
    n.temp = num(r, "temp");
    const cJSON *u = cJSON_GetObjectItemCaseSensitive(r, "unit");
    n.unit = cJSON_IsString(u) && strchr(u->valuestring, 'C') ? 'C' : 'F';
    n.humidity = num(r, "humidity");
    n.wind = num(r, "wind");
    const cJSON *wu = cJSON_GetObjectItemCaseSensitive(r, "wind_unit");
    snprintf(n.wind_unit, sizeof(n.wind_unit), "%s", cJSON_IsString(wu) ? wu->valuestring : "");
    n.n_hour = items(n.hour, cJSON_GetObjectItemCaseSensitive(r, "hourly"), false);
    n.n_day = items(n.day, cJSON_GetObjectItemCaseSensitive(r, "daily"), true);
    n.hi = n.lo = SUI_WX_NONE;
    if (n.n_day) { n.hi = n.day[0].temp; n.lo = n.day[0].low; }
    cJSON_Delete(r);
    if (n.temp == SUI_WX_NONE) return -1;          // nothing to show
    n.valid = true;
    *w = n;
    return 0;
}

/* ------------------------------------------------------------------ "what's the weather?" */
// word (or phrase) at word boundaries in s (lower case, single spaces)
static bool has(const char *s, const char *w)
{
    size_t n = strlen(w);
    for (const char *p = strstr(s, w); p; p = strstr(p + 1, w))
        if ((p == s || p[-1] == ' ') && (p[n] == 0 || p[n] == ' ')) return true;
    return false;
}

static bool any(const char *s, const char *const *ws)
{
    for (; *ws; ws++) if (has(s, *ws)) return true;
    return false;
}

sui_wx_ask_t sui_wx_ask(const char *text)
{
    char s[160];
    int n = 0;
    for (const char *p = text; p && *p && n < (int)sizeof(s) - 1; p++) {
        char ch = (char)tolower((unsigned char)*p);
        if (isalnum((unsigned char)ch)) s[n++] = ch;
        else if (n && s[n - 1] != ' ' && *p != '\'') s[n++] = ' ';
    }
    while (n && s[n - 1] == ' ') n--;
    s[n] = 0;
    static const char *const strong[] = {"weather", "forecast", "umbrella", "how hot", "how cold", "how warm", NULL};
    static const char *const conds[] = {"rain", "raining", "rainy", "snow", "snowing", "storm", "stormy", "thunder",
                                        "sunny", "windy", "cloudy", "foggy", "hail", "freezing", "sleet", NULL};
    static const char *const cues[] = {"will it", "is it", "going to", "gonna", "chance of", "today", "tomorrow", "tonight",
                                       "this week", "weekend", "outside", "should i", "do i need", "any", "be", NULL};
    static const char *const temps[] = {"temperature", "hot", "cold", "warm", "degrees", NULL};
    static const char *const outs[] = {"outside", "out there", "today", "tomorrow", "tonight", "it be", "this week", NULL};
    static const char *const nots[] = {"thermostat", "heating", "heater", "set the", "turn", "play", "song", "oven", NULL};
    if (!n || any(s, nots)) return SUI_WX_ASK_NONE;
    bool yes = any(s, strong) || (any(s, conds) && any(s, cues)) || (any(s, temps) && any(s, outs));
    if (!yes) return SUI_WX_ASK_NONE;
    if (has(s, "tomorrow")) return SUI_WX_ASK_TOMORROW;
    static const char *const week[] = {"week", "weekend", "days", "forecast", "monday", "tuesday", "wednesday", "thursday",
                                       "friday", "saturday", "sunday", NULL};
    return any(s, week) ? SUI_WX_ASK_WEEK : SUI_WX_ASK_NOW;
}

/* ------------------------------------------------------------------ show / linger / close */
void sui_wx_show(sui_wx_t *w, sui_wx_ask_t view)
{
    if (!w->frame || !w->stat || !w->data.valid || view == SUI_WX_ASK_NONE) return;
    if (!w->on || w->closing) { w->t = 0.f; w->age = 0.f; }
    w->on = true;
    w->closing = false;
    w->view = view;
    w->linger = LINGER_S;
    w->key = 0;                                     // redraw the static layer
}

void sui_wx_hide(sui_wx_t *w) { if (w->on) w->closing = true; }
bool sui_wx_active(const sui_wx_t *w) { return w && w->on; }

bool sui_wx_touch(sui_wx_t *w)
{
    if (!w || !w->on) return false;
    w->closing = true;
    return true;
}

void sui_wx_tick(sui_wx_t *w, float dt, bool conversation)
{
    if (!w || !w->on) return;
    w->t += dt;
    w->age += dt;
    if (w->t > 3600.f) w->t -= 3600.f;
    if (!w->closing) {
        w->fade = fminf(1.f, w->fade + dt / FADE_S);
        if (conversation) w->linger = LINGER_S;
        else w->linger -= dt;
        if (w->linger <= 0.f || w->age > MAX_S) w->closing = true;
    } else {
        w->fade -= dt / FADE_S;
        if (w->fade <= 0.f) { w->fade = 0.f; w->on = w->closing = false; }
    }
}
