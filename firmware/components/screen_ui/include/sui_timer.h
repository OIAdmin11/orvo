// sui_timer.h -- voice timers on screen: a countdown pill (top left, every screen but Settings) and,
// when one finishes, a "Time's up!" card with a big Dismiss button over whatever is shown.
// The device fills sui_timer_t each frame (from the satellite) and hands it to sui_compose via
// sui_ctx_t.timer; taps go to sui_timer_gesture() first. Portable: also builds into the simulator.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct sui_timer_s {
    int count;              // timers running or paused (0 = no pill)
    int left_s;             // soonest one: seconds left
    bool paused;
    char name[48];          // its name ("" = unnamed)
    bool ringing;           // a timer finished: show the card
    char ring_name[48];
    float ring_t;           // seconds since it started ringing (pulse; the device advances it)
} sui_timer_t;

void sui_timer_fmt(int secs, char *buf, size_t n);          // "4:05", "1:02:03"
// what the layer looks like now (0 = nothing to draw); a change means a redraw (about 1-2 Hz)
uint32_t sui_timer_key(const sui_timer_t *t, int shown_mode);
void sui_timer_draw(sui_gfx_t *g, const sui_timer_t *t, int shown_mode);
// while ringing every touch lands on the card: returns true when it was a tap on Dismiss
bool sui_timer_dismiss_hit(const sui_timer_t *t, float x, float y);
