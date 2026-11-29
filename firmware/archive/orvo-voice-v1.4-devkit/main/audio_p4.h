#pragma once
#include <stdint.h>
#include "esp_err.h"

// ES8311 codec + NS4150B amp on the ESP32-P4-Module-DEV-KIT, full duplex 16 kHz.
// Must be called after display_init() (shares the BSP's I2C bus on SDA7/SCL8).
esp_err_t audio_init(int volume_percent, float mic_gain_db);
int audio_mic_read(int16_t *mono, int n, void *ctx);          // blocking, 16 kHz mono
int audio_spk_write(const int16_t *mono, int n, void *ctx);   // blocking, 16 kHz mono
void audio_spk_begin(void *ctx);
void audio_spk_end(void *ctx);
// UI chime (16 kHz mono): plays only if the speaker is free (never over Orvo's voice). Blocking.
#include <stdbool.h>
bool audio_play_chime(const int16_t *pcm, int n);

// Music player (lowest priority): takes the speaker only when it is free, gives it back as soon as
// Orvo's voice wants it (audio_music_wanted()). acquire never waits; release may run on any task.
bool audio_music_acquire(void);
void audio_music_release(void);
bool audio_music_wanted(void);
int audio_music_write(const int16_t *mono, int n);   // 16 kHz mono, blocking
int audio_out_latency_ms(void);
