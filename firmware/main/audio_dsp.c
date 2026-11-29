// audio_dsp.c -- signal processing around the codecs: two-mic mix with digital
// make-up gain and a soft limiter, 24 kHz -> 16 kHz mic decimator, speaker EQ
// (small-enclosure presence) + limiter, volume curve, and :audio meters.
#include "audio_dsp.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"

#define FS 32768.f
#define KNEE 0.70f                   // the limiter leaves everything below -3 dBFS untouched
#define WIN_16K 1600                 // 100 ms at 16 kHz

typedef struct {
    float peak;                      // largest |sample| since the last print (0..1)
    double win_sq;
    int win_n, win_len;
    float win_max_db;
    double all_sq;
    uint32_t all_n, limited;
} meter_t;

typedef struct {
    float b0, b1, b2, a1, a2, z1, z2;
} bq_t;

static meter_t s_mic = {.win_max_db = -99.f, .win_len = WIN_16K};
static meter_t s_spk = {.win_max_db = -99.f, .win_len = WIN_16K};
static float s_mic_gain = 1.f;

static float db(double x) { return x > 1e-9 ? 20.f * log10f((float)x) : -99.f; }

static void meter(meter_t *m, float v)
{
    float a = fabsf(v);
    if (a > m->peak) m->peak = a;
    m->win_sq += (double)v * v;
    m->all_sq += (double)v * v;
    m->all_n++;
    int wl = m->win_len > 0 ? m->win_len : WIN_16K;
    if (++m->win_n == wl) {
        float d = db(sqrt(m->win_sq / wl));
        if (d > m->win_max_db) m->win_max_db = d;
        m->win_sq = 0;
        m->win_n = 0;
    }
}

static inline float limit(float v, uint32_t *hits)
{
    float a = fabsf(v);
    if (a <= KNEE) return v;
    (*hits)++;
    float y = KNEE + (1.f - KNEE) * tanhf((a - KNEE) / (1.f - KNEE));
    return v < 0 ? -y : y;
}

static inline float bq_step(bq_t *f, float x)
{
    float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

static void bq_zero(bq_t *f) { f->z1 = f->z2 = 0.f; }

// RBJ cookbook; a0 is normalized out. kind: 0=LPF, 1=HPF, 2=peaking, 3=high shelf.
static void bq_design(bq_t *f, int kind, float fs, float f0, float q, float gain_db)
{
    const float w0 = 2.f * (float)M_PI * f0 / fs;
    const float c = cosf(w0), s = sinf(w0);
    const float A = powf(10.f, gain_db / 40.f);
    float alpha, b0, b1, b2, a0, a1, a2;
    if (kind == 2) {                 // peaking
        alpha = s / (2.f * q);
        b0 = 1.f + alpha * A; b1 = -2.f * c; b2 = 1.f - alpha * A;
        a0 = 1.f + alpha / A; a1 = -2.f * c; a2 = 1.f - alpha / A;
    } else if (kind == 3) {          // high shelf (S = 1)
        alpha = s * 0.70710678f;
        const float As = 2.f * sqrtf(A) * alpha, Am = A - 1.f, Ap = A + 1.f;
        b0 =      A * (Ap + Am * c + As);
        b1 = -2.f * A * (Am + Ap * c);
        b2 =      A * (Ap + Am * c - As);
        a0 =            (Ap - Am * c + As);
        a1 =  2.f *     (Am - Ap * c);
        a2 =            (Ap - Am * c - As);
    } else {                         // LPF (0) / HPF (1)
        alpha = s / (2.f * q);
        if (kind == 1) { b0 = (1.f + c) * 0.5f; b1 = -(1.f + c); b2 = (1.f + c) * 0.5f; }
        else           { b0 = (1.f - c) * 0.5f; b1 =   1.f - c;  b2 = (1.f - c) * 0.5f; }
        a0 = 1.f + alpha; a1 = -2.f * c; a2 = 1.f - alpha;
    }
    f->b0 = b0 / a0; f->b1 = b1 / a0; f->b2 = b2 / a0;
    f->a1 = a1 / a0; f->a2 = a2 / a0;
    bq_zero(f);
}

void adsp_set_mic_gain_db(float d) { s_mic_gain = powf(10.f, d / 20.f); }

void adsp_mic_mix(const int16_t *st, int16_t *mono, int k, int which)
{
    for (int i = 0; i < k; i++) {
        float v = which == 1 ? st[2 * i] : which == 2 ? st[2 * i + 1] : 0.5f * ((float)st[2 * i] + st[2 * i + 1]);
        v = limit(v * s_mic_gain / FS, &s_mic.limited);
        mono[i] = (int16_t)lrintf(v * 32767.f);
    }
}

void adsp_spk_meter(const int16_t *mono, int k)
{
    for (int i = 0; i < k; i++) meter(&s_spk, mono[i] / FS);
}

static void print_meter(const char *what, meter_t *m)
{
    if (!m->all_n) { printf("  %s: no audio since the last :audio\n", what); return; }
    printf("  %s: peak %.1f dBFS, loudest 100 ms %.1f dBFS RMS, average %.1f dBFS RMS, limited %.2f%% of samples\n",
           what, db(m->peak), m->win_max_db, db(sqrt(m->all_sq / m->all_n)), 100.0 * m->limited / m->all_n);
    int wl = m->win_len;
    *m = (meter_t){.win_max_db = -99.f, .win_len = wl};
}

void adsp_print_levels(void)
{
    print_meter("mic (sent to HA)", &s_mic);
    print_meter("speaker", &s_spk);
}

const esp_codec_dev_vol_map_t adsp_vol_curve[ADSP_VOL_POINTS] = {
    {.vol = 1, .db_value = -42.f}, {.vol = 25, .db_value = -22.f}, {.vol = 50, .db_value = -11.f},
    {.vol = 75, .db_value = -4.f}, {.vol = 100, .db_value = 0.f},
};

float adsp_vol_db(int pct)
{
    if (pct <= 0) return -96.f;
    const esp_codec_dev_vol_map_t *c = adsp_vol_curve;
    if (pct <= c[0].vol) return c[0].db_value;
    for (int i = 1; i < ADSP_VOL_POINTS; i++)
        if (pct <= c[i].vol)
            return c[i - 1].db_value + (c[i].db_value - c[i - 1].db_value) * (pct - c[i - 1].vol) / (c[i].vol - c[i - 1].vol);
    return 0.f;
}

/* ------------------------------------------------------------------ speaker EQ */
// Tuned for a small speaker in a closed 3D-printed shell: drop the boxy low end
// the speaker cannot reproduce, lift the 2-4 kHz presence band (consonants), and
// add a little air above 6 kHz. The limiter after the boosts stops clipping.
static bq_t s_eq[3];
static int s_spk_ready;

void adsp_spk_init(int sample_rate)
{
    if (sample_rate < 8000) sample_rate = 8000;
    bq_design(&s_eq[0], 1, (float)sample_rate, 180.f, 0.707f, 0.f);     // HPF
    bq_design(&s_eq[1], 2, (float)sample_rate, 3000.f, 1.0f, 3.5f);     // presence
    bq_design(&s_eq[2], 3, (float)sample_rate, 6000.f, 0.707f, 2.0f);   // air
    s_spk.win_len = sample_rate / 10;                                   // 100 ms
    s_spk_ready = 1;
}

void adsp_spk_reset(void)
{
    for (int i = 0; i < 3; i++) bq_zero(&s_eq[i]);
}

void adsp_spk_process(const int16_t *in, int16_t *out, int frames)
{
    if (!s_spk_ready) adsp_spk_init(24000);
    for (int i = 0; i < frames; i++) {
        float v = in[i] / FS;
        v = bq_step(&s_eq[0], v);
        v = bq_step(&s_eq[1], v);
        v = bq_step(&s_eq[2], v);
        v = limit(v, &s_spk.limited);
        meter(&s_spk, v);
        float s = v * 32767.f;
        out[i] = (int16_t)lrintf(s > 32767.f ? 32767.f : (s < -32768.f ? -32768.f : s));
    }
}

/* ------------------------------------------------------------------ mic 24 kHz -> 16 kHz */
// 3:2 decimation: low-pass at 7.5 kHz (below the 8 kHz Nyquist of the 16 kHz
// stream Home Assistant and the wake word expect), then cubic interpolate at
// step 1.5. A small ring holds leftover filtered samples so any block size
// and any output cap stay aligned (no dropped or repeated audio).
#define MIC_RING 16

static bq_t s_mic_lpf;
static float s_mring[MIC_RING];
static int s_mrh, s_mrn;             // head, count
static double s_mpos;                // read position in the ring (0..s_mrn)
static int s_mic_dec_ready;

void adsp_mic_24to16_reset(void)
{
    if (!s_mic_dec_ready) {
        bq_design(&s_mic_lpf, 0, 24000.f, 7500.f, 0.707f, 0.f);
        s_mic_dec_ready = 1;
    } else {
        bq_zero(&s_mic_lpf);
    }
    s_mrh = s_mrn = 0;
    s_mpos = 0.0;
}

static inline float hermite(float y0, float y1, float y2, float y3, float t)
{
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

static inline float mring_at(int i)
{
    return s_mring[(s_mrh + i) % MIC_RING];
}

static void mring_push(float v)
{
    s_mring[(s_mrh + s_mrn) % MIC_RING] = v;
    s_mrn++;
}

static void mring_drop(int n)
{
    s_mrh = (s_mrh + n) % MIC_RING;
    s_mrn -= n;
    s_mpos -= n;
}

int adsp_mic_24to16(const int16_t *in, int n_in, int16_t *out, int n_out_max)
{
    if (!s_mic_dec_ready) adsp_mic_24to16_reset();
    if (n_out_max <= 0) return 0;
    int no = 0, ii = 0;
    while (no < n_out_max) {
        while (s_mpos + 2.0 < (double)s_mrn && no < n_out_max) {
            int i = (int)floor(s_mpos);
            float t = (float)(s_mpos - i);
            // cubic needs i-1..i+2; if i == 0 the first sample uses y0 = y1
            float y0 = i > 0 ? mring_at(i - 1) : mring_at(i);
            float v = hermite(y0, mring_at(i), mring_at(i + 1), mring_at(i + 2), t);
            v = v > 1.f ? 1.f : (v < -1.f ? -1.f : v);
            out[no++] = (int16_t)lrintf(v * 32767.f);
            meter(&s_mic, v);
            s_mpos += 1.5;
        }
        // drop samples we no longer need for cubic history (keep 1 before pos)
        int keep = (int)floor(s_mpos) - 1;
        if (keep > 0) mring_drop(keep);
        if (ii >= n_in) break;
        if (s_mrn >= MIC_RING - 1) break;      // should not happen
        mring_push(bq_step(&s_mic_lpf, in[ii++] / FS));
    }
    return no;
}
