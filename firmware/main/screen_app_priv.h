// screen_app_priv.h -- internals shared by the modules below
//   screen_app.c       screen app core: start-up, per-frame composition, commands from other tasks.
//   scr_cfg.c          screen settings: JSON <-> config, NVS load / save, applying voice + privacy settings.
//   scr_work.c         background workers: chimes, saves, Wi-Fi scan / join / forget; the Settings > Wi-Fi and Now Playing models.
//   scr_api.c          the screen's HTTP / console API: mode commands, status JSON, calendar push, photo control.
//   scr_input.c        touch input (GT911 polling -> gestures) and the photo loader task.
//   scr_ramble.c       goofy "old buddy" stories: when to tell one, asking Home Assistant for it.
#pragma once
#include "screen_app.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/time.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include "esp_app_desc.h"
#include "sdkconfig.h"
#include "app.h"
#include "audio_p4.h"
#include "display_p4.h"
#include "net.h"
#include "orvo_music.h"
#include "orvo_sat.h"
#include "photos.h"
#include "screen_ui.h"
#if CONFIG_ORVO_TOUCH
#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "esp_lcd_touch.h"
#endif

#define DEFAULT_TZ "CST6CDT,M3.2.0,M11.1.0"     // America/Chicago

/* ------------------------------------------------------------------ state */
typedef struct {
    sui_cfg_t ui;
    char tz[64];
    bool touch_flip;            // screen mounted the other way up: rotate touches 180 degrees
    char cal_select[512];       // calendar ids to show ("" = all)
} app_cfg_t;

typedef enum {
    CMD_MODE, CMD_CLEAR, CMD_SKIP, CMD_PAUSE, CMD_PIN, CMD_GESTURE, CMD_SHOW_PHOTO, CMD_WEATHER,
} cmd_kind_t;

typedef struct {
    cmd_kind_t kind;
    sui_mode_t mode;
    sui_src_t src;
    int arg;                    // skip dir / pause 0,1,2(toggle) / pin 0,1 / photo index / mode pin
    float for_s;
    sui_gesture_t g;
} cmd_t;

typedef enum { WORK_CHIME, WORK_BRIGHTNESS, WORK_SAVE, WORK_SETUP_DONE, WORK_RAMBLE } work_kind_t;
typedef enum { WIFI_SCAN, WIFI_JOIN, WIFI_FORGET, WIFI_FACTORY_RESET } wifi_work_t;
typedef struct { work_kind_t kind; int arg; } work_t;

typedef struct {
    sui_mode_t shown, desired;
    bool in_tr, ovr, pinned, paused, menu;
    sui_mode_t ovr_mode;
    sui_src_t ovr_src;
    float ovr_left;
    float idle_s;
    int rule;
    bool time_valid;
    int photo_idx, photo_n;
    bool conv;
} snap_t;
#define ART_JPEG_MAX (128 * 1024)

/* ------------------------------------------------------------------ touch */

// shared between the modules (were file-static before the split)
extern bool s_ready;
extern face_voice_t *s_voice;
extern QueueHandle_t s_cmdq;
extern QueueHandle_t s_workq;
extern portMUX_TYPE s_mux;
extern SemaphoreHandle_t s_cal_mu;
extern SemaphoreHandle_t s_cfg_mu;
extern SemaphoreHandle_t s_load_mu;
extern app_cfg_t s_cfg;
extern volatile bool s_cfg_dirty;
extern sui_mgr_t s_mgr;
extern sui_show_t *s_show;
extern sui_calendar_t *s_cal;
extern sui_calendar_t *s_cal_stage;
extern volatile uint32_t s_cal_version;
extern uint8_t s_bad[SUI_SHOW_MAX / 8];
extern snap_t s_snap;
extern TaskHandle_t s_loader;
extern bool s_touch_ok;
extern sui_music_t s_mus;
extern uint16_t *s_art_px[2];
extern int s_art_front;
extern volatile uint32_t s_art_ready;
extern volatile bool s_art_none;
extern uint32_t s_art_req;
extern uint8_t *s_art_jpg;
extern sui_wifi_t s_wifi;
extern QueueHandle_t s_wifiq;
extern SemaphoreHandle_t s_wifi_mu;
extern bool s_setup_done;
void scr_cfg_load(void);
void scr_cfg_save(void);
void scr_work(work_kind_t k, int arg);
void scr_work_task(void *arg);
void scr_wifi_task(void *arg);
void scr_apply_voice(const sui_cfg_t *c);
void scr_cfg_from_screen(void);
void scr_wifi_update(float dt);
void scr_loader_task(void *arg);
void scr_skip_bad(void);
#if CONFIG_ORVO_TOUCH
void scr_touch_start(void);
#else
static inline void scr_touch_start(void) {}
#endif

/* ------------------------------------------------------------------ voice tap */
static inline void post_cmd(const cmd_t *c) { if (s_cmdq) xQueueSend(s_cmdq, c, pdMS_TO_TICKS(20)); }
bool scr_voice_dupe(sui_vc_t vc);
void scr_apply_tz(const char *tz);

static inline bool clock_valid(void) { return time(NULL) > 1767225600; }
void scr_music_update(void);
// scr_ramble.c: spontaneous stories
void scr_quiet_tapped(void);
const sui_timer_t *scr_timer_update(float dt);   // scr_timer.c
bool scr_timer_gesture(const sui_gesture_t *g);
void scr_weather_init(void);                     // scr_weather.c
void scr_weather_heard(const char *text);
void scr_weather_cmd(int ask);
bool scr_weather_gesture(const sui_gesture_t *g);
sui_wx_t *scr_weather_update(float dt, bool conv);
void scr_ramble_tick(float dt, bool conv, bool hold);
void scr_ramble_send(int arg);
void scr_ramble_status(cJSON *j);
