// sat_priv.h -- internals shared by the orvo_sat modules (not part of the public API).
//   orvo_sat.c     state, utilities, public API, start-up
//   sat_send.c     outgoing events (info, run-pipeline)
//   sat_audio.c    speaker ring, HA reply audio, tones, mic + speaker threads
//   sat_vad.c      optional post-wake listen gate (Off = v1.5.8 timing, no extra wait)
//   sat_events.c   incoming events
//   sat_timer.c    voice timers: countdown model, alarm chime, dismissal (tap / wake word / voice)
//   sat_server.c   TCP server: the satellite connection + short "describe" side connections
#pragma once
#include "orvo_sat.h"
#include <errno.h>
#include <math.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "wy_proto.h"

// resampler scratch: one allocation at start (~40 KB, PSRAM on the P4), none per chunk
#define SAT_RS_BLOCK 4096
#define SAT_RS_OUT (SAT_RS_BLOCK * 3 + 8)   // up to 3x upsampling (8 kHz -> 24 kHz)
#define MAX_TIMERS 8
#define SPK_BLOCK (ORVO_SPK_RATE / 50)  // 20 ms @ 24 kHz = 480
#define RERUN_DELAY_MS 1500
#define MUTE_TAIL_MS 350

typedef struct {
    char id[48];
    char name[48];
    int64_t end_ms;                 // running: when it ends (sat_now_ms clock)
    int64_t left_ms;                // paused: what is left
    bool paused;
} sat_timer_t;

typedef struct {
    orvo_sat_cfg_t cfg;
    int listen_fd;
    // socket writes (mic thread + server thread + speaker thread)
    pthread_mutex_t wmu;
    int client_fd;                  // guarded by wmu
    volatile bool streaming;        // send mic audio-chunks
    volatile bool sat_running;      // HA sent run-satellite
    volatile bool mic_off;          // Settings > Voice: microphone off / privacy mode (only silence leaves)
    volatile bool wake_off;         // Settings > Voice: no wake word (tap Orvo's face to talk)
    volatile int64_t talk_until_ms; // tap-to-talk: stream the mic until then
    volatile uint32_t generation;   // bumps on every (dis)connect
    int64_t rerun_at_ms;
    int64_t t0_ms;
    // speaker ring (24 kHz mono)
    pthread_mutex_t rmu;
    pthread_cond_t r_data, r_space;
    int16_t *ring;
    int cap, head, count;
    bool remote_active;             // HA audio-start seen, "played" not yet sent
    bool remote_stop_pending;       // HA audio-stop seen
    volatile int64_t mute_until_ms;
    // resampler for the current HA audio stream
    int src_rate, src_width, src_ch;
    double rs_pos;
    float rs_hist[3];               // last 3 mono samples (oldest first), for cubic
    float rs_lp_z1, rs_lp_z2;       // anti-alias biquad state (downsampling only)
    float rs_lp_b0, rs_lp_b1, rs_lp_b2, rs_lp_a1, rs_lp_a2;
    int rs_lp_on;
    float *rs_mono;                 // SAT_RS_BLOCK frames, allocated once at start
    int16_t *rs_out;                // SAT_RS_OUT samples
    uint8_t rs_carry[32];           // a frame split across two chunks
    int rs_carry_n;
    // timers / alarm (sat_timer.c); tmu guards timers[] and ring_name
    pthread_mutex_t tmu;
    sat_timer_t timers[MAX_TIMERS];
    volatile int64_t alarm_until_ms;  // ringing until then (0 = not ringing)
    int64_t alarm_next_ms;
    char ring_name[48];
    volatile int64_t dismissed_ms;    // last local dismissal (wake word / tap / voice)
    volatile bool drop_reply;         // the current reply answers a dismissal: don't play or caption it
    int16_t *chime;                   // alarm chime, rendered once (24 kHz mono)
    int chime_n;
} sat_state_t;

extern sat_state_t g_sat;

int64_t sat_now_ms(void);
void sat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void sat_post(face_voice_ev_t ev, const char *text);
float sat_level_from_rms(double rms, float floor_db, float span_db);
double sat_rms16(const int16_t *s, int n);

int sat_send_event(const char *type, cJSON *data, const void *payload, uint32_t plen);
int sat_send_raw(const char *type, const char *data_json, const void *payload, uint32_t plen);
cJSON *sat_info_json(void);
void sat_send_run_pipeline(void);

void sat_ring_clear_locked(void);
int sat_ring_push(const int16_t *s, int n, bool block);
void sat_push_tone(float f1, float f2, int ms, float amp);
void sat_push_remote_audio(const uint8_t *p, uint32_t bytes);
void sat_remote_audio_start(int rate, int width, int ch);
void *sat_mic_thread(void *arg);
void *sat_spk_thread(void *arg);

void sat_vad_init(void);
void sat_vad_set_wait(orvo_listen_wait_t wait);
bool sat_vad_gated(void);              // false when Time to speak is Off
void sat_vad_on_listen(void);
void sat_vad_on_idle(void);
int sat_vad_filter(int16_t *buf, int n);   // may zero buf; 1 = send audio-stop (timed out)

void sat_timer_init(void);
bool sat_timer_event(const wy_event_t *ev);    // true: it was a timer-* event
void sat_timer_tick(int64_t now);              // alarm loop (server thread)
void sat_timer_on_wake(void);                  // wake word while ringing = dismiss
void sat_timer_on_transcript(const char *text);// may set drop_reply

void sat_handle_event(const wy_event_t *ev);
void *sat_server_thread(void *arg);
