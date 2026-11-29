// net_eth.c -- the Ethernet link (IP101 PHY) for boards built without Wi-Fi.
#include "net_priv.h"
#if !CONFIG_ORVO_NET_WIFI

static const char *TAG = "net";
void net_refresh_rssi(void) {}
esp_err_t net_set_wifi(const char *ssid, const char *password)
{
    ESP_LOGW(TAG, "built for Ethernet; Wi-Fi credentials ignored");
    return ESP_ERR_NOT_SUPPORTED;
}
esp_err_t net_forget_wifi(void) { return ESP_ERR_NOT_SUPPORTED; }
int net_scan(net_scan_item_t *out, int max) { return -1; }

static void on_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    ip_event_got_ip_t *e = data;
    snprintf(g_net_ip_str, sizeof(g_net_ip_str), IPSTR, IP2STR(&e->ip_info.ip));
    g_net_ip = true;
    ESP_LOGI(TAG, "got IP %s -- Home Assistant can now reach Orvo at %s:%d", g_net_ip_str, g_net_ip_str, CONFIG_ORVO_SAT_PORT);
}

static void on_eth(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == ETHERNET_EVENT_CONNECTED) ESP_LOGI(TAG, "Ethernet link up");
    else if (id == ETHERNET_EVENT_DISCONNECTED) { g_net_ip = false; ESP_LOGW(TAG, "Ethernet link down"); }
}

esp_err_t net_link_start(void)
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
    g_net_netif = esp_netif_new(&ncfg);
    ESP_ERROR_CHECK(esp_netif_attach(g_net_netif, esp_eth_new_netif_glue(eth)));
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
    net_mac_str(o);
    o->connected = g_net_ip;
    o->provisioned = true;
    snprintf(o->ssid, sizeof(o->ssid), "(Ethernet)");
    snprintf(o->ip, sizeof(o->ip), "%s", g_net_ip_str);
    o->last_reason_text = "";
}

void net_link_status(void)
{
    printf("network: Ethernet, %s, IP %s, Wyoming port %d\n", g_net_ip ? "up" : "down", g_net_ip_str, CONFIG_ORVO_SAT_PORT);
}
#endif  /* !CONFIG_ORVO_NET_WIFI */
