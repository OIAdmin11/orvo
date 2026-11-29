// scr_work.c -- background workers: chimes, saves, Wi-Fi scan / join / forget; the Settings > Wi-Fi and Now Playing models.
#include "esp_attr.h"
#include "screen_app_priv.h"

static const char *TAG = "screen";
static uint32_t s_mus_seen = 0xFFFFFFFF;
        // ... or "there is no art"
static uint32_t s_art_shown = 0xFFFFFFFF;
static net_scan_item_t s_scan_res[SUI_WIFI_MAX];   // guarded by s_wifi_mu
static int s_scan_n;
static volatile uint32_t s_scan_seq;
static volatile uint32_t s_scan_seen;
static char s_join_ssid[33];      // guarded by s_wifi_mu
static char s_join_pass[65];
static volatile bool s_scan_busy;
static float s_wifi_poll_t = 1e9f;

/* ------------------------------------------------------------------ chimes */
// Tiny synthesized UI sounds (24 kHz mono): soft sine "glass" notes with a fast attack.
static int synth(int16_t *out, int max, const float *notes, int n_notes, float note_s, float gap_s, float amp)
{
    const int sr = 24000;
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
    static EXT_RAM_BSS_ATTR int16_t buf[24000 * 6 / 10];   // 28.8 KB: PSRAM
    const int max = sizeof(buf) / sizeof(buf[0]);
    int n = 0;
    switch (c) {
    case SUI_CHIME_MODE: { const float f[] = {784.f, 1175.f}; n = synth(buf, max, f, 2, 0.14f, 0.0f, 0.16f); break; }
    case SUI_CHIME_FACE: { const float f[] = {1175.f, 784.f}; n = synth(buf, max, f, 2, 0.13f, 0.0f, 0.14f); break; }
    case SUI_CHIME_PIN: { const float f[] = {1319.f, 1319.f}; n = synth(buf, max, f, 2, 0.07f, 0.03f, 0.13f); break; }
    case SUI_CHIME_MENU: { const float f[] = {988.f}; n = synth(buf, max, f, 1, 0.12f, 0.f, 0.13f); break; }
    case SUI_CHIME_TAP: { const float f[] = {1568.f}; n = synth(buf, max, f, 1, 0.05f, 0.f, 0.10f); break; }
    case SUI_CHIME_PHOTO: { const float f[] = {1047.f}; n = synth(buf, max, f, 1, 0.08f, 0.f, 0.09f); break; }
    case SUI_CHIME_KEY: { const float f[] = {2093.f}; n = synth(buf, max, f, 1, 0.03f, 0.f, 0.06f); break; }
    case SUI_CHIME_OK: { const float f[] = {784.f, 988.f, 1319.f}; n = synth(buf, max, f, 3, 0.11f, 0.0f, 0.15f); break; }
    case SUI_CHIME_ERR: { const float f[] = {440.f, 349.f}; n = synth(buf, max, f, 2, 0.13f, 0.02f, 0.14f); break; }
    default: return;
    }
    if (n) audio_play_chime(buf, n);
}

void scr_work(work_kind_t k, int arg)
{
    work_t w = {k, arg};
    if (s_workq) xQueueSend(s_workq, &w, 0);
}

void scr_work_task(void *arg)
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
        case WORK_SAVE: scr_cfg_save(); break;
        case WORK_RAMBLE: scr_ramble_send(w.arg); break;
        case WORK_SETUP_DONE: {
            nvs_handle_t h;
            if (nvs_open("orvo_scr", NVS_READWRITE, &h) == ESP_OK) {
                if (nvs_set_u8(h, "setup", 1) == ESP_OK) nvs_commit(h);
                nvs_close(h);
            }
            ESP_LOGI(TAG, "first-run setup finished");
            break;
        }
        }
    }
}

/* ------------------------------------------------------------------ Settings > Wi-Fi */
void scr_wifi_task(void *arg)
{
    wifi_work_t w;
    for (;;) {
        // idle: refresh the cached signal strength every 10 s (2 s while Settings is open)
        TickType_t wait = pdMS_TO_TICKS(s_mgr.shown == SUI_MODE_SETTINGS ? 2000 : 10000);
        if (xQueueReceive(s_wifiq, &w, wait) != pdTRUE) { net_refresh_rssi(); continue; }
        if (w == WIFI_SCAN) {
            net_scan_item_t *res = calloc(SUI_WIFI_MAX, sizeof(*res));
            int n = res ? net_scan(res, SUI_WIFI_MAX) : -1;
            xSemaphoreTake(s_wifi_mu, portMAX_DELAY);
            s_scan_n = n;
            if (n > 0) memcpy(s_scan_res, res, sizeof(*res) * n);
            xSemaphoreGive(s_wifi_mu);
            free(res);
            s_scan_busy = false;
            s_scan_seq++;
            ESP_LOGI(TAG, "settings: Wi-Fi scan found %d network(s)", n);
        } else if (w == WIFI_JOIN) {
            char ssid[33], pass[65];
            xSemaphoreTake(s_wifi_mu, portMAX_DELAY);
            snprintf(ssid, sizeof(ssid), "%s", s_join_ssid);
            snprintf(pass, sizeof(pass), "%s", s_join_pass);
            memset(s_join_pass, 0, sizeof(s_join_pass));
            xSemaphoreGive(s_wifi_mu);
            ESP_LOGI(TAG, "settings: joining \"%s\" from the touch screen", ssid);
            net_set_wifi(ssid, pass);                       // same path as  :wifi  and the setup page
            memset(pass, 0, sizeof(pass));
        } else if (w == WIFI_FORGET) {
            ESP_LOGI(TAG, "settings: forgetting the saved Wi-Fi (touch screen)");
            net_forget_wifi();
        } else if (w == WIFI_FACTORY_RESET) {
            // everything Orvo remembers lives in NVS (Wi-Fi, settings, pairing state, setup flag);
            // photos are on their own partition / the SD card and stay
            ESP_LOGW(TAG, "FACTORY RESET from the touch screen: erasing NVS and restarting");
            vTaskDelay(pdMS_TO_TICKS(400));
            nvs_flash_deinit();
            esp_err_t e = nvs_flash_erase();
            if (e != ESP_OK) ESP_LOGE(TAG, "nvs erase: %s", esp_err_to_name(e));
            esp_restart();
        }
    }
}

static void wifi_post(wifi_work_t w) { if (s_wifiq) xQueueSend(s_wifiq, &w, 0); }

// render task: refresh the model a few times a second, pick up scan results, carry out requests
void scr_wifi_update(float dt)
{
    sui_wifi_t *w = &s_wifi;
    bool ch = false;
    s_wifi_poll_t += dt;
    if (s_wifi_poll_t >= 0.25f) {
        s_wifi_poll_t = 0.f;
        net_info_t ni;
        net_get_info(&ni);
        bool avail = ni.wifi;
        int rssi = ni.connected ? ni.rssi : 0;
        // quantize the signal so it doesn't redraw for every dBm of wobble
        int rq = rssi ? (rssi / 3) * 3 : 0;
        if (avail != w->available || ni.connected != w->connected || ni.connecting != w->connecting ||
            strcmp(ni.ssid, w->ssid) || strcmp(ni.ip, w->ip) || rq != w->rssi || ni.last_reason != w->reason ||
            orvo_sat_connected() != w->ha_paired) {
            w->available = avail;
            w->connected = ni.connected;
            w->connecting = ni.connecting;
            snprintf(w->ssid, sizeof(w->ssid), "%s", avail ? ni.ssid : "");
            snprintf(w->ip, sizeof(w->ip), "%s", ni.ip);
            w->rssi = rq;
            w->reason = ni.last_reason;
            w->reason_text = ni.last_reason_text ? ni.last_reason_text : "";
            w->ha_paired = orvo_sat_connected();
            ch = true;
        }
        if (strcmp(ni.mac, w->mac)) { snprintf(w->mac, sizeof(w->mac), "%s", ni.mac); ch = true; }
        // until setup is finished the setup wizard is where Orvo starts (needs the touch screen)
        s_mgr.set.required = s_touch_ok && !s_setup_done;
    }
    if (s_scan_seq != s_scan_seen && xSemaphoreTake(s_wifi_mu, 0) == pdTRUE) {
        s_scan_seen = s_scan_seq;
        w->scanning = s_scan_busy;
        w->scanned = true;
        w->scan_failed = s_scan_n < 0;
        if (s_scan_n >= 0) {
            w->n = 0;
            for (int i = 0; i < s_scan_n && w->n < SUI_WIFI_MAX; i++) {
                sui_net_t *o = &w->nets[w->n++];
                snprintf(o->ssid, sizeof(o->ssid), "%.32s", s_scan_res[i].ssid);
                o->rssi = s_scan_res[i].rssi;
                o->secure = s_scan_res[i].secure;
            }
        }
        xSemaphoreGive(s_wifi_mu);
        ch = true;
    }
    uint32_t rqb = sui_mgr_take_wifi_req(&s_mgr);
    if ((rqb & SUI_WIFI_REQ_SCAN) && w->available && !s_scan_busy) {
        s_scan_busy = true;
        w->scanning = true;
        ch = true;
        wifi_post(WIFI_SCAN);
    }
    if (rqb & SUI_WIFI_REQ_CONNECT) {
        xSemaphoreTake(s_wifi_mu, portMAX_DELAY);
        snprintf(s_join_ssid, sizeof(s_join_ssid), "%s", s_mgr.set.join_ssid);
        snprintf(s_join_pass, sizeof(s_join_pass), "%s", s_mgr.set.join_pass);
        xSemaphoreGive(s_wifi_mu);
        wifi_post(WIFI_JOIN);
    }
    if (rqb & SUI_WIFI_REQ_FORGET) wifi_post(WIFI_FORGET);
    if (rqb & SUI_WIFI_REQ_CFG) scr_cfg_from_screen();
    if (rqb & SUI_WIFI_REQ_VOL_TEST) scr_work(WORK_CHIME, SUI_CHIME_OK);      // even with sound effects off
    if (rqb & SUI_WIFI_REQ_RAMBLE) scr_ramble_now();
    if (rqb & SUI_WIFI_REQ_SETUP_DONE) { s_setup_done = true; scr_work(WORK_SETUP_DONE, 0); }
    if (rqb & SUI_WIFI_REQ_RESET) wifi_post(WIFI_FACTORY_RESET);
    if (ch) w->version++;
}

/* ------------------------------------------------------------------ render task side */
// pull the music player's state into the Now Playing model (render task, every frame)
void scr_music_update(void)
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
