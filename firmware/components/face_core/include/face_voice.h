// face_voice -- "face director": turns voice-assistant pipeline events into expressions.
// Portable (ESP-IDF + desktop). Events may be posted from any thread; face_voice_update()
// must be called from the render loop (the only place that touches face_anim/face_sched).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "face_core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FV_EV_CONNECTED = 0,   // Home Assistant connected / satellite started
    FV_EV_DISCONNECTED,    // HA went away: end any interaction
    FV_EV_WAKE,            // wake word detected            ("detection")
    FV_EV_STT_START,       // HA started speech-to-text      ("transcribe")
    FV_EV_VOICE_START,     // VAD: user started talking      ("voice-started")
    FV_EV_VOICE_STOP,      // VAD: user stopped talking      ("voice-stopped")
    FV_EV_TRANSCRIPT,      // text = what the user said      ("transcript")
    FV_EV_RESPONSE,        // text = what Orvo will say      ("synthesize")
    FV_EV_TTS_START,       // response audio starts          ("audio-start")
    FV_EV_TTS_END,         // response audio finished        (we sent "played")
    FV_EV_ERROR,           // text = error code/message      ("error")
    FV_EV_TIMER_STARTED,   // "timer-started"
    FV_EV_TIMER_FINISHED,  // "timer-finished" (alarm ringing)
    FV_EV_TIMER_CANCELLED, // "timer-cancelled"
    FV_EV_RAMBLE,          // Orvo asked HA for a story on his own (text "fail" = HA didn't take it)
    FV_EV_COUNT
} face_voice_ev_t;

/* ---------------------------------------------------------------- mapping table
 * Everything that decides WHICH face goes with WHAT lives in face_intent_map.c.  */
typedef enum { FV_MATCH_TRANSCRIPT = 1, FV_MATCH_RESPONSE = 2, FV_MATCH_EITHER = 3 } face_voice_match_t;

#define FV_SEQ_MAX 3
typedef struct {
    face_expr_t face;      // expression to show
    float hold_s;          // how long; 0 = stay until the next interaction (or q / BOOT)
} face_voice_step_t;

typedef struct {
    const char *tag;                     // name used in logs, e.g. "bedtime"
    face_voice_match_t where;            // which text to search
    const char *patterns;                // lowercase substrings separated by '|'
    face_expr_t while_speaking;          // face while the reply plays (usually EXPR_TALKING)
    face_voice_step_t after[FV_SEQ_MAX]; // sequence after the reply; face==EXPR_COUNT ends it
} face_voice_rule_t;

typedef struct {
    // pipeline moment -> face
    face_expr_t on_wake;          // wake word detected (gets an "alert pop")
    face_expr_t on_listening;     // streaming the command to STT
    face_expr_t on_processing;    // user stopped talking, HA is thinking
    face_expr_t on_speaking;      // default face while the reply plays
    face_voice_step_t on_success[FV_SEQ_MAX];   // default "after" when no rule matched
    face_voice_step_t on_error[FV_SEQ_MAX];     // pipeline error / nothing understood
    face_voice_step_t on_timer_started[FV_SEQ_MAX];
    face_voice_step_t on_timer_finished[FV_SEQ_MAX];
    float ramble_wait_s;          // story asked for but no audio yet -> give up (after-faces)
    // safety timeouts (seconds)
    float listen_timeout_s;       // wake but no transcript -> give up
    float think_timeout_s;        // transcript but no reply -> confused
    float no_audio_grace_s;       // reply text but no audio (TTS off) -> treat as spoken
    // rules, first match wins
    const face_voice_rule_t *rules;
    int rule_count;
} face_voice_map_t;

extern const face_voice_map_t g_face_voice_map;   // defined in face_intent_map.c

/* ---------------------------------------------------------------- director */
typedef void (*face_voice_log_fn)(const char *msg, void *ctx);

typedef struct face_voice face_voice_t;

face_voice_t *face_voice_create(const face_voice_map_t *map, face_voice_log_fn log, void *log_ctx);
// Thread-safe: queue an event (text may be NULL; it is copied).
void face_voice_post(face_voice_t *v, face_voice_ev_t ev, const char *text);
// Thread-safe level hooks (0..1).
void face_voice_set_mic_level(face_voice_t *v, float level);
void face_voice_set_talk_level(face_voice_t *v, float level);
// Render-loop side: drain events, run timers, drive anim. Pauses the scheduler while busy.
void face_voice_update(face_voice_t *v, face_anim_t *a, face_sched_t *s, float dt);
// True while an interaction (or its after-face hold) owns the face.
bool face_voice_busy(const face_voice_t *v);
// True from the wake word until the reply has finished playing (not during the "after" face).
bool face_voice_in_conversation(const face_voice_t *v);
// Optional: called (in the posting thread) for every event posted with face_voice_post().
typedef void (*face_voice_listener_fn)(face_voice_ev_t ev, const char *text, void *ctx);
void face_voice_set_listener(face_voice_t *v, face_voice_listener_fn fn, void *ctx);
// Manual input (q/BOOT) while a long "after" hold is showing: release the face to idle.
void face_voice_release(face_voice_t *v);
// Pure helper used by the director and the tests: pick the rule for a transcript/response.
const face_voice_rule_t *face_voice_match(const face_voice_map_t *map, const char *transcript, const char *response);
const char *face_voice_ev_name(face_voice_ev_t ev);

#ifdef __cplusplus
}
#endif
