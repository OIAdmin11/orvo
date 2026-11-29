// audio_dsp.h -- mic mix + make-up gain + soft limiter, 24 kHz->16 kHz mic
// decimator, speaker EQ + limiter, volume curve, level meters.
#pragma once
#include <stdint.h>
#include "esp_codec_dev_vol.h"

#define ADSP_VOL_POINTS 5
extern const esp_codec_dev_vol_map_t adsp_vol_curve[ADSP_VOL_POINTS];
float adsp_vol_db(int percent);                       // the curve above, for reports

void adsp_set_mic_gain_db(float db);                  // digital make-up gain after the ES7210 PGA
// stereo ES7210 frames -> mono: which 0 = MIC1+MIC2 average, 1 = MIC1, 2 = MIC2; gain, limit, meter
void adsp_mic_mix(const int16_t *stereo, int16_t *mono, int frames, int which);
void adsp_spk_meter(const int16_t *mono, int frames);
void adsp_print_levels(void);                         // print and reset the meters

// Speaker EQ (high-pass + presence + high shelf) and a soft limiter, run at the
// I2S rate. Init once; reset at the start of each playback so a leftover filter
// state cannot click. Process is in-place or in -> out.
void adsp_spk_init(int sample_rate);
void adsp_spk_reset(void);
void adsp_spk_process(const int16_t *in, int16_t *out, int frames);

// 24 kHz mono -> 16 kHz mono (3:2) with an anti-alias low-pass. Carry is kept
// in module state so the caller can feed any block length. Returns output count.
void adsp_mic_24to16_reset(void);
int adsp_mic_24to16(const int16_t *in, int n_in, int16_t *out, int n_out_max);
