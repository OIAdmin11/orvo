// sim_test_weather.c -- the weather card: JSON parser, weather-question matcher, show / linger /
// close timing, redraw rate, and one still per condition (screen_sim weather <dir> [frames]).
#include "sim_priv.h"

static sui_wx_t WX;

static void iso(char *b, size_t n, int64_t t)
{
    time_t tt = (time_t)t;
    struct tm tm;
    gmtime_r(&tt, &tm);
    strftime(b, n, "%Y-%m-%dT%H:%M:%S+00:00", &tm);
}

// a push like the smart-home package sends (weather.get_forecasts items)
static char *sample_json(const char *cond, bool night, int temp)
{
    static const char *const hc[] = {"rainy", "pouring", "lightning-rainy", "cloudy", "partlycloudy", "sunny"};
    static const char *const dc[] = {"partlycloudy", "rainy", "snowy", "sunny", "windy", "fog"};
    static char js[4096];
    char t[40];
    int n = snprintf(js, sizeof(js), "{\"cond\":\"%s\",\"temp\":%d.4,\"unit\":\"\xC2\xB0" "F\",\"night\":%s,\"humidity\":64,"
                     "\"wind\":9.6,\"wind_unit\":\"mph\",\"hourly\":[", cond, temp, night ? "true" : "false");
    int64_t h0 = (base_now / 3600 + 1) * 3600;
    for (int i = 0; i < 8; i++) {
        iso(t, sizeof(t), h0 + i * 3600);
        n += snprintf(js + n, sizeof(js) - n, "%s{\"datetime\":\"%s\",\"condition\":\"%s\",\"temperature\":%d,"
                      "\"precipitation_probability\":%d}", i ? "," : "", t, hc[i % 6], temp - i, i * 15 % 90);
    }
    n += snprintf(js + n, sizeof(js) - n, "],\"daily\":[");
    for (int i = 0; i < 6; i++) {
        iso(t, sizeof(t), base_now + i * 86400);
        n += snprintf(js + n, sizeof(js) - n, "%s{\"datetime\":\"%s\",\"condition\":\"%s\",\"temperature\":%d,\"templow\":%d,"
                      "\"precipitation_probability\":%d}", i ? "," : "", t, dc[i], temp + 6 - i, temp - 12 - i, (i * 30) % 100);
    }
    snprintf(js + n, sizeof(js) - n, "]}");
    return js;
}

static void load(const char *cond, bool night, int temp)
{
    CHECK(sui_weather_parse(&WX.data, sample_json(cond, night, temp)) == 0);
    WX.data.updated = base_now;
    WX.version++;
}

static void test_parse(void)
{
    sui_weather_t w;
    CHECK(sui_weather_parse(&w, "nope") == -1);
    CHECK(sui_weather_parse(&w, "{\"cond\":\"sunny\"}") == -1);           // no temperature: nothing to show
    CHECK(sui_weather_parse(&w, sample_json("lightning-rainy", false, 71)) == 0);
    CHECK(w.valid && w.cond == SUI_WX_STORM_RAIN && w.temp == 71 && w.unit == 'F' && w.wind == 10 && w.humidity == 64);
    CHECK(w.n_hour == SUI_WX_ITEMS && w.n_day == SUI_WX_ITEMS && w.hi == 77 && w.lo == 59);
    CHECK(w.hour[1].cond == SUI_WX_POURING && w.hour[2].pop == 30 && w.day[2].cond == SUI_WX_SNOW && w.day[1].low == 58);
    CHECK(sui_weather_parse(&w, "{\"cond\":\"clear-night\",\"temp\":-3,\"unit\":\"\xC2\xB0" "C\",\"daily\":[{\"datetime\":\"bad\"}]}") == 0);
    CHECK(w.night && w.unit == 'C' && w.temp == -3 && w.n_day == 0 && w.hi == SUI_WX_NONE);
    CHECK(sui_wx_cond_parse("windy-variant") == SUI_WX_WINDY && sui_wx_cond_parse("unavailable") == SUI_WX_CLOUDY);
}

static void test_ask(void)
{
    CHECK(sui_wx_ask("What's the weather?") == SUI_WX_ASK_NOW);
    CHECK(sui_wx_ask("how's the weather like today") == SUI_WX_ASK_NOW);
    CHECK(sui_wx_ask("Will it rain tomorrow?") == SUI_WX_ASK_TOMORROW);
    CHECK(sui_wx_ask("what's the forecast") == SUI_WX_ASK_WEEK);
    CHECK(sui_wx_ask("Is it going to snow this weekend") == SUI_WX_ASK_WEEK);
    CHECK(sui_wx_ask("How cold is it outside?") == SUI_WX_ASK_NOW);
    CHECK(sui_wx_ask("do I need an umbrella") == SUI_WX_ASK_NOW);
    CHECK(sui_wx_ask("what's the temperature outside") == SUI_WX_ASK_NOW);
    CHECK(sui_wx_ask("is it raining") == SUI_WX_ASK_NOW);
    CHECK(sui_wx_ask("set the temperature to 70") == SUI_WX_ASK_NONE);
    CHECK(sui_wx_ask("what's the thermostat set to") == SUI_WX_ASK_NONE);
    CHECK(sui_wx_ask("play stormy weather") == SUI_WX_ASK_NONE);
    CHECK(sui_wx_ask("turn on the kitchen lights") == SUI_WX_ASK_NONE);
    CHECK(sui_wx_ask("tell me a story") == SUI_WX_ASK_NONE);
    CHECK(sui_wx_ask("") == SUI_WX_ASK_NONE && sui_wx_ask(NULL) == SUI_WX_ASK_NONE);
}

static void test_timing(void)
{
    load("rainy", false, 64);
    C.wx = &WX;
    sui_wx_show(&WX, SUI_WX_ASK_NOW);
    CHECK(WX.on);
    for (int i = 0; i < 30 * 20; i++) { sui_wx_tick(&WX, 1 / 30.f, true); step(1 / 30.f, true, false); }
    CHECK(WX.on && WX.fade >= 1.f);                 // stays while the conversation runs
    // opaque: about 15 redraws a second, whatever the face does underneath
    int flips = 0;
    for (int i = 0; i < 60; i++) {
        bool fc = true, ch = false;
        sui_wx_tick(&WX, 1 / 30.f, false);
        sui_compose(&M, &C, 1 / 30.f, fc, &ch);
        flips += ch;
    }
    CHECK(flips >= 26 && flips <= 34);
    for (int i = 0; i < 30 * 9; i++) { sui_wx_tick(&WX, 1 / 30.f, false); step(1 / 30.f, false, false); }
    CHECK(WX.on && !WX.closing);                    // 11 s after the reply: still up
    for (int i = 0; i < 30 * 2; i++) { sui_wx_tick(&WX, 1 / 30.f, false); step(1 / 30.f, false, false); }
    CHECK(!WX.on);                                  // 12 s + fade: gone
    bool ch = false;
    sui_compose(&M, &C, 1 / 30.f, false, &ch);
    sui_wx_show(&WX, SUI_WX_ASK_WEEK);
    sui_wx_tick(&WX, 0.1f, true);
    CHECK(sui_wx_touch(&WX) && WX.closing);         // a touch closes it
    for (int i = 0; i < 20; i++) { sui_wx_tick(&WX, 1 / 30.f, true); step(1 / 30.f, true, false); }
    CHECK(!WX.on && !sui_wx_touch(&WX));
    WX.data.valid = false;
    sui_wx_show(&WX, SUI_WX_ASK_NOW);
    CHECK(!WX.on);                                  // no data: no card
    C.wx = NULL;
}

void test_weather(void)
{
    if (!WX.frame) { WX.frame = malloc(SUI_W * SUI_H * 2); WX.stat = malloc(SUI_W * SUI_H * 2); }
    test_parse();
    test_ask();
    test_timing();
}

// one still per condition (+ night, forecast and tomorrow views); frames > 0 also writes that many
// animation frames per condition (<dir>/<name>-NNN.ppm, 15 fps)
int cmd_weather_stills(const char *dir, int frames)
{
    static const struct { const char *name, *cond; bool night; int temp; int view; } k[] = {
        {"sunny", "sunny", false, 78, SUI_WX_ASK_NOW}, {"clear-night", "clear-night", true, 54, SUI_WX_ASK_NOW},
        {"partly-cloudy", "partlycloudy", false, 68, SUI_WX_ASK_NOW}, {"partly-cloudy-night", "partlycloudy", true, 55, SUI_WX_ASK_NOW},
        {"cloudy", "cloudy", false, 61, SUI_WX_ASK_NOW}, {"fog", "fog", false, 49, SUI_WX_ASK_NOW},
        {"rainy", "rainy", false, 57, SUI_WX_ASK_NOW}, {"pouring", "pouring", false, 55, SUI_WX_ASK_NOW},
        {"thunder", "lightning", false, 74, SUI_WX_ASK_NOW}, {"thunderstorm", "lightning-rainy", false, 72, SUI_WX_ASK_NOW},
        {"snowy", "snowy", false, 28, SUI_WX_ASK_NOW}, {"sleet", "snowy-rainy", false, 33, SUI_WX_ASK_NOW},
        {"hail", "hail", false, 45, SUI_WX_ASK_NOW}, {"windy", "windy", false, 63, SUI_WX_ASK_NOW},
        {"exceptional", "exceptional", false, 97, SUI_WX_ASK_NOW}, {"rainy-night", "rainy", true, 50, SUI_WX_ASK_NOW},
        {"week", "partlycloudy", false, 66, SUI_WX_ASK_WEEK}, {"tomorrow", "sunny", false, 70, SUI_WX_ASK_TOMORROW},
    };
    if (!WX.frame) { WX.frame = malloc(SUI_W * SUI_H * 2); WX.stat = malloc(SUI_W * SUI_H * 2); }
    char p[600];
    C.wx = &WX;
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        load(k[i].cond, k[i].night, k[i].temp);
        sui_wx_show(&WX, (sui_wx_ask_t)k[i].view);
        WX.t = 0.f;
        // 1.1 s in: faded in, rain mid-air, the storm's first flash just over
        const uint16_t *f = NULL;
        for (int s = 0; s < 33; s++) { sui_wx_tick(&WX, 1 / 30.f, true); f = step(1 / 30.f, true, false); }
        if (strstr(k[i].cond, "lightning")) { WX.t = 2.6f + 0.25f; f = step(1 / 30.f, true, false); }   // mid flash
        snprintf(p, sizeof(p), "%s/w-%s.ppm", dir, k[i].name);
        write_ppm(p, f);
        for (int fr = 0; fr < frames; fr++) {
            sui_wx_tick(&WX, 1 / 15.f, true);
            f = step(1 / 15.f, true, false);
            snprintf(p, sizeof(p), "%s/%s-%03d.ppm", dir, k[i].name, fr);
            write_ppm(p, f);
        }
        WX.on = false; WX.fade = 0.f;
        step(1 / 30.f, false, false);
    }
    C.wx = NULL;
    return 0;
}
