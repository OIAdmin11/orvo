// portal_priv.h -- internals shared by the modules below
//   portal.c           web server core: start-up, request helpers, page, status and face API.
//   portal_screen.c    web API for the screen modes: screen / music / calendar / photos endpoints.
#pragma once
#include "portal.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "app.h"
#include "diag.h"
#include "net.h"
#include "orvo_sat.h"
#include "photos.h"
#include "screen_app.h"
#include "music_app.h"
#include "orvo_music.h"
#include "screen_ui.h"
#include "sdkconfig.h"

// shared between the modules (were file-static before the split)
bool portal_form_get(const char *qs, const char *key, char *out, size_t n);
char *portal_get_query(httpd_req_t *req);
esp_err_t portal_send_json(httpd_req_t *req, cJSON *j, const char *status);
esp_err_t portal_send_text_json(httpd_req_t *req, char *txt, const char *status);
esp_err_t portal_reply(httpd_req_t *req, bool ok, const char *msg);
char *portal_read_body_alloc(httpd_req_t *req, size_t max);
esp_err_t portal_h_screen(httpd_req_t *req);

static inline esp_err_t h_screen_cfg_get(httpd_req_t *req) { return portal_send_text_json(req, screen_app_config_json(), NULL); }
esp_err_t portal_h_screen_cfg_post(httpd_req_t *req);
esp_err_t portal_h_music(httpd_req_t *req);

static inline esp_err_t h_music_cfg_get(httpd_req_t *req) { return portal_send_text_json(req, music_app_config_json(), NULL); }
esp_err_t portal_h_music_cfg_post(httpd_req_t *req);
esp_err_t portal_h_music_art(httpd_req_t *req);

static inline esp_err_t h_calendar_get(httpd_req_t *req) { return portal_send_text_json(req, screen_app_calendar_json(), NULL); }
esp_err_t portal_h_calendar_post(httpd_req_t *req);
esp_err_t portal_h_weather(httpd_req_t *req);       // GET status / POST a weather push
esp_err_t portal_h_photos_list(httpd_req_t *req);
esp_err_t portal_h_photos_upload(httpd_req_t *req);
esp_err_t portal_h_photos_delete(httpd_req_t *req);
esp_err_t portal_h_photo_get(httpd_req_t *req);
esp_err_t portal_h_photos_show(httpd_req_t *req);
