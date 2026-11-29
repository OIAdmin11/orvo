#pragma once
// screen_app -- Orvo's screen modes on the device: face / photos (slideshow) / calendar,
// touch gestures, schedule, chimes, and the thread-safe API used by the web server + console.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "face_voice.h"

// After net_start(): loads settings (NVS), mounts photo storage, starts SNTP, the photo loader,
// the touch poller and the chime worker, and taps the voice events (wake word / transcripts).
esp_err_t screen_app_start(face_voice_t *voice);
bool screen_app_ready(void);

// Render task (core 1), every frame, after the face renderer drew into face_fb. Returns the
// frame to present and *changed (false = same as last time). Before start(): returns face_fb.
const uint16_t *screen_app_frame(const uint16_t *face_fb, float dt, bool face_changed, bool *changed);
// true when the face is what's on screen (the setup QR cue is only drawn then)
bool screen_app_face_visible(void);

// ---- thread-safe API (web server, console, voice) ----
// mode: "face"|"photos"|"calendar"|NULL; action: next|prev|pause|resume|toggle_pause|pin|unpin|
// clear|NULL; pin: -1 keep, 0/1; for_s: >0 temporary; src: "touch"|"voice"|"remote"|NULL.
esp_err_t screen_app_command(const char *mode, const char *action, int pin, float for_s, const char *src,
                             char *msg, size_t msg_n);
char *screen_app_status_json(void);             // malloc'd; caller frees
char *screen_app_config_json(void);             // malloc'd
esp_err_t screen_app_config_set(const char *json, char *err, size_t err_n);   // partial updates OK
esp_err_t screen_app_calendar_push(const char *json, char *msg, size_t msg_n);
char *screen_app_calendar_json(void);           // calendars + events as Orvo has them
void screen_app_photos_changed(void);           // after an upload / delete
esp_err_t screen_app_show_photo(const char *name);
