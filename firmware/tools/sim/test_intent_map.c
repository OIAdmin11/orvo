// test_intent_map -- checks which face rule (components/face_core/face_intent_map.c) each
// example request picks. Run after editing the map:  ./build.sh && ./test_intent_map
#include <stdio.h>
#include <string.h>
#include "face_voice.h"

typedef struct { const char *said, *reply, *want; } tc_t;
static const tc_t k_cases[] = {
    {"turn on the kitchen lights", "Turned on the lights.", "(success)"},
    {"turn off the kitchen lights", "Turned off the lights.", "(success)"},
    {"good night", "Good night! I turned off all the lights.", "bedtime"},
    {"turn off all the lights", "Turned off the lights.", "bedtime"},
    {"set a timer for five minutes", "Timer set for 5 minutes.", "timer"},
    {"make me a coffee", "Starting the coffee maker.", "coffee"},
    {"are you ready", "Ready Bull gives you wings!", "ready-bull"},
    {"flibber the garage wobble", "Sorry, I couldn't understand that.", "not-understood"},
    {"turn on the bathroom fan", "Sorry, I am not aware of any device called bathroom fan.", "not-understood"},
    {"lock the front door", "Locked the front door.", "guard"},
    {"what's the temperature outside", "It is 54 degrees.", "question"},
    {"thank you", "You're welcome!", "thanks"},
    {"tell me a story", "Hey buddy, so there I was...", "(success)"},     // stories: a normal reply
    {"tell me a funny story", "Okay okay, listen...", "(success)"},
    {"stop rambling", "Okay, okay. My lips are sealed.", "ramble-stop"},
    {"make a silly face", "Hee hee!", "(success)"},
};

// the face director's spontaneous-story flow: exactly a normal reply (thinking, talking, happy)
static int bad;
#define EXPECT(c) do { if (!(c)) { printf("FAIL  director: %s (line %d)\n", #c, __LINE__); bad++; } else printf("ok    director: %s\n", #c); } while (0)
static void steps(face_voice_t *v, face_anim_t *a, face_sched_t *s, float secs)
{
    for (float t = 0; t < secs; t += 0.05f) { face_voice_update(v, a, s, 0.05f); face_anim_update(a, 0.05f); }
}
static void test_director(void)
{
    face_anim_t a;
    face_sched_t s;
    face_anim_init(&a, EXPR_HAPPY, 3u);
    face_sched_init(&s, EXPR_HAPPY, 4000, 15000, 5u);
    face_voice_t *v = face_voice_create(NULL, NULL, NULL);
    face_voice_post(v, FV_EV_RAMBLE, NULL);
    steps(v, &a, &s, 0.5f);
    EXPECT(face_anim_target(&a) == EXPR_THINKING && face_voice_in_conversation(v) && s.paused);
    face_voice_post(v, FV_EV_TTS_START, NULL);           // HA's announcement starts playing
    steps(v, &a, &s, 20.f);
    EXPECT(face_anim_target(&a) == EXPR_TALKING && face_voice_in_conversation(v));
    face_voice_post(v, FV_EV_TTS_END, NULL);
    steps(v, &a, &s, 1.f);
    EXPECT(face_anim_target(&a) == EXPR_HAPPY && !face_voice_in_conversation(v) && face_voice_busy(v));
    steps(v, &a, &s, 6.f);
    EXPECT(!face_voice_busy(v) && !s.paused);            // back to the idle rotation
    // HA unreachable: straight back to idle (no confused face)
    face_voice_post(v, FV_EV_RAMBLE, NULL);
    steps(v, &a, &s, 0.3f);
    face_voice_post(v, FV_EV_RAMBLE, "fail");
    steps(v, &a, &s, 0.3f);
    EXPECT(!face_voice_busy(v) && !s.paused && face_anim_target(&a) != EXPR_CONFUSED);
    // no story ever comes: gives up after ramble_wait_s (well past the 20 s think timeout), never confused
    face_voice_post(v, FV_EV_RAMBLE, NULL);
    steps(v, &a, &s, g_face_voice_map.think_timeout_s + 2.f);
    EXPECT(face_anim_target(&a) == EXPR_THINKING && face_voice_busy(v));
    steps(v, &a, &s, g_face_voice_map.ramble_wait_s - g_face_voice_map.think_timeout_s);
    EXPECT(!face_voice_busy(v) && face_anim_target(&a) != EXPR_CONFUSED);
    // never interrupts a conversation
    face_voice_post(v, FV_EV_WAKE, NULL);
    face_voice_post(v, FV_EV_RAMBLE, NULL);
    steps(v, &a, &s, 0.5f);
    EXPECT(face_anim_target(&a) == EXPR_LISTENING);
    // the wake word cancels a pending story
    face_voice_post(v, FV_EV_ERROR, "no-speech");
    steps(v, &a, &s, 6.f);
    face_voice_post(v, FV_EV_RAMBLE, NULL);
    face_voice_post(v, FV_EV_WAKE, NULL);
    face_voice_post(v, FV_EV_TTS_START, NULL);
    steps(v, &a, &s, 0.5f);
    EXPECT(face_anim_target(&a) == EXPR_TALKING);
}

// the speaker / quiet-mode button fits in every expression's primitive budget (never pushed out)
static void test_hud(void)
{
    static face_scene_t sc;
    int worst = 0;
    for (int e = 0; e < EXPR_COUNT; e++) {
        face_anim_t a;
        face_anim_init(&a, EXPR_HAPPY, 5u + e);
        face_anim_set_hud(&a, e & 1 ? FACE_HUD_QUIET : FACE_HUD_SPEAKER, 46.f, 434.f, 26.f);
        face_anim_go(&a, (face_expr_t)e);
        for (int i = 0; i < 300; i++) {
            face_anim_update(&a, 1 / 30.f);
            face_anim_build(&a, &sc);
            if (sc.count > worst) worst = sc.count;
        }
    }
    printf("most primitives in a scene with the button: %d of %d\n", worst, SCENE_MAX_PRIMS);
    EXPECT(worst < SCENE_MAX_PRIMS);
}

int main(void)
{
    for (unsigned i = 0; i < sizeof(k_cases) / sizeof(k_cases[0]); i++) {
        const face_voice_rule_t *r = face_voice_match(&g_face_voice_map, k_cases[i].said, k_cases[i].reply);
        const char *got = r ? r->tag : "(success)";
        int ok = !strcmp(got, k_cases[i].want);
        bad += !ok;
        const face_voice_step_t *st = r ? r->after : g_face_voice_map.on_success;
        printf("%s  %-32s -> %-15s after: %s%s%s\n", ok ? "ok  " : "FAIL", k_cases[i].said, got, face_expr_name(st[0].face),
               st[1].face < EXPR_COUNT ? " then " : "", st[1].face < EXPR_COUNT ? face_expr_name(st[1].face) : "");
    }
    test_director();
    test_hud();
    printf("%s\n", bad ? "SOME FAILED" : "ALL PASS");
    return bad != 0;
}
