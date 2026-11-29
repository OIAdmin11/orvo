#pragma once
#include "esp_err.h"
// Web server on port 80: setup page / dashboard ("/"), JSON API (/status, /face, /scan, /wifi),
// captive-portal probes. Works on the home network and on the Orvo-Setup hotspot.
esp_err_t portal_start(void);
// DNS catch-all for the setup hotspot (every name -> 192.168.4.1). Called by net.c.
void portal_dns_start(void);
void portal_dns_stop(void);
