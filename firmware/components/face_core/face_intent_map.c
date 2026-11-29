// face_intent_map.c -- THE one file that pairs voice commands with Orvo's faces.
//
// Edit freely: change which face shows at each pipeline moment, add rules, reorder them.
// Rules are checked top to bottom; the first match wins.  Matching is a case-insensitive
// substring search; separate alternatives with '|'.
//   where = FV_MATCH_TRANSCRIPT  -> what you said        ("hey orvo, good night")
//           FV_MATCH_RESPONSE    -> what Home Assistant answered ("Sorry, I couldn't ...")
//           FV_MATCH_EITHER      -> either one
//   after = up to 3 {face, seconds} steps shown after the reply finishes playing;
//           seconds = 0 means "stay on this face until the next 'Hey Orvo' or q / BOOT".
//           {EXPR_COUNT, 0} (or leaving the slot empty) ends the sequence; then the idle
//           random scheduler takes over again.
//
// Home Assistant does not tell a Wyoming satellite which intent ran, so the face is chosen
// from the transcript + response text (and from error / timer events, which it does send).
#include "face_voice.h"

#define END {EXPR_COUNT, 0.f}

static const face_voice_rule_t k_rules[] = {
    // -- "make a ___ face": explicit face commands (checked first, on what you SAID, so they work
    //    even when Home Assistant / the conversation agent answers with something like "Sorry, I can't make faces")
    {"face-fierce", FV_MATCH_TRANSCRIPT,
     "fierce face|angry face|mad face|grumpy face|look fierce|be fierce|look angry|get fierce|scary face",
     EXPR_TALKING, {{EXPR_FIERCE, 8.0f}, END}},
    {"face-happy", FV_MATCH_TRANSCRIPT,
     "happy face|smiley face|smile for me|give me a smile|look happy|be happy|show me a smile",
     EXPR_TALKING, {{EXPR_HAPPY, 8.0f}, END}},
    {"face-sleepy", FV_MATCH_TRANSCRIPT,
     "sleepy face|tired face|look sleepy|look tired|pretend to sleep|act sleepy",
     EXPR_TALKING, {{EXPR_SLEEPY, 8.0f}, END}},
    {"face-thinking", FV_MATCH_TRANSCRIPT,
     "thinking face|think face|thoughtful face|look thoughtful|look like you're thinking|pretend to think",
     EXPR_TALKING, {{EXPR_THINKING, 8.0f}, END}},
    {"face-drinking", FV_MATCH_TRANSCRIPT,
     "drinking face|drink face|ready bull face|take a sip|have a drink|drink your",
     EXPR_TALKING, {{EXPR_DRINKING, 8.0f}, {EXPR_HAPPY, 2.0f}, END}},
    {"face-confused", FV_MATCH_TRANSCRIPT,
     "confused face|look confused|puzzled face",
     EXPR_TALKING, {{EXPR_CONFUSED, 6.0f}, END}},
    {"face-talking", FV_MATCH_TRANSCRIPT,
     "talking face|talk face",
     EXPR_TALKING, {{EXPR_TALKING, 8.0f}, END}},

    // -- stories: told with the normal talking face (asked for, or on his own via FV_EV_RAMBLE)
    {"ramble-stop", FV_MATCH_TRANSCRIPT,
     "stop rambling|no more stories|stop telling stories|quit rambling|enough stories",
     EXPR_TALKING, {{EXPR_SLEEPY, 2.0f}, {EXPR_HAPPY, 1.5f}, END}},

    // -- HA could not do it (these come back as normal speech, not as pipeline errors) ---------
    // screen modes (v1.3): a quick happy look, then the screen switches (screen_app / the hub)
    {"screen-calendar", FV_MATCH_TRANSCRIPT,
     "show my calendar|show the calendar|show me my calendar|open my calendar|my agenda|pull up my calendar",
     EXPR_TALKING, {{EXPR_HAPPY, 1.0f}, END}},
    {"screen-photos", FV_MATCH_TRANSCRIPT,
     "slideshow|slide show|show my photos|show my pictures|show me my photos|play my photos|photo frame|picture frame",
     EXPR_TALKING, {{EXPR_HAPPY, 1.0f}, END}},
    {"screen-photo-skip", FV_MATCH_TRANSCRIPT,
     "next photo|next picture|previous photo|previous picture|pause the slide|resume the slide",
     EXPR_TALKING, {{EXPR_HAPPY, 1.0f}, END}},
    {"screen-face", FV_MATCH_TRANSCRIPT,
     "back to your face|show your face|stop the slide|close the calendar|hide the calendar|stop the photos",
     EXPR_HAPPY, {{EXPR_HAPPY, 3.0f}, END}},
    {"not-understood", FV_MATCH_RESPONSE,
     "sorry|couldn't|could not|can't|cannot|don't understand|didn't understand|not aware of|"
     "no device|unable to|unexpected error|i'm not sure|not sure what|no timer|invalid",
     EXPR_TALKING, {{EXPR_CONFUSED, 3.5f}, END}},

    // -- Ready Bull easter egg + anything coffee / energy --------------------------------------
    {"ready-bull", FV_MATCH_EITHER,
     "ready bull|red bull|energy drink|are you ready|get ready|i'm ready|im ready",
     EXPR_TALKING, {{EXPR_DRINKING, 7.0f}, {EXPR_HAPPY, 2.5f}, END}},
    {"coffee", FV_MATCH_TRANSCRIPT,
     "coffee|espresso|latte|caffeine|kettle|energy|wake me up|thirsty|drink",
     EXPR_TALKING, {{EXPR_DRINKING, 6.0f}, {EXPR_HAPPY, 2.0f}, END}},

    // -- bedtime: Orvo goes to sleep and stays asleep until woken -------------------------------
    {"bedtime", FV_MATCH_TRANSCRIPT,
     "good night|goodnight|night night|bedtime|bed time|go to sleep|time for bed|nap time|"
     "lights out|turn off all the lights|turn off all lights|all lights off|all the lights off|"
     "everything off|sleep mode|night mode",
     EXPR_TALKING, {{EXPR_SLEEPY, 0.f}, END}},

    // -- timers / reminders: "thinking" (setting it up) then happy ------------------------------
    {"timer", FV_MATCH_TRANSCRIPT,
     "timer|remind me|reminder|alarm for|countdown|minutes|seconds",
     EXPR_TALKING, {{EXPR_THINKING, 1.4f}, {EXPR_HAPPY, 2.5f}, END}},

    // -- security / locking: a little fierce guard-dog moment -----------------------------------
    {"guard", FV_MATCH_TRANSCRIPT,
     "lock the|lock all|lock up|arm the|arm alarm|security|intruder",
     EXPR_TALKING, {{EXPR_FIERCE, 2.5f}, {EXPR_HAPPY, 1.5f}, END}},

    // -- questions that need thought (weather, time, what's on) ----------------------------------
    {"question", FV_MATCH_TRANSCRIPT,
     "what's|what is|how much|how many|weather|temperature|forecast|what time|is the",
     EXPR_TALKING, {{EXPR_HAPPY, 2.5f}, END}},

    // -- compliments ----------------------------------------------------------------------------
    {"thanks", FV_MATCH_TRANSCRIPT,
     "thank|thanks|good job|good boy|good robot|love you|you're the best|you are the best",
     EXPR_TALKING, {{EXPR_HAPPY, 4.0f}, END}},
};

const face_voice_map_t g_face_voice_map = {
    .on_wake = EXPR_LISTENING,        // eyes pop tall, sound-wave ears follow the mic
    .on_listening = EXPR_LISTENING,
    .on_processing = EXPR_THINKING,   // chin tap while HA works
    .on_speaking = EXPR_TALKING,      // mouth follows the real TTS amplitude
    .on_success = {{EXPR_HAPPY, 3.0f}, END},                 // lights on, scenes, etc.
    .on_error = {{EXPR_CONFUSED, 3.5f}, END},                // pipeline error / heard nothing
    .on_timer_started = {{EXPR_THINKING, 1.4f}, {EXPR_HAPPY, 2.5f}, END},
    .on_timer_finished = {{EXPR_LISTENING, 6.0f}, {EXPR_HAPPY, 3.0f}, END},
    .ramble_wait_s = 45.f,
    .listen_timeout_s = 15.f,
    .think_timeout_s = 20.f,
    .no_audio_grace_s = 2.5f,
    .rules = k_rules,
    .rule_count = (int)(sizeof(k_rules) / sizeof(k_rules[0])),
};
