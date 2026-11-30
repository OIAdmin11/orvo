// scr_weather.c -- the weather card on the device. The smart-home package pushes the weather
// (POST /weather, every 10 minutes and when it changes); when a transcript asks about the weather the
// render task brings up the card (components/screen_ui/sui_weather.c). Orvo never asks the server
// for anything itself: no token on Orvo.
#include "screen_app_priv.h"

#define FRESH_S (6 * 3600)              // older data isn't shown

static const char *TAG = "weather";
static sui_wx_t s_wx;                   // render task
static sui_weather_t s_stage;           // newest push (guarded by s_mu)
static SemaphoreHandle_t s_mu;
static volatile uint32_t s_stage_ver;
static uint32_t s_seen_ver;

void scr_weather_init(void)
{
    s_mu = xSemaphoreCreateMutex();
    size_t fb = SUI_W * SUI_H * 2;
    s_wx.frame = heap_caps_aligned_calloc(64, 1, fb, MALLOC_CAP_SPIRAM);
    s_wx.stat = heap_caps_aligned_calloc(64, 1, fb, MALLOC_CAP_SPIRAM);
    if (!s_wx.frame || !s_wx.stat) ESP_LOGW(TAG, "no PSRAM for the weather card: it stays off");
}

// web server task: POST /weather
esp_err_t screen_app_weather_push(const char *json, char *msg, size_t mn)
{
    if (!s_mu) { snprintf(msg, mn, "screen not ready"); return ESP_ERR_INVALID_STATE; }
    sui_weather_t *w = malloc(sizeof(*w));
    if (!w) { snprintf(msg, mn, "out of memory"); return ESP_ERR_NO_MEM; }
    if (sui_weather_parse(w, json) != 0) { free(w); snprintf(msg, mn, "bad weather JSON (needs cond + temp)"); return ESP_ERR_INVALID_ARG; }
    w->updated = time(NULL);
    xSemaphoreTake(s_mu, portMAX_DELAY);
    s_stage = *w;
    s_stage_ver++;
    xSemaphoreGive(s_mu);
    snprintf(msg, mn, "%s %d%c, %d hours, %d days", sui_wx_cond_label((sui_wx_cond_t)w->cond, w->night), w->temp, w->unit,
             w->n_hour, w->n_day);
    ESP_LOGI(TAG, "weather: %s", msg);
    free(w);
    return ESP_OK;
}

// web server task: GET /weather
char *screen_app_weather_json(void)
{
    cJSON *j = cJSON_CreateObject();
    if (s_mu) {
        xSemaphoreTake(s_mu, portMAX_DELAY);
        sui_weather_t w = s_stage;
        xSemaphoreGive(s_mu);
        cJSON_AddBoolToObject(j, "valid", w.valid);
        if (w.valid) {
            cJSON_AddStringToObject(j, "condition", sui_wx_cond_label((sui_wx_cond_t)w.cond, w.night));
            cJSON_AddNumberToObject(j, "temp", w.temp);
            char u[2] = {w.unit, 0};
            cJSON_AddStringToObject(j, "unit", u);
            cJSON_AddNumberToObject(j, "age_s", (double)(time(NULL) - w.updated));
            cJSON_AddNumberToObject(j, "hours", w.n_hour);
            cJSON_AddNumberToObject(j, "days", w.n_day);
        }
        cJSON_AddBoolToObject(j, "showing", s_wx.on);
    }
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

// voice callback (any task): a weather question -> the render task shows the card
void scr_weather_heard(const char *text)
{
    sui_wx_ask_t a = sui_wx_ask(text);
    if (a == SUI_WX_ASK_NONE || !s_cmdq) return;
    cmd_t c = {.kind = CMD_WEATHER, .arg = a, .src = SUI_SRC_VOICE};
    xQueueSend(s_cmdq, &c, 0);
}

// render task
void scr_weather_cmd(int ask)
{
    if (s_mgr.shown == SUI_MODE_SETTINGS || s_mgr.set.required) return;   // not over Settings / setup
    if (!s_wx.data.valid || (clock_valid() && time(NULL) - s_wx.data.updated > FRESH_S)) {
        ESP_LOGI(TAG, "weather question, but no fresh weather (install the weather package)");
        return;
    }
    sui_wx_show(&s_wx, (sui_wx_ask_t)ask);
    sui_mgr_activity(&s_mgr);
    ESP_LOGI(TAG, "weather card up (%s)", ask == SUI_WX_ASK_TOMORROW ? "tomorrow" : ask == SUI_WX_ASK_WEEK ? "days" : "now");
}

// render task: true = the touch closed the card
bool scr_weather_gesture(const sui_gesture_t *g)
{
    if (!sui_wx_active(&s_wx) || s_mgr.shown == SUI_MODE_SETTINGS) return false;
    sui_mgr_activity(&s_mgr);
    return sui_wx_touch(&s_wx);
}

// render task, every frame
sui_wx_t *scr_weather_update(float dt, bool conv)
{
    if (!s_mu) return NULL;
    if (s_stage_ver != s_seen_ver && xSemaphoreTake(s_mu, 0) == pdTRUE) {
        s_wx.data = s_stage;
        s_seen_ver = s_stage_ver;
        xSemaphoreGive(s_mu);
        s_wx.version++;
    }
    sui_wx_tick(&s_wx, dt, conv);
    return &s_wx;
}
