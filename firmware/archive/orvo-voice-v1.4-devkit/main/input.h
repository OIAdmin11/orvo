#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <stdbool.h>

typedef enum {
    INPUT_NEXT = 0,      // 'q' on the console or the BOOT button
    INPUT_JUMP,          // '1'..'8' -> arg = expression index (7 listening, 8 confused)
    INPUT_PAUSE_TOGGLE,  // 'p'
    INPUT_RANDOM_NOW,    // 'r'
    INPUT_HELP,          // 'h' / '?'
    INPUT_FACE,          // :face / HTTP /face -> arg = expression (EXPR_COUNT = back to idle), hold = seconds
} input_kind_t;

typedef struct {
    input_kind_t kind;
    int arg;
    float hold;          // INPUT_FACE: seconds to keep the face (0 = until next command)
    const char *source;  // "console" / "BOOT"
} input_event_t;

// Starts the console reader + BOOT button tasks (boot_gpio < 0: no button); returns the event queue.
QueueHandle_t input_start(int boot_gpio);

// Thread-safe: queue an event from any task (returns false if the queue is full / not started).
bool input_post(input_kind_t kind, int arg, float hold, const char *source);

// ':'-prefixed console lines (without the ':') go to this handler (called from the console task).
typedef void (*input_line_fn)(const char *line);
void input_set_line_handler(input_line_fn fn);
