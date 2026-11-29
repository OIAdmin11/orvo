// board.h -- Orvo board profile.
//
// This branch targets the Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 (sold on Amazon as
// "ESP32-P4-WIFI6 4.3inch Touch LCD Development Board", ASIN B0GQQDZ6DQ):
//   ESP32-P4NRW32 (32 MB in-package PSRAM) + 32 MB GD25Q256 NOR flash
//   ESP32-C6-MINI-1 Wi-Fi 6 / BLE 5 co-processor over SDIO (ESP-Hosted)
//   4.3" 480x800 IPS, ST7701, 2-lane MIPI-DSI @ 500 Mbps/lane, 30 MHz DPI clock
//   GT911 touch on the shared I2C bus (0x5D or 0x14), polled, INT/RST not driven
//   ES8311 DAC -> NS4150B amp -> MX/GH1.25 speaker header; ES7210 ADC <- 2 onboard mics
//   Backlight: LEDC PWM on GPIO26; LCD reset GPIO27
// Source: Waveshare BSP waveshare/esp32_p4_wifi6_touch_lcd_4_3 1.0.1 + product schematic
// (see the Waveshare wiki (schematic + mechanical files)). Not yet verified on hardware.
#pragma once
#include "driver/gpio.h"

#define ORVO_BOARD_NAME        "ESP32-P4-WIFI6-Touch-LCD-4.3"
#define ORVO_PANEL_DESC        "Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 (ST7701, 2-lane MIPI-DSI)"

// Shared I2C bus (BSP owns it): GT911 touch, ES8311, ES7210
#define ORVO_I2C_SDA           GPIO_NUM_7
#define ORVO_I2C_SCL           GPIO_NUM_8
#define ORVO_GT911_ADDR        0x5D
#define ORVO_GT911_ADDR_ALT    0x14
#define ORVO_ES8311_ADDR_7BIT  0x18
#define ORVO_ES7210_ADDR_7BIT  0x40   // esp_codec_dev ES7210_CODEC_DEFAULT_ADDR is the 8-bit 0x80

// I2S (same GPIOs as the ESP32-P4-Module-DEV-KIT)
#define ORVO_I2S_MCLK          GPIO_NUM_13
#define ORVO_I2S_BCLK          GPIO_NUM_12
#define ORVO_I2S_WS            GPIO_NUM_10
#define ORVO_I2S_DOUT          GPIO_NUM_9    // P4 -> ES8311 DSDIN
#define ORVO_I2S_DIN           GPIO_NUM_11   // ES7210 SDOUT -> P4 (net I2S_ASDOUT)
#define ORVO_PA_ENABLE         GPIO_NUM_53   // NS4150B enable, active high

// Mic front end: ES7210 MIC1 + MIC2 are the two onboard mics. In plain I2S (non-TDM) mode the
// ES7210 puts MIC1 on the left slot and MIC2 on the right slot.
#define ORVO_HAS_ES7210        1

// Display: always present on this board (no separate screen to detect)
#define ORVO_DISPLAY_INTEGRATED 1
#define ORVO_LCD_BACKLIGHT     GPIO_NUM_26
#define ORVO_LCD_RST           GPIO_NUM_27

// BOOT key (strapping pin) -- same as the dev kit
#define ORVO_BOOT_GPIO         GPIO_NUM_35
