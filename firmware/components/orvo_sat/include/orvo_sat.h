// orvo_sat -- Wyoming voice satellite for Home Assistant (portable: ESP-IDF lwIP + Linux).
//
// Orvo is a TCP *server* (default port 10700, advertised as _wyoming._tcp by mDNS).
// Home Assistant's Wyoming integration connects to it and runs the Assist pipeline:
//   wake word (openWakeWord in HA, e.g. "hey_orvo") -> STT -> intent -> TTS -> back to Orvo.
// Orvo streams its microphone continuously (16 kHz / 16-bit / mono), plays the TTS reply
// on its speaker, and reports every pipeline moment to the face director (face_voice).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "face_voice.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ORVO_MIC_RATE 16000
#define ORVO_SPK_RATE 24000

typedef struct {
    // Blocking read of up to n mono 16 kHz samples; returns count (<=0: none / error).
    int (*mic_read)(int16_t *buf, int n, void *ctx);
    // Blocking (real-time paced) write of n mono 24 kHz samples to the speaker.
    int (*spk_write)(const int16_t *buf, int n, void *ctx);
    // Optional: speaker session start / end (e.g. power the amp, flush DMA).
    void (*spk_begin)(void *ctx);
    void (*spk_end)(void *ctx);
    void *ctx;
} orvo_audio_if_t;

typedef struct {
    const char *name;            // satellite name shown in HA ("Orvo")
    const char *area;            // optional HA area, NULL = none
    const char *description;
    int port;                    // TCP port (10700)
    const char *wake_word_name;  // optional: ask HA's wake engine for this word id (e.g. "hey_orvo"); NULL = pipeline default
    bool wake_sound;             // short "blip" when the wake word is detected
    bool mute_mic_while_speaking;// don't stream the mic while the reply plays (avoids self-wake)
    int spk_buffer_seconds;      // reply audio buffer (24 kHz mono int16): 30 s = 1.44 MB, PSRAM
    int mic_chunk_samples;       // samples per audio-chunk event (1024 = 64 ms)
    face_voice_t *face;          // face director (may be NULL)
    orvo_audio_if_t audio;
    void (*log)(const char *msg);// optional log sink
} orvo_sat_cfg_t;

void orvo_sat_default_cfg(orvo_sat_cfg_t *c);
// Starts the server, mic and speaker threads. Returns 0 on success.
int orvo_sat_start(const orvo_sat_cfg_t *cfg);
// For logs / tests.
bool orvo_sat_connected(void);
bool orvo_sat_streaming(void);
// IPv4 (host order) Home Assistant's satellite connection comes from (last known), 0 = never connected.
uint32_t orvo_sat_ha_ip(void);   // HA started the satellite and mic audio is flowing
int orvo_sat_active_timers(void);
// Voice timers for the screen (any task): the soonest running timer, and whether one is ringing.
typedef struct {
    int count;          // timers running or paused
    int left_s;         // soonest one: seconds left, rounded up (-1 = none)
    bool paused;        // ... and it is paused
    char name[48];      // ... its name ("" = unnamed)
    bool ringing;       // a timer finished and its chime is looping
    char ring_name[48]; // name of the ringing timer ("" = unnamed)
} orvo_timer_view_t;
void orvo_sat_timer_view(orvo_timer_view_t *v);
// Stop the ringing chime (the screen's Dismiss button; the wake word and "stop the timer" do it too).
void orvo_sat_timer_dismiss(const char *why);
// Settings > Voice (any task). Mic off: only silence is streamed and the face sees no level.
void orvo_sat_set_mic(bool on);
// Wake word off: Orvo streams silence until orvo_sat_talk() (a tap on the face) opens a
// 15 s "listening" window and asks Home Assistant to run speech-to-text straight away.
void orvo_sat_set_wake(bool on);
bool orvo_sat_talk(void);               // false: wake word is on, mic off, or not connected
// Settings > Voice > Time to speak: how long to wait for the user to start after the wake word
// (or a tap). Off = no extra wait (v1.5.8 timing). Short = 4 s, Normal = 8 s, Patient = 15 s.
typedef enum { ORVO_LISTEN_OFF = 0, ORVO_LISTEN_SHORT, ORVO_LISTEN_NORMAL, ORVO_LISTEN_PATIENT, ORVO_LISTEN_COUNT } orvo_listen_wait_t;
void orvo_sat_set_listen_wait(orvo_listen_wait_t wait);

#ifdef __cplusplus
}
#endif
