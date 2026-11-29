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
#define ORVO_SPK_RATE 16000

typedef struct {
    // Blocking read of up to n mono 16 kHz samples; returns count (<=0: none / error).
    int (*mic_read)(int16_t *buf, int n, void *ctx);
    // Blocking (real-time paced) write of n mono 16 kHz samples to the speaker.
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
    int spk_buffer_seconds;      // reply audio buffer (16 kHz mono int16): 30 s = 960 KB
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
bool orvo_sat_streaming(void);   // HA started the satellite and mic audio is flowing
int orvo_sat_active_timers(void);

#ifdef __cplusplus
}
#endif
