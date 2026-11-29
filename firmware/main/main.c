// Orvo -- a desk robot: animated face + Home Assistant voice satellite.
// Board: Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 (all-in-one; see board.h). Dev-kit build: ../orvo-voice
//
//  * Idle: random expression every CONFIG_FACE_DWELL_MIN..MAX ms; 'q' (console) or BOOT = next.
//  * "Hey Orvo ...": Home Assistant (Wyoming integration) runs wake word -> STT -> intent -> TTS;
//    face_voice pairs each pipeline moment and each kind of request with a face
//    (components/face_core/face_intent_map.c is the one file to edit).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pthread.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "audio_p4.h"
#include "display_p4.h"
#include "face_core.h"
#include "face_voice.h"
#include "input.h"
#include "music_app.h"
#include "net.h"
#include "orvo_sat.h"
#include "app.h"
#include "console.h"
#include "diag.h"
#include "portal.h"
#include "screen_app.h"

static const char *TAG = "orvo";


// the big renderer/scene state (~34 KB) lives in PSRAM: internal RAM is kept for ESP-Hosted's
// SDIO DMA buffers, which a fast HA TTS burst needs in one contiguous block
static EXT_RAM_BSS_ATTR face_renderer_t s_r;
static face_anim_t s_anim;
static face_sched_t s_sched;
static EXT_RAM_BSS_ATTR face_scene_t s_scene;
static face_voice_t *s_voice;

static void *must_alloc(size_t n, uint32_t caps, const char *what)
{
    void *p = heap_caps_aligned_alloc(128, n, caps);
    if (!p) {
        ESP_LOGE(TAG, "out of memory for %s (%u bytes)", what, (unsigned)n);
        abort();
    }
    return p;
}

/* ------------------------------------------------------------------ face requests (any task) */
#define FACE_DEFAULT_HOLD_S 8.f
static volatile face_expr_t s_cur_face = EXPR_HAPPY;
static float s_hold_left;          // face task only
static bool s_hold_forever;
static face_expr_t s_hold_prev;

static const struct { const char *name; face_expr_t e; } k_face_names[] = {
    {"happy", EXPR_HAPPY}, {"smile", EXPR_HAPPY},
    {"fierce", EXPR_FIERCE}, {"angry", EXPR_FIERCE}, {"mad", EXPR_FIERCE},
    {"sleepy", EXPR_SLEEPY}, {"sleep", EXPR_SLEEPY}, {"tired", EXPR_SLEEPY},
    {"talking", EXPR_TALKING}, {"talk", EXPR_TALKING},
    {"drink", EXPR_DRINKING}, {"drinking", EXPR_DRINKING}, {"readybull", EXPR_DRINKING},
    {"ready_bull", EXPR_DRINKING}, {"ready-bull", EXPR_DRINKING}, {"ready bull", EXPR_DRINKING},
    {"thinking", EXPR_THINKING}, {"think", EXPR_THINKING},
    {"listening", EXPR_LISTENING}, {"listen", EXPR_LISTENING},
    {"confused", EXPR_CONFUSED},
    {"idle", EXPR_COUNT}, {"auto", EXPR_COUNT}, {"normal", EXPR_COUNT}, {"random", EXPR_COUNT},
};

const char *app_face_names(void) { return "happy, fierce, sleepy, talking, drink, thinking, listening, confused"; }

bool app_face_parse(const char *name, face_expr_t *out)
{
    if (!name) return false;
    for (size_t i = 0; i < sizeof(k_face_names) / sizeof(k_face_names[0]); i++) {
        if (!strcasecmp(name, k_face_names[i].name)) { *out = k_face_names[i].e; return true; }
    }
    // numeric index 0..7 is accepted too
    if (name[0] >= '0' && name[0] <= '7' && !name[1]) { *out = (face_expr_t)(name[0] - '0'); return true; }
    return false;
}

bool app_face_request(face_expr_t e, float hold_s, const char *source)
{
    if (hold_s < 0.f) hold_s = FACE_DEFAULT_HOLD_S;
    if (hold_s > 3600.f) hold_s = 3600.f;
    return input_post(INPUT_FACE, (int)e, hold_s, source);
}

face_expr_t app_face_current(void) { return s_cur_face; }

// privacy mode: lines that quote what was said (or answered) stay out of the log
static bool quiet(const char *msg) { return screen_app_privacy() && strchr(msg, '"'); }
static void voice_log(const char *msg, void *ctx) { if (!quiet(msg)) ESP_LOGI("voice", "%s", msg); }
static void sat_log(const char *msg) { if (!quiet(msg)) ESP_LOGI("wyoming", "%s", msg); }

static void show(face_expr_t e, const char *why)
{
    ESP_LOGI(TAG, "expression -> %s (%s)", face_expr_name(e), why);
    face_anim_go(&s_anim, e);
    s_cur_face = e;
}

static void face_task(void *arg)
{
    QueueHandle_t q = (QueueHandle_t)arg;
    const TickType_t period_ticks = pdMS_TO_TICKS(1000 / CONFIG_FACE_TARGET_FPS) > 0 ? pdMS_TO_TICKS(1000 / CONFIG_FACE_TARGET_FPS) : 1;
    int64_t last = esp_timer_get_time(), stat_t0 = last;
    int frames = 0, presents = 0;
    int64_t render_us = 0, present_us = 0, worst_us = 0;
    TickType_t wake = xTaskGetTickCount();

    for (;;) {
        input_event_t ev;
        while (xQueueReceive(q, &ev, 0) == pdTRUE) {
            if (ev.kind == INPUT_HELP) { console_print_help(); continue; }
            if (face_voice_busy(s_voice)) {
                // Manual input ends an "after" face (e.g. asleep after good night); the
                // key then applies normally. Mid-conversation keys are ignored.
                face_voice_release(s_voice);
                face_voice_update(s_voice, &s_anim, &s_sched, 0.f);
                if (face_voice_busy(s_voice)) { ESP_LOGI(TAG, "busy talking to Home Assistant; key ignored"); continue; }
            }
            if (ev.kind != INPUT_FACE && ev.kind != INPUT_PAUSE_TOGGLE) { s_hold_left = 0.f; s_hold_forever = false; }
            switch (ev.kind) {
            case INPUT_FACE:
                if (ev.arg >= EXPR_COUNT || ev.arg < 0) {          // "idle": back to normal behaviour
                    bool was = s_hold_left > 0.f || s_hold_forever;
                    s_hold_left = 0.f; s_hold_forever = false;
                    if (was && s_sched.paused) show(s_hold_prev, "face request: idle");
                    else s_sched.next_switch = s_sched.now;       // random pick right away
                    break;
                }
                if (!(s_hold_left > 0.f || s_hold_forever)) s_hold_prev = s_cur_face < EXPR_IDLE_COUNT ? s_cur_face : EXPR_HAPPY;
                face_sched_jump(&s_sched, (face_expr_t)ev.arg);
                show((face_expr_t)ev.arg, ev.source);
                s_hold_forever = ev.hold <= 0.f;
                s_hold_left = ev.hold;
                // keep the random scheduler from switching away while the face is held
                s_sched.next_switch = s_sched.now + (s_hold_forever ? 1e9f : ev.hold + 1.f);
                break;
            case INPUT_NEXT: show(face_sched_next(&s_sched), ev.source); break;
            case INPUT_JUMP:
                face_sched_jump(&s_sched, (face_expr_t)ev.arg);
                show((face_expr_t)ev.arg, "console jump");
                break;
            case INPUT_PAUSE_TOGGLE:
                s_sched.paused = !s_sched.paused;
                if (!s_sched.paused) face_sched_jump(&s_sched, s_sched.cur);   // fresh dwell
                ESP_LOGI(TAG, "random scheduler %s", s_sched.paused ? "PAUSED" : "running");
                break;
            case INPUT_RANDOM_NOW: s_sched.next_switch = s_sched.now; break;
            default: break;
            }
        }
        int64_t now = esp_timer_get_time();
        float dt = (now - last) / 1e6f;
        last = now;
        face_voice_update(s_voice, &s_anim, &s_sched, dt);   // pauses the scheduler while busy
        if (s_hold_left > 0.f && !s_hold_forever) {
            s_hold_left -= dt;
            if (s_hold_left <= 0.f) {                          // hold over: back to normal idle
                s_hold_left = 0.f;
                if (!face_voice_busy(s_voice)) {
                    if (s_sched.paused) show(s_hold_prev, "face hold over");
                    else s_sched.next_switch = s_sched.now;
                }
            }
        }
        face_expr_t e;
        if (face_sched_tick(&s_sched, dt, &e)) show(e, "random");
        face_anim_update(&s_anim, dt);
        s_cur_face = face_anim_target(&s_anim);              // read by /status and :status

        int64_t t0 = esp_timer_get_time();
        float hx, hy, hr;
        face_hud_t hud = screen_app_hud(&hx, &hy, &hr);    // speaker / quiet-mode button
        face_anim_set_hud(&s_anim, hud, hx, hy, hr);
        face_anim_build(&s_anim, &s_scene);
        face_rect_t dirty;
        bool changed = face_render(&s_r, &s_scene, &dirty);
        // screen modes (photos / calendar / overlays) are composed on top of / instead of the face
        bool scr_changed = false;
        const uint16_t *frame = screen_app_frame(s_r.fb, dt, changed, &scr_changed);
        int64_t t1 = esp_timer_get_time();
        if (scr_changed) {
            display_present(frame);
            presents++;
        }
        int64_t t2 = esp_timer_get_time();
        render_us += t1 - t0;
        present_us += t2 - t1;
        if (t2 - t0 > worst_us) worst_us = t2 - t0;
        frames++;
#if CONFIG_FACE_LOG_FPS
        if (now - stat_t0 > 5000000) {
            float secs = (now - stat_t0) / 1e6f;
            ESP_LOGI(TAG, "%.1f fps loop, %.1f flips/s, render %.1f ms, rotate+flip %.1f ms, worst %.1f ms [%s]%s",
                     frames / secs, presents / secs, render_us / 1000.f / frames, present_us / 1000.f / frames,
                     worst_us / 1000.f, face_expr_name(s_anim.cur), face_voice_busy(s_voice) ? " voice" : "");
            stat_t0 = now; frames = presents = 0; render_us = present_us = worst_us = 0;
        }
#endif
        if (!xTaskDelayUntil(&wake, period_ticks)) wake = xTaskGetTickCount();
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Orvo starting: face + Home Assistant voice satellite");
    diag_boot_log();
    ESP_ERROR_CHECK(display_init(CONFIG_FACE_BACKLIGHT_PERCENT));

    uint16_t *fb = must_alloc(FACE_W * FACE_H * 2, MALLOC_CAP_SPIRAM, "face canvas");
    uint8_t *scratch = must_alloc(FACE_W * FACE_H, MALLOC_CAP_SPIRAM, "coverage scratch");
    float *rowcov = must_alloc((FACE_W + 8) * sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT, "row coverage");
    size_t pool_n = face_can_cache_bytes();
    void *pool = heap_caps_malloc(pool_n, MALLOC_CAP_SPIRAM);
    if (!pool) ESP_LOGW(TAG, "no PSRAM for can cache (%u bytes); drinking will be slower", (unsigned)pool_n);
    face_renderer_init(&s_r, fb, scratch, rowcov, pool, pool ? pool_n : 0);

    uint32_t seed = esp_random();
    face_expr_t first = CONFIG_FACE_START_EXPRESSION < EXPR_IDLE_COUNT ? (face_expr_t)CONFIG_FACE_START_EXPRESSION
                                                                       : (face_expr_t)(seed % EXPR_IDLE_COUNT);
    face_anim_init(&s_anim, first, seed);
    s_cur_face = first;
    face_sched_init(&s_sched, first, CONFIG_FACE_DWELL_MIN_MS, CONFIG_FACE_DWELL_MAX_MS, seed ^ 0x5bd1e995u);
#if !CONFIG_FACE_AUTO_START
    s_sched.paused = true;
#endif
    s_voice = face_voice_create(&g_face_voice_map, voice_log, NULL);
    ESP_LOGI(TAG, "expression -> %s (boot)", face_expr_name(first));

#if CONFIG_ORVO_NET_ETHERNET
    QueueHandle_t q = input_start(-1);     // GPIO35 is RMII TXD1: no BOOT button with Ethernet
#else
    QueueHandle_t q = input_start(CONFIG_FACE_BOOT_GPIO);
#endif
    console_start();
    // Render on core 1; network, audio and the Wyoming threads stay on core 0.
    xTaskCreatePinnedToCore(face_task, "face", 8192, q, 4, NULL, 1);

    esp_err_t ae = audio_init(CONFIG_ORVO_VOLUME, (float)CONFIG_ORVO_MIC_GAIN_DB);
    if (ae != ESP_OK) ESP_LOGE(TAG, "audio init failed (%s): voice disabled, face keeps running", esp_err_to_name(ae));
    ESP_ERROR_CHECK(net_start(CONFIG_ORVO_HOSTNAME, CONFIG_ORVO_SAT_NAME, CONFIG_ORVO_SAT_PORT));
    esp_err_t se = screen_app_start(s_voice);
    if (se != ESP_OK) ESP_LOGE(TAG, "screen modes unavailable (%s): Orvo's face only", esp_err_to_name(se));
    if (ae == ESP_OK) music_app_start();        // Orvo's speaker as a player for the home music server
    if (portal_start() != ESP_OK) ESP_LOGE(TAG, "web server failed to start (dashboard / face API unavailable)");

    if (ae == ESP_OK) {
        // pthreads used by orvo_sat: core 0, above idle work, below Wi-Fi/lwIP
        esp_pthread_cfg_t pc = esp_pthread_get_default_config();
        pc.pin_to_core = 0;
        pc.prio = 6;
        pc.stack_size = 8192;
        esp_pthread_set_cfg(&pc);

        orvo_sat_cfg_t sc;
        orvo_sat_default_cfg(&sc);
        sc.name = CONFIG_ORVO_SAT_NAME;
        sc.area = CONFIG_ORVO_SAT_AREA;
        sc.port = CONFIG_ORVO_SAT_PORT;
        sc.wake_word_name = WAKE_NAME;
        sc.wake_sound = CONFIG_ORVO_WAKE_SOUND;
        sc.spk_buffer_seconds = CONFIG_ORVO_SPK_BUFFER_S;
        sc.face = s_voice;
        sc.log = sat_log;
        sc.audio = (orvo_audio_if_t){audio_mic_read, audio_spk_write, audio_spk_begin, audio_spk_end, NULL};
        if (orvo_sat_start(&sc) != 0) ESP_LOGE(TAG, "Wyoming satellite failed to start");
        else ESP_LOGI(TAG, "voice ready: add Orvo in HA (Settings > Devices > Wyoming Protocol), wake word hint '%s'", WAKE_NAME);
    }
    console_print_help();
    diag_start(CONFIG_ORVO_DIAG_PERIOD_S);
}
