// Orvo -- a desk robot: animated face + Home Assistant voice satellite.
// Board: Waveshare ESP32-P4-Module-DEV-KIT + 4-DSI-TOUCH-A.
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
#include "portal.h"
#include "qrcode.h"
#include "screen_app.h"

static const char *TAG = "orvo";

#if CONFIG_ORVO_WAKE_HEY_ORVO
#define WAKE_NAME "hey_orvo"
#elif CONFIG_ORVO_WAKE_OKAY_NABU
#define WAKE_NAME "okay_nabu"
#else
#define WAKE_NAME "hey_jarvis"
#endif

static face_renderer_t s_r;
static face_anim_t s_anim;
static face_sched_t s_sched;
static face_scene_t s_scene;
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

static void print_help(void)
{
    printf("\n=== Orvo controls ===\n"
           "  q       next expression (in order) + reset random timer   (BOOT button does the same%s)\n"
           "  1..6    jump: 1 happy, 2 fierce, 3 sleepy, 4 talking, 5 drinking, 6 thinking\n"
           "  7 / 8   preview the voice faces: 7 listening, 8 confused\n"
           "  p       pause / resume the random scheduler\n"
           "  r       pick a random expression now\n"
           "  h or ?  this help\n"
           "  :wifi <ssid> <password>   save Wi-Fi credentials (NVS) and reconnect\n"
           "  :forget                   erase saved Wi-Fi credentials\n"
           "  :status                   network / Home Assistant status\n"
           "  :face <name> [seconds]    show a face (%s; 'idle' = back to normal)\n"
           "  :setup                    open the Orvo-Setup Wi-Fi hotspot + setup page now\n"
           "  :screen [status|config]   screen mode status / settings (JSON)\n"
           "  :screen <face|photos|calendar|music> [pin]   show a screen;  :screen <next|prev|pause|resume|pin|unpin|clear>\n"
           "  :music [status|config]    music player state;  :music <play|pause|next|prev|stop>, :music volume 40, :music seek -30\n"
           "Voice: say \"%s\" (wake word is chosen in your HA Assist pipeline).\n"
           "Web: http://orvo.local/ (dashboard)  --  API: /status, /face?e=<name>&hold=<s>, /screen?mode=<m>\n\n",
#if CONFIG_ORVO_NET_ETHERNET
           " -- disabled with Ethernet",
#else
           "",
#endif
           app_face_names(),
           !strcmp(WAKE_NAME, "hey_orvo") ? "Hey Orvo" : (!strcmp(WAKE_NAME, "okay_nabu") ? "Okay Nabu" : "Hey Jarvis"));
}

// Strip one pair of surrounding double quotes (":wifi MyWiFi \"pa ss\"" -> pa ss) and
// trailing CR/LF. Everything else (spaces, symbols, inner quotes) is kept verbatim.
static void unquote(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        memmove(s, s + 1, n - 2);
        s[n - 2] = 0;
    }
}

static void on_line(const char *line)
{
    while (*line == ' ') line++;
    if (!strncmp(line, "wifi ", 5)) {
        char ssid[33] = {0}, pass[66] = {0};
        const char *p = line + 5;
        while (*p == ' ') p++;
        int i = 0;
        if (*p == '"') {                   // :wifi "My Network" password
            p++;
            while (*p && *p != '"' && i < 32) ssid[i++] = *p++;
            if (*p == '"') p++;
        } else {
            while (*p && *p != ' ' && i < 32) ssid[i++] = *p++;
        }
        while (*p == ' ') p++;
        snprintf(pass, sizeof(pass), "%s", p);
        unquote(pass);                     // :wifi MyWiFi "my pass"  ==  :wifi MyWiFi my pass
        if (!ssid[0]) { printf("usage: :wifi <ssid> <password>   (quote either one if it has spaces)\n"); return; }
        if (strlen(pass) > 64) { printf("password too long (max 64 characters)\n"); return; }
        if (pass[0] && strlen(pass) < 8) printf("warning: WPA passwords are 8..64 characters; got %u\n", (unsigned)strlen(pass));
        printf("saving Wi-Fi \"%s\" (password %u characters)\n", ssid, (unsigned)strlen(pass));
        net_set_wifi(ssid, pass);
    } else if (!strcmp(line, "forget")) {
        net_forget_wifi();
    } else if (!strcmp(line, "setup")) {
        net_start_setup("console :setup");
    } else if (!strcmp(line, "status")) {
        net_print_status();
        printf("home assistant: %s, wake word hint: %s, timers: %d, face: %s\n",
               orvo_sat_connected() ? (orvo_sat_streaming() ? "connected, streaming" : "connected") : "not connected",
               WAKE_NAME, orvo_sat_active_timers(), face_expr_name(app_face_current()));
    } else if (!strncmp(line, "face", 4) && (line[4] == ' ' || line[4] == 0)) {
        char name[32] = {0};
        float hold = -1.f;
        const char *p = line + 4;
        while (*p == ' ') p++;
        int i = 0;
        while (*p && *p != ' ' && i < (int)sizeof(name) - 1) name[i++] = *p++;
        while (*p == ' ') p++;
        if (*p) hold = strtof(p, NULL);
        face_expr_t e;
        if (!name[0] || !app_face_parse(name, &e)) {
            printf("usage: :face <name> [seconds]   names: %s, idle\n", app_face_names());
            return;
        }
        app_face_request(e, hold, "console :face");
    } else if (!strncmp(line, "screen", 6) && (line[6] == ' ' || line[6] == 0)) {
        const char *p = line + 6;
        while (*p == ' ') p++;
        char msg[96];
        if (!*p || !strcmp(p, "status")) {
            char *s = screen_app_status_json();
            printf("%s\n", s ? s : "{}");
            free(s);
            return;
        }
        if (!strcmp(p, "config")) {
            char *s = screen_app_config_json();
            printf("%s\n", s ? s : "{}");
            free(s);
            return;
        }
        bool is_mode = !strncmp(p, "face", 4) || !strncmp(p, "photos", 6) || !strncmp(p, "calendar", 8) || !strncmp(p, "music", 5);
        bool pin = strstr(p, " pin") != NULL;
        char word[16] = {0};
        sscanf(p, "%15s", word);
        esp_err_t e = screen_app_command(is_mode ? word : NULL, is_mode ? NULL : word, is_mode ? (pin ? 1 : -1) : -1, 0.f,
                                         "remote", msg, sizeof(msg));
        printf("screen: %s%s\n", e == ESP_OK ? "" : "error: ", msg);
    } else if (!strncmp(line, "music", 5) && (line[5] == ' ' || line[5] == 0)) {
        const char *p = line + 5;
        while (*p == ' ') p++;
        if (!*p || !strcmp(p, "status") || !strcmp(p, "config")) {
            char *s = !strcmp(p, "config") ? music_app_config_json() : music_app_status_json();
            printf("%s\n", s ? s : "{}");
            free(s);
            return;
        }
        char word[16] = {0};
        int arg = 0;
        sscanf(p, "%15s %d", word, &arg);
        char msg[96];
        esp_err_t e = music_app_command(word, arg, msg, sizeof(msg));
        printf("music: %s%s\n", e == ESP_OK ? "" : "error: ", msg);
    } else {
        printf("unknown command ':%s' (try :wifi, :forget, :status, :face, :screen, :music, :setup)\n", line);
    }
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

/* ------------------------------------------------------------------ on-screen setup cue */
// While the Orvo-Setup hotspot is up and a screen is attached, a Wi-Fi icon and a QR code
// (scan = join the hotspot) are drawn in the bottom-right corner on top of the face.
#define QR_MAX 41
static volatile bool s_cue_on;
static volatile bool s_cue_dirty;
static uint8_t s_qr[QR_MAX][QR_MAX];
static int s_qr_n;

static void qr_capture(esp_qrcode_handle_t q)
{
    int n = esp_qrcode_get_size(q);
    if (n > QR_MAX) n = 0;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) s_qr[y][x] = esp_qrcode_get_module(q, x, y);
    s_qr_n = n;
    esp_qrcode_print_console(q);       // headless: scan it straight off the serial console
}

void app_set_setup_cue(bool on, const char *qr_text)
{
    if (on && qr_text) {
        s_cue_on = false;
        esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
        cfg.display_func = qr_capture;
        cfg.max_qrcode_version = 6;
        cfg.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
        if (esp_qrcode_generate(&cfg, qr_text) != ESP_OK) s_qr_n = 0;
    }
    s_cue_on = on;
    s_cue_dirty = true;
}

#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
static void fill(uint16_t *fb, int x0, int y0, int w, int h, uint16_t c)
{
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= FACE_H) continue;
        for (int x = x0; x < x0 + w; x++) if (x >= 0 && x < FACE_W) fb[y * FACE_W + x] = c;
    }
}

static void draw_setup_cue(uint16_t *fb)
{
    const uint16_t ink = RGB565(0x1A, 0x22, 0x1F), paper = RGB565(0xF4, 0xFA, 0xF7);
    const int mod = s_qr_n ? (s_qr_n <= 29 ? 5 : 4) : 0;
    const int side = s_qr_n * mod + 4 * mod;               // 2-module quiet zone each side
    const int x0 = FACE_W - side - 12, y0 = FACE_H - side - 12;
    if (s_qr_n) {
        fill(fb, x0, y0, side, side, paper);
        for (int y = 0; y < s_qr_n; y++)
            for (int x = 0; x < s_qr_n; x++)
                if (s_qr[y][x]) fill(fb, x0 + (x + 2) * mod, y0 + (y + 2) * mod, mod, mod, ink);
    }
    // Wi-Fi icon (three arcs + dot) centred above the QR code, in the face's ink colour
    const int cx = s_qr_n ? x0 + side / 2 : FACE_W - 70, cy = s_qr_n ? y0 - 10 : FACE_H - 20;
    for (int y = cy - 46; y <= cy + 6; y++) {
        for (int x = cx - 46; x <= cx + 46; x++) {
            if (x < 0 || x >= FACE_W || y < 0 || y >= FACE_H) continue;
            int dx = x - cx, dy = y - cy;
            int d2 = dx * dx + dy * dy;
            bool on = d2 <= 36;                                   // dot
            if (!on && dy < 0 && (dx < 0 ? -dx : dx) <= -dy) {    // 90-degree wedge pointing up
                on = (d2 >= 14 * 14 && d2 <= 20 * 20) || (d2 >= 26 * 26 && d2 <= 32 * 32) ||
                     (d2 >= 38 * 38 && d2 <= 44 * 44);
            }
            if (on) fb[y * FACE_W + x] = ink;
        }
    }
}

static void voice_log(const char *msg, void *ctx) { ESP_LOGI("voice", "%s", msg); }
static void sat_log(const char *msg) { ESP_LOGI("wyoming", "%s", msg); }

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
            if (ev.kind == INPUT_HELP) { print_help(); continue; }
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
        face_anim_build(&s_anim, &s_scene);
        face_rect_t dirty;
        bool cue_changed = s_cue_dirty;
        if (cue_changed) {
            s_cue_dirty = false;
            face_render_invalidate(&s_r);                     // full redraw (also erases an old cue)
        }
        bool changed = face_render(&s_r, &s_scene, &dirty);
        if (s_cue_on && !display_is_headless() && changed) draw_setup_cue(s_r.fb);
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
    input_set_line_handler(on_line);
    // Render on core 1; network, audio and the Wyoming threads stay on core 0.
    xTaskCreatePinnedToCore(face_task, "face", 8192, q, 4, NULL, 1);

    esp_err_t ae = audio_init(CONFIG_ORVO_VOLUME, (float)CONFIG_ORVO_MIC_GAIN_DB);
    if (ae != ESP_OK) ESP_LOGE(TAG, "audio init failed (%s): voice disabled, face keeps running", esp_err_to_name(ae));
    ESP_ERROR_CHECK(net_start(CONFIG_ORVO_HOSTNAME, CONFIG_ORVO_SAT_NAME, CONFIG_ORVO_SAT_PORT));
    esp_err_t se = screen_app_start(s_voice);
    if (se != ESP_OK) ESP_LOGE(TAG, "screen modes unavailable (%s): Orvo's face only", esp_err_to_name(se));
    if (ae == ESP_OK) music_app_start();        // Orvo's speaker as a player for the home music server
    if (portal_start() != ESP_OK) ESP_LOGE(TAG, "web server failed to start (face API / setup page unavailable)");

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
    print_help();
}
