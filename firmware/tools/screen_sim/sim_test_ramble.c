// sim_test_ramble.c -- logic checks for Orvo's spontaneous stories: the timer, quiet hours, quiet mode, the
// Settings > Voice > Stories rows.
#include "sim_priv.h"
#include "../../components/screen_ui/sui_settings_priv.h"

// run the timer for `secs` (1 s steps); returns how many stories fired
static int rtick(sui_ramble_t *r, int secs, int freq, bool idle, int minute, bool quiet)
{
    int n = 0;
    for (int i = 0; i < secs; i++) n += sui_ramble_tick(r, 1.f, freq, idle, minute, quiet, 22 * 60, 8 * 60);
    return n;
}

static void test_timer(void)
{
    uint8_t f = 9;
    CHECK(sui_ramble_parse("often", &f) && f == SUI_RAMBLE_OFTEN);
    CHECK(sui_ramble_parse("OFF", &f) && f == SUI_RAMBLE_OFF);
    CHECK(sui_ramble_parse("on", &f) && f == SUI_RAMBLE_SOMETIMES);
    CHECK(sui_ramble_parse("1", &f) && f == SUI_RAMBLE_RARELY);
    CHECK(!sui_ramble_parse("loads", &f) && !sui_ramble_parse("", &f) && !sui_ramble_parse(NULL, &f));
    CHECK(!strcmp(sui_ramble_name(SUI_RAMBLE_SOMETIMES), "sometimes") && !strcmp(sui_ramble_label(SUI_RAMBLE_OFTEN), "Often"));
    int lo, hi;
    sui_ramble_range(SUI_RAMBLE_SOMETIMES, &lo, &hi);
    CHECK(lo == 45 && hi == 90);
    // quiet hours cross midnight; start == end = never quiet
    CHECK(sui_ramble_quiet(23 * 60, 22 * 60, 8 * 60) && sui_ramble_quiet(3 * 60, 22 * 60, 8 * 60));
    CHECK(!sui_ramble_quiet(8 * 60, 22 * 60, 8 * 60) && !sui_ramble_quiet(12 * 60, 22 * 60, 8 * 60));
    CHECK(sui_ramble_quiet(13 * 60, 12 * 60, 14 * 60) && !sui_ramble_quiet(14 * 60, 12 * 60, 14 * 60));
    CHECK(!sui_ramble_quiet(5, 600, 600));
    // gaps stay inside the range for every seed
    for (uint32_t seed = 1; seed < 40; seed++) {
        sui_ramble_t r;
        sui_ramble_init(&r, SUI_RAMBLE_SOMETIMES, seed);
        CHECK(r.left_s >= 45 * 60 && r.left_s <= 90 * 60);
    }
    sui_ramble_t r;
    sui_ramble_init(&r, SUI_RAMBLE_OFTEN, 7);
    CHECK(rtick(&r, 14 * 60, SUI_RAMBLE_OFTEN, true, 12 * 60, true) == 0);          // never before 15 min
    CHECK(rtick(&r, 16 * 60 + 1, SUI_RAMBLE_OFTEN, true, 12 * 60, true) == 1);      // ... and by 30 min
    // a day at "often", idle the whole time, noon: one story per 15-30 min
    int day = rtick(&r, 12 * 3600, SUI_RAMBLE_OFTEN, true, 12 * 60, true);
    CHECK(day >= 24 && day <= 48);
    // off: never
    CHECK(rtick(&r, 24 * 3600, SUI_RAMBLE_OFF, true, 12 * 60, true) == 0);
    // quiet hours hold it; it comes once quiet hours end (within the 2-5 min re-check)
    sui_ramble_init(&r, SUI_RAMBLE_OFTEN, 11);
    CHECK(rtick(&r, 4 * 3600, SUI_RAMBLE_OFTEN, true, 23 * 60, true) == 0);
    CHECK(rtick(&r, 301, SUI_RAMBLE_OFTEN, true, 8 * 60, true) == 1);
    // quiet hours off: night is fine
    sui_ramble_init(&r, SUI_RAMBLE_OFTEN, 12);
    CHECK(rtick(&r, 31 * 60, SUI_RAMBLE_OFTEN, true, 2 * 60, false) == 1);
    // clock not set: no stories (quiet hours unknown)
    sui_ramble_init(&r, SUI_RAMBLE_OFTEN, 13);
    CHECK(rtick(&r, 3600, SUI_RAMBLE_OFTEN, true, -1, true) == 0);
    // busy (conversation / music / Settings): it waits, then tells it soon after Orvo is free
    sui_ramble_init(&r, SUI_RAMBLE_OFTEN, 14);
    CHECK(rtick(&r, 3600, SUI_RAMBLE_OFTEN, false, 12 * 60, true) == 0);
    CHECK(rtick(&r, 301, SUI_RAMBLE_OFTEN, true, 12 * 60, true) == 1);
    // changing the setting draws a fresh gap for the new frequency
    sui_ramble_init(&r, SUI_RAMBLE_RARELY, 15);
    CHECK(r.left_s >= 120 * 60);
    sui_ramble_tick(&r, 1.f, SUI_RAMBLE_OFTEN, true, 12 * 60, true, 22 * 60, 8 * 60);
    CHECK(r.freq == SUI_RAMBLE_OFTEN && r.left_s <= 30 * 60);
    // asked for one: the next spontaneous one is a full gap away
    r.left_s = 5.f;
    sui_ramble_restart(&r);
    CHECK(r.left_s >= 15 * 60);
}

// Settings > Voice: Stories (Off / Rarely / Sometimes / Often), Quiet at night, Tell me one now
static void test_rows(void)
{
    sui_cfg_t c2;
    sui_cfg_defaults(&c2);
    CHECK(c2.ramble == SUI_RAMBLE_SOMETIMES && c2.ramble_quiet && c2.quiet_start_min == 22 * 60 && c2.quiet_end_min == 8 * 60);
    sui_mgr_t q;
    sui_mgr_init(&q, &c2);
    q.wifi = &W;
    sui_mgr_request(&q, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0);
    for (int i = 0; i < 20; i++) sui_mgr_tick(&q, 0.05f, false, false, 3);
    q.set.required = false;
    sui_gesture_t tab_voice = {SUI_G_TAP, 268 + 54 * 3 + 25, 54};
    sui_mgr_gesture(&q, &tab_voice);
    for (int i = 0; i < 10; i++) sui_mgr_tick(&q, 0.05f, false, false, 3);
    CHECK(q.set.sec == SUI_SEC_VOICE);
    int n = sset_build_rows(&q, &W, s_rows, ROWS_MAX);
    int ri = -1;
    for (int i = 0; i < n; i++) if (s_rows[i].id == RID_RAMBLE) ri = i;
    CHECK(ri >= 0 && n == ri + 3 && s_rows[ri].sel == SUI_RAMBLE_SOMETIMES && s_rows[ri].n_opts == 4);
    CHECK(s_rows[ri + 1].id == RID_RAMBLE_QUIET && s_rows[ri + 1].on && strstr(s_rows[ri + 1].sub, "10:00 PM"));
    sui_gesture_t su = {SUI_G_SWIPE_U, 400, 300};
    for (int i = 0; i < 4; i++) { sui_mgr_gesture(&q, &su); sui_mgr_tick(&q, 0.5f, false, false, 3); }
    int sc = q.set.sec_scroll;
    CHECK(sc >= 2 && ri - sc >= 0);                                  // scrolled far enough to see all three
    float y0 = 146 + 64 * (ri - sc);
    float xs[5], ws[5];
    sset_seg_geom(&s_rows[ri], xs, ws);
    sui_gesture_t often = {SUI_G_TAP, xs[3] + ws[3] / 2, y0}, off = {SUI_G_TAP, xs[0] + ws[0] / 2, y0};
    sui_mgr_gesture(&q, &often);
    CHECK(q.cfg.ramble == SUI_RAMBLE_OFTEN && (sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_CFG));
    sui_gesture_t quiet = {SUI_G_TAP, 700, y0 + 64};
    sui_mgr_gesture(&q, &quiet);
    CHECK(!q.cfg.ramble_quiet);
    sui_mgr_gesture(&q, &quiet);
    CHECK(q.cfg.ramble_quiet);
    sui_mgr_take_wifi_req(&q);
    sui_gesture_t now = {SUI_G_TAP, 400, y0 + 128};
    sui_mgr_gesture(&q, &now);
    CHECK(sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_RAMBLE);
    sui_mgr_gesture(&q, &off);
    CHECK(q.cfg.ramble == SUI_RAMBLE_OFF);
    sui_mgr_gesture(&q, &quiet);                                      // dimmed while stories are off
    CHECK(q.cfg.ramble_quiet);
}

void test_ramble(void)
{
    test_timer();
    test_rows();
}

// quiet mode: the face's speaker button, Settings > Sound > Quiet mode, the voice phrases, the pill
void test_quiet(void)
{
    sui_cfg_t c2;
    sui_cfg_defaults(&c2);
    CHECK(!c2.quiet);
    sui_mgr_t q;
    sui_mgr_init(&q, &c2);
    q.wifi = &W;
    for (int i = 0; i < 20; i++) sui_mgr_tick(&q, 0.05f, false, false, 3);
    CHECK(q.shown == SUI_MODE_FACE);
    sui_gesture_t btn = {SUI_G_TAP, SUI_QUIET_X + 10, SUI_QUIET_Y - 10}, face = {SUI_G_TAP, 400, 240};
    CHECK(sui_mgr_gesture(&q, &btn) == SUI_ACT_TOGGLE_QUIET && q.cfg.quiet);
    CHECK(sui_mgr_take_chime(&q) == SUI_CHIME_NONE);                 // going quiet makes no sound
    CHECK(sui_mgr_gesture(&q, &face) == SUI_ACT_FACE_POKE && q.cfg.quiet);
    CHECK(sui_mgr_gesture(&q, &btn) == SUI_ACT_TOGGLE_QUIET && !q.cfg.quiet);
    CHECK(sui_mgr_take_chime(&q) == SUI_CHIME_TAP);
    CHECK(sui_quiet_hit(SUI_QUIET_X, SUI_QUIET_Y) && !sui_quiet_hit(SUI_QUIET_X + 60, SUI_QUIET_Y) && !sui_quiet_hit(400, 240));
    // voice: "be quiet" / "unmute" (checked before anything else)
    CHECK(sui_voice_command("Orvo, be quiet") == SUI_VC_QUIET);
    CHECK(sui_voice_command("turn on quiet mode") == SUI_VC_QUIET);
    CHECK(sui_voice_command("hush") == SUI_VC_QUIET);
    CHECK(sui_voice_command("unmute") == SUI_VC_UNQUIET);
    CHECK(sui_voice_command("turn off quiet mode") == SUI_VC_UNQUIET);
    CHECK(sui_voice_command("you can talk again") == SUI_VC_UNQUIET);
    CHECK(sui_voice_command("show my calendar") == SUI_VC_CALENDAR);
    // Settings > Sound > Quiet mode (last row); Voice > Tell me one now is greyed out while quiet
    sui_mgr_request(&q, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0);
    for (int i = 0; i < 20; i++) sui_mgr_tick(&q, 0.05f, false, false, 3);
    q.set.required = false;
    sui_gesture_t tab_sound = {SUI_G_TAP, 268 + 54 * SUI_SEC_SOUND + 25, 54};
    sui_mgr_gesture(&q, &tab_sound);
    for (int i = 0; i < 10; i++) sui_mgr_tick(&q, 0.05f, false, false, 3);
    CHECK(q.set.sec == SUI_SEC_SOUND);
    int n = sset_build_rows(&q, &W, s_rows, ROWS_MAX);
    CHECK(n == 4 && s_rows[3].id == RID_QUIET && !s_rows[3].on);
    sui_mgr_take_wifi_req(&q);
    sui_gesture_t row = {SUI_G_TAP, 700, 146 + 64 * 3};
    sui_mgr_gesture(&q, &row);
    CHECK(q.cfg.quiet && (sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_CFG));
    sset_build_rows(&q, &W, s_rows, ROWS_MAX);
    CHECK(s_rows[3].on);
    sui_gesture_t tab_voice = {SUI_G_TAP, 268 + 54 * SUI_SEC_VOICE + 25, 54};
    sui_mgr_gesture(&q, &tab_voice);
    for (int i = 0; i < 10; i++) sui_mgr_tick(&q, 0.05f, false, false, 3);
    n = sset_build_rows(&q, &W, s_rows, ROWS_MAX);
    CHECK(s_rows[n - 1].id == RID_RAMBLE_NOW && s_rows[n - 1].dim && strstr(s_rows[n - 1].val, "Quiet"));
    // the shared sim: quiet on the face = button only (no full-frame copy), on photos = the pill
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.2f, false);
    tap(SUI_QUIET_X, SUI_QUIET_Y);
    CHECK(M.cfg.quiet);
    const uint16_t *f = step(1 / 30.f, false, false);
    CHECK(f == C.face);                                                // the face frame itself, no copy
    int px = ((int)SUI_QUIET_Y - 14) * SUI_W + (int)SUI_QUIET_X + 12;   // inside the button: red-ish
    CHECK(((f[px] >> 11) & 31) > 20 && ((f[px] >> 5) & 63) < 40);
    sui_mgr_request(&M, SUI_MODE_PHOTOS, SUI_SRC_TOUCH, false, 0);
    run(1.5f, false);
    f = step(1 / 30.f, false, false);
    CHECK(f == C.out && C.last_mic);                                   // the "Quiet mode" pill
    M.cfg.quiet = false;
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.2f, false);
}
