// scr_input.c -- touch input (GT911 polling -> gestures) and the photo loader task.
#include "screen_app_priv.h"

static const char *TAG = "screen";

/* ------------------------------------------------------------------ photo loader */
static bool is_bad(int i) { return i >= 0 && i < SUI_SHOW_MAX && (s_bad[i >> 3] & (1u << (i & 7))); }

void scr_loader_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60));
        if (!s_show) continue;
        xSemaphoreTake(s_load_mu, portMAX_DELAY);
        sui_img_t *slot = s_show->nxt;
        int want = s_show->want;
        if (want >= 0 && !is_bad(want) && (slot->idx != want || !slot->ok)) {
            slot->ok = false;
            slot->idx = -1;
            esp_err_t e = photos_decode(want, slot->px);
            if (e == ESP_OK) {
                slot->idx = want;
                slot->ok = true;
            } else if (want < SUI_SHOW_MAX) {
                s_bad[want >> 3] |= 1u << (want & 7);
            }
        }
        xSemaphoreGive(s_load_mu);
        // Now Playing cover art changed: decode it into the back buffer (the render task flips)
        uint32_t want_art = s_art_req;
        if (want_art && want_art != s_art_ready && s_art_jpg) {
            uint32_t ver = 0;
            size_t n = orvo_music_art_jpeg(s_art_jpg, ART_JPEG_MAX, &ver);
            uint16_t *back = s_art_px[s_art_front ^ 1];
            bool ok = n && back && photos_decode_jpeg(s_art_jpg, n, back, SUI_ART_W, SUI_ART_H) == ESP_OK;
            if (!ok && n) ESP_LOGW(TAG, "cover art: can't decode (%u bytes)", (unsigned)n);
            s_art_none = !ok;
            s_art_ready = ver ? ver : want_art;
        }
    }
}

// skip photos that failed to decode (corrupt / progressive / too big)
void scr_skip_bad(void)
{
    sui_show_t *s = s_show;
    if (s->n <= 0) return;
    for (int guard = 0; guard < s->n; guard++) {
        if (!s->cur->ok) {
            if (!is_bad(s->order[s->pos % s->n])) break;
            s->pos = (s->pos + 1) % s->n;
        } else {
            if (!is_bad(s->order[s->tpos % s->n])) break;
            s->tpos = (s->tpos + 1) % s->n;
            if (s->order[s->tpos] == s->cur->idx) break;
        }
    }
}
#if CONFIG_ORVO_TOUCH
static void touch_task(void *arg)
{
    esp_lcd_touch_handle_t tp = (esp_lcd_touch_handle_t)arg;
    sui_touch_t t = {0};
    bool was = false;
    float lx = 0, ly = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(16));
        bool pressed = false;
        float x = lx, y = ly;
        if (esp_lcd_touch_read_data(tp) == ESP_OK) {
            esp_lcd_touch_point_data_t pt[1];
            uint8_t cnt = 0;
            if (esp_lcd_touch_get_data(tp, pt, &cnt, 1) == ESP_OK && cnt > 0) {
                // panel is 480x800 portrait; the UI is 800x480 landscape (same rotation as display_p4.c)
                int px = pt[0].x, py = pt[0].y;
#if CONFIG_FACE_ROTATE_270
                x = (float)py; y = (float)(SUI_H - 1 - px);
#else
                x = (float)(SUI_W - 1 - py); y = (float)px;
#endif
                if (s_cfg.touch_flip) { x = SUI_W - 1 - x; y = SUI_H - 1 - y; }
                pressed = true;
                lx = x; ly = y;
            }
        }
        float now = esp_timer_get_time() / 1e6f;
        if (pressed || was || t.down) {
            sui_gesture_t g = sui_touch_feed(&t, pressed, x, y, now);
            if (g.kind != SUI_G_NONE) {
                cmd_t c = {.kind = CMD_GESTURE, .g = g, .src = SUI_SRC_TOUCH};
                xQueueSend(s_cmdq, &c, 0);
                ESP_LOGI(TAG, "touch: %s at %.0f,%.0f", sui_gesture_name(g.kind), g.x, g.y);
            }
        }
        was = pressed;
    }
}

void scr_touch_start(void)
{
    if (display_is_headless()) return;
    bsp_display_cfg_t dc;
    memset(&dc, 0, sizeof(dc));
    esp_lcd_touch_handle_t tp = NULL;
    esp_err_t e = bsp_touch_new(&dc, &tp);
    if (e != ESP_OK || !tp) { ESP_LOGW(TAG, "no touch controller (%s): voice + web control only", esp_err_to_name(e)); return; }
    s_touch_ok = true;
    xTaskCreatePinnedToCore(touch_task, "touch", 4096, tp, 5, NULL, 0);
    ESP_LOGI(TAG, "touch ready (GT911, polled)");
}
#endif

// console test hook: a gesture as if it came from the touch screen
void screen_app_inject(sui_gkind_t kind, float x, float y)
{
    if (!s_cmdq) return;
    cmd_t c = {.kind = CMD_GESTURE, .g = {.kind = kind, .x = x, .y = y}, .src = SUI_SRC_TOUCH};
    xQueueSend(s_cmdq, &c, pdMS_TO_TICKS(20));
    ESP_LOGI(TAG, "touch (console): %s at %.0f,%.0f", sui_gesture_name(kind), x, y);
}
