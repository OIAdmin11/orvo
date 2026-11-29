// diag.c -- see diag.h.
#include "diag.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"

static const char *TAG = "diag";

const char *diag_reset_reason(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "reset pin";
    case ESP_RST_SW: return "restart (software)";
    case ESP_RST_PANIC: return "panic (crash)";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_BROWNOUT: return "brownout (power dip)";
    case ESP_RST_SDIO: return "SDIO";
    case ESP_RST_USB: return "USB";
    case ESP_RST_JTAG: return "JTAG";
    case ESP_RST_EFUSE: return "eFuse";
    case ESP_RST_PWR_GLITCH: return "power glitch";
    case ESP_RST_CPU_LOCKUP: return "CPU lockup";
    default: return "unknown";
    }
}

bool diag_reset_was_crash(void)
{
    esp_reset_reason_t r = esp_reset_reason();
    return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT ||
           r == ESP_RST_BROWNOUT || r == ESP_RST_PWR_GLITCH || r == ESP_RST_CPU_LOCKUP;
}

void diag_boot_log(void)
{
    if (diag_reset_was_crash()) ESP_LOGW(TAG, "last restart: %s", diag_reset_reason());
    else ESP_LOGI(TAG, "last restart: %s", diag_reset_reason());
}

typedef struct { char name[configMAX_TASK_NAME_LEN]; unsigned free_b; int core, prio; } task_row_t;

// snapshot of every task (heap: called from the console / web server, never per frame)
static int task_rows(task_row_t **out)
{
    *out = NULL;
#if CONFIG_FREERTOS_USE_TRACE_FACILITY
    UBaseType_t n = uxTaskGetNumberOfTasks() + 4;
    TaskStatus_t *st = calloc(n, sizeof(*st));
    task_row_t *rows = calloc(n, sizeof(*rows));
    if (!st || !rows) { free(st); free(rows); return 0; }
    n = uxTaskGetSystemState(st, n, NULL);
    for (UBaseType_t i = 0; i < n; i++) {
        snprintf(rows[i].name, sizeof(rows[i].name), "%s", st[i].pcTaskName);
        rows[i].free_b = (unsigned)st[i].usStackHighWaterMark * sizeof(StackType_t);
        BaseType_t c = xTaskGetCoreID(st[i].xHandle);
        rows[i].core = c == tskNO_AFFINITY ? -1 : (int)c;
        rows[i].prio = (int)st[i].uxCurrentPriority;
    }
    free(st);
    *out = rows;
    return (int)n;
#else
    return 0;
#endif
}

static int by_free(const void *a, const void *b)
{
    return (int)((const task_row_t *)a)->free_b - (int)((const task_row_t *)b)->free_b;
}

void diag_print(void)
{
    printf("last restart: %s, uptime %llds\n", diag_reset_reason(), (long long)(esp_log_timestamp() / 1000));
    printf("internal RAM free %u (min %u, largest %u), PSRAM free %u (min %u)\n",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
           (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
    task_row_t *r;
    int n = task_rows(&r);
    qsort(r, n, sizeof(*r), by_free);
    printf("%-16s %10s %5s %5s\n", "task", "stack free", "core", "prio");
    for (int i = 0; i < n; i++) printf("%-16s %10u %5d %5d\n", r[i].name, r[i].free_b, r[i].core, r[i].prio);
    free(r);
}

cJSON *diag_json(void)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "reset_reason", diag_reset_reason());
    cJSON *h = cJSON_AddObjectToObject(j, "heap");
    cJSON_AddNumberToObject(h, "internal_free", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(h, "internal_min", heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(h, "internal_largest", heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(h, "psram_free", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(h, "psram_min", heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
    cJSON *a = cJSON_AddArrayToObject(j, "tasks");
    task_row_t *r;
    int n = task_rows(&r);
    qsort(r, n, sizeof(*r), by_free);
    for (int i = 0; i < n; i++) {
        cJSON *t = cJSON_CreateObject();
        cJSON_AddStringToObject(t, "name", r[i].name);
        cJSON_AddNumberToObject(t, "stack_free", r[i].free_b);
        cJSON_AddNumberToObject(t, "core", r[i].core);
        cJSON_AddNumberToObject(t, "prio", r[i].prio);
        cJSON_AddItemToArray(a, t);
    }
    free(r);
    return j;
}

static void diag_task(void *arg)
{
    const TickType_t period = pdMS_TO_TICKS((int)(intptr_t)arg * 1000);
    for (;;) {
        vTaskDelay(period);
        task_row_t *r;
        int n = task_rows(&r);
        qsort(r, n, sizeof(*r), by_free);
        char worst[160] = "";
        for (int i = 0, o = 0; i < n && i < 4; i++)
            o += snprintf(worst + o, sizeof(worst) - o, "%s%s %u", i ? ", " : "", r[i].name, r[i].free_b);
        free(r);
        ESP_LOGI(TAG, "RAM free %u (min %u), PSRAM free %u; least stack left: %s",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), worst);
    }
}

void diag_start(int period_s)
{
    if (period_s > 0) xTaskCreatePinnedToCore(diag_task, "diag", 4096, (void *)(intptr_t)period_s, 1, NULL, 0);
}
