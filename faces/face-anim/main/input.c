// input.c -- 'q' on the USB-UART console and the BOOT button (GPIO35) -> events.
#include <stdio.h>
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

static void post(input_kind_t k, int arg, const char *src)
{
    input_event_t e = {.kind = k, .arg = arg, .source = src};
    xQueueSend(s_q, &e, 0);
}

static void console_task(void *arg)
{
    uint8_t buf[16];
    for (;;) {
        int n = uart_read_bytes(UART_NUM_0, buf, sizeof(buf), pdMS_TO_TICKS(20));
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == 'q' || c == 'Q') post(INPUT_NEXT, 0, "console 'q'");
            else if (c >= '1' && c <= '6') post(INPUT_JUMP, c - '1', "console");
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
    xTaskCreate(console_task, "console_in", 3072, NULL, 5, NULL);

    gpio_config_t io = {
        .pin_bit_mask = 1ULL << boot_gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    xTaskCreate(boot_task, "boot_btn", 2048, NULL, 5, NULL);
    ESP_LOGI(TAG, "keys: q=next  1-6=jump  p=pause/resume random  r=random now  h=help;  BOOT (GPIO%d)=next", boot_gpio);
    return s_q;
}
