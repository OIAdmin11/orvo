// net_priv.h -- internals shared by net.c (common: state, mDNS, status) and the link drivers
// net_wifi.c (ESP32-C6 over SDIO) / net_eth.c (IP101 Ethernet); exactly one of them is compiled in.
#pragma once
#include "net.h"
#include <stdio.h>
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
#if CONFIG_ORVO_NET_WIFI
#include "esp_wifi.h"     // provided by esp_wifi_remote on the ESP32-P4
#else
#include "esp_eth.h"
#include "esp_eth_mac_esp.h"
#include "esp_eth_phy.h"
#include "driver/gpio.h"
#endif

extern volatile bool g_net_ip;          // have an IP address
extern esp_netif_t *g_net_netif;
extern char g_net_ip_str[20];

void net_mac_str(net_info_t *o);     // fills o->mac
esp_err_t net_link_start(void);      // bring the link up (driver specific)
void net_link_status(void);
void net_wifi_reconnect(void);       // drop and rejoin the saved network (net_ctl task)          // one console line about the link (driver specific)
