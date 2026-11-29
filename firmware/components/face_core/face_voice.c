// face_voice.c -- face director for the Home Assistant voice pipeline (see face_voice.h).
#include "face_voice.h"
#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FV_QUEUE 24
#define FV_TEXT 200

typedef enum { ST_IDLE = 0, ST_LISTENING, ST_THINKING, ST_SPEAKING, ST_AFTER } fv_state_t;
static const char *k_st_names[] = {"idle", "listening", "thinking", "speaking", "after"};

typedef struct {
    face_voice_ev_t ev;
    char text[FV_TEXT];
} fv_msg_t;

struct face_voice {
    const face_voice_map_t *map;
    face_voice_log_fn log;
    void *log_ctx;
    pthread_mutex_t mu;
    fv_msg_t q[FV_QUEUE];
    int q_head, q_count;
    volatile float mic_level, talk_level;
    // render-loop-only state
    fv_state_t st;
    float st_t;                 // time in state
    float resp_t;               // time since the response text arrived (-1 = none)
    char transcript[FV_TEXT], response[FV_TEXT];
    const face_voice_rule_t *rule;
    bool error_pending, timer_started;
    face_voice_step_t seq[FV_SEQ_MAX];
    int seq_idx;
    float step_t;
    bool busy, release_req;
    bool ramble;                // the current interaction is a spontaneous story
    bool user_paused;           // scheduler pause state before we took over
    face_expr_t want;           // face we last asked for
    bool want_dirty;
    const char *want_why;
    face_voice_listener_fn listener;   // optional tap on every posted event (screen modes)
    void *listener_ctx;
};

const char *face_voice_ev_name(face_voice_ev_t ev)
{
    static const char *n[FV_EV_COUNT] = {"connected", "disconnected", "wake", "stt-start", "voice-start",
                                         "voice-stop", "transcript", "response", "tts-start", "tts-end",
                                         "error", "timer-started", "timer-finished", "timer-cancelled", "ramble"};
    return (ev >= 0 && ev < FV_EV_COUNT) ? n[ev] : "?";
}

static void logf_(face_voice_t *v, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void logf_(face_voice_t *v, const char *fmt, ...)
{
    if (!v->log) return;
    char buf[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    v->log(buf, v->log_ctx);
}

/* ---------------------------------------------------------------- matching */
static bool contains_ci(const char *hay, const char *needle, size_t nlen)
{
    if (!hay || nlen == 0) return false;
    for (const char *h = hay; *h; h++) {
        size_t i = 0;
        while (i < nlen && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nlen) return true;
    }
    return false;
}

static bool match_patterns(const char *text, const char *patterns)
{
    if (!text || !*text || !patterns) return false;
    const char *p = patterns;
    while (*p) {
        const char *bar = strchr(p, '|');
        size_t n = bar ? (size_t)(bar - p) : strlen(p);
        if (n && contains_ci(text, p, n)) return true;
        if (!bar) break;
        p = bar + 1;
    }
    return false;
}

const face_voice_rule_t *face_voice_match(const face_voice_map_t *map, const char *transcript, const char *response)
{
    for (int i = 0; i < map->rule_count; i++) {
        const face_voice_rule_t *r = &map->rules[i];
        if ((r->where & FV_MATCH_TRANSCRIPT) && match_patterns(transcript, r->patterns)) return r;
        if ((r->where & FV_MATCH_RESPONSE) && match_patterns(response, r->patterns)) return r;
    }
    return NULL;
}

/* ---------------------------------------------------------------- thread-safe API */
face_voice_t *face_voice_create(const face_voice_map_t *map, face_voice_log_fn log, void *log_ctx)
{
    face_voice_t *v = calloc(1, sizeof(*v));
    if (!v) return NULL;
    v->map = map ? map : &g_face_voice_map;
    v->log = log;
    v->log_ctx = log_ctx;
    pthread_mutex_init(&v->mu, NULL);
    v->resp_t = -1.f;
    v->want = EXPR_COUNT;
    return v;
}

void face_voice_post(face_voice_t *v, face_voice_ev_t ev, const char *text)
{
    if (!v) return;
    pthread_mutex_lock(&v->mu);
    if (v->q_count == FV_QUEUE) {           // drop the oldest; never block the network thread
        v->q_head = (v->q_head + 1) % FV_QUEUE;
        v->q_count--;
    }
    fv_msg_t *m = &v->q[(v->q_head + v->q_count) % FV_QUEUE];
    m->ev = ev;
    m->text[0] = 0;
    if (text) snprintf(m->text, sizeof(m->text), "%s", text);
    v->q_count++;
    face_voice_listener_fn fn = v->listener;
    void *ctx = v->listener_ctx;
    pthread_mutex_unlock(&v->mu);
    if (fn) fn(ev, text, ctx);              // posting thread; must be quick + thread-safe
}

void face_voice_set_listener(face_voice_t *v, face_voice_listener_fn fn, void *ctx)
{
    if (!v) return;
    pthread_mutex_lock(&v->mu);
    v->listener = fn;
    v->listener_ctx = ctx;
    pthread_mutex_unlock(&v->mu);
}

bool face_voice_in_conversation(const face_voice_t *v) { return v && v->busy && v->st != ST_AFTER; }

void face_voice_set_mic_level(face_voice_t *v, float level) { if (v) v->mic_level = level; }
void face_voice_set_talk_level(face_voice_t *v, float level) { if (v) v->talk_level = level; }
bool face_voice_busy(const face_voice_t *v) { return v && v->busy; }
void face_voice_release(face_voice_t *v) { if (v) v->release_req = true; }

static bool pop(face_voice_t *v, fv_msg_t *out)
{
    bool ok = false;
    pthread_mutex_lock(&v->mu);
    if (v->q_count) {
        *out = v->q[v->q_head];
        v->q_head = (v->q_head + 1) % FV_QUEUE;
        v->q_count--;
        ok = true;
    }
    pthread_mutex_unlock(&v->mu);
    return ok;
}

/* ---------------------------------------------------------------- render-loop side */
static void show(face_voice_t *v, face_expr_t e, const char *why)
{
    if (e < 0 || e >= EXPR_COUNT) return;
    v->want = e;
    v->want_dirty = true;
    v->want_why = why;
}

static void set_state(face_voice_t *v, fv_state_t st)
{
    if (v->st != st) logf_(v, "voice state %s -> %s", k_st_names[v->st], k_st_names[st]);
    v->st = st;
    v->st_t = 0.f;
}

static void take_over(face_voice_t *v, face_sched_t *s)
{
    if (!v->busy) {
        v->user_paused = s->paused;
        v->busy = true;
    }
    s->paused = true;
}

static void release(face_voice_t *v, face_anim_t *a, face_sched_t *s, const char *why)
{
    if (!v->busy) return;
    v->busy = false;
    set_state(v, ST_IDLE);
    v->rule = NULL;
    v->error_pending = v->timer_started = v->ramble = false;
    v->resp_t = -1.f;
    face_expr_t cur = face_anim_target(a);
    if (cur >= EXPR_IDLE_COUNT) {
        cur = EXPR_HAPPY;
        show(v, cur, why);
    }
    s->paused = v->user_paused;
    face_sched_jump(s, cur);           // idle scheduler resumes with a fresh dwell
    logf_(v, "voice released face to idle scheduler (%s)", why);
}

static void start_seq(face_voice_t *v, const face_voice_step_t *steps, const char *why)
{
    memcpy(v->seq, steps, sizeof(v->seq));
    v->seq_idx = 0;
    v->step_t = 0.f;
    set_state(v, ST_AFTER);
    if (v->seq[0].face < EXPR_COUNT) show(v, v->seq[0].face, why);
}

static void finish_reply(face_voice_t *v, const char *why)
{
    const face_voice_step_t *steps = v->map->on_success;
    const char *tag = "success";
    v->ramble = false;                            // a story ends like any reply
    if (v->error_pending) { steps = v->map->on_error; tag = "error"; }
    else if (v->rule) { steps = v->rule->after; tag = v->rule->tag; }
    else if (v->timer_started) { steps = v->map->on_timer_started; tag = "timer"; }
    logf_(v, "reply done (%s) -> after-faces for '%s'", why, tag);
    start_seq(v, steps, tag);
}

// a new interaction (wake word / spontaneous story) takes the face over with a clean slate
static void begin(face_voice_t *v, face_sched_t *s, fv_state_t st, face_expr_t e, const char *why)
{
    take_over(v, s);
    v->transcript[0] = v->response[0] = 0;
    v->rule = NULL;
    v->error_pending = v->timer_started = v->ramble = false;
    v->resp_t = -1.f;
    set_state(v, st);
    show(v, e, why);
}

static void handle(face_voice_t *v, const fv_msg_t *m, face_anim_t *a, face_sched_t *s)
{
    const face_voice_map_t *map = v->map;
    if (m->text[0]) logf_(v, "voice event %s: \"%s\"", face_voice_ev_name(m->ev), m->text);
    else logf_(v, "voice event %s", face_voice_ev_name(m->ev));
    switch (m->ev) {
    case FV_EV_CONNECTED: break;
    case FV_EV_DISCONNECTED:
        if (v->busy && !(v->st == ST_AFTER)) release(v, a, s, "HA disconnected");
        break;
    case FV_EV_WAKE:
        begin(v, s, ST_LISTENING, map->on_wake, "wake word");
        break;
    case FV_EV_RAMBLE:
        // a story looks exactly like a normal reply: thinking while HA writes it, talking while it plays
        if (!strcmp(m->text, "fail")) {          // HA never got the request: straight back to idle
            if (v->ramble && v->st == ST_THINKING) release(v, a, s, "ramble (no story)");
        } else if (!v->busy || v->st == ST_AFTER) {   // never interrupts a conversation
            begin(v, s, ST_THINKING, map->on_processing, "ramble");
            v->ramble = true;
        }
        break;
    case FV_EV_STT_START:
    case FV_EV_VOICE_START:
        if (v->st == ST_IDLE || v->st == ST_AFTER) {
            take_over(v, s);
            set_state(v, ST_LISTENING);
            show(v, map->on_listening, "listening");
        }
        break;
    case FV_EV_VOICE_STOP:
        if (v->st == ST_LISTENING) { set_state(v, ST_THINKING); show(v, map->on_processing, "processing"); }
        break;
    case FV_EV_TRANSCRIPT:
        take_over(v, s);
        snprintf(v->transcript, sizeof(v->transcript), "%s", m->text);
        if (v->st != ST_THINKING) { set_state(v, ST_THINKING); show(v, map->on_processing, "processing"); }
        break;
    case FV_EV_RESPONSE:
        take_over(v, s);
        snprintf(v->response, sizeof(v->response), "%s", m->text);
        v->rule = face_voice_match(map, v->transcript, v->response);
        logf_(v, "face rule for \"%s\" / \"%s\": %s", v->transcript, v->response, v->rule ? v->rule->tag : "(default success)");
        v->resp_t = 0.f;
        if (v->st == ST_IDLE || v->st == ST_LISTENING || v->st == ST_AFTER) {
            set_state(v, ST_THINKING);
            show(v, map->on_processing, "processing");
        }
        break;
    case FV_EV_TTS_START:
        take_over(v, s);
        v->resp_t = -1.f;
        set_state(v, ST_SPEAKING);
        show(v, v->rule ? v->rule->while_speaking : map->on_speaking, "speaking");
        break;
    case FV_EV_TTS_END:
        if (v->st == ST_SPEAKING || v->st == ST_THINKING) finish_reply(v, "audio played");
        break;
    case FV_EV_ERROR:
        if (v->st == ST_SPEAKING) { v->error_pending = true; break; }
        if (v->st == ST_IDLE) break;   // e.g. pipeline cancelled while nobody was talking to us
        take_over(v, s);
        start_seq(v, map->on_error, "error");
        break;
    case FV_EV_TIMER_STARTED:
        v->timer_started = true;
        if (v->st == ST_IDLE) { take_over(v, s); start_seq(v, map->on_timer_started, "timer started"); }
        break;
    case FV_EV_TIMER_FINISHED:
        take_over(v, s);
        start_seq(v, map->on_timer_finished, "timer finished");
        break;
    case FV_EV_TIMER_CANCELLED:
    default: break;
    }
}

void face_voice_update(face_voice_t *v, face_anim_t *a, face_sched_t *s, float dt)
{
    if (!v) return;
    fv_msg_t m;
    while (pop(v, &m)) handle(v, &m, a, s);
    if (v->release_req) {
        v->release_req = false;
        if (v->busy) release(v, a, s, "manual");
    }
    v->st_t += dt;
    if (v->resp_t >= 0.f) v->resp_t += dt;
    const face_voice_map_t *map = v->map;
    switch (v->st) {
    case ST_LISTENING:
        if (v->st_t > map->listen_timeout_s) release(v, a, s, "listen timeout");
        break;
    case ST_THINKING:
        if (v->resp_t > map->no_audio_grace_s) finish_reply(v, "no reply audio");
        else if (v->ramble && v->st_t > map->ramble_wait_s) release(v, a, s, "no story came");
        else if (!v->ramble && v->st_t > map->think_timeout_s) { logf_(v, "think timeout"); start_seq(v, map->on_error, "timeout"); }
        break;
    case ST_SPEAKING:
        if (v->st_t > 90.f) finish_reply(v, "speaking timeout");
        break;
    case ST_AFTER: {
        v->step_t += dt;
        const face_voice_step_t *st = &v->seq[v->seq_idx];
        if (st->face >= EXPR_COUNT) { release(v, a, s, "sequence done"); break; }
        if (st->hold_s > 0.f && v->step_t >= st->hold_s) {
            v->seq_idx++;
            v->step_t = 0.f;
            if (v->seq_idx >= FV_SEQ_MAX || v->seq[v->seq_idx].face >= EXPR_COUNT) release(v, a, s, "sequence done");
            else show(v, v->seq[v->seq_idx].face, "after-face");
        }
        break;
    }
    default: break;
    }
    if (v->busy) s->paused = true;
    if (v->want_dirty) {
        v->want_dirty = false;
        if (face_anim_target(a) != v->want || v->want == EXPR_LISTENING)
            logf_(v, "expression -> %s (%s)", face_expr_name(v->want), v->want_why ? v->want_why : "voice");
        face_anim_go(a, v->want);
    }
    face_anim_set_listen_level(a, v->mic_level);
    face_anim_set_talk_level(a, (v->busy && v->st == ST_SPEAKING) ? v->talk_level : -1.f);
}
