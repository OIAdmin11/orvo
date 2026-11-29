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
//   any (web, console, voice)  screen_app_command / config / calendar -> queue + mailboxes
#include "screen_app.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/time.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "app.h"
#include "audio_p4.h"
#include "display_p4.h"
#include "orvo_music.h"
#include "photos.h"
#include "screen_ui.h"
#if CONFIG_ORVO_TOUCH
#include "bsp/esp32_p4_platform.h"
#include "bsp/touch.h"
#include "esp_lcd_touch.h"
#endif

static const char *TAG = "screen";

#define DEFAULT_TZ "CST6CDT,M3.2.0,M11.1.0"     // America/Chicago
#define VOICE_DEDUPE_US (15 * 1000000LL)

/* ------------------------------------------------------------------ state */
typedef struct {
    sui_cfg_t ui;
    char tz[64];
    bool touch_flip;            // screen mounted the other way up: rotate touches 180 degrees
    char cal_select[512];       // calendar ids to show ("" = all)
} app_cfg_t;

typedef enum {
    CMD_MODE, CMD_CLEAR, CMD_SKIP, CMD_PAUSE, CMD_PIN, CMD_GESTURE, CMD_SHOW_PHOTO,
} cmd_kind_t;

typedef struct {
    cmd_kind_t kind;
    sui_mode_t mode;
    sui_src_t src;
    int arg;                    // skip dir / pause 0,1,2(toggle) / pin 0,1 / photo index / mode pin
    float for_s;
    sui_gesture_t g;
} cmd_t;

typedef enum { WORK_CHIME, WORK_BRIGHTNESS, WORK_SAVE } work_kind_t;
typedef struct { work_kind_t kind; int arg; } work_t;

typedef struct {
    sui_mode_t shown, desired;
    bool in_tr, ovr, pinned, paused, menu;
    sui_mode_t ovr_mode;
    sui_src_t ovr_src;
    float ovr_left;
    float idle_s;
    int rule;
    bool time_valid;
    int photo_idx, photo_n;
    bool conv;
} snap_t;

static bool s_ready;
static face_voice_t *s_voice;
static QueueHandle_t s_cmdq, s_workq;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t s_cal_mu, s_cfg_mu, s_load_mu;
static app_cfg_t s_cfg;                 // guarded by s_cfg_mu (writers: web/console/render)
static volatile bool s_cfg_dirty;       // render task picks up s_cfg
static sui_mgr_t s_mgr;
static sui_ctx_t s_ctx;
static sui_show_t *s_show;
static sui_img_t s_slot[2];
static sui_calendar_t *s_cal, *s_cal_stage;
static volatile uint32_t s_cal_version = 1;
static uint32_t s_photos_seen = 0xFFFFFFFF;
static volatile bool s_photos_reset;
static uint8_t s_bad[SUI_SHOW_MAX / 8];
static snap_t s_snap;
static TaskHandle_t s_loader;
static bool s_touch_ok;
static char s_addr[48] = "http://orvo.local";
static struct { sui_vc_t vc; int64_t at; } s_last_local;
// Now Playing
static sui_music_t s_mus;
static uint32_t s_mus_seen = 0xFFFFFFFF;
static uint16_t *s_art_px[2];           // front (on screen) / back (loader decodes into it)
static int s_art_front;
static volatile uint32_t s_art_ready;   // music art_version the back buffer now holds (0 = none)
static volatile bool s_art_none;        // ... or "there is no art"
static uint32_t s_art_shown = 0xFFFFFFFF, s_art_req;
static uint8_t *s_art_jpg;
#define ART_JPEG_MAX (128 * 1024)

/* ------------------------------------------------------------------ settings */
static void rules_to_json(cJSON *arr, const sui_cfg_t *c)
{
    for (int i = 0; i < c->n_rules; i++) {
        const sui_rule_t *r = &c->rules[i];
        cJSON *o = cJSON_CreateObject();
        char t[8];
        cJSON_AddBoolToObject(o, "on", r->on);
        cJSON_AddNumberToObject(o, "days", r->days);
        snprintf(t, sizeof(t), "%02d:%02d", r->start_min / 60, r->start_min % 60);
        cJSON_AddStringToObject(o, "start", t);
        snprintf(t, sizeof(t), "%02d:%02d", r->end_min / 60, r->end_min % 60);
        cJSON_AddStringToObject(o, "end", t);
        cJSON_AddStringToObject(o, "mode", sui_mode_name((sui_mode_t)r->mode));
        cJSON_AddItemToArray(arr, o);
    }
}

static cJSON *cfg_to_json(const app_cfg_t *a)
{
    const sui_cfg_t *c = &a->ui;
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "idle_photos", c->idle_photos);
    cJSON_AddNumberToObject(j, "idle_s", c->idle_s);
    cJSON_AddNumberToObject(j, "photo_s", c->photo_s);
    cJSON_AddBoolToObject(j, "shuffle", c->shuffle);
    cJSON_AddStringToObject(j, "transition", c->kenburns ? "kenburns" : "crossfade");
    cJSON_AddBoolToObject(j, "kenburns", c->kenburns);
    cJSON_AddBoolToObject(j, "photo_clock", c->photo_clock);
    cJSON_AddNumberToObject(j, "cal_timeout_s", c->cal_timeout_s);
    cJSON_AddNumberToObject(j, "cal_days", c->cal_days);
    cJSON_AddBoolToObject(j, "h24", c->h24);
    cJSON_AddBoolToObject(j, "sounds", c->sounds);
    cJSON_AddBoolToObject(j, "voice_local", c->voice_local);
    cJSON_AddBoolToObject(j, "schedule_on", c->schedule_on);
    cJSON_AddNumberToObject(j, "brightness", c->brightness);
    cJSON_AddBoolToObject(j, "music_auto", c->music_auto);
    cJSON_AddNumberToObject(j, "music_linger_s", c->music_linger_s);
    cJSON_AddStringToObject(j, "tz", a->tz);
    cJSON_AddBoolToObject(j, "touch_flip", a->touch_flip);
    cJSON_AddStringToObject(j, "cal_select", a->cal_select);
    rules_to_json(cJSON_AddArrayToObject(j, "rules"), c);
    return j;
}

static int parse_hhmm(const char *s)
{
    int h = 0, m = 0;
    if (!s || sscanf(s, "%d:%d", &h, &m) < 1 || h < 0 || h > 24 || m < 0 || m > 59) return -1;
    int v = h * 60 + m;
    return v > 1440 ? -1 : (v == 1440 ? 0 : v);
}

static bool jbool(cJSON *j, const char *k, bool *out)
{
    cJSON *v = cJSON_GetObjectItem(j, k);
    if (cJSON_IsBool(v)) { *out = cJSON_IsTrue(v); return true; }
    if (cJSON_IsNumber(v)) { *out = v->valuedouble != 0; return true; }
    return false;
}

static bool jnum(cJSON *j, const char *k, double lo, double hi, double *out)
{
    cJSON *v = cJSON_GetObjectItem(j, k);
    if (!cJSON_IsNumber(v)) return false;
    double d = v->valuedouble;
    *out = d < lo ? lo : (d > hi ? hi : d);
    return true;
}

// apply a (partial) JSON object onto *a; returns false + err on a bad schedule
static bool cfg_apply_json(app_cfg_t *a, cJSON *j, char *err, size_t en)
{
    sui_cfg_t *c = &a->ui;
    double d;
    jbool(j, "idle_photos", &c->idle_photos);
    if (jnum(j, "idle_s", 15, 7200, &d)) c->idle_s = (uint16_t)d;
    if (jnum(j, "photo_s", 3, 3600, &d)) c->photo_s = (uint16_t)d;
    jbool(j, "shuffle", &c->shuffle);
    jbool(j, "kenburns", &c->kenburns);
    cJSON *tr = cJSON_GetObjectItem(j, "transition");
    if (cJSON_IsString(tr)) c->kenburns = !strcasecmp(tr->valuestring, "kenburns");
    jbool(j, "photo_clock", &c->photo_clock);
    if (jnum(j, "cal_timeout_s", 0, 7200, &d)) c->cal_timeout_s = (uint16_t)d;
    if (jnum(j, "cal_days", 0, 7, &d)) c->cal_days = (uint16_t)d;
    jbool(j, "h24", &c->h24);
    jbool(j, "sounds", &c->sounds);
    jbool(j, "voice_local", &c->voice_local);
    jbool(j, "schedule_on", &c->schedule_on);
    if (jnum(j, "brightness", 5, 100, &d)) c->brightness = (uint8_t)d;
    jbool(j, "music_auto", &c->music_auto);
    if (jnum(j, "music_linger_s", 10, 3600, &d)) c->music_linger_s = (uint16_t)d;
    cJSON *tz = cJSON_GetObjectItem(j, "tz");
    if (cJSON_IsString(tz)) snprintf(a->tz, sizeof(a->tz), "%s", tz->valuestring[0] ? tz->valuestring : DEFAULT_TZ);
    jbool(j, "touch_flip", &a->touch_flip);
    cJSON *cs = cJSON_GetObjectItem(j, "cal_select");
    if (cJSON_IsString(cs)) snprintf(a->cal_select, sizeof(a->cal_select), "%s", cs->valuestring);
    else if (cJSON_IsArray(cs)) {
        a->cal_select[0] = 0;
        cJSON *it;
        cJSON_ArrayForEach(it, cs) if (cJSON_IsString(it)) {
            size_t l = strlen(a->cal_select);
            snprintf(a->cal_select + l, sizeof(a->cal_select) - l, "%s%s", l ? "," : "", it->valuestring);
        }
    }
    cJSON *rules = cJSON_GetObjectItem(j, "rules");
    if (cJSON_IsArray(rules)) {
        sui_rule_t nr[SUI_MAX_RULES];
        int n = 0;
        cJSON *it;
        cJSON_ArrayForEach(it, rules) {
            if (n >= SUI_MAX_RULES) { snprintf(err, en, "at most %d schedule rules", SUI_MAX_RULES); return false; }
            sui_rule_t r = {.on = true, .days = 0x7F};
            bool b;
            if (jbool(it, "on", &b)) r.on = b;
            cJSON *days = cJSON_GetObjectItem(it, "days");
            if (cJSON_IsNumber(days)) r.days = (uint8_t)((int)days->valuedouble & 0x7F);
            else if (cJSON_IsArray(days)) {
                r.days = 0;
                cJSON *dd;
                cJSON_ArrayForEach(dd, days) if (cJSON_IsNumber(dd) && dd->valueint >= 0 && dd->valueint < 7) r.days |= 1u << dd->valueint;
            }
            int st = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(it, "start")));
            int en2 = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(it, "end")));
            sui_mode_t m;
            if (st < 0 || en2 < 0) { snprintf(err, en, "rule %d: times must look like 07:30", n + 1); return false; }
            if (!sui_mode_parse(cJSON_GetStringValue(cJSON_GetObjectItem(it, "mode")), &m)) {
                snprintf(err, en, "rule %d: mode must be face, photos, calendar or music", n + 1);
                return false;
            }
            r.start_min = (uint16_t)st;
            r.end_min = (uint16_t)en2;
            r.mode = (uint8_t)m;
            nr[n++] = r;
        }
        memcpy(c->rules, nr, sizeof(nr[0]) * n);
        c->n_rules = n;
    }
    return true;
}

static void cfg_load(void)
{
    sui_cfg_defaults(&s_cfg.ui);
    snprintf(s_cfg.tz, sizeof(s_cfg.tz), "%s", DEFAULT_TZ);
    s_cfg.touch_flip = false;
    s_cfg.cal_select[0] = 0;
    nvs_handle_t h;
    if (nvs_open("orvo_scr", NVS_READONLY, &h) != ESP_OK) return;
    size_t n = 0;
    if (nvs_get_str(h, "cfg", NULL, &n) == ESP_OK && n > 1 && n < 8192) {
        char *s = malloc(n);
        if (s && nvs_get_str(h, "cfg", s, &n) == ESP_OK) {
            cJSON *j = cJSON_Parse(s);
            char err[64];
            if (j && !cfg_apply_json(&s_cfg, j, err, sizeof(err))) ESP_LOGW(TAG, "saved settings: %s", err);
            cJSON_Delete(j);
        }
        free(s);
    }
    nvs_close(h);
}

static void cfg_save(void)
{
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    cJSON *j = cfg_to_json(&s_cfg);
    xSemaphoreGive(s_cfg_mu);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    nvs_handle_t h;
    if (s && nvs_open("orvo_scr", NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_str(h, "cfg", s) == ESP_OK) nvs_commit(h);
        nvs_close(h);
    }
    free(s);
}

/* ------------------------------------------------------------------ chimes */
// Tiny synthesized UI sounds (16 kHz mono): soft sine "glass" notes with a fast attack.
static int synth(int16_t *out, int max, const float *notes, int n_notes, float note_s, float gap_s, float amp)
{
    const int sr = 16000;
    int n = 0;
    for (int k = 0; k < n_notes; k++) {
        int len = (int)(note_s * sr);
        for (int i = 0; i < len && n < max; i++, n++) {
            float t = (float)i / sr;
            float env = fminf(1.f, t / 0.006f) * expf(-t * 9.f / note_s);
            float v = sinf(2.f * (float)M_PI * notes[k] * t) + 0.25f * sinf(4.f * (float)M_PI * notes[k] * t);
            out[n] = (int16_t)(v * env * amp * 26000.f);
        }
        for (int i = 0; i < (int)(gap_s * sr) && n < max; i++) out[n++] = 0;
    }
    return n;
}

static void play_chime(sui_chime_t c)
{
    static int16_t buf[16000 * 6 / 10];
    const int max = sizeof(buf) / sizeof(buf[0]);
    int n = 0;
    switch (c) {
    case SUI_CHIME_MODE: { const float f[] = {784.f, 1175.f}; n = synth(buf, max, f, 2, 0.14f, 0.0f, 0.16f); break; }
    case SUI_CHIME_FACE: { const float f[] = {1175.f, 784.f}; n = synth(buf, max, f, 2, 0.13f, 0.0f, 0.14f); break; }
    case SUI_CHIME_PIN: { const float f[] = {1319.f, 1319.f}; n = synth(buf, max, f, 2, 0.07f, 0.03f, 0.13f); break; }
    case SUI_CHIME_MENU: { const float f[] = {988.f}; n = synth(buf, max, f, 1, 0.12f, 0.f, 0.13f); break; }
    case SUI_CHIME_TAP: { const float f[] = {1568.f}; n = synth(buf, max, f, 1, 0.05f, 0.f, 0.10f); break; }
    case SUI_CHIME_PHOTO: { const float f[] = {1047.f}; n = synth(buf, max, f, 1, 0.08f, 0.f, 0.09f); break; }
    default: return;
    }
    if (n) audio_play_chime(buf, n);
}

static void work(work_kind_t k, int arg)
{
    work_t w = {k, arg};
    if (s_workq) xQueueSend(s_workq, &w, 0);
}

static void work_task(void *arg)
{
    work_t w;
    for (;;) {
        if (xQueueReceive(s_workq, &w, portMAX_DELAY) != pdTRUE) continue;
        switch (w.kind) {
        case WORK_CHIME:
            if (s_voice && face_voice_busy(s_voice)) break;        // never over a conversation
            play_chime((sui_chime_t)w.arg);
            break;
        case WORK_BRIGHTNESS: display_set_brightness(w.arg); break;
        case WORK_SAVE: cfg_save(); break;
        }
    }
}

/* ------------------------------------------------------------------ photo loader */
static bool is_bad(int i) { return i >= 0 && i < SUI_SHOW_MAX && (s_bad[i >> 3] & (1u << (i & 7))); }

static void loader_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60));
        if (!s_show) continue;
        xSemaphoreTake(s_load_mu, portMAX_DELAY);
        sui_img_t *slot = s_show->nxt;
        int want = s_show->want;
        if (want >= 0 && !is_bad(want) && (slot->idx != want || !slot->ok)) {
            slot->ok = false;
            slot->idx = -1;
            esp_err_t e = photos_decode(want, slot->px);
            if (e == ESP_OK) {
                slot->idx = want;
                slot->ok = true;
            } else if (want < SUI_SHOW_MAX) {
                s_bad[want >> 3] |= 1u << (want & 7);
            }
        }
        xSemaphoreGive(s_load_mu);
        // Now Playing cover art changed: decode it into the back buffer (the render task flips)
        uint32_t want_art = s_art_req;
        if (want_art && want_art != s_art_ready && s_art_jpg) {
            uint32_t ver = 0;
            size_t n = orvo_music_art_jpeg(s_art_jpg, ART_JPEG_MAX, &ver);
            uint16_t *back = s_art_px[s_art_front ^ 1];
            bool ok = n && back && photos_decode_jpeg(s_art_jpg, n, back, SUI_ART_W, SUI_ART_H) == ESP_OK;
            if (!ok && n) ESP_LOGW(TAG, "cover art: can't decode (%u bytes)", (unsigned)n);
            s_art_none = !ok;
            s_art_ready = ver ? ver : want_art;
        }
    }
}

// skip photos that failed to decode (corrupt / progressive / too big)
static void skip_bad(void)
{
    sui_show_t *s = s_show;
    if (s->n <= 0) return;
    for (int guard = 0; guard < s->n; guard++) {
        if (!s->cur->ok) {
            if (!is_bad(s->order[s->pos % s->n])) break;
            s->pos = (s->pos + 1) % s->n;
        } else {
            if (!is_bad(s->order[s->tpos % s->n])) break;
            s->tpos = (s->tpos + 1) % s->n;
            if (s->order[s->tpos] == s->cur->idx) break;
        }
    }
}

/* ------------------------------------------------------------------ touch */
#if CONFIG_ORVO_TOUCH
static void touch_task(void *arg)
{
    esp_lcd_touch_handle_t tp = (esp_lcd_touch_handle_t)arg;
    sui_touch_t t = {0};
    bool was = false;
    float lx = 0, ly = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(16));
        bool pressed = false;
        float x = lx, y = ly;
        if (esp_lcd_touch_read_data(tp) == ESP_OK) {
            esp_lcd_touch_point_data_t pt[1];
            uint8_t cnt = 0;
            if (esp_lcd_touch_get_data(tp, pt, &cnt, 1) == ESP_OK && cnt > 0) {
                // panel is 480x800 portrait; the UI is 800x480 landscape (same rotation as display_p4.c)
                int px = pt[0].x, py = pt[0].y;
#if CONFIG_FACE_ROTATE_270
                x = (float)py; y = (float)(SUI_H - 1 - px);
#else
                x = (float)(SUI_W - 1 - py); y = (float)px;
#endif
                if (s_cfg.touch_flip) { x = SUI_W - 1 - x; y = SUI_H - 1 - y; }
                pressed = true;
                lx = x; ly = y;
            }
        }
        float now = esp_timer_get_time() / 1e6f;
        if (pressed || was || t.down) {
            sui_gesture_t g = sui_touch_feed(&t, pressed, x, y, now);
            if (g.kind != SUI_G_NONE) {
                cmd_t c = {.kind = CMD_GESTURE, .g = g, .src = SUI_SRC_TOUCH};
                xQueueSend(s_cmdq, &c, 0);
                ESP_LOGI(TAG, "touch: %s at %.0f,%.0f", sui_gesture_name(g.kind), g.x, g.y);
            }
        }
        was = pressed;
    }
}

static void touch_start(void)
{
    if (display_is_headless()) return;
    bsp_display_cfg_t dc;
    memset(&dc, 0, sizeof(dc));
    esp_lcd_touch_handle_t tp = NULL;
    esp_err_t e = bsp_touch_new(&dc, &tp);
    if (e != ESP_OK || !tp) { ESP_LOGW(TAG, "no touch controller (%s): voice + web control only", esp_err_to_name(e)); return; }
    s_touch_ok = true;
    xTaskCreatePinnedToCore(touch_task, "touch", 4096, tp, 5, NULL, 0);
    ESP_LOGI(TAG, "touch ready (GT911, polled)");
}
#else
static void touch_start(void) {}
#endif

/* ------------------------------------------------------------------ voice tap */
static void post_cmd(const cmd_t *c) { if (s_cmdq) xQueueSend(s_cmdq, c, pdMS_TO_TICKS(20)); }

static void on_voice(face_voice_ev_t ev, const char *text, void *ctx)
{
    if (ev == FV_EV_TRANSCRIPT && text) orvo_music_note_transcript(text);   // "pause the music": no auto-resume
    if (ev != FV_EV_TRANSCRIPT || !text || !s_cfg.ui.voice_local) return;
    sui_vc_t vc = sui_voice_command(text);
    if (vc == SUI_VC_NONE) return;
    cmd_t c = {.src = SUI_SRC_VOICE};
    switch (vc) {
    case SUI_VC_FACE: c.kind = CMD_MODE; c.mode = SUI_MODE_FACE; c.arg = -1; break;
    case SUI_VC_PHOTOS: c.kind = CMD_MODE; c.mode = SUI_MODE_PHOTOS; c.arg = -1; break;
    case SUI_VC_CALENDAR: c.kind = CMD_MODE; c.mode = SUI_MODE_CALENDAR; c.arg = -1; break;
    case SUI_VC_MUSIC: c.kind = CMD_MODE; c.mode = SUI_MODE_MUSIC; c.arg = -1; break;
    case SUI_VC_NEXT: c.kind = CMD_SKIP; c.arg = 1; break;
    case SUI_VC_PREV: c.kind = CMD_SKIP; c.arg = -1; break;
    case SUI_VC_PAUSE: c.kind = CMD_PAUSE; c.arg = 1; break;
    case SUI_VC_RESUME: c.kind = CMD_PAUSE; c.arg = 0; break;
    default: return;
    }
    portENTER_CRITICAL(&s_mux);
    s_last_local.vc = vc;
    s_last_local.at = esp_timer_get_time();
    portEXIT_CRITICAL(&s_mux);
    ESP_LOGI(TAG, "voice (on device): \"%s\"", text);
    post_cmd(&c);
}

// the hub's intent for the same sentence arrives a moment later: don't do it twice
static bool voice_dupe(sui_vc_t vc)
{
    portENTER_CRITICAL(&s_mux);
    bool d = s_last_local.vc == vc && esp_timer_get_time() - s_last_local.at < VOICE_DEDUPE_US;
    portEXIT_CRITICAL(&s_mux);
    return d;
}

/* ------------------------------------------------------------------ time */
static void apply_tz(const char *tz)
{
    setenv("TZ", tz && tz[0] ? tz : DEFAULT_TZ, 1);
    tzset();
}

static bool clock_valid(void) { return time(NULL) > 1767225600; }   // after 2026-01-01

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
    cfg_load();
    apply_tz(s_cfg.tz);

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

    // clock: NTP (the calendar push also carries the time, in case NTP is blocked)
    esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sc.start = true;
    if (esp_netif_sntp_init(&sc) != ESP_OK) ESP_LOGW(TAG, "SNTP init failed (the clock will come from calendar pushes)");

    xTaskCreatePinnedToCore(loader_task, "photoload", 6144, NULL, 3, &s_loader, 0);
    xTaskCreatePinnedToCore(work_task, "scrwork", 4096, NULL, 3, NULL, 0);
    touch_start();
    if (voice) face_voice_set_listener(voice, on_voice, NULL);
    work(WORK_BRIGHTNESS, s_cfg.ui.brightness);
    s_ready = true;
    ESP_LOGI(TAG, "screen modes ready: photos on %s (%d), schedule %s with %d rule(s), TZ %s, touch %s",
             photos_storage(), photos_count(), s_cfg.ui.schedule_on ? "on" : "off", s_cfg.ui.n_rules, s_cfg.tz,
             s_touch_ok ? "yes" : "no");
    return ESP_OK;
}

/* ------------------------------------------------------------------ render task side */
// pull the music player's state into the Now Playing model (render task, every frame)
static void music_update(void)
{
    orvo_music_state_t st;
    orvo_music_get(&st);
    if (st.version != s_mus_seen) {
        s_mus_seen = st.version;
        s_mus.active = st.connected && st.active;
        s_mus.playing = st.playing;
        s_mus.book = st.book;
        s_mus.connected = st.connected;
        s_mus.can_prev = st.can_prev;
        s_mus.can_next = st.can_next;
        s_mus.can_seek = st.can_seek;
        snprintf(s_mus.title, sizeof(s_mus.title), "%s", st.title);
        snprintf(s_mus.artist, sizeof(s_mus.artist), "%s", st.artist);
        snprintf(s_mus.album, sizeof(s_mus.album), "%s", st.album);
        s_mus.volume = st.volume;
        s_mus.muted = st.muted;
        s_mus.version++;
    }
    s_mus.pos_ms = st.pos_ms;
    s_mus.dur_ms = st.dur_ms;
    // cover art: ask the loader for a new one, flip when it's decoded
    uint32_t want = st.has_art ? st.art_version : 0;
    if (want != s_art_req) {
        s_art_req = want;
        if (!want) { s_mus.art = NULL; s_mus.art_version++; s_art_shown = 0; }
        else if (s_loader) xTaskNotifyGive(s_loader);
    }
    if (s_art_req && s_art_ready == s_art_req && s_art_shown != s_art_req) {
        s_art_shown = s_art_req;
        if (s_art_none) s_mus.art = NULL;
        else { s_art_front ^= 1; s_mus.art = s_art_px[s_art_front]; }
        s_mus.art_version++;
    }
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
    case CMD_GESTURE: {
        sui_action_t a = sui_mgr_gesture(m, &c->g);
        switch (a) {
        case SUI_ACT_NEXT_PHOTO: sui_show_skip(s_show, 1); break;
        case SUI_ACT_PREV_PHOTO: sui_show_skip(s_show, -1); break;
        case SUI_ACT_FACE_POKE: app_face_request(EXPR_HAPPY, 3.f, "touch"); break;
        case SUI_ACT_MUSIC_PLAYPAUSE: orvo_music_command(ORVO_MUSIC_TOGGLE, 0); break;
        case SUI_ACT_MUSIC_NEXT: orvo_music_command(ORVO_MUSIC_NEXT, 0); break;
        case SUI_ACT_MUSIC_PREV: orvo_music_command(ORVO_MUSIC_PREV, 0); break;
        case SUI_ACT_MUSIC_BACK30: orvo_music_command(ORVO_MUSIC_SEEK_REL, -30); break;
        case SUI_ACT_MUSIC_FWD30: orvo_music_command(ORVO_MUSIC_SEEK_REL, 30); break;
        case SUI_ACT_MUSIC_VOLUME: orvo_music_command(ORVO_MUSIC_VOLUME, m->act_value); break;
        case SUI_ACT_TOGGLE_IDLE:
            xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
            s_cfg.ui.idle_photos = m->cfg.idle_photos;
            xSemaphoreGive(s_cfg_mu);
            work(WORK_SAVE, 0);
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
        apply_tz(tz);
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
    music_update();
    sui_mgr_set_music(m, s_mus.active, s_mus.playing, s_mus.book, s_mus.volume);
    sui_mode_t before = m->shown;
    sui_mgr_tick(m, dt, conv, hold, photos_count());
    if (m->shown != before) ESP_LOGI(TAG, "screen: %s -> %s (%s)", sui_mode_name(before), sui_mode_name(m->shown), m->why ? m->why : "");

    bool photos_on = m->shown == SUI_MODE_PHOTOS || (m->in_tr && m->from == SUI_MODE_PHOTOS) || sui_mgr_desired(m) == SUI_MODE_PHOTOS;
    skip_bad();
    int want0 = s_show->want;
    sui_show_tick(s_show, dt, m->shown == SUI_MODE_PHOTOS && !m->in_tr, m->paused, m->cfg.photo_s);
    // preload as soon as photos are coming up (and keep the next one ready while they play)
    if (photos_on && (s_show->want != want0 || s_show->want != s_show->nxt->idx || !s_show->nxt->ok) && s_loader)
        xTaskNotifyGive(s_loader);

    sui_chime_t ch = sui_mgr_take_chime(m);
    if (ch != SUI_CHIME_NONE && m->cfg.sounds && !conv) work(WORK_CHIME, ch);

    s_ctx.now = time(NULL);
    s_ctx.cal_version = s_cal_version;
    xSemaphoreTake(s_cal_mu, portMAX_DELAY);
    s_ctx.face = face_fb;
    const uint16_t *out = sui_compose(m, &s_ctx, dt, face_changed, changed);
    xSemaphoreGive(s_cal_mu);
    publish();
    return out;
}

/* ------------------------------------------------------------------ thread-safe API */
static sui_src_t parse_src(const char *s)
{
    if (!s) return SUI_SRC_REMOTE;
    if (!strcasecmp(s, "touch")) return SUI_SRC_TOUCH;
    if (!strcasecmp(s, "voice")) return SUI_SRC_VOICE;
    if (!strcasecmp(s, "schedule")) return SUI_SRC_SCHEDULE;
    return SUI_SRC_REMOTE;
}

esp_err_t screen_app_command(const char *mode, const char *action, int pin, float for_s, const char *src,
                             char *msg, size_t msg_n)
{
    if (!s_ready) { snprintf(msg, msg_n, "screen not ready"); return ESP_ERR_INVALID_STATE; }
    sui_src_t sr = parse_src(src);
    if (mode && *mode) {
        sui_mode_t m;
        if (!strcasecmp(mode, "normal") || !strcasecmp(mode, "auto") || !strcasecmp(mode, "schedule")) {
            cmd_t c = {.kind = CMD_CLEAR, .src = sr};
            post_cmd(&c);
            snprintf(msg, msg_n, "back to normal");
            return ESP_OK;
        }
        if (!sui_mode_parse(mode, &m)) { snprintf(msg, msg_n, "mode must be face, photos, calendar or music"); return ESP_ERR_INVALID_ARG; }
        sui_vc_t vc = m == SUI_MODE_FACE ? SUI_VC_FACE : (m == SUI_MODE_PHOTOS ? SUI_VC_PHOTOS :
                      (m == SUI_MODE_CALENDAR ? SUI_VC_CALENDAR : SUI_VC_MUSIC));
        if (sr == SUI_SRC_VOICE && voice_dupe(vc)) { snprintf(msg, msg_n, "already done"); return ESP_OK; }
        cmd_t c = {.kind = CMD_MODE, .mode = m, .src = sr, .arg = pin, .for_s = for_s};
        post_cmd(&c);
        snprintf(msg, msg_n, "%s", sui_mode_name(m));
        if (!action || !*action) return ESP_OK;
    } else if (pin >= 0 && (!action || !*action)) {
        cmd_t c = {.kind = CMD_PIN, .arg = pin, .src = sr};
        post_cmd(&c);
        snprintf(msg, msg_n, pin ? "pinned" : "unpinned");
        return ESP_OK;
    }
    if (!action || !*action) { snprintf(msg, msg_n, "give mode= or action="); return ESP_ERR_INVALID_ARG; }
    cmd_t c = {.src = sr};
    sui_vc_t vc = SUI_VC_NONE;
    if (!strcasecmp(action, "next")) { c.kind = CMD_SKIP; c.arg = 1; vc = SUI_VC_NEXT; }
    else if (!strcasecmp(action, "prev") || !strcasecmp(action, "previous")) { c.kind = CMD_SKIP; c.arg = -1; vc = SUI_VC_PREV; }
    else if (!strcasecmp(action, "pause")) { c.kind = CMD_PAUSE; c.arg = 1; vc = SUI_VC_PAUSE; }
    else if (!strcasecmp(action, "resume") || !strcasecmp(action, "play")) { c.kind = CMD_PAUSE; c.arg = 0; vc = SUI_VC_RESUME; }
    else if (!strcasecmp(action, "toggle_pause")) { c.kind = CMD_PAUSE; c.arg = 2; }
    else if (!strcasecmp(action, "pin")) { c.kind = CMD_PIN; c.arg = 1; }
    else if (!strcasecmp(action, "unpin")) { c.kind = CMD_PIN; c.arg = 0; }
    else if (!strcasecmp(action, "clear") || !strcasecmp(action, "normal")) { c.kind = CMD_CLEAR; }
    else { snprintf(msg, msg_n, "unknown action (next, prev, pause, resume, toggle_pause, pin, unpin, clear)"); return ESP_ERR_INVALID_ARG; }
    if (sr == SUI_SRC_VOICE && vc != SUI_VC_NONE && voice_dupe(vc)) { snprintf(msg, msg_n, "already done"); return ESP_OK; }
    post_cmd(&c);
    snprintf(msg, msg_n, "%s", action);
    return ESP_OK;
}

static const char *photo_storage_label(void)
{
    const char *s = photos_storage();
    return !strcmp(s, "sd") ? "microSD card" : (!strcmp(s, "flash") ? "Orvo's memory" : "none");
}

char *screen_app_status_json(void)
{
    snap_t n;
    portENTER_CRITICAL(&s_mux);
    n = s_snap;
    portEXIT_CRITICAL(&s_mux);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ready", s_ready);
    cJSON_AddStringToObject(j, "mode", sui_mode_name(n.shown));
    cJSON_AddStringToObject(j, "label", sui_mode_label(n.shown));
    cJSON_AddStringToObject(j, "target", sui_mode_name(n.desired));
    cJSON_AddBoolToObject(j, "pinned", n.pinned);
    cJSON_AddBoolToObject(j, "paused", n.paused);
    cJSON_AddBoolToObject(j, "menu", n.menu);
    cJSON_AddBoolToObject(j, "talking", n.conv);
    cJSON *o = cJSON_AddObjectToObject(j, "override");
    cJSON_AddBoolToObject(o, "active", n.ovr);
    if (n.ovr) {
        cJSON_AddStringToObject(o, "mode", sui_mode_name(n.ovr_mode));
        cJSON_AddStringToObject(o, "source", sui_src_name(n.ovr_src));
        if (n.ovr_left > 0) cJSON_AddNumberToObject(o, "seconds_left", (int)n.ovr_left);
    }
    cJSON_AddNumberToObject(j, "idle_s", (int)n.idle_s);
    cJSON *sc = cJSON_AddObjectToObject(j, "schedule");
    cJSON_AddBoolToObject(sc, "on", s_mgr.cfg.schedule_on);
    cJSON_AddNumberToObject(sc, "active_rule", n.rule);
    if (n.rule >= 0 && n.rule < s_mgr.cfg.n_rules) cJSON_AddStringToObject(sc, "mode", sui_mode_name((sui_mode_t)s_mgr.cfg.rules[n.rule].mode));
    cJSON_AddBoolToObject(sc, "clock_ok", n.time_valid);
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char tbuf[40];
    strftime(tbuf, sizeof(tbuf), "%a %Y-%m-%d %H:%M", &tm);
    cJSON_AddStringToObject(sc, "local_time", n.time_valid ? tbuf : "unknown");
    cJSON *p = cJSON_AddObjectToObject(j, "photos");
    cJSON_AddNumberToObject(p, "count", photos_count());
    char name[64];
    if (n.photo_idx >= 0 && photos_name(n.photo_idx, name, sizeof(name))) cJSON_AddStringToObject(p, "current", name);
    cJSON_AddStringToObject(p, "storage", photos_storage());
    cJSON_AddStringToObject(p, "storage_label", photo_storage_label());
    uint64_t tot, fr;
    photos_space(&tot, &fr);
    cJSON_AddNumberToObject(p, "total_bytes", (double)tot);
    cJSON_AddNumberToObject(p, "free_bytes", (double)fr);
    cJSON *ca = cJSON_AddObjectToObject(j, "calendar");
    xSemaphoreTake(s_cal_mu, portMAX_DELAY);
    cJSON_AddNumberToObject(ca, "updated", (double)s_cal->updated);
    cJSON_AddNumberToObject(ca, "events", s_cal->n_events);
    cJSON_AddNumberToObject(ca, "calendars", s_cal->n_cals);
    xSemaphoreGive(s_cal_mu);
    cJSON_AddBoolToObject(j, "touch", s_touch_ok);
    orvo_music_state_t ms;
    orvo_music_get(&ms);
    cJSON *mu = cJSON_AddObjectToObject(j, "music");
    cJSON_AddBoolToObject(mu, "connected", ms.connected);
    cJSON_AddBoolToObject(mu, "active", ms.active);
    cJSON_AddBoolToObject(mu, "playing", ms.playing);
    if (ms.active) {
        cJSON_AddStringToObject(mu, "title", ms.title);
        cJSON_AddStringToObject(mu, "artist", ms.artist);
    }
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

char *screen_app_config_json(void)
{
    if (!s_cfg_mu) return strdup("{}");
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    cJSON *j = cfg_to_json(&s_cfg);
    xSemaphoreGive(s_cfg_mu);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

esp_err_t screen_app_config_set(const char *json, char *err, size_t en)
{
    if (!s_ready) { snprintf(err, en, "screen not ready"); return ESP_ERR_INVALID_STATE; }
    cJSON *j = cJSON_Parse(json);
    if (!j || !cJSON_IsObject(j)) { cJSON_Delete(j); snprintf(err, en, "send a JSON object"); return ESP_ERR_INVALID_ARG; }
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    app_cfg_t next = s_cfg;
    bool ok = cfg_apply_json(&next, j, err, en);
    bool bright = ok && next.ui.brightness != s_cfg.ui.brightness;
    bool sel = ok && strcmp(next.cal_select, s_cfg.cal_select) != 0;
    if (ok) { s_cfg = next; s_cfg_dirty = true; }
    char csv[sizeof(s_cfg.cal_select)];
    snprintf(csv, sizeof(csv), "%s", s_cfg.cal_select);
    int b = s_cfg.ui.brightness;
    xSemaphoreGive(s_cfg_mu);
    cJSON_Delete(j);
    if (!ok) return ESP_ERR_INVALID_ARG;
    if (sel) {
        xSemaphoreTake(s_cal_mu, portMAX_DELAY);
        sui_calendar_select(s_cal, csv);
        s_cal_version++;
        xSemaphoreGive(s_cal_mu);
    }
    if (bright) work(WORK_BRIGHTNESS, b);
    work(WORK_SAVE, 0);
    snprintf(err, en, "saved");
    return ESP_OK;
}

esp_err_t screen_app_calendar_push(const char *json, char *msg, size_t mn)
{
    if (!s_ready) { snprintf(msg, mn, "screen not ready"); return ESP_ERR_INVALID_STATE; }
    static SemaphoreHandle_t stage_mu;
    if (!stage_mu) stage_mu = xSemaphoreCreateMutex();
    xSemaphoreTake(stage_mu, portMAX_DELAY);
    int64_t now_hint = 0;
    int n = sui_calendar_parse(s_cal_stage, json, &now_hint);
    if (n < 0) { xSemaphoreGive(stage_mu); snprintf(msg, mn, "bad calendar JSON"); return ESP_ERR_INVALID_ARG; }
    // the hub's clock as a fallback when NTP is unreachable
    if (!clock_valid() && now_hint > 1767225600) {
        struct timeval tv = {.tv_sec = (time_t)now_hint};
        settimeofday(&tv, NULL);
        ESP_LOGI(TAG, "clock set from the calendar push");
    }
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    char csv[sizeof(s_cfg.cal_select)];
    snprintf(csv, sizeof(csv), "%s", s_cfg.cal_select);
    xSemaphoreGive(s_cfg_mu);
    sui_calendar_select(s_cal_stage, csv);
    s_cal_stage->updated = time(NULL);
    xSemaphoreTake(s_cal_mu, portMAX_DELAY);
    memcpy(s_cal, s_cal_stage, sizeof(*s_cal));
    s_cal_version++;
    xSemaphoreGive(s_cal_mu);
    int cals = s_cal_stage->n_cals;
    xSemaphoreGive(stage_mu);
    snprintf(msg, mn, "%d events from %d calendars", n, cals);
    ESP_LOGI(TAG, "calendar: %s", msg);
    return ESP_OK;
}

char *screen_app_calendar_json(void)
{
    cJSON *j = cJSON_CreateObject();
    if (s_ready) {
        xSemaphoreTake(s_cal_mu, portMAX_DELAY);
        cJSON_AddNumberToObject(j, "updated", (double)s_cal->updated);
        cJSON *cals = cJSON_AddArrayToObject(j, "calendars");
        for (int i = 0; i < s_cal->n_cals; i++) {
            const sui_cal_src_t *c = &s_cal->cals[i];
            cJSON *o = cJSON_CreateObject();
            char col[8];
            snprintf(col, sizeof(col), "#%06lx", (unsigned long)(c->color & 0xFFFFFF));
            cJSON_AddStringToObject(o, "id", c->id);
            cJSON_AddStringToObject(o, "name", c->name[0] ? c->name : c->id);
            cJSON_AddStringToObject(o, "color", col);
            cJSON_AddBoolToObject(o, "selected", c->selected);
            int cnt = 0;
            for (int k = 0; k < s_cal->n_events; k++) cnt += s_cal->ev[k].cal == i;
            cJSON_AddNumberToObject(o, "events", cnt);
            cJSON_AddItemToArray(cals, o);
        }
        cJSON *evs = cJSON_AddArrayToObject(j, "events");
        for (int k = 0; k < s_cal->n_events; k++) {
            const sui_event_t *e = &s_cal->ev[k];
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "summary", e->title);
            cJSON_AddNumberToObject(o, "start", (double)e->start);
            cJSON_AddNumberToObject(o, "end", (double)e->end);
            cJSON_AddBoolToObject(o, "all_day", e->all_day);
            if (e->cal < s_cal->n_cals) cJSON_AddStringToObject(o, "cal", s_cal->cals[e->cal].id);
            if (e->where[0]) cJSON_AddStringToObject(o, "location", e->where);
            cJSON_AddItemToArray(evs, o);
        }
        xSemaphoreGive(s_cal_mu);
    }
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

void screen_app_photos_changed(void) { if (s_loader) xTaskNotifyGive(s_loader); }

esp_err_t screen_app_show_photo(const char *name)
{
    int i = photos_find(name);
    if (i < 0) return ESP_ERR_NOT_FOUND;
    cmd_t c = {.kind = CMD_SHOW_PHOTO, .arg = i, .src = SUI_SRC_REMOTE};
    post_cmd(&c);
    return ESP_OK;
}
