# Third-party notices

Orvo's own code is under the MIT license (see `LICENSE`). The firmware is built with, and the
prebuilt binaries contain, the open-source components below. Each keeps its own license; the full
license texts ship with each component (ESP-IDF in its source tree, managed components under
`firmware/managed_components/<name>/LICENSE*` after the first build). None of them is copyleft, so nothing
forces a license other than MIT on Orvo's code. The same list is shown on Orvo's screen under
**Settings > About > Open-source licenses** (`firmware/components/screen_ui/sui_prefs.inc`, keep in sync).

| Component | Version | License | Used for |
|---|---|---|---|
| [ESP-IDF](https://github.com/espressif/esp-idf) (FreeRTOS, lwIP, mbedTLS, NVS, drivers, cJSON, ...) | v5.5.4 | Apache-2.0; bundled parts MIT / BSD (see `esp-idf/COPYRIGHT.rst`) | everything |
| FreeRTOS kernel (in ESP-IDF) | | MIT | RTOS |
| lwIP (in ESP-IDF) | | BSD-3-Clause | TCP/IP |
| mbedTLS (in ESP-IDF) | | Apache-2.0 | crypto |
| cJSON (in ESP-IDF) | | MIT | JSON |
| waveshare/esp32_p4_wifi6_touch_lcd_4_3 | 1.0.1 | Apache-2.0 | board support (display, touch, audio, SD) |
| espressif/esp_hosted | 1.4.7 | Apache-2.0 | Wi-Fi through the ESP32-C6 |
| espressif/esp_wifi_remote | 0.14.5 | Apache-2.0 | Wi-Fi API over ESP-Hosted |
| espressif/esp_serial_slave_link, eppp_link | 1.1.2, 1.1.6 | Apache-2.0 | ESP-Hosted transport |
| espressif/esp_codec_dev | 1.5.11 | Apache-2.0 | ES8311 speaker codec, ES7210 microphones |
| espressif/esp_lcd_st7701 | 2.0.3 | Apache-2.0 | MIPI-DSI panel |
| espressif/esp_lcd_touch, esp_lcd_touch_gt911 | 1.2.1, 1.2.1 | Apache-2.0 | touch screen |
| espressif/mdns | 1.15.1 | Apache-2.0 | `orvo.local`, Home Assistant discovery |
| espressif/esp_websocket_client | 1.8.0 | Apache-2.0 | music player link |
| espressif/esp_lvgl_adapter, esp_lv_decoder, esp_lv_fs, esp_mmap_assets | 0.6.4, 0.5.1, 1.0.1, 2.0.1 | Apache-2.0 | pulled in by the board support package |
| espressif/button, knob, cmake_utilities | 4.2.3, 1.1.0, 0.5.3 | Apache-2.0 | board support dependencies |
| espressif/esp_new_jpeg | 1.0.2 | Espressif MIT (use limited to Espressif chips) | board support dependency |
| LVGL | 9.5.0 | MIT | pulled in by the board support package |
| espressif/freetype (FreeType 2) | 2.15.0 | FreeType License (FTL, chosen over GPLv2) | LVGL dependency. Portions of this software are copyright (c) The FreeType Project (www.freetype.org). All rights reserved. |
| espressif/libpng | 1.6.59 | libpng license (PNG Reference Library License v2) | LVGL dependency |
| espressif/zlib | 1.4.0 | zlib license | libpng dependency |
| espressif/qoi | 0.20260529.0 | MIT | LVGL dependency |
| sendspin/sendspin-cpp | 0.9.5 | Apache-2.0 | music / audiobook player |
| esphome/micro-flac | 0.3.0 | Apache-2.0 | FLAC decoding for music |
| esphome/libsodium | 1.10021.12 | ISC (libsodium) / MIT (ESP-IDF port) | encrypted music link |
| esphome/noise-c | 0.1.31 | MIT | encrypted music link |
| bblanchon/ArduinoJson | 7.4.3 | MIT | sendspin-cpp dependency |
| [Nunito](https://github.com/googlefonts/nunito) typeface (rendered into `firmware/components/screen_ui/sui_fonts.c`) | | SIL Open Font License 1.1 | on-screen text |
| [Wyoming protocol](https://github.com/OHF-Voice/wyoming) (protocol, re-implemented in `firmware/components/orvo_sat`) | | MIT | Home Assistant voice link |

Notes

* **Nunito**: Copyright 2014 The Nunito Project Authors. Licensed under the SIL Open Font License,
  Version 1.1 (https://openfontlicense.org). The font is embedded as bitmaps, not sold on its own.
* **Wake word model** `wakeword/hey_orvo.tflite` was trained with the openWakeWord tooling
  (Apache-2.0 code). It runs in Home Assistant, not on Orvo. Check the licenses of the training
  datasets you use before redistributing a model you train yourself.
* PC-only test tools under `firmware/tools/` use Python packages (wyoming, numpy, Pillow, Piper voices,
  openWakeWord); they are not part of the firmware and are installed by `firmware/tools/setup_pc_tests.sh`.
* Versions are the ones locked in `firmware/dependencies.lock` for this release.
