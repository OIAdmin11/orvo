// screen_app.c -- device side of Orvo's screen modes (see components/screen_ui for the
// portable logic + drawing, which also runs in tools/screen_sim on a PC).
//
// Threads:
//   render task (core 1)  screen_app_frame(): drains the command queue, ticks the mode manager
//                         and the slideshow, composes the frame, publishes a status snapshot
//   "photoload"           decodes the next photo (hardware JPEG) into the spare slot, and the
//                         Now Playing cover art when it changes
//   "touch"               polls the GT911 at ~60 Hz, turns samples into gestures
//   "scrwork"             chimes, backlight, saving settings (slow I/O off the render loop)
//   "wifiwork"            Settings > Wi-Fi: scans (block a few seconds), save + connect, forget
//   any (web, console, voice)  screen_app_command / config / calendar -> queue + mailboxes
// (split: screen app core: start-up, per-frame composition, commands from other tasks.)
#include "screen_app_priv.h"

#define VOICE_DEDUPE_US (15 * 1000000LL)

static const char *TAG = "screen";

bool s_ready;
face_voice_t *s_voice;
QueueHandle_t s_cmdq;
QueueHandle_t s_workq;
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
SemaphoreHandle_t s_cal_mu;
SemaphoreHandle_t s_cfg_mu;
SemaphoreHandle_t s_load_mu;
app_cfg_t s_cfg;                 // guarded by s_cfg_mu (writers: web/console/render)
volatile bool s_cfg_dirty;       // render task picks up s_cfg
sui_mgr_t s_mgr;
static sui_ctx_t s_ctx;
sui_show_t *s_show;
static sui_img_t s_slot[2];
sui_calendar_t *s_cal;
sui_calendar_t *s_cal_stage;
volatile uint32_t s_cal_version = 1;
static uint32_t s_photos_seen = 0xFFFFFFFF;
static volatile bool s_photos_reset;
uint8_t s_bad[SUI_SHOW_MAX / 8];
snap_t s_snap;
TaskHandle_t s_loader;
bool s_touch_ok;
static char s_addr[48] = "http://orvo.local";
static struct { sui_vc_t vc; int64_t at; } s_last_local;
// Now Playing
sui_music_t s_mus;
uint16_t *s_art_px[2];           // front (on screen) / back (loader decodes into it)
int s_art_front;
volatile uint32_t s_art_ready;   // music art_version the back buffer now holds (0 = none)
volatile bool s_art_none;uint32_t s_art_req;
uint8_t *s_art_jpg;
// Settings > Wi-Fi: s_wifi is the render task's model; the wifi worker hands scan results over
sui_wifi_t s_wifi;
QueueHandle_t s_wifiq;
SemaphoreHandle_t s_wifi_mu;
bool s_setup_done;
static void on_voice(face_voice_ev_t ev, const char *text, void *ctx)
{
    if (ev == FV_EV_TRANSCRIPT && text) orvo_music_note_transcript(text);   // "pause the music": no auto-resume
    if (ev == FV_EV_TRANSCRIPT && text) scr_weather_heard(text);            // "will it rain?": the weather card
    if (ev != FV_EV_TRANSCRIPT || !text || !s_cfg.ui.voice_local) return;
    bool priv = s_cfg.ui.privacy;
    sui_vc_t vc = sui_voice_command(text);
    if (vc == SUI_VC_NONE) return;
    cmd_t c = {.src = SUI_SRC_VOICE};
    switch (vc) {
    case SUI_VC_FACE: c.kind = CMD_MODE; c.mode = SUI_MODE_FACE; c.arg = -1; break;
    case SUI_VC_PHOTOS: c.kind = CMD_MODE; c.mode = SUI_MODE_PHOTOS; c.arg = -1; break;
    case SUI_VC_CALENDAR: c.kind = CMD_MODE; c.mode = SUI_MODE_CALENDAR; c.arg = -1; break;
    case SUI_VC_MUSIC: c.kind = CMD_MODE; c.mode = SUI_MODE_MUSIC; c.arg = -1; break;
    case SUI_VC_SETTINGS: c.kind = CMD_MODE; c.mode = SUI_MODE_SETTINGS; c.arg = -1; break;
    case SUI_VC_NEXT: c.kind = CMD_SKIP; c.arg = 1; break;
    case SUI_VC_PREV: c.kind = CMD_SKIP; c.arg = -1; break;
    case SUI_VC_PAUSE: c.kind = CMD_PAUSE; c.arg = 1; break;
    case SUI_VC_RESUME: c.kind = CMD_PAUSE; c.arg = 0; break;
    case SUI_VC_QUIET: case SUI_VC_UNQUIET: screen_app_set_quiet(vc == SUI_VC_QUIET, "voice"); return;
    default: return;
    }
    portENTER_CRITICAL(&s_mux);
    s_last_local.vc = vc;
    s_last_local.at = esp_timer_get_time();
    portEXIT_CRITICAL(&s_mux);
    if (priv) ESP_LOGI(TAG, "voice (on device): command %d", (int)vc);   // privacy mode: no words in the log
    else ESP_LOGI(TAG, "voice (on device): \"%s\"", text);
    post_cmd(&c);
}

// the hub's intent for the same sentence arrives a moment later: don't do it twice
bool scr_voice_dupe(sui_vc_t vc)
{
    portENTER_CRITICAL(&s_mux);
    bool d = s_last_local.vc == vc && esp_timer_get_time() - s_last_local.at < VOICE_DEDUPE_US;
    portEXIT_CRITICAL(&s_mux);
    return d;
}

/* ------------------------------------------------------------------ time */
void scr_apply_tz(const char *tz)
{
    setenv("TZ", tz && tz[0] ? tz : DEFAULT_TZ, 1);
    tzset();
}
   // after 2026-01-01

/* ------------------------------------------------------------------ start */
static void *psram(size_t n, const char *what)
{
    void *p = heap_caps_aligned_calloc(64, 1, n, MALLOC_CAP_SPIRAM);
    if (!p) ESP_LOGE(TAG, "out of PSRAM for %s", what);
    return p;
}

bool screen_app_ready(void) { return s_ready; }

esp_err_t screen_app_start(face_voice_t *voice)
{
    s_voice = voice;
    s_cfg_mu = xSemaphoreCreateMutex();
    s_cal_mu = xSemaphoreCreateMutex();
    s_load_mu = xSemaphoreCreateMutex();
    s_cmdq = xQueueCreate(16, sizeof(cmd_t));
    s_workq = xQueueCreate(8, sizeof(work_t));
    s_wifiq = xQueueCreate(4, sizeof(wifi_work_t));
    s_wifi_mu = xSemaphoreCreateMutex();
    scr_cfg_load();
    {   // a known zone id wins over the stored POSIX rule
        int z = sui_tz_find(s_cfg.ui.tz);
        if (z >= 0) snprintf(s_cfg.tz, sizeof(s_cfg.tz), "%s", sui_tz_get(z)->posix);
    }
    scr_apply_tz(s_cfg.tz);
    scr_apply_voice(&s_cfg.ui);
    {   // first-run setup done? (an Orvo that already had Wi-Fi before fw 1.5.1 counts as set up)
        nvs_handle_t h;
        uint8_t v = 0;
        bool have = false;
        if (nvs_open("orvo_scr", NVS_READONLY, &h) == ESP_OK) {
            have = nvs_get_u8(h, "setup", &v) == ESP_OK;
            nvs_close(h);
        }
        if (!have) {
            net_info_t ni;
            net_get_info(&ni);
            if (ni.ssid[0]) {
                v = 1;
                if (nvs_open("orvo_scr", NVS_READWRITE, &h) == ESP_OK) { nvs_set_u8(h, "setup", 1); nvs_commit(h); nvs_close(h); }
            }
        }
        s_setup_done = v != 0;
    }

    size_t fb = SUI_W * SUI_H * 2;
    s_ctx.photo_frame = psram(fb, "photo frame");
    s_ctx.cal_frame = psram(fb, "calendar frame");
    s_ctx.out = psram(fb, "screen frame");
    uint16_t *backdrop = psram(fb, "backdrop");
    s_ctx.tmp = psram(sui_gfx_tmp_bytes(), "blur scratch");
    s_show = psram(sizeof(sui_show_t), "slideshow");
    s_cal = psram(sizeof(sui_calendar_t), "calendar");
    s_cal_stage = psram(sizeof(sui_calendar_t), "calendar");
    s_ctx.music_frame = psram(fb, "now playing frame");
    s_ctx.music_static = psram(fb, "now playing layer");
    s_ctx.music_bg = psram(fb, "now playing backdrop");
    s_art_px[0] = psram(SUI_ART_W * SUI_ART_H * 2, "cover art");
    s_art_px[1] = psram(SUI_ART_W * SUI_ART_H * 2, "cover art");
    s_art_jpg = psram(ART_JPEG_MAX, "cover art jpeg");
    if (s_ctx.music_frame && s_ctx.music_static && s_ctx.music_bg && s_art_px[0] && s_art_px[1]) s_ctx.music = &s_mus;
    else ESP_LOGW(TAG, "no PSRAM for Now Playing: music plays without its screen");
    s_ctx.set_frame = psram(fb, "settings frame");
    s_ctx.set_static = psram(fb, "settings layer");
    if (!s_ctx.set_frame || !s_ctx.set_static) ESP_LOGW(TAG, "no PSRAM for the Settings page");
    snprintf(s_wifi.host, sizeof(s_wifi.host), "%s.local", CONFIG_ORVO_HOSTNAME);
    s_wifi.port = CONFIG_ORVO_SAT_PORT;
    snprintf(s_wifi.fw, sizeof(s_wifi.fw), "%s", esp_app_get_description()->version);
    snprintf(s_wifi.source_url, sizeof(s_wifi.source_url), "%s", CONFIG_ORVO_SOURCE_URL);
    s_ctx.wifi = &s_wifi;
    scr_weather_init();
    if (!s_ctx.photo_frame || !s_ctx.cal_frame || !s_ctx.out || !backdrop || !s_ctx.tmp || !s_show || !s_cal || !s_cal_stage)
        return ESP_ERR_NO_MEM;

    photos_init();
    for (int i = 0; i < 2; i++) {
        s_slot[i].px = photos_alloc_frame();
        if (!s_slot[i].px) return ESP_ERR_NO_MEM;
    }
    sui_show_init(s_show, &s_slot[0], &s_slot[1], (uint32_t)esp_timer_get_time() | 1u);

    sui_gfx_t g;
    sui_gfx_init(&g, backdrop, s_ctx.tmp);
    sui_view_backdrop(&g, 0.f);
    s_ctx.backdrop = backdrop;
    s_ctx.cal = s_cal;
    s_ctx.show = s_show;
    s_ctx.addr = s_addr;
    snprintf(s_addr, sizeof(s_addr), "http://%s.local", CONFIG_ORVO_HOSTNAME);
    sui_mgr_init(&s_mgr, &s_cfg.ui);
    s_mgr.wifi = &s_wifi;

    // clock: NTP (the calendar push also carries the time, in case NTP is blocked)
    esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sc.start = true;
    if (esp_netif_sntp_init(&sc) != ESP_OK) ESP_LOGW(TAG, "SNTP init failed (the clock will come from calendar pushes)");

    xTaskCreatePinnedToCore(scr_loader_task, "photoload", 6144, NULL, 3, &s_loader, 0);
    xTaskCreatePinnedToCore(scr_work_task, "scrwork", 4096, NULL, 3, NULL, 0);
    xTaskCreatePinnedToCore(scr_wifi_task, "wifiwork", 4096, NULL, 3, NULL, 0);
    scr_touch_start();
    if (voice) face_voice_set_listener(voice, on_voice, NULL);
    scr_work(WORK_BRIGHTNESS, s_cfg.ui.brightness);
    s_ready = true;
    ESP_LOGI(TAG, "screen modes ready: photos on %s (%d), schedule %s with %d rule(s), TZ %s, touch %s",
             photos_storage(), photos_count(), s_cfg.ui.schedule_on ? "on" : "off", s_cfg.ui.n_rules, s_cfg.tz,
             s_touch_ok ? "yes" : "no");
    return ESP_OK;
}

static void do_cmd(const cmd_t *c)
{
    sui_mgr_t *m = &s_mgr;
    switch (c->kind) {
    case CMD_MODE:
        sui_mgr_request(m, c->mode, c->src, c->arg == 1, c->for_s);
        if (c->mode == SUI_MODE_PHOTOS && photos_count() == 0) m->why = "photos (none yet)";
        ESP_LOGI(TAG, "%s -> %s%s%s", sui_src_name(c->src), sui_mode_name(c->mode), c->arg == 1 ? " (pinned)" : "",
                 c->for_s > 0 ? " (temporary)" : "");
        break;
    case CMD_CLEAR: sui_mgr_clear(m, "request"); ESP_LOGI(TAG, "%s -> back to normal", sui_src_name(c->src)); break;
    case CMD_SKIP:
        if (sui_mgr_desired(m) != SUI_MODE_PHOTOS) sui_mgr_request(m, SUI_MODE_PHOTOS, c->src, false, 0.f);
        else { sui_show_skip(s_show, c->arg); m->chime = SUI_CHIME_PHOTO; sui_mgr_activity(m); }
        break;
    case CMD_PAUSE:
        if (c->arg == 0 && sui_mgr_desired(m) != SUI_MODE_PHOTOS) sui_mgr_request(m, SUI_MODE_PHOTOS, c->src, false, 0.f);
        m->paused = c->arg == 2 ? !m->paused : c->arg == 1;
        m->chime = SUI_CHIME_TAP;
        break;
    case CMD_PIN: sui_mgr_set_pin(m, c->arg != 0); break;
    case CMD_WEATHER: scr_weather_cmd(c->arg); break;
    case CMD_GESTURE: {
        if (scr_timer_gesture(&c->g) || scr_weather_gesture(&c->g)) break;   // timer / weather cards take touches first
        sui_action_t a = sui_mgr_gesture(m, &c->g);
        switch (a) {
        case SUI_ACT_NEXT_PHOTO: sui_show_skip(s_show, 1); break;
        case SUI_ACT_PREV_PHOTO: sui_show_skip(s_show, -1); break;
        case SUI_ACT_FACE_POKE:
            // wake word off: a tap on the face is how you talk to Orvo
            if (!m->cfg.wake_on && !m->cfg.mic_off && !m->cfg.privacy && orvo_sat_talk()) break;
            app_face_request(EXPR_HAPPY, 3.f, "touch");
            break;
        case SUI_ACT_MUSIC_PLAYPAUSE: orvo_music_command(ORVO_MUSIC_TOGGLE, 0); break;
        case SUI_ACT_MUSIC_NEXT: orvo_music_command(ORVO_MUSIC_NEXT, 0); break;
        case SUI_ACT_MUSIC_PREV: orvo_music_command(ORVO_MUSIC_PREV, 0); break;
        case SUI_ACT_MUSIC_BACK30: orvo_music_command(ORVO_MUSIC_SEEK_REL, -30); break;
        case SUI_ACT_MUSIC_FWD30: orvo_music_command(ORVO_MUSIC_SEEK_REL, 30); break;
        case SUI_ACT_MUSIC_VOLUME: orvo_music_command(ORVO_MUSIC_VOLUME, m->act_value); break;
        case SUI_ACT_TOGGLE_QUIET: scr_quiet_tapped(); break;
        case SUI_ACT_TOGGLE_IDLE:
            xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
            s_cfg.ui.idle_photos = m->cfg.idle_photos;
            xSemaphoreGive(s_cfg_mu);
            scr_work(WORK_SAVE, 0);
            break;
        default: break;
        }
        break;
    }
    case CMD_SHOW_PHOTO: {
        sui_show_t *s = s_show;
        sui_mgr_request(m, SUI_MODE_PHOTOS, c->src, false, 0.f);
        for (int i = 0; i < s->n; i++) {
            if (s->order[i] != c->arg) continue;
            if (!s->cur->ok) s->pos = i;
            else if (s->cur->idx != c->arg) { s->tpos = i; s->skip_now = true; }
            break;
        }
        break;
    }
    }
}

static void publish(void)
{
    snap_t n = {
        .shown = s_mgr.shown, .desired = sui_mgr_desired(&s_mgr), .in_tr = s_mgr.in_tr, .ovr = s_mgr.ovr,
        .pinned = s_mgr.ovr && s_mgr.ovr_pinned, .paused = s_mgr.paused, .menu = s_mgr.menu, .ovr_mode = s_mgr.ovr_mode,
        .ovr_src = s_mgr.ovr_src, .ovr_left = s_mgr.ovr_left, .idle_s = s_mgr.idle_s, .rule = s_mgr.rule_active,
        .time_valid = s_mgr.time_valid, .photo_idx = sui_show_current(s_show), .photo_n = s_show->n, .conv = s_mgr.conv,
    };
    portENTER_CRITICAL(&s_mux);
    s_snap = n;
    portEXIT_CRITICAL(&s_mux);
}

bool screen_app_face_visible(void) { return !s_ready || (s_mgr.shown == SUI_MODE_FACE && !s_mgr.in_tr); }

const uint16_t *screen_app_frame(const uint16_t *face_fb, float dt, bool face_changed, bool *changed)
{
    if (!s_ready) { *changed = face_changed; return face_fb; }
    static float clock_t = 1e9f;
    sui_mgr_t *m = &s_mgr;

    // settings changed (web page / console / HA)
    if (s_cfg_dirty) {
        xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
        s_cfg_dirty = false;
        sui_cfg_t ui = s_cfg.ui;
        char tz[64];
        snprintf(tz, sizeof(tz), "%s", s_cfg.tz);
        xSemaphoreGive(s_cfg_mu);
        bool shuffle_changed = ui.shuffle != m->cfg.shuffle;
        sui_mgr_set_cfg(m, &ui);
        scr_apply_tz(tz);
        scr_apply_voice(&ui);
        clock_t = 1e9f;
        s_cal_version++;
        if (shuffle_changed) s_photos_reset = true;
    }
    // photo library changed
    if (photos_version() != s_photos_seen || s_photos_reset) {
        if (xSemaphoreTake(s_load_mu, 0) == pdTRUE) {
            s_photos_seen = photos_version();
            s_photos_reset = false;
            memset(s_bad, 0, sizeof(s_bad));
            s_show->nxt->ok = false;
            s_show->nxt->idx = -1;
            sui_show_reset(s_show, photos_count(), m->cfg.shuffle);
            xSemaphoreGive(s_load_mu);
        }
    }
    cmd_t c;
    while (xQueueReceive(s_cmdq, &c, 0) == pdTRUE) do_cmd(&c);

    // local time for the schedule (once a second)
    clock_t += dt;
    if (clock_t >= 1.f) {
        clock_t = 0.f;
        time_t now = time(NULL);
        bool ok = clock_valid();
        struct tm tm;
        localtime_r(&now, &tm);
        sui_mgr_set_time(m, ok, tm.tm_wday, tm.tm_hour * 60 + tm.tm_min);
    }
    bool conv = s_voice && face_voice_in_conversation(s_voice);
    bool hold = s_voice && face_voice_busy(s_voice) && !conv;
    orvo_music_set_conversation(conv);              // pause / mute the music while Orvo listens + talks
    scr_music_update();
    sui_mgr_set_music(m, s_mus.active, s_mus.playing, s_mus.book, s_mus.volume);
    sui_mode_t before = m->shown;
    if (s_ctx.set_frame) scr_wifi_update(dt);           // Settings > Wi-Fi model + requests
    sui_mgr_tick(m, dt, conv, hold, photos_count());
    scr_ramble_tick(dt, conv, hold);
    if (m->shown != before) ESP_LOGI(TAG, "screen: %s -> %s (%s)", sui_mode_name(before), sui_mode_name(m->shown), m->why ? m->why : "");

    bool photos_on = m->shown == SUI_MODE_PHOTOS || (m->in_tr && m->from == SUI_MODE_PHOTOS) || sui_mgr_desired(m) == SUI_MODE_PHOTOS;
    scr_skip_bad();
    int want0 = s_show->want;
    sui_show_tick(s_show, dt, m->shown == SUI_MODE_PHOTOS && !m->in_tr, m->paused, m->cfg.photo_s);
    // preload as soon as photos are coming up (and keep the next one ready while they play)
    if (photos_on && (s_show->want != want0 || s_show->want != s_show->nxt->idx || !s_show->nxt->ok) && s_loader)
        xTaskNotifyGive(s_loader);

    sui_chime_t ch = sui_mgr_take_chime(m);
    if (ch != SUI_CHIME_NONE && m->cfg.sounds && !m->cfg.quiet && !conv) scr_work(WORK_CHIME, ch);

    s_ctx.now = time(NULL);
    s_ctx.cal_version = s_cal_version;
    xSemaphoreTake(s_cal_mu, portMAX_DELAY);
    s_ctx.face = face_fb;
    s_ctx.timer = scr_timer_update(dt);
    s_ctx.wx = scr_weather_update(dt, conv);
    const uint16_t *out = sui_compose(m, &s_ctx, dt, face_changed, changed);
    xSemaphoreGive(s_cal_mu);
    publish();
    return out;
}
