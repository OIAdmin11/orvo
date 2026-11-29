// net.c -- Wi-Fi (ESP32-C6 over SDIO via esp_wifi_remote + esp_hosted) or Ethernet (IP101),
// mDNS "_wyoming._tcp" (Home Assistant discovery) + "_http._tcp" (dashboard), and the
// first-run "Orvo-Setup" SoftAP used by the captive setup portal (portal.c).
#include "net.h"
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "mdns.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "app.h"
#include "portal.h"
#if CONFIG_ORVO_NET_WIFI
#include "esp_wifi.h"     // provided by esp_wifi_remote on the ESP32-P4
#else
#include "esp_eth.h"
#include "esp_eth_mac_esp.h"
#include "esp_eth_phy.h"
#include "driver/gpio.h"
#endif

static const char *TAG = "net";
static volatile bool s_ip;
static esp_netif_t *s_netif;
static char s_ip_str[20] = "-";

bool net_has_ip(void) { return s_ip; }

const char *net_reason_text(int r)
{
    switch (r) {
    case 0: return "";
    case 2: return "auth expired";
    case 4: return "assoc expired";
    case 8: return "left the network";
    case 15: return "4-way handshake timeout (usually a wrong password)";
    case 23: return "802.1X auth failed";
    case 200: return "beacon timeout (weak signal?)";
    case 201: return "network not found (check the name / 2.4 GHz)";
    case 202: return "authentication failed (wrong password?)";
    case 203: return "association failed";
    case 204: return "handshake timeout (wrong password?)";
    case 205: return "connection failed";
    case 210: return "no network with a compatible security mode";
    case 211: return "network security below the allowed minimum";
    default: return "see esp_wifi_types.h wifi_err_reason_t";
    }
}

#if CONFIG_ORVO_NET_WIFI
#define NVS_NS "orvo"
#define BIT_START_AP  (1u << 0)
#define BIT_STOP_AP   (1u << 1)
#define BIT_RECONNECT (1u << 2)
#define EVB_SCAN_DONE (1u << 0)

static char s_ssid[33], s_pass[65];
static int s_retry;
static volatile int s_last_reason;
static volatile bool s_prov;          // NVS "prov": these credentials have worked before
static volatile bool s_ap_on, s_ap_failed, s_scanning;
static esp_netif_t *s_ap_netif;
static esp_timer_handle_t s_retry_timer, s_setup_timer, s_ap_close_timer;
static TaskHandle_t s_ctl_task;
static SemaphoreHandle_t s_mtx;       // serialises mode changes / scans / reconnects
static EventGroupHandle_t s_evg;
static const char *s_setup_why = "";

static void notify(uint32_t bits) { if (s_ctl_task) xTaskNotify(s_ctl_task, bits, eSetBits); }

static void retry_cb(void *arg) { if (s_ssid[0] && !s_scanning) esp_wifi_connect(); }
static void setup_timeout_cb(void *arg)
{
    if (!s_ip && !s_prov) {
        ESP_LOGW(TAG, "no connection to \"%s\" after %d s: opening the Orvo-Setup hotspot", s_ssid, CONFIG_ORVO_SETUP_FALLBACK_S);
        s_setup_why = "could not join the saved Wi-Fi";
        notify(BIT_START_AP);
    }
}
static void ap_close_cb(void *arg) { if (s_ip) notify(BIT_STOP_AP); }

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
            ESP_LOGI(TAG, "using Wi-Fi credentials saved with :wifi / setup page (NVS)");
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
    snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&e->ip_info.ip));
    s_ip = true;
    s_last_reason = 0;
    ESP_LOGI(TAG, "got IP %s -- Home Assistant can now reach Orvo at %s:%d, dashboard http://%s/", s_ip_str, s_ip_str,
             CONFIG_ORVO_SAT_PORT, s_ip_str);
    esp_timer_stop(s_setup_timer);
    if (!s_prov) prov_set(true);
    if (s_ap_on) {
        ESP_LOGI(TAG, "setup done: Orvo-Setup hotspot closes in 90 s (the setup page shows the new address)");
        arm(s_ap_close_timer, 90LL * 1000000);
    }
}

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == WIFI_EVENT_STA_START) {
        if (!s_ssid[0]) {
            ESP_LOGW(TAG, "no Wi-Fi configured: opening the Orvo-Setup hotspot (or type  :wifi <ssid> <password>)");
            return;
        }
        ESP_LOGI(TAG, "connecting to Wi-Fi \"%s\" (via ESP32-C6)...", s_ssid);
        wifi_apply_and_connect();
    } else if (id == WIFI_EVENT_STA_CONNECTED) {
        s_retry = 0;
        ESP_LOGI(TAG, "Wi-Fi associated with \"%s\", waiting for DHCP...", s_ssid);
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        s_ip = false;
        snprintf(s_ip_str, sizeof(s_ip_str), "-");
        wifi_event_sta_disconnected_t *d = data;
        if (s_scanning) return;                           // we disconnected on purpose to scan
        s_last_reason = d->reason;
        // with the setup hotspot up, retry slowly: every attempt hops channels and upsets phones
        int delay_ms = s_ap_on ? 15000 : (s_retry < 5 ? 1000 : 5000);
        s_retry++;
        ESP_LOGW(TAG, "Wi-Fi disconnected from \"%s\" (reason %d: %s), retry #%d in %d s", s_ssid, d->reason,
                 net_reason_text(d->reason), s_retry, delay_ms / 1000);
        if (s_ssid[0]) arm(s_retry_timer, (int64_t)delay_ms * 1000);
    } else if (id == WIFI_EVENT_SCAN_DONE) {
        xEventGroupSetBits(s_evg, EVB_SCAN_DONE);
    } else if (id == WIFI_EVENT_AP_STACONNECTED) {
        ESP_LOGI(TAG, "a phone/laptop joined Orvo-Setup -- open http://192.168.4.1/");
    }
}

/* ---------------------------------------------------------------- setup hotspot */
static void ap_start(void)
{
    if (s_ap_on) return;
    if (!s_ap_netif) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
        if (!s_ap_netif) { s_ap_failed = true; ESP_LOGE(TAG, "could not create the SoftAP netif"); return; }
        // DHCP option 114 (RFC 8910): tells phones where the captive portal is.
        static const char uri[] = "http://192.168.4.1/";
        esp_netif_dhcps_stop(s_ap_netif);
        esp_netif_dhcps_option(s_ap_netif, ESP_NETIF_OP_SET, ESP_NETIF_CAPTIVEPORTAL_URI, (void *)uri, sizeof(uri) - 1);
        esp_netif_dhcps_start(s_ap_netif);
    }
    esp_err_t e = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (e == ESP_OK) {
        wifi_config_t ap = {0};
        const char *pw = CONFIG_ORVO_SETUP_AP_PASSWORD;
        snprintf((char *)ap.ap.ssid, sizeof(ap.ap.ssid), "%s", CONFIG_ORVO_SETUP_AP_SSID);
        ap.ap.ssid_len = strlen((char *)ap.ap.ssid);
        ap.ap.channel = 6;
        ap.ap.max_connection = 4;
        if (strlen(pw) >= 8) {
            snprintf((char *)ap.ap.password, sizeof(ap.ap.password), "%s", pw);
            ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
        } else {
            ap.ap.authmode = WIFI_AUTH_OPEN;
        }
        ap.ap.pmf_cfg.required = false;
        e = esp_wifi_set_config(WIFI_IF_AP, &ap);
    }
    if (e != ESP_OK) {
        s_ap_failed = true;
        ESP_LOGE(TAG, "SoftAP (APSTA) refused by the ESP32-C6 firmware (%s). Setup hotspot unavailable: "
                      "use  :wifi <ssid> <password>  on the serial console instead.", esp_err_to_name(e));
        esp_wifi_set_mode(WIFI_MODE_STA);
        return;
    }
    s_ap_failed = false;
    s_ap_on = true;
    portal_dns_start();
    const bool open = strlen(CONFIG_ORVO_SETUP_AP_PASSWORD) < 8;
    char qr[120];
    if (open) snprintf(qr, sizeof(qr), "WIFI:T:nopass;S:%s;;", CONFIG_ORVO_SETUP_AP_SSID);
    else snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", CONFIG_ORVO_SETUP_AP_SSID, CONFIG_ORVO_SETUP_AP_PASSWORD);
    printf("\n"
           "  ************************************************************\n"
           "  *  ORVO SETUP (%s)\n"
           "  *  1. On your phone, join Wi-Fi  \"%s\"  %s%s\n"
           "  *  2. The setup page opens by itself, or browse to\n"
           "  *        http://192.168.4.1/\n"
           "  *  (or scan the QR code below to join the hotspot)\n"
           "  ************************************************************\n",
           s_setup_why, CONFIG_ORVO_SETUP_AP_SSID, open ? "(no password)" : "password: ",
           open ? "" : CONFIG_ORVO_SETUP_AP_PASSWORD);
    app_set_setup_cue(true, qr);
    app_face_request(EXPR_HAPPY, 0.f, "setup hotspot");
}

static void ap_stop(void)
{
    if (!s_ap_on) return;
    portal_dns_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    s_ap_on = false;
    app_set_setup_cue(false, NULL);
    app_face_request(EXPR_COUNT, 0.f, "setup finished");
    ESP_LOGI(TAG, "Orvo-Setup hotspot closed; dashboard: http://%s.local/ or http://%s/", CONFIG_ORVO_HOSTNAME, s_ip_str);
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
        if (bits & BIT_START_AP) ap_start();
        if ((bits & BIT_STOP_AP) && s_ip) ap_stop();
        xSemaphoreGive(s_mtx);
    }
}

void net_start_setup(const char *why)
{
    s_setup_why = why ? why : "";
    notify(BIT_START_AP);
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
    arm(s_setup_timer, (int64_t)CONFIG_ORVO_SETUP_FALLBACK_S * 1000000);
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
    esp_timer_stop(s_setup_timer);
    s_scanning = true;
    esp_wifi_disconnect();
    s_scanning = false;
    ESP_LOGI(TAG, "saved Wi-Fi credentials erased; opening the Orvo-Setup hotspot");
    net_start_setup("Wi-Fi forgotten");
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
    if (!s_ip) { esp_wifi_disconnect(); vTaskDelay(pdMS_TO_TICKS(100)); }   // stop a pending connect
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
    if (s_ssid[0] && !s_ip) arm(s_retry_timer, 500 * 1000);
    xSemaphoreGive(s_mtx);
    return n;
}

static esp_err_t link_start(void)
{
    load_creds();
    s_mtx = xSemaphoreCreateMutex();
    s_evg = xEventGroupCreate();
    esp_timer_create_args_t ta = {.callback = retry_cb, .name = "wifi_retry"};
    esp_timer_create(&ta, &s_retry_timer);
    ta = (esp_timer_create_args_t){.callback = setup_timeout_cb, .name = "wifi_setup"};
    esp_timer_create(&ta, &s_setup_timer);
    ta = (esp_timer_create_args_t){.callback = ap_close_cb, .name = "ap_close"};
    esp_timer_create(&ta, &s_ap_close_timer);
    xTaskCreatePinnedToCore(ctl_task, "net_ctl", 4096, NULL, 5, &s_ctl_task, 0);

    s_netif = esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));   // low latency for the audio stream
    ESP_ERROR_CHECK(esp_wifi_start());
    if (!s_ssid[0]) {
        net_start_setup("first run: no Wi-Fi saved");
    } else if (!s_prov) {
        // first setup with these credentials: if they don't work, open the hotspot after a while
        arm(s_setup_timer, (int64_t)CONFIG_ORVO_SETUP_FALLBACK_S * 1000000);
    }
    return ESP_OK;
}

void net_get_info(net_info_t *o)
{
    memset(o, 0, sizeof(*o));
    o->wifi = true;
    o->connected = s_ip;
    snprintf(o->ssid, sizeof(o->ssid), "%s", s_ssid);
    snprintf(o->ip, sizeof(o->ip), "%s", s_ip_str);
    if (s_ip) {
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) o->rssi = ap.rssi;
    }
    o->last_reason = s_last_reason;
    o->last_reason_text = net_reason_text(s_last_reason);
    o->provisioned = s_prov;
    o->setup_ap = s_ap_on;
    o->setup_ap_failed = s_ap_failed;
    o->setup_ap_open = strlen(CONFIG_ORVO_SETUP_AP_PASSWORD) < 8;
    snprintf(o->setup_ssid, sizeof(o->setup_ssid), "%s", CONFIG_ORVO_SETUP_AP_SSID);
    snprintf(o->setup_ip, sizeof(o->setup_ip), "192.168.4.1");
    o->connecting = s_ssid[0] && !s_ip;
}

#else  /* ------------------------------------------------------------- Ethernet */
esp_err_t net_set_wifi(const char *ssid, const char *password)
{
    ESP_LOGW(TAG, "built for Ethernet; Wi-Fi credentials ignored");
    return ESP_ERR_NOT_SUPPORTED;
}
esp_err_t net_forget_wifi(void) { return ESP_ERR_NOT_SUPPORTED; }
void net_start_setup(const char *why) { ESP_LOGW(TAG, "built for Ethernet; no setup hotspot"); }
int net_scan(net_scan_item_t *out, int max) { return -1; }

static void on_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    ip_event_got_ip_t *e = data;
    snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&e->ip_info.ip));
    s_ip = true;
    ESP_LOGI(TAG, "got IP %s -- Home Assistant can now reach Orvo at %s:%d", s_ip_str, s_ip_str, CONFIG_ORVO_SAT_PORT);
}

static void on_eth(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == ETHERNET_EVENT_CONNECTED) ESP_LOGI(TAG, "Ethernet link up");
    else if (id == ETHERNET_EVENT_DISCONNECTED) { s_ip = false; ESP_LOGW(TAG, "Ethernet link down"); }
}

static esp_err_t link_start(void)
{
    // ESP32-P4 internal EMAC (RMII) + IP101GRI PHY, pins as Waveshare's 11_ethernetbasic example.
    // NOTE: RMII TXD1 is GPIO35 = the BOOT button, so BOOT can't be used as an input here.
    eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
    eth_esp32_emac_config_t emac_cfg = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    emac_cfg.smi_gpio.mdc_num = CONFIG_ORVO_ETH_MDC_GPIO;
    emac_cfg.smi_gpio.mdio_num = CONFIG_ORVO_ETH_MDIO_GPIO;
    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emac_cfg, &mac_cfg);
    eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
    phy_cfg.phy_addr = CONFIG_ORVO_ETH_PHY_ADDR;
    phy_cfg.reset_gpio_num = CONFIG_ORVO_ETH_PHY_RST_GPIO;
    esp_eth_phy_t *phy = esp_eth_phy_new_ip101(&phy_cfg);
    esp_eth_config_t cfg = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth = NULL;
    ESP_ERROR_CHECK(esp_eth_driver_install(&cfg, &eth));
    esp_netif_config_t ncfg = ESP_NETIF_DEFAULT_ETH();
    s_netif = esp_netif_new(&ncfg);
    ESP_ERROR_CHECK(esp_netif_attach(s_netif, esp_eth_new_netif_glue(eth)));
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, on_eth, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_ip, NULL));
    ESP_ERROR_CHECK(esp_eth_start(eth));
    ESP_LOGI(TAG, "Ethernet started (IP101, MDC %d, MDIO %d, RST %d)", CONFIG_ORVO_ETH_MDC_GPIO,
             CONFIG_ORVO_ETH_MDIO_GPIO, CONFIG_ORVO_ETH_PHY_RST_GPIO);
    return ESP_OK;
}

void net_get_info(net_info_t *o)
{
    memset(o, 0, sizeof(*o));
    o->connected = s_ip;
    o->provisioned = true;
    snprintf(o->ssid, sizeof(o->ssid), "(Ethernet)");
    snprintf(o->ip, sizeof(o->ip), "%s", s_ip_str);
    o->last_reason_text = "";
}
#endif

void net_print_status(void)
{
#if CONFIG_ORVO_NET_WIFI
    printf("network: Wi-Fi \"%s\", %s, IP %s, Wyoming port %d", s_ssid[0] ? s_ssid : "(not set)",
           s_ip ? "connected" : "not connected", s_ip_str, CONFIG_ORVO_SAT_PORT);
    if (!s_ip && s_last_reason) printf(", last disconnect reason %d (%s)", s_last_reason, net_reason_text(s_last_reason));
    printf("\nsetup hotspot: %s\n", s_ap_on ? "ON  (join \"" CONFIG_ORVO_SETUP_AP_SSID "\", open http://192.168.4.1/)"
                                            : (s_ap_failed ? "unavailable (C6 firmware refused SoftAP)" : "off"));
#else
    printf("network: Ethernet, %s, IP %s, Wyoming port %d\n", s_ip ? "up" : "down", s_ip_str, CONFIG_ORVO_SAT_PORT);
#endif
    if (s_ip) printf("dashboard: http://%s.local/  or  http://%s/\n", CONFIG_ORVO_HOSTNAME, s_ip_str);
}

esp_err_t net_start(const char *hostname, const char *instance, int port)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        e = nvs_flash_init();
    }
    ESP_ERROR_CHECK(e);
    ESP_ERROR_CHECK(esp_netif_init());
    e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return e;
    ESP_ERROR_CHECK(link_start());
    esp_netif_set_hostname(s_netif, hostname);

    // mDNS: HA's Wyoming integration auto-discovers "_wyoming._tcp"; "_http._tcp" = dashboard.
    ESP_ERROR_CHECK(mdns_init());
    mdns_hostname_set(hostname);
    mdns_instance_name_set(instance);
    ESP_ERROR_CHECK(mdns_service_add(instance, "_wyoming", "_tcp", (uint16_t)port, NULL, 0));
    mdns_txt_item_t txt[] = {{"path", "/"}, {"api", "/status,/face"}};
    if (mdns_service_add(instance, "_http", "_tcp", 80, txt, 2) != ESP_OK) ESP_LOGW(TAG, "mDNS _http._tcp failed");
    ESP_LOGI(TAG, "mDNS: %s.local, \"%s\" _wyoming._tcp port %d + _http._tcp port 80", hostname, instance, port);
    return ESP_OK;
}
