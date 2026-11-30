// sim_test.c -- logic checks: mode manager, schedule, ISO parser, Now Playing, music resampler.
#include "sim_priv.h"

int fails, passes;   // test counters (CHECK, sim_priv.h)
// mode manager: schedule, overrides, idle slideshow, conversation, gestures, voice fallback, ISO dates
static void test_mgr(void)
{
    sui_cfg_t cfg;
    sui_cfg_defaults(&cfg);
    cfg.n_rules = 3;
    cfg.rules[0] = (sui_rule_t){true, 0x3E, 7 * 60, 8 * 60, SUI_MODE_CALENDAR};      // weekdays 7-8
    cfg.rules[1] = (sui_rule_t){true, 0x7F, 18 * 60, 22 * 60, SUI_MODE_PHOTOS};      // daily 18-22
    cfg.rules[2] = (sui_rule_t){true, 0x7F, 23 * 60, 6 * 60, SUI_MODE_FACE};         // night: face only
    CHECK(sui_sched_active(&cfg, 1, 7 * 60 + 30) == 0);
    CHECK(sui_sched_active(&cfg, 0, 7 * 60 + 30) == -1);      // Sunday
    CHECK(sui_sched_active(&cfg, 3, 19 * 60) == 1);
    CHECK(sui_sched_active(&cfg, 3, 23 * 60 + 30) == 2);
    CHECK(sui_sched_active(&cfg, 4, 2 * 60) == 2);            // after midnight belongs to the night rule
    CHECK(sui_sched_next_change(&cfg, 1, 7 * 60 + 30) == 30);
    sui_mgr_t m;
    sui_mgr_init(&m, &cfg);
    sui_mgr_set_time(&m, true, 1, 7 * 60 + 10);
    sui_mgr_tick(&m, 0.1f, false, false, 5);
    for (int i = 0; i < 20; i++) sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(m.shown == SUI_MODE_CALENDAR);                      // schedule puts the calendar up
    sui_mgr_request(&m, SUI_MODE_FACE, SUI_SRC_VOICE, false, 0);   // "go back to your face"
    for (int i = 0; i < 20; i++) sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(m.shown == SUI_MODE_FACE);
    sui_mgr_set_time(&m, true, 1, 7 * 60 + 40);
    for (int i = 0; i < 20; i++) sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(m.shown == SUI_MODE_FACE);                          // override holds inside the same rule
    sui_mgr_set_time(&m, true, 1, 8 * 60 + 1);                // boundary: rule ends
    sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(!m.ovr);
    // idle slideshow after idle_s
    m.cfg.idle_s = 10;
    for (int i = 0; i < 230; i++) sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(m.shown == SUI_MODE_PHOTOS);
    // wake word interrupts the slideshow
    sui_mgr_tick(&m, 0.05f, true, false, 5);
    for (int i = 0; i < 10; i++) sui_mgr_tick(&m, 0.05f, true, false, 5);
    CHECK(m.shown == SUI_MODE_FACE);
    // "show my calendar" during the conversation -> shown right after the reply
    sui_mgr_request(&m, SUI_MODE_CALENDAR, SUI_SRC_VOICE, false, 0);
    for (int i = 0; i < 10; i++) sui_mgr_tick(&m, 0.05f, true, false, 5);
    CHECK(m.shown == SUI_MODE_FACE);
    for (int i = 0; i < 40; i++) sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(m.shown == SUI_MODE_CALENDAR);
    // calendar times out after cal_timeout_s unless pinned
    for (int i = 0; i < 20 * 62; i++) sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(m.shown != SUI_MODE_CALENDAR);
    sui_mgr_request(&m, SUI_MODE_CALENDAR, SUI_SRC_TOUCH, true, 0);
    for (int i = 0; i < 20 * 90; i++) sui_mgr_tick(&m, 0.05f, false, false, 5);
    CHECK(m.shown == SUI_MODE_CALENDAR);                      // pinned stays
    // asleep after "good night": no idle slideshow
    sui_mgr_clear(&m, "test");
    for (int i = 0; i < 20 * 30; i++) sui_mgr_tick(&m, 0.05f, false, true, 5);
    CHECK(m.shown == SUI_MODE_FACE);
    // gestures
    sui_touch_t t = {0};
    sui_touch_feed(&t, true, 600, 240, 0);
    sui_touch_feed(&t, true, 450, 250, 0.15f);
    sui_gesture_t g = sui_touch_feed(&t, false, 0, 0, 0.2f);
    CHECK(g.kind == SUI_G_SWIPE_L);
    sui_touch_feed(&t, true, 400, 240, 1);
    g = sui_touch_feed(&t, false, 0, 0, 1.1f);
    CHECK(g.kind == SUI_G_TAP);
    sui_touch_feed(&t, true, 400, 240, 2);
    g = sui_touch_feed(&t, true, 402, 241, 2.8f);
    CHECK(g.kind == SUI_G_LONG);
    // voice fallback
    CHECK(sui_voice_command("Show my calendar") == SUI_VC_CALENDAR);
    CHECK(sui_voice_command("start the slideshow") == SUI_VC_PHOTOS);
    CHECK(sui_voice_command("go back to your face") == SUI_VC_FACE);
    CHECK(sui_voice_command("next photo please") == SUI_VC_NEXT);
    CHECK(sui_voice_command("turn on the kitchen lights") == SUI_VC_NONE);
    // ISO parsing
    setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
    tzset();
    bool ad;
    CHECK(sui_parse_iso("2026-11-16T08:00:00-06:00", &ad) == 1794837600 && !ad);
    CHECK(sui_parse_iso("2026-11-16T14:00:00Z", &ad) == 1794837600);
    CHECK(sui_parse_iso("2026-11-16", &ad) == 1794808800 && ad);
}

// Now Playing model + hit tests, and the music resampler
static void test_music(void)
{
    // ---- Now Playing
    {
        sui_cfg_t c2;
        sui_cfg_defaults(&c2);
        c2.n_rules = 1;
        c2.rules[0] = (sui_rule_t){true, 0x7F, 18 * 60, 22 * 60, SUI_MODE_PHOTOS};
        sui_mgr_t q;
        sui_mgr_init(&q, &c2);
        sui_mgr_set_time(&q, true, 2, 9 * 60);
#define TICKS(n, conv) for (int i_ = 0; i_ < (n); i_++) { sui_mgr_tick(&q, 0.05f, (conv), false, 5); }
        TICKS(10, false);
        CHECK(q.shown == SUI_MODE_FACE);
        sui_mgr_set_music(&q, true, true, false, 50);
        TICKS(20, false);
        CHECK(q.shown == SUI_MODE_MUSIC);                    // auto-shown when music starts
        CHECK(q.ovr && q.ovr_src == SUI_SRC_MUSIC);
        // wake word: face while talking (music ducked), Now Playing comes back after the reply
        sui_mgr_set_music(&q, true, false, false, 50);
        TICKS(40, true);
        CHECK(q.shown == SUI_MODE_FACE);
        TICKS(4, false);
        CHECK(q.shown == SUI_MODE_FACE);
        sui_mgr_set_music(&q, true, true, false, 50);
        TICKS(200, false);
        CHECK(q.shown == SUI_MODE_MUSIC);
        // transport buttons + volume
        int v = 0;
        CHECK(sui_music_hit(false, 50, 570, 372, &v) == SUI_ACT_MUSIC_PLAYPAUSE);
        CHECK(sui_music_hit(false, 50, 652, 372, &v) == SUI_ACT_MUSIC_NEXT);
        CHECK(sui_music_hit(true, 50, 506, 372, &v) == SUI_ACT_MUSIC_BACK30);
        CHECK(sui_music_hit(true, 50, 634, 372, &v) == SUI_ACT_MUSIC_FWD30);
        CHECK(sui_music_hit(false, 50, 196, 392, &v) == SUI_ACT_MUSIC_VOLUME && v == 50);
        CHECK(sui_music_hit(false, 50, 84, 392, &v) == SUI_ACT_MUSIC_VOLUME && v == 40);
        sui_gesture_t tp = {SUI_G_TAP, 570, 372};
        CHECK(sui_mgr_gesture(&q, &tp) == SUI_ACT_MUSIC_PLAYPAUSE);
        // swipe away (right / down): back to normal, and it stays away while the same session plays
        sui_gesture_t sw = {SUI_G_SWIPE_L, 400, 240}, swr = {SUI_G_SWIPE_R, 400, 240};
        sui_mgr_gesture(&q, &swr);
        TICKS(40, false);
        CHECK(q.shown == SUI_MODE_FACE && q.mus_dismissed);
        TICKS(200, false);
        CHECK(q.shown == SUI_MODE_FACE);
        // ... but it is still in the carousel: Calendar -> swipe left -> Now Playing
        sui_mgr_request(&q, SUI_MODE_CALENDAR, SUI_SRC_TOUCH, false, 0);
        TICKS(30, false);
        sui_mgr_gesture(&q, &sw);
        TICKS(30, false);
        CHECK(q.shown == SUI_MODE_MUSIC);
        // schedule boundary still ends it (photos rule at 18:00)
        sui_mgr_set_time(&q, true, 2, 18 * 60);
        TICKS(30, false);
        CHECK(q.shown == SUI_MODE_PHOTOS);
        sui_mgr_set_time(&q, true, 2, 22 * 60 + 5);
        TICKS(30, false);
        // paused for longer than music_linger_s: the session ends
        sui_mgr_set_music(&q, true, false, false, 50);
        TICKS(20 * 125, false);
        CHECK(!q.mus_session);
        // a new session while the calendar is pinned: no auto Now Playing
        sui_mgr_request(&q, SUI_MODE_CALENDAR, SUI_SRC_TOUCH, true, 0);
        TICKS(20, false);
        sui_mgr_set_music(&q, true, true, true, 50);
        TICKS(30, false);
        CHECK(q.shown == SUI_MODE_CALENDAR && q.mus_session);
        // a "music" schedule rule shows Now Playing only while something plays
        sui_mgr_clear(&q, "t");
        q.cfg.rules[0] = (sui_rule_t){true, 0x7F, 6 * 60, 9 * 60, SUI_MODE_MUSIC};
        sui_mgr_set_time(&q, true, 3, 7 * 60);
        TICKS(40, false);
        CHECK(q.shown == SUI_MODE_MUSIC);
        sui_mgr_set_music(&q, false, false, false, 50);
        TICKS(40, false);
        CHECK(q.shown == SUI_MODE_FACE);
        CHECK(sui_voice_command("what's playing right now") == SUI_VC_MUSIC);
        sui_mode_t mm;
        CHECK(sui_mode_parse("nowplaying", &mm) && mm == SUI_MODE_MUSIC);
#undef TICKS
    }
    // ---- music resampler: 48 kHz -> 24 kHz keeps 1 kHz, removes 16 kHz (would alias to 8 kHz)
    {
        static int16_t in[48000 * 2], out[24000];
        odsp_dec_t d;
        for (int pass = 0; pass < 2; pass++) {
            float fr = pass == 0 ? 1000.f : 16000.f;
            for (int i = 0; i < 48000; i++) {
                int16_t v = (int16_t)(16000 * sinf(6.2831853f * fr * i / 48000.f));
                in[2 * i] = in[2 * i + 1] = v;
            }
            odsp_init(&d);
            int n = odsp_process(&d, in, 48000, 2, out);
            double e = 0;
            for (int i = 4000; i < n; i++) e += (double)out[i] * out[i];
            double rms = sqrt(e / (n - 4000));
            if (pass == 0) CHECK(n == 24000 && rms > 16000 * 0.70 && rms < 16000 * 0.72);
            else CHECK(rms < 16000 * 0.707 * 0.01);        // < -40 dB
        }
        // volume curve + click-free ramp to silence
        CHECK(odsp_volume_gain_q15(100) == 32768 && odsp_volume_gain_q15(50) == 8192 && odsp_volume_gain_q15(0) == 0);
        odsp_set_volume(&d, 0, 1);
        odsp_process(&d, in, 4800, 2, out);
        CHECK(d.gain == 0);
    }
}

int cmd_test(void)
{
    test_mgr();
    test_music();
    test_settings();
    test_ramble();
    test_quiet();
    test_stories();
    test_weather();
    fprintf(stderr, "%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
