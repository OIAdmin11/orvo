// orvo_music_dsp -- portable C (no ESP-IDF): turns the 48 kHz music stream into what Orvo's speaker
// path plays (16 kHz mono 16-bit), with the music volume applied as a click-free gain.
// Also built by tools/screen_sim for its tests.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ODSP_TAPS 95            // windowed-sinc low-pass, cutoff 7.2 kHz @ 48 kHz (Blackman)
#define ODSP_RATIO 3            // 48 kHz -> 16 kHz

typedef struct {
    int16_t hist[2 * ODSP_TAPS];
    int pos;                    // next write position (0..ODSP_TAPS-1); mirrored at +ODSP_TAPS
    int phase;                  // input samples since the last output
    int32_t gain, target;       // Q15 (32768 = unity)
} odsp_dec_t;

void odsp_init(odsp_dec_t *d);
void odsp_reset(odsp_dec_t *d);                  // clear the history (new stream), keeps the gain
// music volume 0..100 (perceptual curve: 50 = -12 dB); muted = 0. Ramps over ~4 ms.
void odsp_set_volume(odsp_dec_t *d, int volume, int muted);
int32_t odsp_volume_gain_q15(int volume);
// Interleaved 16-bit input at 48 kHz (1 or 2 channels; stereo is averaged). Writes at most
// ceil(frames / 3) samples to out and returns how many it wrote.
int odsp_process(odsp_dec_t *d, const int16_t *in, int frames, int channels, int16_t *out);

#ifdef __cplusplus
}
#endif
