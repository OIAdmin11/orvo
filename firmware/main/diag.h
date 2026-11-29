// diag.h -- health numbers for bug reports: why Orvo last restarted, task stack headroom,
// internal RAM + PSRAM. Shown with  :diag  on the serial console and under "diag" in /status.
#pragma once
#include <stdbool.h>
#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

const char *diag_reset_reason(void);         // "power-on", "panic (crash)", "brownout", ...
bool diag_reset_was_crash(void);             // panic / watchdog / brownout
void diag_boot_log(void);                    // one line at start-up (WARN level after a crash)
void diag_print(void);                       // full table to the console
cJSON *diag_json(void);                      // {"reset_reason","heap":{...},"tasks":[{name,free,core,prio}]}
void diag_start(int period_s);               // optional periodic one-line summary (0 = off)

#ifdef __cplusplus
}
#endif
