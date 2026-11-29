#pragma once
#include "esp_err.h"
// Web server on port 80 (home network): dashboard ("/") and the JSON API (/status, /face,
// /screen, /music, /calendar, /photos). Wi-Fi is set up on Orvo's touch screen.
esp_err_t portal_start(void);
