// scr_timer.c -- voice timers on the device screen: each frame the countdown model comes from the
// satellite (Home Assistant's timer events) into the screen's timer layer (sui_timer.c), and a tap
// on the "Time's up!" card's Dismiss button stops the chime. Render task only.
#include "screen_app_priv.h"
#include "esp_log.h"

static const char *TAG = "timer";
static sui_timer_t s_tm;

const sui_timer_t *scr_timer_update(float dt)
{
    orvo_timer_view_t v;
    orvo_sat_timer_view(&v);
    if (v.ringing && !s_tm.ringing) { s_tm.ring_t = 0.f; sui_mgr_activity(&s_mgr); ESP_LOGI(TAG, "ringing"); }
    s_tm.ring_t = v.ringing ? s_tm.ring_t + dt : 0.f;
    s_tm.count = v.count;
    s_tm.left_s = v.left_s;
    s_tm.paused = v.paused;
    s_tm.ringing = v.ringing;
    memcpy(s_tm.name, v.name, sizeof(s_tm.name));
    memcpy(s_tm.ring_name, v.ring_name, sizeof(s_tm.ring_name));
    return &s_tm;
}

// true: the touch belonged to the timer card (every touch does while it rings)
bool scr_timer_gesture(const sui_gesture_t *g)
{
    if (!s_tm.ringing) return false;
    sui_mgr_activity(&s_mgr);
    if (g->kind == SUI_G_TAP && sui_timer_dismiss_hit(&s_tm, g->x, g->y)) {
        orvo_sat_timer_dismiss("Dismiss button");
        s_tm.ringing = false;
        s_mgr.chime = SUI_CHIME_TAP;
    }
    return true;
}
