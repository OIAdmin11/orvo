// sui_style.h -- screen_ui internals shared by the view modules: the palette and small easing
// helpers (one definition instead of a copy per file).
#pragma once

#ifdef ESP_PLATFORM
#include "esp_attr.h"       // EXT_RAM_BSS_ATTR: big statics go to PSRAM on the device
#else
#define EXT_RAM_BSS_ATTR
#endif
#define INK 0x13201C
#define INK_MUTED 0x46675D
#define SEAFOAM 0x8FCFB8
#define TEAL 0x2C9C83
#define BRONZE 0xD39A5B
#define ALERT 0xC8553D
#define GOOD 0x2FB57F
#define WHITE 0xFFFFFF

static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static inline float ease_out(float t) { t = clamp01(t); float u = 1.f - t; return 1.f - u * u * u; }
