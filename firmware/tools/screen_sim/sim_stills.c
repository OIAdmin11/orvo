// sim_stills.c -- the stills (docs/screens) and the scripted story videos.
#include "sim_priv.h"

static int cmd_settings_stills(const char *dir);
int cmd_stills(const char *dir)
{
    char p[600];
    // 1. face
    run(2.0f, false);
    snprintf(p, sizeof(p), "%s/1-face.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // 8. voice timers: the countdown pill, then the "Time's up!" card
    static sui_timer_t tm = {.count = 2, .left_s = 272, .name = "pasta"};
    C.timer = &tm;
    snprintf(p, sizeof(p), "%s/8-timer-countdown.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    tm.count = 0; tm.ringing = true; snprintf(tm.ring_name, sizeof(tm.ring_name), "eggs");
    snprintf(p, sizeof(p), "%s/8b-timer-done.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    C.timer = NULL;
    // 2. calendar (requested by voice/touch), settled
    sui_mgr_request(&M, SUI_MODE_CALENDAR, SUI_SRC_TOUCH, false, 0);
    for (int i = 0; i < 9; i++) step(1 / 30.f, false, false);
    snprintf(p, sizeof(p), "%s/5-transition-face-to-calendar.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    run(3.0f, false);
    snprintf(p, sizeof(p), "%s/2-calendar.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    static sui_timer_t tm2 = {.count = 1, .left_s = 3725, .name = "roast"};
    C.timer = &tm2;
    snprintf(p, sizeof(p), "%s/8c-timer-on-calendar.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    C.timer = NULL;
    // calendar pinned + toast
    sui_mgr_set_pin(&M, true);
    M.toast_t = 0.5f; M.toast_mode = SUI_MODE_CALENDAR;
    snprintf(p, sizeof(p), "%s/2b-calendar-pinned.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // 3. photos with the clock
    sui_mgr_request(&M, SUI_MODE_PHOTOS, SUI_SRC_TOUCH, false, 0);
    run(4.0f, false);
    snprintf(p, sizeof(p), "%s/3-photos.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // 3b. crossfade to the next photo
    sui_show_skip(&show, 1);
    for (int i = 0; i < 18; i++) step(1 / 30.f, false, false);
    snprintf(p, sizeof(p), "%s/3c-photos-crossfade.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    run(2.0f, false);
    // 3b. tap -> controls
    sui_gesture_t tap = {SUI_G_TAP, 400, 240};
    sui_mgr_gesture(&M, &tap);
    run(0.5f, false);
    snprintf(p, sizeof(p), "%s/3b-photos-controls.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // 4. quick menu (long press) over the face
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.5f, false);
    sui_gesture_t lp = {SUI_G_LONG, 400, 240};
    sui_mgr_gesture(&M, &lp);
    run(0.6f, false);
    snprintf(p, sizeof(p), "%s/4-quick-menu.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // 6. empty states
    sui_gesture_t out = {SUI_G_TAP, 20, 20};
    sui_mgr_gesture(&M, &out);
    sui_show_reset(&show, 0, false);
    slotA.ok = slotB.ok = false;
    sui_mgr_request(&M, SUI_MODE_PHOTOS, SUI_SRC_TOUCH, false, 0);
    run(2.5f, false);
    snprintf(p, sizeof(p), "%s/6-photos-empty.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    static sui_calendar_t empty;          // ~9 KB: not on the stack
    memset(&empty, 0, sizeof(empty));
    C.cal = &empty; C.cal_version++;
    sui_mgr_request(&M, SUI_MODE_CALENDAR, SUI_SRC_TOUCH, false, 0);
    run(2.5f, false);
    snprintf(p, sizeof(p), "%s/7-calendar-not-linked.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // 9. Now Playing: music starts -> comes up by itself
    C.cal = &cal; C.cal_version++;
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.0f, false);
    music_song(true);
    for (int i = 0; i < 9; i++) step(1 / 30.f, false, false);
    snprintf(p, sizeof(p), "%s/9e-transition-to-now-playing.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    run(2.5f, false);
    snprintf(p, sizeof(p), "%s/9-now-playing.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // paused, with the play button just tapped
    MU.playing = false; MU.version++;
    run(0.5f, false);
    sui_gesture_t vt = {SUI_G_TAP, 250, 392};
    sui_mgr_gesture(&M, &vt);
    MU.volume = (uint8_t)M.act_value; MU.version++;
    run(0.1f, false);
    snprintf(p, sizeof(p), "%s/9b-now-playing-paused-volume.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // audiobook
    music_book(true);
    sui_mgr_request(&M, SUI_MODE_MUSIC, SUI_SRC_VOICE, false, 0);
    run(2.5f, false);
    snprintf(p, sizeof(p), "%s/9c-now-playing-audiobook.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // quick menu with four modes while a book plays
    sui_gesture_t lp2 = {SUI_G_LONG, 400, 240};
    sui_mgr_gesture(&M, &lp2);
    run(0.6f, false);
    snprintf(p, sizeof(p), "%s/9f-quick-menu-with-music.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    sui_gesture_t out2 = {SUI_G_TAP, 20, 20};
    sui_mgr_gesture(&M, &out2);
    // nothing playing (asked for Now Playing from the menu)
    memset(&MU, 0, sizeof(MU)); MU.connected = true; MU.version = 99;
    run(1.0f, false);                                    // the music stops: back to the face
    sui_mgr_request(&M, SUI_MODE_MUSIC, SUI_SRC_TOUCH, false, 0);
    run(2.5f, false);
    snprintf(p, sizeof(p), "%s/9d-now-playing-nothing.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    return cmd_settings_stills(dir);
}

// Settings > Wi-Fi
static int cmd_settings_stills(const char *dir)
{
    char p[600];
#define SHOT(name) do { snprintf(p, sizeof(p), "%s/" name ".ppm", dir); write_ppm(p, step(1 / 30.f, false, false)); } while (0)
    memset(&MU, 0, sizeof(MU)); MU.version = 123;
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.0f, false);
    // swipe face -> calendar -> settings
    sui_gesture_t sl = {SUI_G_SWIPE_L, 600, 240};
    sui_mgr_gesture(&M, &sl);
    run(1.5f, false);
    wifi_sample(true, true);
    sui_mgr_gesture(&M, &sl);
    for (int i = 0; i < 9; i++) step(1 / 30.f, false, false);
    SHOT("10e-transition-calendar-to-settings");
    run(0.8f, false);
    SHOT("10b-settings-scanning");
    wifi_sample(true, false);
    run(0.8f, false);
    SHOT("10-settings-wifi");
    // a network: password keyboard
    tap(560, 174 + 56 * 1 + 28);                        // "Guest Wi-Fi"
    run(0.6f, false);
    SHOT("11a-keyboard-empty");
    type_text("Sunflower26");
    M.set.last_key_t = 0.3f;
    run(0.2f, false);
    SHOT("11-keyboard-password");
    float x, y;
    sui_settings_key_pos(0, 2, &x, &y); tap(x, y);      // ?123
    run(0.4f, false);
    SHOT("11b-keyboard-symbols");
    sui_settings_key_pos(3, 2, &x, &y); tap(x, y);      // ABC
    tap(624 - 34, 84 + 31);                             // show the password
    run(0.4f, false);
    SHOT("11c-keyboard-shown");
    // join
    tap(636 + 70, 84 + 31);
    W.connected = false; W.connecting = true; snprintf(W.ssid, sizeof(W.ssid), "Guest Wi-Fi"); W.ip[0] = 0; W.version++;
    run(1.2f, false);
    SHOT("12-joining");
    W.connected = true; W.connecting = false; snprintf(W.ip, sizeof(W.ip), "192.0.2.50"); W.rssi = -61; W.version++;
    run(1.0f, false);
    SHOT("12b-connected");
    run(3.0f, false);
    SHOT("12c-settings-after-join");
    // wrong password
    tap(560, 174 + 28);                                  // "Home Wi-Fi"
    run(0.4f, false);
    type_text("password1");
    tap(636 + 70, 84 + 31);
    W.connected = false; W.connecting = true; snprintf(W.ssid, sizeof(W.ssid), "Home Wi-Fi"); W.version++;
    run(1.0f, false);
    W.reason = 15; W.reason_text = "4-way handshake timeout (usually a wrong password)"; W.version++;
    run(2.0f, false);
    SHOT("12d-wrong-password");
    tap(800 / 2 - 120, (480 - 300) / 2 + 10 + 300 - 74 + 25);   // Back
    W.connected = true; W.connecting = false; W.reason = 0; W.reason_text = ""; snprintf(W.ip, sizeof(W.ip), "192.0.2.50"); W.rssi = -54; W.version++;
    run(0.8f, false);
    // forget sheet
    tap(24 + 20 + 60, 104 + 352 - 62 + 23);
    run(0.6f, false);
    SHOT("13-forget-confirm");
    tap(20, 20);
    run(0.5f, false);
    // hidden network: name field
    sui_gesture_t su = {SUI_G_SWIPE_U, 560, 300};
    sui_mgr_gesture(&M, &su);
    run(0.6f, false);
    SHOT("10c-settings-scrolled");
    tap(560, 174 + 56 * 4 + 28);                         // "Other network..." (last row)
    run(0.5f, false);
    type_text("Basement");
    run(0.2f, false);
    SHOT("11d-keyboard-hidden-network");
    tap(644 + 60, 20 + 23);                              // Cancel
    run(0.5f, false);
    // ---- first-run setup wizard
    memset(&W, 0, sizeof(W)); wifi_sample(false, false);
    W.ssid[0] = 0; W.connecting = false; W.version++;
    M.time_valid = true; M.minute = 22 * 60 + 6;
    M.set.required = true; M.set.wiz = SUI_WIZ_WELCOME; M.set.wiz_t = 0.f;
    sui_mgr_clear(&M, "first run");
    run(2.4f, false);
    SHOT("20-setup-welcome");
    tap(400, 400); run(0.8f, false);
    SHOT("21-setup-language");
    tap(710, 55); run(1.2f, false);
    SHOT("22-setup-wifi");
    tap(560, 174 + 28); run(0.5f, false);                 // "Home Wi-Fi" -> keyboard
    type_text("Sunflower26");
    M.set.last_key_t = 0.3f;
    run(0.2f, false);
    SHOT("22b-setup-wifi-password");
    tap(636 + 70, 84 + 31);
    W.connecting = true; snprintf(W.ssid, sizeof(W.ssid), "Home Wi-Fi"); W.version++;
    run(1.0f, false);
    W.connected = true; W.connecting = false; snprintf(W.ip, sizeof(W.ip), "192.0.2.50"); W.rssi = -54; W.version++;
    run(1.0f, false);
    SHOT("22c-setup-wifi-connected");
    run(2.5f, false);
    run(1.0f, false);
    SHOT("23-setup-time-zone");
    tap(710, 55); run(1.4f, false);
    SHOT("24-setup-home-assistant");
    W.ha_paired = true; W.version++;
    run(0.8f, false);
    SHOT("24b-setup-home-assistant-paired");
    run(2.6f, false);
    SHOT("25-setup-privacy");
    tap(710, 55); run(1.6f, false);
    SHOT("26-setup-done");
    tap(400, 430); run(1.5f, false);
    M.set.required = false;
    // ---- settings sections
    sui_mgr_request(&M, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0);
    run(1.2f, false);
    static const struct { int sec; const char *name; } secs[] = {
        {SUI_SEC_SOUND, "31-settings-sound"}, {SUI_SEC_DISPLAY, "32-settings-display"}, {SUI_SEC_VOICE, "33-settings-voice"},
        {SUI_SEC_TIME, "34-settings-time"}, {SUI_SEC_HA, "35-settings-home-assistant"}, {SUI_SEC_ABOUT, "36-settings-about"},
        {SUI_SEC_RESET, "37-settings-reset"},
    };
    SHOT("30-settings-wifi-tabs");
    for (int i = 0; i < 7; i++) {
        tap(268 + 54 * secs[i].sec + 25, 54);
        run(0.9f, false);
        snprintf(p, sizeof(p), "%s/%s.ppm", dir, secs[i].name); write_ppm(p, step(1 / 30.f, false, false));
    }
    tap(400, 104 + 294); run(0.6f, false);                // reset -> confirm
    SHOT("37b-settings-reset-confirm");
    tap(20, 20); run(0.4f, false);
    // voice: mic off (+ the badge on the face)
    tap(268 + 54 * 3 + 25, 54); run(0.6f, false);
    tap(700, 146); run(0.4f, false);
    SHOT("33b-settings-voice-mic-off");
    tap(500, 146 + 192); run(0.6f, false);                // what Orvo sends
    SHOT("33c-settings-privacy-info");
    tap(80, 134); run(0.3f, false);
    for (int i = 0; i < 3; i++) { sui_gesture_t su = {SUI_G_SWIPE_U, 400, 300}; sui_mgr_gesture(&M, &su); run(0.4f, false); }
    SHOT("33d-settings-voice-stories");
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.2f, false);
    SHOT("1b-face-mic-off-badge");
    M.cfg.mic_off = false;
    // quiet mode: the speaker button on the face, the pill on other screens
    tap(SUI_QUIET_X, SUI_QUIET_Y); run(0.5f, false);
    SHOT("1c-face-quiet");
    sui_mgr_request(&M, SUI_MODE_PHOTOS, SUI_SRC_TOUCH, false, 0);
    run(1.5f, false);
    SHOT("1d-photos-quiet-badge");
    M.cfg.quiet = false;
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.2f, false);
    // display: schedule + rule editor
    sui_rule_t r0 = {.on = true, .days = 0x7F, .start_min = 22 * 60, .end_min = 7 * 60, .mode = SUI_MODE_PHOTOS};
    sui_rule_t r1 = {.on = true, .days = 0x3E, .start_min = 7 * 60, .end_min = 9 * 60, .mode = SUI_MODE_CALENDAR};
    M.cfg.rules[0] = r0; M.cfg.rules[1] = r1; M.cfg.n_rules = 2;
    sui_mgr_request(&M, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0);
    run(1.0f, false);
    tap(268 + 54 * 2 + 25, 54); run(0.5f, false);
    sui_gesture_t su2 = {SUI_G_SWIPE_U, 400, 300};
    sui_mgr_gesture(&M, &su2); run(0.5f, false);
    tap(400, 146 + 4 * 64); run(0.6f, false);
    SHOT("32b-settings-schedule");
    tap(300, 104 + 64 + 32); run(0.6f, false);
    SHOT("32c-settings-schedule-edit");
    tap(80, 134); run(0.3f, false);
    tap(80, 134); run(0.3f, false);
    // time zone picker, licenses
    tap(268 + 54 * 4 + 25, 54); run(0.5f, false);
    tap(400, 146); run(0.6f, false);
    SHOT("34b-settings-time-zone");
    tap(80, 134); run(0.3f, false);
    tap(268 + 54 * 6 + 25, 54); run(0.5f, false);
    tap(400, 146 + 5 * 64 - 64); run(0.2f, false);
    sui_mgr_gesture(&M, &su2); run(0.4f, false);
    tap(400, 146 + 4 * 64); run(0.6f, false);
    SHOT("36b-settings-licenses");
    tap(80, 134); run(0.3f, false);
    // Home Assistant: how to pair
    tap(268 + 54 * 5 + 25, 54); run(0.5f, false);
    tap(400, 146 + 4 * 64); run(0.6f, false);
    SHOT("35b-settings-pairing");
    tap(400, 100 + 226 + 25); run(0.3f, false);
    tap(268 + 25, 54); run(0.6f, false);
    // the quick menu's Settings button
    wifi_sample(true, false);
    sui_mgr_request(&M, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0);
    run(1.0f, false);
    sui_gesture_t lp = {SUI_G_LONG, 400, 240};
    sui_mgr_gesture(&M, &lp);
    run(0.6f, false);
    SHOT("4b-quick-menu-settings-button");
    tap(20, 20);
#undef SHOT
    return 0;
}

// the scripted story for the demo video (15 fps raw RGB24 on stdout)
int cmd_story(void)
{
    static uint8_t rgb[SUI_W * SUI_H * 3];
    M.cfg.idle_s = 6;                 // idle slideshow after 6 s (default 5 min) so the story is short
    M.cfg.photo_s = 6;
    M.cfg.cal_timeout_s = 12;
    sui_show_reset(&show, 2, false);
    const float dt = 1 / 15.f;
    for (int f = 0; f < 15 * 62; f++) {
        float t = f * dt;
        bool conv = (t >= 22.f && t < 26.f);           // "Hey Orvo, show my calendar"
        if (fabsf(t - 22.0f) < dt / 2) face_anim_go(&A, EXPR_LISTENING);
        if (fabsf(t - 23.5f) < dt / 2) face_anim_go(&A, EXPR_THINKING);
        if (fabsf(t - 24.4f) < dt / 2) { face_anim_go(&A, EXPR_TALKING); sui_mgr_request(&M, SUI_MODE_CALENDAR, SUI_SRC_VOICE, false, 0); }
        if (fabsf(t - 26.0f) < dt / 2) face_anim_go(&A, EXPR_HAPPY);
        if (fabsf(t - 16.0f) < dt / 2) { sui_gesture_t g = {SUI_G_TAP, 400, 240}; sui_mgr_gesture(&M, &g); }
        if (fabsf(t - 18.0f) < dt / 2) { sui_gesture_t g = {SUI_G_TAP, sui_controls_hit(477, 420) == 2 ? 477 : 477, 420}; sui_mgr_gesture(&M, &g); show.jump = 1; }
        if (fabsf(t - 47.0f) < dt / 2) { sui_gesture_t g = {SUI_G_SWIPE_R, 400, 240}; sui_mgr_gesture(&M, &g); }
        if (fabsf(t - 52.0f) < dt / 2) { sui_gesture_t g = {SUI_G_LONG, 400, 240}; sui_mgr_gesture(&M, &g); }
        if (fabsf(t - 55.0f) < dt / 2) { sui_gesture_t g = {SUI_G_TAP, 300 + 195, 240}; sui_mgr_gesture(&M, &g); }
        C.now = base_now + (time_t)t;
        const uint16_t *fb = step(dt, conv, false);
        to_rgb(fb, rgb);
        fwrite(rgb, 1, sizeof(rgb), stdout);
        if (f % 15 == 0) fprintf(stderr, "t=%4.1f shown=%-8s ovr=%d(%s) idle=%.0f %s\n", t, sui_mode_name(M.shown), M.ovr,
                                 sui_mode_name(M.ovr_mode), M.idle_s, M.why);
    }
    return 0;
}

// Now Playing story (15 fps raw RGB24): music starts, wake word ducks it, skip, swipe away, book
int cmd_music_story(void)
{
    static uint8_t rgb[SUI_W * SUI_H * 3];
    const float dt = 1 / 15.f;
    for (int f = 0; f < 15 * 34; f++) {
        float t = f * dt;
        if (fabsf(t - 1.5f) < dt / 2) music_song(true);                       // "Hey Orvo, play Night Roads"
        bool conv = (t >= 8.f && t < 11.5f);                                   // wake word: face, music ducked
        if (fabsf(t - 8.0f) < dt / 2) { face_anim_go(&A, EXPR_LISTENING); MU.playing = false; MU.version++; }
        if (fabsf(t - 9.5f) < dt / 2) face_anim_go(&A, EXPR_TALKING);
        if (fabsf(t - 11.5f) < dt / 2) face_anim_go(&A, EXPR_HAPPY);
        if (fabsf(t - 12.4f) < dt / 2) { MU.playing = true; MU.version++; }   // resumes after the reply
        if (fabsf(t - 21.0f) < dt / 2) { sui_gesture_t g = {SUI_G_TAP, 652, 372}; sui_mgr_gesture(&M, &g);
                                         snprintf(MU.title, sizeof(MU.title), "Neon Coastline"); MU.pos_ms = 0; MU.dur_ms = 187000; MU.version++; }
        if (fabsf(t - 24.0f) < dt / 2) { sui_gesture_t g = {SUI_G_SWIPE_R, 400, 240}; sui_mgr_gesture(&M, &g); }   // swipe it away
        if (fabsf(t - 27.0f) < dt / 2) { sui_gesture_t g = {SUI_G_SWIPE_L, 400, 240}; sui_mgr_gesture(&M, &g); }   // face -> calendar
        if (fabsf(t - 29.0f) < dt / 2) { sui_gesture_t g = {SUI_G_SWIPE_L, 400, 240}; sui_mgr_gesture(&M, &g); }   // -> Now Playing
        C.now = base_now + (time_t)t;
        const uint16_t *fb = step(dt, conv, false);
        to_rgb(fb, rgb);
        fwrite(rgb, 1, sizeof(rgb), stdout);
        if (f % 15 == 0) fprintf(stderr, "t=%4.1f shown=%-8s ovr=%d(%s) %s\n", t, sui_mode_name(M.shown), M.ovr, sui_mode_name(M.ovr_mode), M.why);
    }
    return 0;
}
