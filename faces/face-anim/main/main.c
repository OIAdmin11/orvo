// face_anim -- Orvo's robot face on the ESP32-P4-Module-DEV-KIT + 4-DSI-TOUCH-A.
// Random expression every CONFIG_FACE_DWELL_MIN..MAX ms; 'q' (console) or BOOT = next.
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "face_core.h"
#include "display_p4.h"
#include "input.h"

static const char *TAG = "face";

static face_renderer_t s_r;
static face_anim_t s_anim;
static face_sched_t s_sched;
static face_scene_t s_scene;

static void *must_alloc(size_t n, uint32_t caps, const char *what)
{
    void *p = heap_caps_aligned_alloc(128, n, caps);
    if (!p) {
        ESP_LOGE(TAG, "out of memory for %s (%u bytes)", what, (unsigned)n);
        abort();
    }
    return p;
}

static void print_help(void)
{
    printf("\n=== Robot face controls ===\n"
           "  q       next expression (in order) + reset random timer   (BOOT button does the same)\n"
           "  1..6    jump: 1 happy, 2 fierce, 3 sleepy, 4 talking, 5 drinking, 6 thinking\n"
           "  p       pause / resume the random scheduler\n"
           "  r       pick a random expression now\n"
           "  h or ?  this help\n\n");
}

static void show(face_expr_t e, const char *why)
{
    ESP_LOGI(TAG, "expression -> %s (%s)", face_expr_name(e), why);
    face_anim_go(&s_anim, e);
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
            switch (ev.kind) {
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
            case INPUT_HELP: print_help(); break;
            }
        }
        int64_t now = esp_timer_get_time();
        float dt = (now - last) / 1e6f;
        last = now;
        face_expr_t e;
        if (face_sched_tick(&s_sched, dt, &e)) show(e, "random");
        face_anim_update(&s_anim, dt);

        int64_t t0 = esp_timer_get_time();
        face_anim_build(&s_anim, &s_scene);
        face_rect_t dirty;
        bool changed = face_render(&s_r, &s_scene, &dirty);
        int64_t t1 = esp_timer_get_time();
        if (changed) {
            display_present(s_r.fb);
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
            ESP_LOGI(TAG, "%.1f fps loop, %.1f flips/s, render %.1f ms, rotate+flip %.1f ms, worst frame %.1f ms [%s]",
                     frames / secs, presents / secs, render_us / 1000.f / frames, present_us / 1000.f / frames,
                     worst_us / 1000.f, face_expr_name(s_anim.cur));
            stat_t0 = now; frames = presents = 0; render_us = present_us = worst_us = 0;
        }
#endif
        // fixed-rate loop; if a frame overruns, don't try to "catch up"
        if (!xTaskDelayUntil(&wake, period_ticks)) wake = xTaskGetTickCount();
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Robot face starting (800x480 landscape on 4-DSI-TOUCH-A)");
    ESP_ERROR_CHECK(display_init(CONFIG_FACE_BACKLIGHT_PERCENT));

    uint16_t *fb = must_alloc(FACE_W * FACE_H * 2, MALLOC_CAP_SPIRAM, "face canvas");
    uint8_t *scratch = must_alloc(FACE_W * FACE_H, MALLOC_CAP_SPIRAM, "coverage scratch");
    float *rowcov = must_alloc((FACE_W + 8) * sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT, "row coverage");
    size_t pool_n = face_can_cache_bytes();
    void *pool = heap_caps_malloc(pool_n, MALLOC_CAP_SPIRAM);
    if (!pool) ESP_LOGW(TAG, "no PSRAM for can cache (%u bytes); drinking will be slower", (unsigned)pool_n);
    int64_t t0 = esp_timer_get_time();
    face_renderer_init(&s_r, fb, scratch, rowcov, pool, pool ? pool_n : 0);
    ESP_LOGI(TAG, "pre-rotated READY BULL can: %u KB in %.0f ms", (unsigned)(pool_n / 1024),
             (esp_timer_get_time() - t0) / 1000.f);

    uint32_t seed = esp_random();
    face_expr_t first = CONFIG_FACE_START_EXPRESSION < EXPR_COUNT ? (face_expr_t)CONFIG_FACE_START_EXPRESSION
                                                                  : (face_expr_t)(seed % EXPR_COUNT);
    face_anim_init(&s_anim, first, seed);
    face_sched_init(&s_sched, first, CONFIG_FACE_DWELL_MIN_MS, CONFIG_FACE_DWELL_MAX_MS, seed ^ 0x5bd1e995u);
#if !CONFIG_FACE_AUTO_START
    s_sched.paused = true;
#endif
    ESP_LOGI(TAG, "expression -> %s (boot)", face_expr_name(first));

    QueueHandle_t q = input_start(CONFIG_FACE_BOOT_GPIO);
    print_help();
    // Render on core 1; the input tasks and Wi-Fi/hosted stacks (if added later) keep core 0.
    xTaskCreatePinnedToCore(face_task, "face", 8192, q, 4, NULL, 1);
}
