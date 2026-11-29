// music_priv.hpp -- internals shared by the music player modules:
//   orvo_music.cpp       state, the C API, start-up
//   music_listeners.cpp  sendspin providers + role listeners (audio write, metadata, artwork, ...)
//   music_task.cpp       the "music" task: client loop, command queue, voice pause / resume
#pragma once
#include "orvo_music.h"
#include "orvo_music_dsp.h"

#include <algorithm>
#include <cctype>
#include <strings.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs.h"

#include "sendspin/artwork_role.h"
#include "sendspin/client.h"
#include "sendspin/controller_role.h"
#include "sendspin/metadata_role.h"
#include "sendspin/player_role.h"

using namespace sendspin;

namespace omus {
using namespace sendspin;

constexpr uint16_t PORT = SendspinClientConfig::DEFAULT_SERVER_PORT;   // 8928
constexpr uint16_t CTRL_PORT = 32771;          // our web page's httpd uses 32769
constexpr size_t MAX_FRAMES = 1536;            // per on_audio_write() slice (32 ms @ 48 kHz)
constexpr size_t ART_MAX = 128 * 1024;
constexpr uint32_t BOOK_MS = 20u * 60u * 1000u;  // items this long are treated as audiobooks
constexpr int64_t RESUME_DELAY_US = 1200000;   // after the reply, before the music resumes
constexpr int64_t IDLE_RELEASE_US = 350000;    // no audio for this long: give the speaker back

struct Cmd {
    orvo_music_cmd_t c;
    int arg;
};

extern SemaphoreHandle_t s_mu;
extern orvo_music_state_t s_st;
extern orvo_music_cfg_t s_cfg;
extern orvo_music_settings_t s_set;
extern QueueHandle_t s_cmdq;
extern char s_token[96];
extern char s_client_id[64];

extern std::atomic<bool> s_conv, s_dont_resume, s_duck;
extern std::atomic<int> s_rate, s_ch, s_bits;
extern std::atomic<int> s_vol;
extern std::atomic<bool> s_muted, s_vol_dirty;
extern std::atomic<bool> s_holding;
extern std::atomic<bool> s_group_playing, s_streaming;
extern std::atomic<int64_t> s_last_write_us;
extern std::atomic<uint32_t> s_underruns;
extern std::atomic<bool> s_bad_format_logged;

extern odsp_dec_t s_dec;
extern int16_t *s_in, *s_out;

extern uint8_t *s_art, *s_art_pend;
extern size_t s_art_n, s_art_pend_n;

extern SendspinClient *s_client;
extern PlayerRole *s_player;
extern ControllerRole *s_ctrl;
extern MetadataRole *s_meta;
extern ArtworkRole *s_artr;
extern std::vector<SendspinControllerCommand> s_supported;
extern float s_speed;

inline void lock() { xSemaphoreTake(s_mu, portMAX_DELAY); }
inline void unlock() { xSemaphoreGive(s_mu); }
void copy_opt(char *dst, size_t n, const std::optional<std::string> &v);
bool supports(SendspinControllerCommand c);
bool send(SendspinControllerCommand c);
bool looks_like_book(const orvo_music_state_t &s);
void load_settings();
void music_task(void *);
// role listeners / providers (music_listeners.cpp)
void attach_player(PlayerRole *p);
void attach_roles(ControllerRole *c, MetadataRole *m, ArtworkRole *a);
void attach_client(SendspinClient *c);   // opens the NVS persistence too
}  // namespace omus
