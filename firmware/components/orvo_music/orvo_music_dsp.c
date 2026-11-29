// orvo_music_dsp.c -- 48 kHz -> 24 kHz mono decimator + music gain (see the header).
#include "orvo_music_dsp.h"
#include <math.h>
#include <string.h>

static int32_t s_coef[ODSP_TAPS];      // Q15, sums to 32768
static int s_coef_ready;

static void make_coefs(void)
{
    const double fc = 9000.0 / 48000.0;    // cutoff, cycles per input sample (Nyquist at 24 kHz is 12 kHz)
    double c[ODSP_TAPS], sum = 0.0;
    const int M = ODSP_TAPS - 1;
    for (int i = 0; i < ODSP_TAPS; i++) {
        double n = i - M / 2.0;
        double sinc = n == 0.0 ? 2.0 * fc : sin(2.0 * M_PI * fc * n) / (M_PI * n);
        double w = 0.42 - 0.5 * cos(2.0 * M_PI * i / M) + 0.08 * cos(4.0 * M_PI * i / M);   // Blackman
        c[i] = sinc * w;
        sum += c[i];
    }
    int32_t tot = 0;
    for (int i = 0; i < ODSP_TAPS; i++) { s_coef[i] = (int32_t)lround(c[i] / sum * 32768.0); tot += s_coef[i]; }
    s_coef[M / 2] += 32768 - tot;          // exact unity DC gain
    s_coef_ready = 1;
}

void odsp_init(odsp_dec_t *d)
{
    if (!s_coef_ready) make_coefs();
    memset(d, 0, sizeof(*d));
    d->gain = d->target = 32768;
}

void odsp_reset(odsp_dec_t *d)
{
    memset(d->hist, 0, sizeof(d->hist));
    d->pos = 0;
    d->phase = 0;
}

int32_t odsp_volume_gain_q15(int v)
{
    if (v <= 0) return 0;
    if (v >= 100) return 32768;
    return (int32_t)((int64_t)v * v * 32768 / 10000);
}

void odsp_set_volume(odsp_dec_t *d, int volume, int muted)
{
    d->target = muted ? 0 : odsp_volume_gain_q15(volume);
}

int odsp_process(odsp_dec_t *d, const int16_t *in, int frames, int channels, int16_t *out)
{
    int n = 0;
    for (int f = 0; f < frames; f++) {
        int32_t s = channels >= 2 ? ((int32_t)in[f * channels] + in[f * channels + 1]) >> 1 : in[f * channels];
        d->hist[d->pos] = d->hist[d->pos + ODSP_TAPS] = (int16_t)s;
        d->pos = d->pos + 1 == ODSP_TAPS ? 0 : d->pos + 1;
        if (++d->phase < ODSP_RATIO) continue;
        d->phase = 0;
        // hist[pos .. pos+TAPS-1] = oldest .. newest (symmetric filter: order doesn't matter)
        const int16_t *h = &d->hist[d->pos];
        int64_t acc = 0;
        for (int k = 0; k < ODSP_TAPS; k++) acc += (int32_t)h[k] * s_coef[k];
        int32_t y = (int32_t)(acc >> 15);
        d->gain += (d->target - d->gain) / 64 + (d->target > d->gain ? 1 : (d->target < d->gain ? -1 : 0));
        y = (int32_t)(((int64_t)y * d->gain) >> 15);
        out[n++] = (int16_t)(y > 32767 ? 32767 : (y < -32768 ? -32768 : y));
    }
    return n;
}
