// sat_timer.c -- voice timers. Home Assistant's timer intents (HassStartTimer, HassCancelTimer, ...)
// send timer-started / -updated / -cancelled / -finished to the satellite; Orvo keeps the countdown
// model for the screen and, when one finishes, loops a two-note chime until it is dismissed (a tap on
// the screen's Dismiss button, the wake word, or "dismiss the timer"), or for at most ALARM_MAX_MS.
// HA forgets a timer once it has finished, so dismissing the ringing one is handled here, on Orvo.
#include "sat_priv.h"
#include <ctype.h>

#define ALARM_MAX_MS (5 * 60 * 1000)
#define ALARM_PERIOD_MS 2000
#define CHIME_MS 1300
#define DISMISS_WINDOW_MS 20000     // a transcript this soon after a dismissal may be "stop the timer"

static volatile bool s_init;       // tmu exists (the screen may ask before the satellite starts)

/* ------------------------------------------------------------------ chime */
static void chime_note(int16_t *b, int n, int at, float f, float amp)
{
    for (int i = at; i < n; i++) {
        float t = (float)(i - at) / ORVO_SPK_RATE;
        float env = fminf(1.f, t / 0.005f) * expf(-t * 4.2f);     // 5 ms attack, bell-like decay
        float w = 6.2831853f * f * t;
        float s = sinf(w) + 0.32f * sinf(2.f * w) + 0.10f * sinf(3.f * w);
        int v = b[i] + (int)(amp * env * s);
        b[i] = (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
    }
}

void sat_timer_init(void)
{
    pthread_mutex_init(&g_sat.tmu, NULL);
    s_init = true;
    int n = ORVO_SPK_RATE * CHIME_MS / 1000;
    g_sat.chime = calloc((size_t)n, sizeof(int16_t));   // 62 KB: lands in PSRAM on the P4
    if (!g_sat.chime) { sat_log("no memory for the timer chime (falls back to beeps)"); return; }
    chime_note(g_sat.chime, n, 0, 1318.5f, 6500.f);                         // E6 ...
    chime_note(g_sat.chime, n, ORVO_SPK_RATE * 380 / 1000, 1046.5f, 6500.f); // ... C6
    for (int i = n - 480; i < n; i++) g_sat.chime[i] = (int16_t)(g_sat.chime[i] * (n - i) / 480);   // no click at the end
    g_sat.chime_n = n;
}

/* ------------------------------------------------------------------ model (tmu held) */
static sat_timer_t *find(const char *id, bool make)
{
    sat_timer_t *free_slot = NULL;
    for (int i = 0; i < MAX_TIMERS; i++) {
        if (g_sat.timers[i].id[0] && !strcmp(g_sat.timers[i].id, id)) return &g_sat.timers[i];
        if (!free_slot && !g_sat.timers[i].id[0]) free_slot = &g_sat.timers[i];
    }
    if (!make || !free_slot) return NULL;
    memset(free_slot, 0, sizeof(*free_slot));
    snprintf(free_slot->id, sizeof(free_slot->id), "%s", id);
    return free_slot;
}

static void set_left(sat_timer_t *t, double secs, bool active)
{
    int64_t ms = (int64_t)(secs * 1000.0);
    t->paused = !active;
    t->left_ms = ms;
    t->end_ms = sat_now_ms() + ms;
}

/* ------------------------------------------------------------------ events from HA */
bool sat_timer_event(const wy_event_t *ev)
{
    const char *t = ev->type;
    if (strncmp(t, "timer-", 6)) return false;
    const char *id = wy_get_str(ev, "id", "?");
    double secs = wy_get_num(ev, "total_seconds", 0);
    bool started = !strcmp(t, "timer-started"), finished = !strcmp(t, "timer-finished");
    pthread_mutex_lock(&g_sat.tmu);
    sat_timer_t *tm = find(id, started || !strcmp(t, "timer-updated"));
    if (started && tm) {
        snprintf(tm->name, sizeof(tm->name), "%s", wy_get_str(ev, "name", ""));
        set_left(tm, secs, true);
    } else if (!strcmp(t, "timer-updated") && tm) {
        set_left(tm, secs, wy_get_bool(ev, "is_active", true));     // pause / resume / add or remove time
    } else if (finished) {
        snprintf(g_sat.ring_name, sizeof(g_sat.ring_name), "%s", tm ? tm->name : "");
    }
    if (tm && (finished || !strcmp(t, "timer-cancelled"))) tm->id[0] = 0;
    pthread_mutex_unlock(&g_sat.tmu);

    if (started) {
        char m[64];
        snprintf(m, sizeof(m), "%.0f s", secs);
        sat_post(FV_EV_TIMER_STARTED, m);
    } else if (!strcmp(t, "timer-cancelled")) {
        sat_post(FV_EV_TIMER_CANCELLED, NULL);
    } else if (finished) {
        g_sat.alarm_next_ms = 0;
        g_sat.alarm_until_ms = sat_now_ms() + ALARM_MAX_MS;
        sat_log("   timer finished: ringing until dismissed");
        sat_post(FV_EV_TIMER_FINISHED, NULL);
    }
    return true;
}

/* ------------------------------------------------------------------ alarm */
void sat_timer_tick(int64_t now)
{
    if (!g_sat.alarm_until_ms) return;
    if (now >= g_sat.alarm_until_ms) { orvo_sat_timer_dismiss("5 minutes without a dismissal"); return; }
    if (now < g_sat.alarm_next_ms) return;
    g_sat.alarm_next_ms = now + ALARM_PERIOD_MS;
    pthread_mutex_lock(&g_sat.rmu);
    bool reply = g_sat.remote_active;               // never mix the chime into a spoken reply
    pthread_mutex_unlock(&g_sat.rmu);
    if (reply) return;
    if (g_sat.chime) sat_ring_push(g_sat.chime, g_sat.chime_n, false);
    else sat_push_tone(988.f, 1319.f, 260, 9000.f);
}

void orvo_sat_timer_dismiss(const char *why)
{
    if (!s_init || !g_sat.alarm_until_ms) return;
    g_sat.alarm_until_ms = 0;
    g_sat.dismissed_ms = sat_now_ms();
    pthread_mutex_lock(&g_sat.rmu);
    if (!g_sat.remote_active) sat_ring_clear_locked();   // stop the chime now (a reply is left alone)
    pthread_mutex_unlock(&g_sat.rmu);
    pthread_mutex_lock(&g_sat.tmu);
    g_sat.ring_name[0] = 0;
    pthread_mutex_unlock(&g_sat.tmu);
    sat_log("timer alarm dismissed (%s)", why);
}

void sat_timer_on_wake(void)
{
    g_sat.drop_reply = false;
    orvo_sat_timer_dismiss("wake word");
}

// "stop", "dismiss the timer", "turn off the alarm", "ok thanks" ...
static bool is_dismissal(const char *text)
{
    char s[96];
    int n = 0;
    for (const char *p = text; *p && n < (int)sizeof(s) - 1; p++)
        if (isalpha((unsigned char)*p) || *p == ' ') s[n++] = (char)tolower((unsigned char)*p);
    s[n] = 0;
    while (n && s[n - 1] == ' ') s[--n] = 0;
    static const char *const alone[] = {"stop", "dismiss", "ok", "okay", "thanks", "thank you", "ok thanks", "okay thanks",
                                        "enough", "quiet", "be quiet", "shut up", "silence", "stop it", "turn it off"};
    for (unsigned i = 0; i < sizeof(alone) / sizeof(alone[0]); i++) if (!strcmp(s, alone[i])) return true;
    bool verb = strstr(s, "stop") || strstr(s, "dismiss") || strstr(s, "cancel") || strstr(s, "silence") ||
                strstr(s, "turn off") || strstr(s, "shut off") || strstr(s, "end ");
    return verb && (strstr(s, "timer") || strstr(s, "alarm") || strstr(s, "ringing") || strstr(s, "beeping"));
}

// After a dismissal (or while ringing, e.g. tap to talk), "stop the timer" reaches HA too, which no
// longer knows the finished timer ("Sorry, I couldn't find that timer"). With no other timer running
// that reply is dropped; with one running, HA's answer plays (it may have cancelled that one).
void sat_timer_on_transcript(const char *text)
{
    bool recent = g_sat.alarm_until_ms || (g_sat.dismissed_ms && sat_now_ms() - g_sat.dismissed_ms < DISMISS_WINDOW_MS);
    if (!recent || !text || !is_dismissal(text)) return;
    orvo_sat_timer_dismiss("voice");
    if (orvo_sat_active_timers() == 0) { g_sat.drop_reply = true; sat_push_tone(660.f, 880.f, 120, 4000.f); }
}

/* ------------------------------------------------------------------ public */
int orvo_sat_active_timers(void)
{
    int n = 0;
    if (!s_init) return 0;
    pthread_mutex_lock(&g_sat.tmu);
    for (int i = 0; i < MAX_TIMERS; i++) n += g_sat.timers[i].id[0] != 0;
    pthread_mutex_unlock(&g_sat.tmu);
    return n;
}

void orvo_sat_timer_view(orvo_timer_view_t *v)
{
    memset(v, 0, sizeof(*v));
    v->left_s = -1;
    if (!s_init) return;
    int64_t now = sat_now_ms(), best = INT64_MAX;
    pthread_mutex_lock(&g_sat.tmu);
    for (int i = 0; i < MAX_TIMERS; i++) {
        const sat_timer_t *t = &g_sat.timers[i];
        if (!t->id[0]) continue;
        v->count++;
        int64_t left = t->paused ? t->left_ms : t->end_ms - now;
        if (left < 0) left = 0;
        if (left < best) { best = left; v->paused = t->paused; snprintf(v->name, sizeof(v->name), "%s", t->name); }
    }
    if (v->count) v->left_s = (int)((best + 999) / 1000);      // 4:59.2 left shows 5:00, like a kitchen timer
    v->ringing = g_sat.alarm_until_ms != 0;
    if (v->ringing) snprintf(v->ring_name, sizeof(v->ring_name), "%s", g_sat.ring_name);
    pthread_mutex_unlock(&g_sat.tmu);
}
