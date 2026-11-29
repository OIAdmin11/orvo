#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

// Bring up the network chosen in menuconfig (Wi-Fi via the onboard ESP32-C6, or Ethernet)
// and advertise the Wyoming satellite (+ the web dashboard) over mDNS. Non-blocking.
esp_err_t net_start(const char *hostname, const char *instance, int wyoming_port);
bool net_has_ip(void);
// Store Wi-Fi credentials in NVS (they override menuconfig) and (re)connect. Any task.
esp_err_t net_set_wifi(const char *ssid, const char *password);
// Erase saved credentials (Orvo's screen then shows Settings > Wi-Fi).
esp_err_t net_forget_wifi(void);
void net_print_status(void);

typedef struct {
    bool wifi;              // built for Wi-Fi (false: Ethernet)
    bool connected;         // has an IP on the home network
    char ssid[33];          // saved / configured network ("" = none)
    char ip[20];            // home-network IP or "-"
    int rssi;               // dBm when connected, else 0
    int last_reason;        // last Wi-Fi disconnect reason (0 = none)
    const char *last_reason_text;
    bool provisioned;       // has connected successfully with the saved credentials
    bool connecting;        // credentials saved, still trying
    char mac[18];           // "AA:BB:CC:DD:EE:FF" of the network interface ("" unknown)
} net_info_t;
void net_get_info(net_info_t *out);   // cheap: cached values only (safe on the render task)
// signal strength: one RPC to the Wi-Fi chip (ms, up to seconds when the link is busy) -- worker tasks only
void net_refresh_rssi(void);
void net_link_cmd(const char *args);  // console `:link ...` (Wi-Fi diagnostics / tuning)

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool secure;
    const char *auth;
} net_scan_item_t;
// Scan nearby networks (blocks up to ~8 s; deduplicated, strongest first). Returns count or <0.
int net_scan(net_scan_item_t *out, int max);
const char *net_reason_text(int reason);
