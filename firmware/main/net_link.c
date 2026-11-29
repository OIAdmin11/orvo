// net_link.c -- Wi-Fi link diagnostics and tuning from the console (`:link ...`): power save, PHY
// mode, bandwidth, and an optional gateway probe that logs every slow / lost ping, so a stall can be
// placed on Orvo's own radio hop (Orvo <-> access point) rather than somewhere else on the network.
#include "net_priv.h"
#if CONFIG_ORVO_NET_WIFI
#include "lwip/inet.h"
#include "ping/ping_sock.h"

static const char *TAG = "net";
static esp_ping_handle_t s_probe;
static uint32_t s_probe_slow, s_probe_lost, s_probe_n;

static void probe_ok(esp_ping_handle_t h, void *arg)
{
    uint32_t ms = 0;
    esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &ms, sizeof(ms));
    s_probe_n++;
    if (ms >= 300) { s_probe_slow++; ESP_LOGW(TAG, "gateway ping %lu ms", (unsigned long)ms); }
}

static void probe_lost(esp_ping_handle_t h, void *arg)
{
    s_probe_n++;
    s_probe_lost++;
    ESP_LOGW(TAG, "gateway ping lost");
}

static void probe(bool on)
{
    if (s_probe) { esp_ping_stop(s_probe); esp_ping_delete_session(s_probe); s_probe = NULL; }
    if (!on) return;
    esp_netif_ip_info_t ip;
    if (!g_net_ip || esp_netif_get_ip_info(g_net_netif, &ip) != ESP_OK) { printf("no IP yet\n"); return; }
    esp_ping_config_t pc = ESP_PING_DEFAULT_CONFIG();
    pc.target_addr.type = IPADDR_TYPE_V4;
    pc.target_addr.u_addr.ip4.addr = ip.gw.addr;
    pc.count = ESP_PING_COUNT_INFINITE;
    pc.interval_ms = 200;
    pc.timeout_ms = 2000;
    pc.task_stack_size = 3072;
    esp_ping_callbacks_t cb = {.on_ping_success = probe_ok, .on_ping_timeout = probe_lost};
    s_probe_slow = s_probe_lost = s_probe_n = 0;
    if (esp_ping_new_session(&pc, &cb, &s_probe) == ESP_OK) esp_ping_start(s_probe);
}

static void print_link(void)
{
    wifi_ps_type_t ps = WIFI_PS_NONE;
    wifi_bandwidth_t bw = WIFI_BW_HT20;
    uint8_t proto = 0;
    wifi_ap_record_t ap = {0};
    esp_wifi_get_ps(&ps);
    esp_wifi_get_bandwidth(WIFI_IF_STA, &bw);
    esp_wifi_get_protocol(WIFI_IF_STA, &proto);
    esp_wifi_sta_get_ap_info(&ap);
    printf("link: ps %s, protocols 0x%02x (%s), bw %s, channel %d, %s, RSSI %d dBm; probe %s (%lu pings, %lu slow, %lu lost)\n",
           ps == WIFI_PS_NONE ? "off" : ps == WIFI_PS_MIN_MODEM ? "min" : "max", proto,
           proto & WIFI_PROTOCOL_11AX ? "b/g/n/ax" : "b/g/n", bw == WIFI_BW_HT40 ? "40" : "20", ap.primary,
           ap.phy_11ax ? "11ax" : ap.phy_11n ? "11n" : "11bg", ap.rssi, s_probe ? "on" : "off",
           (unsigned long)s_probe_n, (unsigned long)s_probe_slow, (unsigned long)s_probe_lost);
}

void net_link_cmd(const char *a)
{
    while (*a == ' ') a++;
    if (!strncmp(a, "ps ", 3)) {
        const char *v = a + 3;
        esp_wifi_set_ps(!strcmp(v, "min") ? WIFI_PS_MIN_MODEM : !strcmp(v, "max") ? WIFI_PS_MAX_MODEM : WIFI_PS_NONE);
    } else if (!strncmp(a, "proto ", 6)) {      // takes effect on the next association
        uint8_t p = WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N;
        if (!strcmp(a + 6, "ax")) p |= WIFI_PROTOCOL_11AX;
        esp_wifi_set_protocol(WIFI_IF_STA, p);
        net_wifi_reconnect();
    } else if (!strncmp(a, "bw ", 3)) {
        esp_wifi_set_bandwidth(WIFI_IF_STA, atoi(a + 3) == 40 ? WIFI_BW_HT40 : WIFI_BW_HT20);
    } else if (!strncmp(a, "probe ", 6)) {
        probe(!strcmp(a + 6, "on"));
    } else if (*a) {
        printf("usage: :link [ps none|min|max] [proto n|ax] [bw 20|40] [probe on|off]\n");
        return;
    }
    print_link();
}
#else
void net_link_cmd(const char *a) { (void)a; }
#endif
