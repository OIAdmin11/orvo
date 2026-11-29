#pragma once
// music_app -- glue between Orvo's speaker / network and the music player component (orvo_music):
// starts it, and offers JSON status / commands / settings for the web page, console and hub.
#include <stddef.h>
#include "esp_err.h"

esp_err_t music_app_start(void);                // after audio_init + net_start
char *music_app_status_json(void);              // malloc'd
// cmd: play pause toggle stop next prev seek(arg s) volume(arg 0..100) volume_step(arg) mute(arg 0/1)
esp_err_t music_app_command(const char *cmd, int arg, char *msg, size_t n);
char *music_app_config_json(void);              // malloc'd
esp_err_t music_app_config_set(const char *json, char *err, size_t n);
