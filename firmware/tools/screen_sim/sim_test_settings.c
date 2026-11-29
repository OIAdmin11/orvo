// sim_test_settings.c -- logic checks for Settings: Wi-Fi page, setup wizard, every section, quick menu.
#include "sim_priv.h"

// Settings: Wi-Fi page, first-run wizard, every section, sub pages, quick menu
void test_settings(void)
{
    // ---- Settings > Wi-Fi
    {
        sui_cfg_t c2;
        sui_cfg_defaults(&c2);
        sui_mgr_t q;
        sui_mgr_init(&q, &c2);
        wifi_sample(true, false);
        q.wifi = &W;
        CHECK(sui_mode_parse("settings", &(sui_mode_t){0}));
        sui_mode_t md;
        CHECK(sui_mode_parse("wifi", &md) && md == SUI_MODE_SETTINGS);
        CHECK(sui_voice_command("open the wi-fi settings") == SUI_VC_SETTINGS);
        CHECK(sui_voice_command("show me settings") == SUI_VC_SETTINGS);
#define QT(n) for (int i_ = 0; i_ < (n); i_++) sui_mgr_tick(&q, 0.05f, false, false, 3)
        QT(5);
        // carousel: face -> calendar -> settings (no music loaded)
        sui_gesture_t sl = {SUI_G_SWIPE_L, 400, 240}, sr = {SUI_G_SWIPE_R, 400, 240};
        sui_mgr_gesture(&q, &sl); QT(20);
        CHECK(q.shown == SUI_MODE_CALENDAR);
        sui_mgr_gesture(&q, &sl); QT(20);
        CHECK(q.shown == SUI_MODE_SETTINGS);
        CHECK(sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_SCAN);        // a scan when it opens
        CHECK(sui_mgr_take_wifi_req(&q) == 0);
        sui_mgr_gesture(&q, &sl); QT(5);
        CHECK(q.shown == SUI_MODE_SETTINGS);                          // end of the carousel
        sui_gesture_t lp = {SUI_G_LONG, 400, 240};
        sui_mgr_gesture(&q, &lp);
        CHECK(!q.menu);                                               // no quick menu over Settings
        // tap a secure network -> keyboard; type; join
        sui_gesture_t row = {SUI_G_TAP, 560, 174 + 56 + 28};
        sui_mgr_gesture(&q, &row); QT(2);
        CHECK(q.set.page == SUI_SET_KB && !strcmp(q.set.kb_ssid, "Guest Wi-Fi"));
        sui_mgr_gesture(&q, &sr); QT(20);
        CHECK(q.shown == SUI_MODE_SETTINGS && q.set.page == SUI_SET_KB);   // swipes don't leave mid-typing
        sui_mgr_t *saveM = &M;
        (void)saveM;
        float x, y;
        const char *pw = "aB3$ x";
        for (const char *p = pw; *p; p++) {
            int c = (unsigned char)*p;
            if (c == 'B') { sui_settings_key_pos(q.set.layer, 1, &x, &y); sui_gesture_t t = {SUI_G_TAP, x, y}; sui_mgr_gesture(&q, &t); q.set.shift_tap_t = 1.f; }
            if (c == '$') { sui_settings_key_pos(q.set.layer, 2, &x, &y); sui_gesture_t t = {SUI_G_TAP, x, y}; sui_mgr_gesture(&q, &t); }
            if (c == ' ' && q.set.layer == 3) { sui_settings_key_pos(3, 2, &x, &y); sui_gesture_t t = {SUI_G_TAP, x, y}; sui_mgr_gesture(&q, &t); }
            CHECK(sui_settings_key_pos(q.set.layer, c, &x, &y));
            sui_gesture_t t = {SUI_G_TAP, x, y};
            sui_mgr_gesture(&q, &t);
        }
        CHECK(!strcmp(q.set.text, "aB3$ x"));
        sui_settings_key_pos(q.set.layer, 8, &x, &y);
        sui_gesture_t bk = {SUI_G_TAP, x, y};
        sui_mgr_gesture(&q, &bk);
        CHECK(!strcmp(q.set.text, "aB3$ "));
        sui_gesture_t join = {SUI_G_TAP, 636 + 70, 84 + 31};
        sui_mgr_gesture(&q, &join);
        CHECK(q.set.page == SUI_SET_KB);                              // < 8 characters: not yet
        snprintf(q.set.text, sizeof(q.set.text), "Sunflower26");
        sui_mgr_gesture(&q, &join);
        CHECK(q.set.page == SUI_SET_JOIN);
        uint32_t rq = sui_mgr_take_wifi_req(&q);
        CHECK((rq & SUI_WIFI_REQ_CONNECT) && !strcmp(q.set.join_ssid, "Guest Wi-Fi") && !strcmp(q.set.join_pass, "Sunflower26"));
        // the device switches networks: down, then up on the new one
        W.connected = false; snprintf(W.ssid, sizeof(W.ssid), "Guest Wi-Fi"); W.version++;
        QT(10);
        CHECK(q.set.join_state == 0);
        W.connected = true; W.version++;
        QT(10);
        CHECK(q.set.join_state == 1);
        QT(80);
        CHECK(q.set.page == SUI_SET_PAIR);                            // online: how to pair with Home Assistant
        sui_gesture_t done = {SUI_G_TAP, 400, 100 + 226 + 25};
        sui_mgr_gesture(&q, &done);
        CHECK(q.set.page == SUI_SET_HOME);
        // wrong password
        sui_gesture_t row0 = {SUI_G_TAP, 560, 174 + 28};
        sui_mgr_gesture(&q, &row0);
        snprintf(q.set.text, sizeof(q.set.text), "wrongpass");
        sui_mgr_gesture(&q, &join);
        W.connected = false; snprintf(W.ssid, sizeof(W.ssid), "Home Wi-Fi"); W.reason = 15; W.version++;
        QT(50);
        CHECK(q.set.join_state == 2);
        sui_gesture_t again = {SUI_G_TAP, 130 + 48 + 234 + 100, 100 + 226 + 25};
        sui_mgr_gesture(&q, &again);
        CHECK(q.set.page == SUI_SET_KB && !strcmp(q.set.text, "wrongpass"));
        // open network: joins straight away
        sui_gesture_t cancel = {SUI_G_TAP, 700, 43};
        sui_mgr_gesture(&q, &cancel);
        CHECK(q.set.page == SUI_SET_HOME);
        W.reason = 0; W.connected = true; W.version++;
        sui_gesture_t open = {SUI_G_TAP, 560, 174 + 56 * 3 + 28};   // "Corner Cafe"
        sui_mgr_gesture(&q, &open);
        CHECK(q.set.page == SUI_SET_JOIN && !strcmp(q.set.join_ssid, "Corner Cafe") && !q.set.join_pass[0]);
        sui_mgr_take_wifi_req(&q);
        sui_gesture_t outside = {SUI_G_TAP, 30, 460};
        sui_mgr_gesture(&q, &outside);
        CHECK(q.set.page == SUI_SET_HOME);
        // forget -> confirm -> request
        sui_gesture_t fg = {SUI_G_TAP, 100, 417};
        sui_mgr_gesture(&q, &fg);
        CHECK(q.set.page == SUI_SET_FORGET);
        sui_gesture_t fok = {SUI_G_TAP, 130 + 48 + 234 + 100, 100 + 226 + 25};
        sui_mgr_gesture(&q, &fok);
        CHECK(sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_FORGET);
        // list scrolls (8 rows, 5 visible)
        sui_gesture_t su = {SUI_G_SWIPE_U, 560, 300}, sd = {SUI_G_SWIPE_D, 560, 300};
        sui_mgr_gesture(&q, &su);
        CHECK(q.set.scroll == 3);
        sui_mgr_gesture(&q, &sd);
        CHECK(q.set.scroll == 0);
        // close button -> face
        sui_gesture_t cl = {SUI_G_TAP, 748, 54};
        sui_mgr_gesture(&q, &cl); QT(20);
        CHECK(q.shown == SUI_MODE_FACE);
        // ---- first-run setup wizard: comes up by itself, stays, and swipes don't leave it
        sui_mgr_clear(&q, "test");
        q.set.required = true; q.set.wiz = SUI_WIZ_WELCOME;
        QT(20);
        CHECK(q.shown == SUI_MODE_SETTINGS);
        for (int i = 0; i < 3000; i++) sui_mgr_tick(&q, 0.1f, false, false, 3);
        CHECK(q.shown == SUI_MODE_SETTINGS && q.set.wiz == SUI_WIZ_WELCOME);
        sui_mgr_gesture(&q, &sr); QT(20);
        CHECK(q.shown == SUI_MODE_SETTINGS);
        sui_gesture_t start = {SUI_G_TAP, 400, 400};
        sui_mgr_gesture(&q, &start); QT(4);
        CHECK(q.set.wiz == SUI_WIZ_LANG);
        sui_gesture_t wnext = {SUI_G_TAP, 710, 55}, wback = {SUI_G_TAP, 570, 55};
        sui_mgr_gesture(&q, &wnext); QT(4);
        CHECK(q.set.wiz == SUI_WIZ_WIFI && (sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_SCAN));
        sui_mgr_gesture(&q, &wback); QT(4);
        CHECK(q.set.wiz == SUI_WIZ_LANG);
        sui_mgr_gesture(&q, &sl); QT(4);                              // swipe left = Next
        CHECK(q.set.wiz == SUI_WIZ_WIFI);
        // a conversation shows the face, then setup comes back on the same page
        sui_gesture_t row1 = {SUI_G_TAP, 560, 174 + 56 + 28};
        sui_mgr_gesture(&q, &row1);
        CHECK(q.set.page == SUI_SET_KB);
        snprintf(q.set.text, sizeof(q.set.text), "half typed");
        for (int i = 0; i < 20; i++) sui_mgr_tick(&q, 0.05f, true, false, 3);
        CHECK(q.shown == SUI_MODE_FACE);
        for (int i = 0; i < 260; i++) sui_mgr_tick(&q, 0.05f, false, false, 3);
        CHECK(q.shown == SUI_MODE_SETTINGS && q.set.page == SUI_SET_KB && !strcmp(q.set.text, "half typed"));
        sui_mgr_gesture(&q, &cancel);
        CHECK(q.set.page == SUI_SET_HOME && q.set.wiz == SUI_WIZ_WIFI);
        // join an open network: once it's online the wizard moves on to the time zone
        W.connected = true; snprintf(W.ssid, sizeof(W.ssid), "Home Wi-Fi"); W.version++;
        sui_gesture_t cafe = {SUI_G_TAP, 560, 174 + 56 * 3 + 28};
        sui_mgr_gesture(&q, &cafe);
        CHECK(q.set.page == SUI_SET_JOIN);
        W.connected = false; snprintf(W.ssid, sizeof(W.ssid), "Corner Cafe"); W.version++; QT(10);
        W.connected = true; W.version++; QT(80);
        CHECK(q.set.wiz == SUI_WIZ_TIME && q.set.page == SUI_SET_HOME);
        sui_mgr_take_wifi_req(&q);
        sui_gesture_t tz2 = {SUI_G_TAP, 560, 104 + 16 + 2 * 64 + 30};
        sui_mgr_gesture(&q, &tz2);
        CHECK(!strcmp(q.cfg.tz, "America/Denver") && (sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_CFG));
        sui_gesture_t h24 = {SUI_G_TAP, 24 + 20 + 134 + 60, 104 + 352 - 46};
        sui_mgr_gesture(&q, &h24);
        CHECK(q.cfg.h24);
        sui_mgr_gesture(&q, &wnext); QT(4);
        CHECK(q.set.wiz == SUI_WIZ_HA);
        QT(40);
        CHECK(q.set.wiz == SUI_WIZ_HA);                               // waits for Home Assistant...
        W.ha_paired = true; W.version++; QT(70);
        CHECK(q.set.wiz == SUI_WIZ_PRIVACY);                          // ...and moves on when it connects
        sui_mgr_gesture(&q, &wnext); QT(4);
        CHECK(q.set.wiz == SUI_WIZ_DONE);
        sui_gesture_t fin = {SUI_G_TAP, 400, 430};
        sui_mgr_gesture(&q, &fin); QT(30);
        CHECK(!q.set.required && (sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_SETUP_DONE) && q.shown == SUI_MODE_FACE);
        q.cfg.h24 = false;
        // ---- settings sections
        sui_mgr_request(&q, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0); QT(20);
        sui_gesture_t tab_sound = {SUI_G_TAP, 268 + 54 * 1 + 25, 54}, tab_display = {SUI_G_TAP, 268 + 54 * 2 + 25, 54},
                      tab_voice = {SUI_G_TAP, 268 + 54 * 3 + 25, 54}, tab_time = {SUI_G_TAP, 268 + 54 * 4 + 25, 54},
                      tab_reset = {SUI_G_TAP, 268 + 54 * 7 + 25, 54}, tab_wifi = {SUI_G_TAP, 268 + 25, 54};
        sui_mgr_gesture(&q, &tab_sound); QT(10);
        CHECK(q.set.sec == SUI_SEC_SOUND);
        int vol0 = q.cfg.volume;
        sui_gesture_t vplus = {SUI_G_TAP, 24 + 752 - 128, 146};
        sui_mgr_gesture(&q, &vplus);
        uint32_t rq2 = sui_mgr_take_wifi_req(&q);
        CHECK(q.cfg.volume == vol0 + 10 && (rq2 & SUI_WIFI_REQ_CFG) && (rq2 & SUI_WIFI_REQ_VOL_TEST));
        sui_gesture_t r2 = {SUI_G_TAP, 700, 146 + 64};
        bool snd0 = q.cfg.sounds;
        sui_mgr_gesture(&q, &r2);
        CHECK(q.cfg.sounds != snd0);
        sui_mgr_gesture(&q, &r2);
        sui_mgr_gesture(&q, &tab_voice); QT(10);
        sui_gesture_t r1 = {SUI_G_TAP, 700, 146}, r_priv = {SUI_G_TAP, 700, 146 + 192};
        CHECK(q.cfg.listen_wait == SUI_LISTEN_OFF);
        sui_mgr_gesture(&q, &r1);
        CHECK(q.cfg.mic_off);
        sui_mgr_gesture(&q, &r1);
        sui_mgr_gesture(&q, &r_priv);
        CHECK(q.cfg.privacy && !q.cfg.mic_off);
        sui_mgr_gesture(&q, &r1);                                     // mic switch is locked while private
        CHECK(!q.cfg.mic_off);
        sui_mgr_gesture(&q, &r_priv);
        CHECK(!q.cfg.privacy);
        // display: schedule editor
        sui_mgr_gesture(&q, &tab_display); QT(10);
        sui_gesture_t su2 = {SUI_G_SWIPE_U, 400, 300};
        sui_mgr_gesture(&q, &su2);
        CHECK(q.set.sec_scroll == 1);
        sui_gesture_t r5 = {SUI_G_TAP, 400, 146 + 4 * 64};
        sui_mgr_gesture(&q, &r5); QT(4);
        CHECK(q.set.sub == SUI_SUB_SCHED);
        int nr0 = q.cfg.n_rules;
        sui_gesture_t add = {SUI_G_TAP, 300, 104 + 64 + 32 + 64 * nr0};
        sui_mgr_gesture(&q, &add);
        CHECK(q.set.sub == SUI_SUB_RULE && q.cfg.n_rules == nr0 + 1);
        sui_gesture_t fplus = {SUI_G_TAP, 24 + 752 - 56, 104 + 64 + 32 + 64};
        sui_mgr_gesture(&q, &fplus);
        CHECK(q.cfg.rules[nr0].start_min == 21 * 60 + 30);
        sui_gesture_t sun = {SUI_G_TAP, 24 + 752 - 28 - (7 * 50 + 6 * 8) + 25, 104 + 64 + 32 + 192};
        sui_mgr_gesture(&q, &sun);
        CHECK(q.cfg.rules[nr0].days == 0x7E);
        sui_gesture_t sback = {SUI_G_TAP, 80, 134};
        sui_mgr_gesture(&q, &sback);
        CHECK(q.set.sub == SUI_SUB_SCHED);
        sui_mgr_gesture(&q, &sr);                                     // swipe right = back
        CHECK(q.set.sub == SUI_SUB_NONE && q.shown == SUI_MODE_SETTINGS);
        // time zone picker (two columns)
        sui_mgr_gesture(&q, &tab_time); QT(10);
        sui_mgr_gesture(&q, &r1);
        CHECK(q.set.sub == SUI_SUB_TZ);
        sui_gesture_t tz5 = {SUI_G_TAP, 600, 104 + 64 + 28};
        sui_mgr_gesture(&q, &tz5);
        CHECK(!strcmp(q.cfg.tz, sui_tz_get(5)->id) && q.set.sub == SUI_SUB_NONE);
        // factory reset asks first
        sui_mgr_gesture(&q, &tab_reset); QT(10);
        sui_gesture_t rbtn = {SUI_G_TAP, 400, 104 + 294};
        sui_mgr_gesture(&q, &rbtn);
        CHECK(q.set.sub == SUI_SUB_RESET && !(sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_RESET));
        sui_gesture_t erase = {SUI_G_TAP, 529, 351};
        sui_mgr_gesture(&q, &erase);
        CHECK(sui_mgr_take_wifi_req(&q) & SUI_WIFI_REQ_RESET);
        sui_mgr_gesture(&q, &tab_wifi);                               // first tap closes the sheet
        sui_mgr_gesture(&q, &tab_wifi); QT(10);
        CHECK(q.set.sec == SUI_SEC_WIFI && q.set.sub == SUI_SUB_NONE);
        CHECK(sui_tz_find("America/Chicago") == 0 && sui_tz_find("Nope/Nowhere") < 0);
        // not required: closes itself after 90 s untouched on the home page
        q.set.required = false;
        sui_mgr_request(&q, SUI_MODE_SETTINGS, SUI_SRC_TOUCH, false, 0);
        QT(20);
        sui_mgr_gesture(&q, &cancel);
        CHECK(q.shown == SUI_MODE_SETTINGS && q.set.page == SUI_SET_HOME);
        for (int i = 0; i < 950; i++) sui_mgr_tick(&q, 0.1f, false, false, 3);
        CHECK(q.shown == SUI_MODE_FACE);
        // Now Playing -> swipe left -> Settings
        sui_mgr_set_music(&q, true, true, false, 50);
        sui_mgr_request(&q, SUI_MODE_MUSIC, SUI_SRC_TOUCH, false, 0);
        QT(20);
        sui_mgr_gesture(&q, &sl); QT(20);
        CHECK(q.shown == SUI_MODE_SETTINGS);
        sui_mgr_gesture(&q, &sr); QT(20);
        CHECK(q.shown == SUI_MODE_MUSIC);
        // the quick menu's gear
        sui_mgr_request(&q, SUI_MODE_FACE, SUI_SRC_TOUCH, false, 0); QT(20);
        sui_mgr_gesture(&q, &lp);
        CHECK(q.menu);
        sui_gesture_t gear = {SUI_G_TAP, (800 - 620) / 2 + 620 - 52, 84 + 40};
        sui_mgr_gesture(&q, &gear); QT(20);
        CHECK(q.shown == SUI_MODE_SETTINGS);
#undef QT
    }
}
