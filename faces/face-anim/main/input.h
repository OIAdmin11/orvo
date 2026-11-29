#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef enum {
    INPUT_NEXT = 0,      // 'q' on the console or the BOOT button
    INPUT_JUMP,          // '1'..'6' -> arg = expression index
    INPUT_PAUSE_TOGGLE,  // 'p'
    INPUT_RANDOM_NOW,    // 'r'
    INPUT_HELP,          // 'h' / '?'
} input_kind_t;

typedef struct {
    input_kind_t kind;
    int arg;
    const char *source;  // "console" / "BOOT"
} input_event_t;

// Starts the console reader + BOOT button tasks; returns the event queue.
QueueHandle_t input_start(int boot_gpio);
