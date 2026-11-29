// sui_ramble -- when Orvo tells a story on his own ("old buddy" stories). Pure logic, no I/O:
// the device picks a built-in story and has Home Assistant speak it (main/scr_ramble.c); tools/screen_sim tests this.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SUI_RAMBLE_OFF = 0, SUI_RAMBLE_RARELY, SUI_RAMBLE_SOMETIMES, SUI_RAMBLE_OFTEN, SUI_RAMBLE_COUNT } sui_ramble_freq_t;

const char *sui_ramble_name(int freq);                 // "off" / "rarely" / "sometimes" / "often"
const char *sui_ramble_label(int freq);                // "Off" / "Rarely" / ... (on screen)
bool sui_ramble_parse(const char *s, uint8_t *out);    // also accepts 0..3 and on (= sometimes)
// random gap between stories for a frequency, minutes (off: 0, 0)
void sui_ramble_range(int freq, int *lo_min, int *hi_min);
// minute of day inside quiet hours [start, end) (may cross midnight; start == end = never quiet)
bool sui_ramble_quiet(int minute, int start_min, int end_min);

typedef struct {
    uint32_t rng;
    float left_s;          // seconds until the next story is due
    uint8_t freq;          // frequency the timer was drawn for
} sui_ramble_t;

void sui_ramble_init(sui_ramble_t *r, int freq, uint32_t seed);
// Every frame. idle: nobody is using Orvo (face or slideshow up, no conversation, music, Settings or
// sleep). minute: local minute of day, -1 = clock not set yet (no stories: quiet hours unknown).
// quiet: quiet hours on. Returns true when a story should start now (and draws the next gap).
// A story that comes due while Orvo is busy / it is quiet waits: re-checked every 2-5 minutes.
bool sui_ramble_tick(sui_ramble_t *r, float dt, int freq, bool idle, int minute, bool quiet, int q_start, int q_end);
// a story was told on request: the next spontaneous one is a full gap away
void sui_ramble_restart(sui_ramble_t *r);

/* ---- the built-in story library (sui_stories*.c, in flash) ---- */
#define SUI_STORY_MAX 64
int sui_story_count(void);
const char *sui_story(int i);          // "" when out of range
// shuffle bag: every story once (random order) before any repeats; persist the struct to keep the order
// across restarts (a zeroed one is fine to start with)
typedef struct {
    uint32_t seed;
    uint8_t idx;           // next position in this round
    uint8_t last;          // story that ended the previous round (0xFF none)
    uint8_t pad[2];
} sui_story_bag_t;
int sui_story_bag_next(sui_story_bag_t *b, int n);

#ifdef __cplusplus
}
#endif
