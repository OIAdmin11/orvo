// sim_priv.h -- internals shared by the modules below
//   screen_sim.c       renders Orvo's screen modes on a PC with the exact firmware code.
//   sim_stills.c       the stills (docs/screens) and the scripted story videos.
//   sim_test.c         logic checks: mode manager, schedule, ISO parser, Now Playing, music resampler.
//   sim_test_settings.c logic checks for Settings: Wi-Fi page, setup wizard, every section, quick menu.
//   sim_test_ramble.c  logic checks for the spontaneous stories: timer, quiet hours, Settings rows.
//   sim_test_stories.c the built-in story library (JSON-safe, length, wording) and the no-repeat shuffle bag.
//   sim_test_weather.c the weather card: parser, question matcher, timing, stills per condition.
#pragma once
// screen_sim -- renders Orvo's screen modes on a PC with the exact firmware code
// (components/screen_ui + components/face_core). Writes PPM stills and raw video frames.
//
//   screen_sim stills <outdir>           one still per mode / overlay (docs/screens/*.png)
//   screen_sim story  > frames.rgb       scripted 75 s story at 15 fps (pipe into ffmpeg)
//   screen_sim test                      logic checks for the mode manager / schedule / parser /
//                                        Now Playing / music resampler
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "face_core.h"
#include "screen_ui.h"
#include "orvo_music_dsp.h"
// test checks: count passes / failures (counters live in sim_test.c)
extern int fails, passes;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); fails++; } else passes++; } while (0)

// shared between the modules (were file-static before the split)
extern face_anim_t A;
extern sui_img_t slotA, slotB;
extern sui_show_t show;
extern sui_calendar_t cal;
extern sui_mgr_t M;
extern sui_ctx_t C;
extern sui_music_t MU;
extern sui_wifi_t W;
void wifi_sample(bool connected, bool scanning);

static inline void tap(float x, float y) { sui_gesture_t g = {SUI_G_TAP, x, y}; sui_mgr_gesture(&M, &g); }
void type_text(const char *s);
void music_song(bool playing);
void music_book(bool playing);
void test_ramble(void);
void test_quiet(void);
void test_stories(void);
void to_rgb(const uint16_t *fb, uint8_t *rgb);
void write_ppm(const char *path, const uint16_t *fb);
extern time_t base_now;
const uint16_t *step(float dt, bool conv, bool hold);

static inline void run(float secs, bool conv) { for (float t = 0; t < secs; t += 1 / 30.f) step(1 / 30.f, conv, false); }
int cmd_stills(const char *dir);
int cmd_story(void);
int cmd_music_story(void);
void test_settings(void);
int cmd_test(void);
void test_weather(void);
int cmd_weather_stills(const char *dir, int frames);
