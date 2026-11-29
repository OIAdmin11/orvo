#pragma once
#include <stdint.h>
#include "esp_err.h"

// Bring up the Waveshare 4-DSI-TOUCH-A through the official BSP, double-buffered.
esp_err_t display_init(int backlight_percent);
// Rotate an 800x480 RGB565 landscape frame into the hidden 480x800 frame buffer
// (PPA hardware, CPU fallback) and flip it on the next vsync.
esp_err_t display_present(const uint16_t *landscape);
// true when no screen answered at boot (faces still run, nothing is drawn)
#include <stdbool.h>
bool display_is_headless(void);
// backlight 5..100 % (I2C to the screen board; call from a worker task, not the render loop)
esp_err_t display_set_brightness(int percent);
