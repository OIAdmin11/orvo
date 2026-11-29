// sui_ramble.c -- the "old buddy" story timer (see sui_ramble.h).
#include "sui_ramble.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *k_name[SUI_RAMBLE_COUNT] = {"off", "rarely", "sometimes", "often"};
static const char *k_label[SUI_RAMBLE_COUNT] = {"Off", "Rarely", "Sometimes", "Often"};
static const uint16_t k_gap_min[SUI_RAMBLE_COUNT][2] = {{0, 0}, {120, 240}, {45, 90}, {15, 30}};
#define RETRY_LO_S 120
#define RETRY_HI_S 300

static int clampf_(int f) { return f < 0 || f >= SUI_RAMBLE_COUNT ? SUI_RAMBLE_SOMETIMES : f; }
const char *sui_ramble_name(int f) { return k_name[clampf_(f)]; }
const char *sui_ramble_label(int f) { return k_label[clampf_(f)]; }

bool sui_ramble_parse(const char *s, uint8_t *out)
{
    if (!s || !*s) return false;
    for (int i = 0; i < SUI_RAMBLE_COUNT; i++)
        if (!strcasecmp(s, k_name[i])) { *out = (uint8_t)i; return true; }
    if (!strcasecmp(s, "on")) { *out = SUI_RAMBLE_SOMETIMES; return true; }
    if (s[0] >= '0' && s[0] <= '3' && !s[1]) { *out = (uint8_t)(s[0] - '0'); return true; }
    return false;
}

void sui_ramble_range(int f, int *lo, int *hi)
{
    f = clampf_(f);
    *lo = k_gap_min[f][0];
    *hi = k_gap_min[f][1];
}

bool sui_ramble_quiet(int minute, int st, int en)
{
    if (st == en) return false;
    return st < en ? (minute >= st && minute < en) : (minute >= st || minute < en);
}

static uint32_t xs(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x5EEDu;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

static float rand_s(sui_ramble_t *r, int lo_s, int hi_s)
{
    return (float)(lo_s + (hi_s > lo_s ? (int)(xs(&r->rng) % (uint32_t)(hi_s - lo_s + 1)) : 0));
}

static void draw_gap(sui_ramble_t *r)
{
    int lo, hi;
    sui_ramble_range(r->freq, &lo, &hi);
    r->left_s = r->freq == SUI_RAMBLE_OFF ? 0.f : rand_s(r, lo * 60, hi * 60);
}

void sui_ramble_init(sui_ramble_t *r, int freq, uint32_t seed)
{
    memset(r, 0, sizeof(*r));
    r->rng = seed ? seed : 0xB0DDu;
    r->freq = (uint8_t)clampf_(freq);
    draw_gap(r);
}

void sui_ramble_restart(sui_ramble_t *r) { draw_gap(r); }

bool sui_ramble_tick(sui_ramble_t *r, float dt, int freq, bool idle, int minute, bool quiet, int q_start, int q_end)
{
    freq = clampf_(freq);
    if (freq != r->freq) { r->freq = (uint8_t)freq; draw_gap(r); }   // new setting: a fresh gap
    if (freq == SUI_RAMBLE_OFF) return false;
    r->left_s -= dt;
    if (r->left_s > 0.f) return false;
    bool hush = minute < 0 || (quiet && sui_ramble_quiet(minute, q_start, q_end));
    if (!idle || hush) { r->left_s = rand_s(r, RETRY_LO_S, RETRY_HI_S); return false; }
    draw_gap(r);
    return true;
}
