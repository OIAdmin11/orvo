// display_p4.c -- MIPI-DSI bring-up via the board BSP (waveshare/esp32_p4_wifi6_touch_lcd_4_3) + PPA rotation.
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_mipi_dsi.h"
#include "driver/ppa.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "board.h"
#include "face_core.h"
#include "display_p4.h"
#include "driver/i2c_master.h"

static const char *TAG = "display";

#define PANEL_W 480   // native portrait width  (BSP_LCD_H_RES on the 4.3" all-in-one)
#define PANEL_H 800   // native portrait height (BSP_LCD_V_RES)

static esp_lcd_panel_handle_t s_panel;
static esp_lcd_panel_io_handle_t s_io;
static void *s_fb[2];
static int s_back = 1;               // DPI driver starts scanning fb[0]
static bool s_swap_pending;
static SemaphoreHandle_t s_vsync;
static ppa_client_handle_t s_ppa;
static bool s_ppa_ok = true;
static bool s_headless;

bool display_is_headless(void) { return s_headless; }

static bool IRAM_ATTR on_refresh_done(esp_lcd_panel_handle_t panel, esp_lcd_dpi_panel_event_data_t *edata, void *ctx)
{
    BaseType_t hp = pdFALSE;
    xSemaphoreGiveFromISR(s_vsync, &hp);
    return hp == pdTRUE;
}

esp_err_t display_init(int backlight_percent)
{
    _Static_assert(PANEL_W == FACE_H && PANEL_H == FACE_W, "face canvas must be the rotated panel");
    ESP_LOGI(TAG, "BSP display init (%s)", ORVO_PANEL_DESC);
    // The panel is built into this board, so there's no separate screen to detect (the dev kit
    // build probed the 4-DSI-TOUCH-A's backlight MCU at 0x45 here). Probe the GT911 only as a
    // diagnostic: a silent touch chip usually means the panel FPC is unseated.
    ESP_RETURN_ON_ERROR(bsp_i2c_init(), TAG, "I2C init");
    if (i2c_master_probe(bsp_i2c_get_handle(), ORVO_GT911_ADDR, 100) != ESP_OK &&
        i2c_master_probe(bsp_i2c_get_handle(), ORVO_GT911_ADDR_ALT, 100) != ESP_OK) {
        ESP_LOGW(TAG, "GT911 silent at 0x%02x/0x%02x: is the panel FPC seated? trying the panel anyway",
                 ORVO_GT911_ADDR, ORVO_GT911_ADDR_ALT);
    }
    ESP_RETURN_ON_ERROR(bsp_display_new(NULL, &s_panel, &s_io), TAG, "bsp_display_new failed -- check the panel FPC");
    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_get_frame_buffer(s_panel, 2, &s_fb[0], &s_fb[1]), TAG,
                        "need CONFIG_BSP_LCD_DPI_BUFFER_NUMS=2");
    // (the DPI driver allocates the frame buffers zeroed and already cache-synced)
    s_vsync = xSemaphoreCreateBinary();
    esp_lcd_dpi_panel_event_callbacks_t cbs = {.on_refresh_done = on_refresh_done};
    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_register_event_callbacks(s_panel, &cbs, NULL), TAG, "dpi callbacks");

    ppa_client_config_t pcfg = {.oper_type = PPA_OPERATION_SRM, .max_pending_trans_num = 1};
    if (ppa_register_client(&pcfg, &s_ppa) != ESP_OK) {
        ESP_LOGW(TAG, "PPA unavailable, using CPU rotation");
        s_ppa_ok = false;
    }
    esp_err_t bl = bsp_display_brightness_set(backlight_percent);
    if (bl != ESP_OK) ESP_LOGW(TAG, "backlight PWM (GPIO%d) set failed: %s", ORVO_LCD_BACKLIGHT, esp_err_to_name(bl));
    ESP_LOGI(TAG, "panel %dx%d, fb0=%p fb1=%p, rotation %s", PANEL_W, PANEL_H, s_fb[0], s_fb[1],
#if CONFIG_FACE_ROTATE_270
             "270"
#else
             "90"
#endif
    );
    return ESP_OK;
}

static void cpu_rotate(const uint16_t *src, uint16_t *dst)
{
    // must match PPA counter-clockwise rotation semantics
    for (int y = 0; y < FACE_H; y++) {
        const uint16_t *row = src + y * FACE_W;
        for (int x = 0; x < FACE_W; x++) {
#if CONFIG_FACE_ROTATE_270
            int dx = FACE_H - 1 - y, dy = x;          // 270 ccw == 90 cw
#else
            int dx = y, dy = FACE_W - 1 - x;          // 90 ccw
#endif
            dst[dy * PANEL_W + dx] = row[x];
        }
    }
}

esp_err_t display_present(const uint16_t *landscape)
{
    if (s_headless) return ESP_OK;
    if (s_swap_pending) {
        // the previous flip must be live before we overwrite the old buffer
        xSemaphoreTake(s_vsync, pdMS_TO_TICKS(60));
        s_swap_pending = false;
    }
    void *dst = s_fb[s_back];
    esp_err_t err = ESP_FAIL;
    if (s_ppa_ok) {
        ppa_srm_oper_config_t op = {
            .in = {
                .buffer = landscape,
                .pic_w = FACE_W, .pic_h = FACE_H,
                .block_w = FACE_W, .block_h = FACE_H,
                .block_offset_x = 0, .block_offset_y = 0,
                .srm_cm = PPA_SRM_COLOR_MODE_RGB565,
            },
            .out = {
                .buffer = dst,
                .buffer_size = PANEL_W * PANEL_H * 2,
                .pic_w = PANEL_W, .pic_h = PANEL_H,
                .block_offset_x = 0, .block_offset_y = 0,
                .srm_cm = PPA_SRM_COLOR_MODE_RGB565,
            },
#if CONFIG_FACE_ROTATE_270
            .rotation_angle = PPA_SRM_ROTATION_ANGLE_270,
#else
            .rotation_angle = PPA_SRM_ROTATION_ANGLE_90,
#endif
            .scale_x = 1.0f, .scale_y = 1.0f,
            .mode = PPA_TRANS_MODE_BLOCKING,
        };
        err = ppa_do_scale_rotate_mirror(s_ppa, &op);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "PPA rotate failed (%s), switching to CPU rotation", esp_err_to_name(err));
            s_ppa_ok = false;
        }
    }
    if (err != ESP_OK) cpu_rotate(landscape, (uint16_t *)dst);
    xSemaphoreTake(s_vsync, 0);  // drop a stale vsync from before the flip
    // pointer inside a DPI frame buffer => driver only flips (plus cache write-back)
    ESP_RETURN_ON_ERROR(esp_lcd_panel_draw_bitmap(s_panel, 0, 0, PANEL_W, PANEL_H, dst), TAG, "flip");
    s_swap_pending = true;
    s_back ^= 1;
    return ESP_OK;
}

esp_err_t display_set_brightness(int percent)
{
    if (s_headless || !s_panel) return ESP_ERR_INVALID_STATE;
    if (percent < 5) percent = 5;
    if (percent > 100) percent = 100;
    return bsp_display_brightness_set(percent);
}
