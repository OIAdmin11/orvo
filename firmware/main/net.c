// net.c -- Wi-Fi (ESP32-C6 over SDIO via esp_wifi_remote + esp_hosted) or Ethernet (IP101),
// mDNS "_wyoming._tcp" (Home Assistant discovery) + "_http._tcp" (dashboard). Wi-Fi is set up
// on Orvo's touch screen (Settings > Wi-Fi, screen_app.c) or with  :wifi  on the console.
// (link drivers: net_wifi.c / net_eth.c)
#include "net_priv.h"

static const char *TAG = "net";
volatile bool g_net_ip;
esp_netif_t *g_net_netif;
char g_net_ip_str[20] = "-";

void net_mac_str(net_info_t *o)
{
    uint8_t m[6];
    if (g_net_netif && esp_netif_get_mac(g_net_netif, m) == ESP_OK && (m[0] | m[1] | m[2] | m[3] | m[4] | m[5]))
        snprintf(o->mac, sizeof(o->mac), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}


bool net_has_ip(void) { return g_net_ip; }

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

void net_print_status(void)
{
    net_link_status();
    if (g_net_ip) printf("dashboard: http://%s.local/  or  http://%s/\n", CONFIG_ORVO_HOSTNAME, g_net_ip_str);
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
    ESP_ERROR_CHECK(net_link_start());
    esp_netif_set_hostname(g_net_netif, hostname);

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
