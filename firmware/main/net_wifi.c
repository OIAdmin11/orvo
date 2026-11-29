// net_wifi.c -- the Wi-Fi link: ESP32-C6 over SDIO (esp_wifi_remote + esp_hosted), saved credentials,
// reconnects, scans, and the cached signal strength.
#include "net_priv.h"
#if CONFIG_ORVO_NET_WIFI

static const char *TAG = "net";
#define NVS_NS "orvo"
#define BIT_RECONNECT (1u << 2)
#define BIT_LINK_UP   (1u << 3)
#define EVB_SCAN_DONE (1u << 0)

static char s_ssid[33], s_pass[65];
static int s_retry;
static volatile int s_last_reason;
static volatile int s_rssi;   // last signal strength (dBm), refreshed by net_refresh_rssi()
static volatile bool s_prov;          // NVS "prov": these credentials have worked before
static volatile bool s_scanning;
static esp_timer_handle_t s_retry_timer;
static TaskHandle_t s_ctl_task;
static SemaphoreHandle_t s_mtx;       // serialises mode changes / scans / reconnects
static EventGroupHandle_t s_evg;

static void notify(uint32_t bits) { if (s_ctl_task) xTaskNotify(s_ctl_task, bits, eSetBits); }

static void retry_cb(void *arg) { if (s_ssid[0] && !s_scanning) esp_wifi_connect(); }
static void prov_set(bool v)
{
    s_prov = v;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        if (v) nvs_set_u8(h, "prov", 1); else nvs_erase_key(h, "prov");
        nvs_commit(h);
        nvs_close(h);
    }
}

static void load_creds(void)
{
    snprintf(s_ssid, sizeof(s_ssid), "%s", CONFIG_ORVO_WIFI_SSID);
    snprintf(s_pass, sizeof(s_pass), "%s", CONFIG_ORVO_WIFI_PASSWORD);
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t n = sizeof(s_ssid);
        if (nvs_get_str(h, "ssid", s_ssid, &n) == ESP_OK) {
            n = sizeof(s_pass);
            if (nvs_get_str(h, "pass", s_pass, &n) != ESP_OK) s_pass[0] = 0;
            ESP_LOGI(TAG, "using Wi-Fi credentials saved on the touch screen / with :wifi (NVS)");
        }
        uint8_t p = 0;
        s_prov = nvs_get_u8(h, "prov", &p) == ESP_OK && p;
        nvs_close(h);
    }
}

static void wifi_apply_and_connect(void)
{
    wifi_config_t wc = {0};
    // 32-char SSIDs / 64-char PSKs fill the field completely (no NUL), so copy by length
    memcpy(wc.sta.ssid, s_ssid, strnlen(s_ssid, sizeof(wc.sta.ssid)));
    memcpy(wc.sta.password, s_pass, strnlen(s_pass, sizeof(wc.sta.password)));
    // WPA_PSK minimum: also joins mixed WPA/WPA2 (TKIP+CCMP) routers; WPA2/WPA3 still preferred.
    wc.sta.threshold.authmode = s_pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    wc.sta.pmf_cfg.capable = true;
    wc.sta.pmf_cfg.required = false;
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;          // pick the strongest AP of that name
    wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_connect();
}

static void arm(esp_timer_handle_t t, int64_t us)
{
    esp_timer_stop(t);
    esp_timer_start_once(t, us);
}

static void on_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    ip_event_got_ip_t *e = data;
    snprintf(g_net_ip_str, sizeof(g_net_ip_str), IPSTR, IP2STR(&e->ip_info.ip));
    g_net_ip = true;
    s_last_reason = 0;
    ESP_LOGI(TAG, "got IP %s -- Home Assistant can now reach Orvo at %s:%d, dashboard http://%s/", g_net_ip_str, g_net_ip_str,
             CONFIG_ORVO_SAT_PORT, g_net_ip_str);
    if (!s_prov) prov_set(true);
    notify(BIT_LINK_UP);   // the RPCs to the C6 run on net_ctl, not on the event task
}

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == WIFI_EVENT_STA_START) {
        if (!s_ssid[0]) {
            ESP_LOGW(TAG, "no Wi-Fi saved: pick a network on Orvo's screen (Settings > Wi-Fi), or type  :wifi <ssid> <password>");
            return;
        }
        ESP_LOGI(TAG, "connecting to Wi-Fi \"%s\" (via ESP32-C6)...", s_ssid);
        wifi_apply_and_connect();
    } else if (id == WIFI_EVENT_STA_CONNECTED) {
        s_retry = 0;
        ESP_LOGI(TAG, "Wi-Fi associated with \"%s\", waiting for DHCP...", s_ssid);
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        g_net_ip = false;
        snprintf(g_net_ip_str, sizeof(g_net_ip_str), "-");
        wifi_event_sta_disconnected_t *d = data;
        if (s_scanning) return;                           // we disconnected on purpose to scan
        s_last_reason = d->reason;
        int delay_ms = s_retry < 5 ? 1000 : 5000;
        s_retry++;
        ESP_LOGW(TAG, "Wi-Fi disconnected from \"%s\" (reason %d: %s), retry #%d in %d s", s_ssid, d->reason,
                 net_reason_text(d->reason), s_retry, delay_ms / 1000);
        if (s_ssid[0]) arm(s_retry_timer, (int64_t)delay_ms * 1000);
    } else if (id == WIFI_EVENT_SCAN_DONE) {
        xEventGroupSetBits(s_evg, EVB_SCAN_DONE);
    }
}

// Once associated: (re)assert no power save -- the C6 firmware can come back up in modem sleep, which
// holds our downlink (HA's TCP ACKs) until the next DTIM beacon and stalls the mic stream -- and log
// what the link actually negotiated.
static void link_tune(void)
{
    wifi_ps_type_t ps = WIFI_PS_MAX_MODEM;
    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_get_ps(&ps);
    wifi_ap_record_t ap = {0};
    esp_wifi_sta_get_ap_info(&ap);
    s_rssi = ap.rssi;
    ESP_LOGI(TAG, "link: power save %s, channel %d, %s%s, RSSI %d dBm", ps == WIFI_PS_NONE ? "off" : "ON",
             ap.primary, ap.phy_11ax ? "11ax" : ap.phy_11n ? "11n" : "11bg", ap.second ? " HT40" : "",
             ap.rssi);
}

static void ctl_task(void *arg)
{
    for (;;) {
        uint32_t bits = 0;
        xTaskNotifyWait(0, UINT32_MAX, &bits, portMAX_DELAY);
        xSemaphoreTake(s_mtx, portMAX_DELAY);
        if (bits & BIT_RECONNECT) {
            esp_timer_stop(s_retry_timer);
            s_retry = 0;
            s_last_reason = 0;
            s_scanning = true;                            // swallow the disconnect event we cause
            esp_wifi_disconnect();
            vTaskDelay(pdMS_TO_TICKS(300));
            s_scanning = false;
            if (s_ssid[0]) {
                ESP_LOGI(TAG, "connecting to Wi-Fi \"%s\" (via ESP32-C6)...", s_ssid);
                wifi_apply_and_connect();
            }
        }
        if (bits & BIT_LINK_UP) link_tune();
        xSemaphoreGive(s_mtx);
    }
}

esp_err_t net_set_wifi(const char *ssid, const char *password)
{
    nvs_handle_t h;
    esp_err_t e = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (e == ESP_OK) {
        nvs_set_str(h, "ssid", ssid);
        nvs_set_str(h, "pass", password ? password : "");
        nvs_erase_key(h, "prov");                       // new network: not proven yet
        e = nvs_commit(h);
        nvs_close(h);
    }
    s_prov = false;
    snprintf(s_ssid, sizeof(s_ssid), "%s", ssid);
    snprintf(s_pass, sizeof(s_pass), "%s", password ? password : "");
    ESP_LOGI(TAG, "Wi-Fi credentials saved for \"%s\" (password %u chars); connecting", s_ssid, (unsigned)strlen(s_pass));
    notify(BIT_RECONNECT);
    return e;
}

esp_err_t net_forget_wifi(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_key(h, "ssid");
        nvs_erase_key(h, "pass");
        nvs_erase_key(h, "prov");
        nvs_commit(h);
        nvs_close(h);
    }
    s_prov = false;
    s_ssid[0] = s_pass[0] = 0;
    esp_timer_stop(s_retry_timer);
    s_scanning = true;
    esp_wifi_disconnect();
    s_scanning = false;
    g_net_ip = false;
    snprintf(g_net_ip_str, sizeof(g_net_ip_str), "-");
    ESP_LOGI(TAG, "saved Wi-Fi credentials erased; pick a network on Orvo's screen (Settings > Wi-Fi)");
    return ESP_OK;
}

static const char *auth_name(wifi_auth_mode_t a)
{
    switch (a) {
    case WIFI_AUTH_OPEN: return "open";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "Enterprise";
    default: return "secured";
    }
}

int net_scan(net_scan_item_t *out, int max)
{
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10000)) != pdTRUE) return -1;
    s_scanning = true;
    esp_timer_stop(s_retry_timer);
    if (!g_net_ip) { esp_wifi_disconnect(); vTaskDelay(pdMS_TO_TICKS(100)); }   // stop a pending connect
    xEventGroupClearBits(s_evg, EVB_SCAN_DONE);
    wifi_scan_config_t sc = {.show_hidden = false, .scan_type = WIFI_SCAN_TYPE_ACTIVE};
    int n = -1;
    if (esp_wifi_scan_start(&sc, false) == ESP_OK &&
        (xEventGroupWaitBits(s_evg, EVB_SCAN_DONE, pdTRUE, pdTRUE, pdMS_TO_TICKS(8000)) & EVB_SCAN_DONE)) {
        uint16_t cnt = 32;
        wifi_ap_record_t *rec = calloc(cnt, sizeof(*rec));
        if (rec && esp_wifi_scan_get_ap_records(&cnt, rec) == ESP_OK) {
            n = 0;
            for (int i = 0; i < cnt && n < max; i++) {
                if (!rec[i].ssid[0]) continue;
                bool dup = false;
                for (int j = 0; j < n; j++) {
                    if (!strcmp(out[j].ssid, (char *)rec[i].ssid)) {
                        dup = true;
                        if (rec[i].rssi > out[j].rssi) out[j].rssi = rec[i].rssi;
                    }
                }
                if (dup) continue;
                snprintf(out[n].ssid, sizeof(out[n].ssid), "%s", (char *)rec[i].ssid);
                out[n].rssi = rec[i].rssi;
                out[n].secure = rec[i].authmode != WIFI_AUTH_OPEN;
                out[n].auth = auth_name(rec[i].authmode);
                n++;
            }
            // strongest first
            for (int i = 1; i < n; i++)
                for (int j = i; j > 0 && out[j].rssi > out[j - 1].rssi; j--) {
                    net_scan_item_t t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
                }
        } else {
            esp_wifi_clear_ap_list();
        }
        free(rec);
    } else {
        ESP_LOGW(TAG, "Wi-Fi scan failed");
        esp_wifi_scan_stop();
    }
    s_scanning = false;
    if (s_ssid[0] && !g_net_ip) arm(s_retry_timer, 500 * 1000);
    xSemaphoreGive(s_mtx);
    return n;
}

esp_err_t net_link_start(void)
{
    load_creds();
    s_mtx = xSemaphoreCreateMutex();
    s_evg = xEventGroupCreate();
    esp_timer_create_args_t ta = {.callback = retry_cb, .name = "wifi_retry"};
    esp_timer_create(&ta, &s_retry_timer);
    xTaskCreatePinnedToCore(ctl_task, "net_ctl", 4096, NULL, 5, &s_ctl_task, 0);

    g_net_netif = esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));   // low latency for the audio stream
    // 802.11b/g/n, not ax: with the C6 in 11ax mode the link to a Wi-Fi 6 router stalled for 1-5 s
    // every ~30 s (server->Orvo ping: 53 of 886 over 1 s, max 5.3 s; on 11n: 3 of 858, max 1.4 s),
    // which starved the mic stream until Home Assistant dropped the satellite. `:link proto ax` to try.
    esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
    ESP_ERROR_CHECK(esp_wifi_start());
    if (!s_ssid[0]) ESP_LOGW(TAG, "first run: no Wi-Fi saved -- Orvo's screen opens Settings > Wi-Fi");
    return ESP_OK;
}

void net_wifi_reconnect(void) { notify(BIT_RECONNECT); }

void net_refresh_rssi(void)
{
    wifi_ap_record_t ap;
    if (g_net_ip && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) s_rssi = ap.rssi;
}

void net_get_info(net_info_t *o)
{
    memset(o, 0, sizeof(*o));
    net_mac_str(o);
    o->wifi = true;
    o->connected = g_net_ip;
    snprintf(o->ssid, sizeof(o->ssid), "%s", s_ssid);
    snprintf(o->ip, sizeof(o->ip), "%s", g_net_ip_str);
    o->rssi = g_net_ip ? s_rssi : 0;   // cached: reading it is an RPC to the C6, never on the render path
    o->last_reason = s_last_reason;
    o->last_reason_text = net_reason_text(s_last_reason);
    o->provisioned = s_prov;
    o->connecting = s_ssid[0] && !g_net_ip;
}


void net_link_status(void)
{
    printf("network: Wi-Fi \"%s\", %s, IP %s, Wyoming port %d", s_ssid[0] ? s_ssid : "(not set)",
           g_net_ip ? "connected" : "not connected", g_net_ip_str, CONFIG_ORVO_SAT_PORT);
    if (!g_net_ip && s_last_reason) printf(", last disconnect reason %d (%s)", s_last_reason, net_reason_text(s_last_reason));
    printf("\n");
}
#endif  /* CONFIG_ORVO_NET_WIFI */
