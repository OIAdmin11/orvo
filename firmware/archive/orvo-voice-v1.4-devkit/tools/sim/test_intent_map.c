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
};

int main(void)
{
    int bad = 0;
    for (unsigned i = 0; i < sizeof(k_cases) / sizeof(k_cases[0]); i++) {
        const face_voice_rule_t *r = face_voice_match(&g_face_voice_map, k_cases[i].said, k_cases[i].reply);
        const char *got = r ? r->tag : "(success)";
        int ok = !strcmp(got, k_cases[i].want);
        bad += !ok;
        const face_voice_step_t *st = r ? r->after : g_face_voice_map.on_success;
        printf("%s  %-32s -> %-15s after: %s%s%s\n", ok ? "ok  " : "FAIL", k_cases[i].said, got, face_expr_name(st[0].face),
               st[1].face < EXPR_COUNT ? " then " : "", st[1].face < EXPR_COUNT ? face_expr_name(st[1].face) : "");
    }
    printf("%s\n", bad ? "SOME FAILED" : "ALL PASS");
    return bad != 0;
}
