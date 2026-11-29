// screen_sim -- renders Orvo's screen modes on a PC with the exact firmware code
// (components/screen_ui + components/face_core). Writes PPM stills and raw video frames.
//
//   screen_sim stills <outdir>           one still per mode / overlay (docs/screens/*.png)
//   screen_sim story  > frames.rgb       scripted 75 s story at 15 fps (pipe into ffmpeg)
//   screen_sim test                      logic checks for the mode manager / schedule / parser /
//                                        Now Playing / music resampler
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "face_core.h"
#include "screen_ui.h"
#include "orvo_music_dsp.h"

static uint16_t face_fb[FACE_W * FACE_H], photo_fb[SUI_W * SUI_H], cal_fb[SUI_W * SUI_H], out_fb[SUI_W * SUI_H], backdrop[SUI_W * SUI_H];
static uint8_t scratch[FACE_W * FACE_H];
static float rowcov[FACE_W + 2];
static face_renderer_t R;
static face_scene_t scene;
static face_anim_t A;
static uint8_t *tmp;
static sui_img_t slotA, slotB;
static uint16_t *photos[2];
static sui_show_t show;
static sui_calendar_t cal;
static sui_mgr_t M;
static sui_ctx_t C;
static uint16_t mus_fb[SUI_W * SUI_H], mus_static[SUI_W * SUI_H], mus_bg[SUI_W * SUI_H];
static uint16_t *art_album, *art_book;
static sui_music_t MU;

static uint16_t *load_art(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing %s (run make_samples.py)\n", path); exit(1); }
    uint16_t *p = malloc(SUI_ART_W * SUI_ART_H * 2);
    if (fread(p, 2, SUI_ART_W * SUI_ART_H, f) != SUI_ART_W * SUI_ART_H) { fprintf(stderr, "short %s\n", path); exit(1); }
    fclose(f);
    return p;
}

// sample tracks (made up)
static void music_song(bool playing)
{
    memset(&MU, 0, sizeof(MU));
    MU.active = true; MU.connected = true; MU.playing = playing; MU.book = false;
    MU.can_prev = MU.can_next = MU.can_seek = true;
    snprintf(MU.title, sizeof(MU.title), "Golden Hour Drive");
    snprintf(MU.artist, sizeof(MU.artist), "The Lanterns");
    snprintf(MU.album, sizeof(MU.album), "Night Roads");
    MU.pos_ms = 83000; MU.dur_ms = 214000; MU.volume = 55;
    MU.art = art_album; MU.art_version = 1; MU.version++;
}

static void music_book(bool playing)
{
    memset(&MU, 0, sizeof(MU));
    MU.active = true; MU.connected = true; MU.playing = playing; MU.book = true;
    MU.can_prev = MU.can_next = MU.can_seek = true;
    snprintf(MU.title, sizeof(MU.title), "Chapter 7: The Lighthouse Keeper\xE2\x80\x99s Log");
    snprintf(MU.artist, sizeof(MU.artist), "M. A. Reyes");
    snprintf(MU.album, sizeof(MU.album), "The Tidekeeper");
    MU.pos_ms = 1234000; MU.dur_ms = 2711000; MU.volume = 40;
    MU.art = art_book; MU.art_version = 2; MU.version += 7;
}

static uint16_t *load565(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing %s (run make_samples.py)\n", path); exit(1); }
    uint16_t *p = malloc(SUI_PHOTO_W * SUI_PHOTO_H * 2);
    if (fread(p, 2, SUI_PHOTO_W * SUI_PHOTO_H, f) != SUI_PHOTO_W * SUI_PHOTO_H) { fprintf(stderr, "short %s\n", path); exit(1); }
    fclose(f);
    return p;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc(n + 1);
    if (fread(b, 1, n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    b[n] = 0;
    fclose(f);
    return b;
}

static void to_rgb(const uint16_t *fb, uint8_t *rgb)
{
    for (int i = 0; i < SUI_W * SUI_H; i++) {
        uint16_t c = fb[i];
        int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        rgb[i * 3] = (uint8_t)((r << 3) | (r >> 2));
        rgb[i * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
        rgb[i * 3 + 2] = (uint8_t)((b << 3) | (b >> 2));
    }
}

static void write_ppm(const char *path, const uint16_t *fb)
{
    static uint8_t rgb[SUI_W * SUI_H * 3];
    to_rgb(fb, rgb);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", SUI_W, SUI_H);
    fwrite(rgb, 1, sizeof(rgb), f);
    fclose(f);
    fprintf(stderr, "wrote %s\n", path);
}

// a tiny "loader": decodes instantly from the two samples (the device does this in a task)
static void loader(void)
{
    if (show.want >= 0 && (show.nxt->idx != show.want || !show.nxt->ok)) {
        memcpy(show.nxt->px, photos[show.want % 2], SUI_PHOTO_W * SUI_PHOTO_H * 2);
        show.nxt->idx = show.want;
        show.nxt->ok = true;
    }
}

static time_t base_now;
static void setup(const char *samples)
{
    setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
    tzset();
    struct tm tm = {.tm_year = 126, .tm_mon = 10, .tm_mday = 16, .tm_hour = 8, .tm_min = 12, .tm_isdst = -1};
    base_now = mktime(&tm);                              // Monday Nov 16 2026, 8:12 AM Chicago
    size_t pool_n = face_can_cache_bytes();
    face_renderer_init(&R, face_fb, scratch, rowcov, malloc(pool_n), pool_n);
    face_anim_init(&A, EXPR_HAPPY, 42u);
    tmp = malloc(sui_gfx_tmp_bytes());
    char p[512];
    snprintf(p, sizeof(p), "%s/sunset.rgb565", samples); photos[0] = load565(p);
    snprintf(p, sizeof(p), "%s/beach.rgb565", samples); photos[1] = load565(p);
    slotA.px = malloc(SUI_PHOTO_W * SUI_PHOTO_H * 2);
    slotB.px = malloc(SUI_PHOTO_W * SUI_PHOTO_H * 2);
    sui_show_init(&show, &slotA, &slotB, 7);
    sui_show_reset(&show, 24, false);
    snprintf(p, sizeof(p), "%s/calendar.json", samples);
    char *js = slurp(p);
    int64_t now_hint;
    int n = sui_calendar_parse(&cal, js, &now_hint);
    cal.updated = base_now - 4 * 60;
    fprintf(stderr, "calendar: %d events, %d calendars\n", n, cal.n_cals);
    free(js);
    sui_gfx_t g;
    sui_gfx_init(&g, backdrop, tmp);
    sui_view_backdrop(&g, 0.f);
    sui_cfg_t cfg;
    sui_cfg_defaults(&cfg);
    sui_mgr_init(&M, &cfg);
    memset(&C, 0, sizeof(C));
    C.face = face_fb; C.photo_frame = photo_fb; C.cal_frame = cal_fb; C.out = out_fb; C.backdrop = backdrop; C.tmp = tmp;
    C.cal = &cal; C.cal_version = 1; C.show = &show; C.addr = "http://orvo.local"; C.now = base_now;
    snprintf(p, sizeof(p), "%s/album.rgb565", samples); art_album = load_art(p);
    snprintf(p, sizeof(p), "%s/book.rgb565", samples); art_book = load_art(p);
    C.music = &MU; C.music_frame = mus_fb; C.music_static = mus_static; C.music_bg = mus_bg;
}

static bool face_frame(float dt)
{
    face_anim_update(&A, dt);
    face_anim_build(&A, &scene);
    face_rect_t d;
    return face_render(&R, &scene, &d);
}

static const uint16_t *step(float dt, bool conv, bool hold)
{
    bool fc = face_frame(dt);
    if (MU.active && MU.playing && MU.dur_ms) { MU.pos_ms += (uint32_t)(dt * 1000.f); if (MU.pos_ms > MU.dur_ms) MU.pos_ms = MU.dur_ms; }
    sui_mgr_set_music(&M, MU.active, MU.playing, MU.book, MU.volume);
    sui_mgr_tick(&M, dt, conv, hold, show.n);
    sui_show_tick(&show, dt, M.shown == SUI_MODE_PHOTOS, M.paused, M.cfg.photo_s);
    loader();
    bool ch;
    return sui_compose(&M, &C, dt, fc, &ch);
}

static void run(float secs, bool conv) { for (float t = 0; t < secs; t += 1 / 30.f) step(1 / 30.f, conv, false); }

static int cmd_stills(const char *dir)
{
    char p[600];
    // 1. face
    run(2.0f, false);
    snprintf(p, sizeof(p), "%s/1-face.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    // 2. calendar (requested by voice/touch), settled
    sui_mgr_request(&M, SUI_MODE_CALENDAR, SUI_SRC_TOUCH, false, 0);
    for (int i = 0; i < 9; i++) step(1 / 30.f, false, false);
    snprintf(p, sizeof(p), "%s/5-transition-face-to-calendar.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
    run(3.0f, false);
    snprintf(p, sizeof(p), "%s/2-calendar.ppm", dir); write_ppm(p, step(1 / 30.f, false, false));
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
    sui_calendar_t empty;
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
    return 0;
}

// the scripted story for the demo video (15 fps raw RGB24 on stdout)
static int cmd_story(void)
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
static int cmd_music_story(void)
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
        if (fabsf(t - 24.0f) < dt / 2) { sui_gesture_t g = {SUI_G_SWIPE_L, 400, 240}; sui_mgr_gesture(&M, &g); }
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

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); fails++; } else passes++; } while (0)
static int cmd_test(void)
{
    int fails = 0, passes = 0;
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
        // swipe away: back to normal, and it stays away while the same session plays
        sui_gesture_t sw = {SUI_G_SWIPE_L, 400, 240};
        sui_mgr_gesture(&q, &sw);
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
    // ---- music resampler: 48 kHz -> 16 kHz keeps 1 kHz, removes 12 kHz (would alias to 4 kHz)
    {
        static int16_t in[48000 * 2], out[16000];
        odsp_dec_t d;
        for (int pass = 0; pass < 2; pass++) {
            float fr = pass == 0 ? 1000.f : 12000.f;
            for (int i = 0; i < 48000; i++) {
                int16_t v = (int16_t)(16000 * sinf(6.2831853f * fr * i / 48000.f));
                in[2 * i] = in[2 * i + 1] = v;
            }
            odsp_init(&d);
            int n = odsp_process(&d, in, 48000, 2, out);
            double e = 0;
            for (int i = 4000; i < n; i++) e += (double)out[i] * out[i];
            double rms = sqrt(e / (n - 4000));
            if (pass == 0) CHECK(n == 16000 && rms > 16000 * 0.70 && rms < 16000 * 0.72);
            else CHECK(rms < 16000 * 0.707 * 0.01);        // < -40 dB
        }
        // volume curve + click-free ramp to silence
        CHECK(odsp_volume_gain_q15(100) == 32768 && odsp_volume_gain_q15(50) == 8192 && odsp_volume_gain_q15(0) == 0);
        odsp_set_volume(&d, 0, 1);
        odsp_process(&d, in, 4800, 2, out);
        CHECK(d.gain == 0);
    }
    fprintf(stderr, "%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
    const char *samples = getenv("SAMPLES") ? getenv("SAMPLES") : "samples";
    if (argc >= 2 && !strcmp(argv[1], "test")) return cmd_test();
    setup(samples);
    if (argc >= 3 && !strcmp(argv[1], "stills")) return cmd_stills(argv[2]);
    if (argc >= 2 && !strcmp(argv[1], "story")) return cmd_story();
    if (argc >= 2 && !strcmp(argv[1], "music-story")) return cmd_music_story();
    fprintf(stderr, "usage: screen_sim stills <dir> | story | music-story | test\n");
    return 2;
}
