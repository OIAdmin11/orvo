#pragma once
#include <stdint.h>
#include "esp_err.h"

// Bring up the Waveshare 4-DSI-TOUCH-A through the official BSP, double-buffered.
esp_err_t display_init(int backlight_percent);
// Rotate an 800x480 RGB565 landscape frame into the hidden 480x800 frame buffer
// (PPA hardware, CPU fallback) and flip it on the next vsync.
esp_err_t display_present(const uint16_t *landscape);
