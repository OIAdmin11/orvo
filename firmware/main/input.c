// input.c -- 'q' on the USB-UART console and the BOOT button (GPIO35) -> events.
// Lines starting with ':' are commands (e.g. ":wifi MySSID MyPassword"), handed to the
// registered line handler on Enter.
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_log.h"
#include "input.h"

static const char *TAG = "input";
static QueueHandle_t s_q;
static int s_boot_gpio;
static input_line_fn s_line_fn;

void input_set_line_handler(input_line_fn fn) { s_line_fn = fn; }

static void post(input_kind_t k, int arg, const char *src)
{
    input_event_t e = {.kind = k, .arg = arg, .source = src};
    xQueueSend(s_q, &e, 0);
}

bool input_post(input_kind_t kind, int arg, float hold, const char *source)
{
    if (!s_q) return false;
    input_event_t e = {.kind = kind, .arg = arg, .hold = hold, .source = source};
    return xQueueSend(s_q, &e, pdMS_TO_TICKS(20)) == pdTRUE;
}

static void console_task(void *arg)
{
    uint8_t buf[16];
    char line[160];
    int ln = -1;                       // -1: single-key mode, >=0: collecting a ':' command
    for (;;) {
        int n = uart_read_bytes(UART_NUM_0, buf, sizeof(buf), pdMS_TO_TICKS(20));
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (ln >= 0) {
                if (c == '\r' || c == '\n') {
                    line[ln] = 0;
                    printf("\n");
                    if (s_line_fn) s_line_fn(line);
                    ln = -1;
                } else if ((c == 8 || c == 127) && ln > 0) {
                    ln--;
                    printf("\b \b");
                } else if (c >= 32 && ln < (int)sizeof(line) - 1) {
                    line[ln++] = c;
                    // don't echo the Wi-Fi password back onto the console log
                    printf("%c", (strncmp(line, "wifi ", 5) == 0 && strchr(line + 5, ' ')) ? '*' : c);
                }
                fflush(stdout);
                continue;
            }
            if (c == ':') { ln = 0; printf(":"); fflush(stdout); }
            else if (c == 'q' || c == 'Q') post(INPUT_NEXT, 0, "console 'q'");
            else if (c >= '1' && c <= '8') post(INPUT_JUMP, c - '1', "console");
            else if (c == 'p' || c == 'P') post(INPUT_PAUSE_TOGGLE, 0, "console");
            else if (c == 'r' || c == 'R') post(INPUT_RANDOM_NOW, 0, "console");
            else if (c == 'h' || c == 'H' || c == '?') post(INPUT_HELP, 0, "console");
        }
    }
}

static void boot_task(void *arg)
{
    // 10 ms polling, 3 identical samples (30 ms) to accept a change
    int stable = 1, last = 1, count = 0;
    for (;;) {
        int lvl = gpio_get_level(s_boot_gpio);
        if (lvl == last) {
            if (count < 3) count++;
        } else {
            count = 0;
            last = lvl;
        }
        if (count == 3 && lvl != stable) {
            stable = lvl;
            if (stable == 0) post(INPUT_NEXT, 0, "BOOT button");
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

QueueHandle_t input_start(int boot_gpio)
{
    s_q = xQueueCreate(16, sizeof(input_event_t));
    s_boot_gpio = boot_gpio;

    // Console: install the UART0 driver so reads are non-blocking and printf keeps working.
    fflush(stdout);
    if (!uart_is_driver_installed(UART_NUM_0)) {
        ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 512, 0, 0, NULL, 0));
    }
    uart_vfs_dev_use_driver(UART_NUM_0);
    xTaskCreate(console_task, "console_in", 5120, NULL, 5, NULL);   // :diag + printf need ~2.6 KB

    if (boot_gpio >= 0) {
        gpio_config_t io = {
            .pin_bit_mask = 1ULL << boot_gpio,
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&io));
        xTaskCreate(boot_task, "boot_btn", 2048, NULL, 5, NULL);
        ESP_LOGI(TAG, "keys: q=next  1-8=jump  p=pause/resume random  r=random now  h=help;  BOOT (GPIO%d)=next", boot_gpio);
    } else {
        ESP_LOGI(TAG, "keys: q=next  1-8=jump  p=pause/resume random  r=random now  h=help  (BOOT button disabled)");
    }
    return s_q;
}
