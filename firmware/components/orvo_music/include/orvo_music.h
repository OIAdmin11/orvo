// orvo_music -- Orvo's own speaker as a music player for the home's music server (Music
// Assistant, over its open Sendspin protocol, via the official sendspin-cpp library).
//
// Orvo advertises itself on the LAN (mDNS _sendspin._tcp, port 8928, path /sendspin); the music
// server finds it, connects and streams FLAC/PCM at 48 kHz. We resample to the 24 kHz mono speaker
// path the voice satellite already uses, share the speaker with it (Orvo's voice always wins),
// pause (or duck) the music while someone talks to Orvo and resume afterwards, and expose the
// now-playing metadata, cover art and transport controls to the Now Playing screen.
//
// User-facing strings never name the protocol or the server software: it's just "Orvo".
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool (*spk_acquire)(void);                    // take the speaker if it is free (never waits)
    void (*spk_release)(void);                    // give it back (mutes the amp)
    bool (*spk_wanted)(void);                     // Orvo's voice wants the speaker: let go now
    int (*spk_write)(const int16_t *pcm, int n);      // blocking write, 24 kHz mono
    int out_latency_ms;                           // DMA + codec delay after spk_write returns
} orvo_music_audio_t;

typedef struct {
    const char *name;                             // shown in the music app ("Orvo")
    const char *version;                          // firmware version
    orvo_music_audio_t audio;
    bool (*net_ready)(void);
} orvo_music_cfg_t;

esp_err_t orvo_music_start(const orvo_music_cfg_t *cfg);

typedef struct {
    bool started;
    bool connected;           // a music server is connected
    bool paired;              // ... with a verified pairing (not guest access)
    bool active;              // a track / book is loaded
    bool playing;             // and playing (server side)
    bool streaming;           // audio is arriving
    bool ducked;              // silenced locally because Orvo is listening / talking
    bool book;                // audiobook (long item): ±30 s controls
    bool can_prev, can_next, can_seek, can_pause;
    char title[96], artist[80], album[96];
    uint32_t pos_ms, dur_ms;
    uint8_t volume;           // player volume 0..100
    bool muted;
    uint32_t version;         // bumps when anything above (except pos) changes
    uint32_t art_version;     // bumps when the cover art changes (0 = none yet)
    bool has_art;
    char server[48];          // group name the music server uses for Orvo
    uint32_t rate, channels;  // current stream format
    uint32_t underruns;
} orvo_music_state_t;
void orvo_music_get(orvo_music_state_t *out);

// copy the current cover (JPEG) into dst; returns its size (0 = none / too big) and its version
size_t orvo_music_art_jpeg(uint8_t *dst, size_t cap, uint32_t *version);

typedef enum {
    ORVO_MUSIC_PLAY = 0, ORVO_MUSIC_PAUSE, ORVO_MUSIC_TOGGLE, ORVO_MUSIC_STOP, ORVO_MUSIC_NEXT, ORVO_MUSIC_PREV,
    ORVO_MUSIC_SEEK_REL,      // arg = seconds (negative = back)
    ORVO_MUSIC_VOLUME,        // arg = 0..100
    ORVO_MUSIC_VOLUME_STEP,   // arg = +/- percent
    ORVO_MUSIC_MUTE,          // arg = 0/1
} orvo_music_cmd_t;
// queue a transport / volume command (any task). false = not connected / not supported
bool orvo_music_command(orvo_music_cmd_t c, int arg);
bool orvo_music_cmd_parse(const char *s, orvo_music_cmd_t *out);

// voice interplay (any task): conversation = wake word .. reply finished
void orvo_music_set_conversation(bool in_conversation);
// the transcript of the request: "pause the music" etc. means "don't resume afterwards"
void orvo_music_note_transcript(const char *text);

typedef struct {
    bool pause_for_voice;     // true: pause while Orvo listens / talks, resume after; false: just mute locally
    bool guest_access;        // the music server may connect without pairing (setup made easy)
    uint8_t start_volume;     // volume before the server sets one
} orvo_music_settings_t;
void orvo_music_get_settings(orvo_music_settings_t *out);
esp_err_t orvo_music_set_settings(const orvo_music_settings_t *s);   // saved in NVS

// pairing token ("SP:...") to paste into the music server's "Pair device" dialog; false before start
bool orvo_music_pairing_token(char *out, size_t n);
const char *orvo_music_client_id(void);

#ifdef __cplusplus
}
#endif
