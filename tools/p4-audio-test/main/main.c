/*
 * p4_audio — record a few seconds from the onboard mic, then play it back.
 *
 * Board: Waveshare ESP32-P4-Module-DEV-KIT
 *        (ESP32-P4NRW32X + ESP32-C6, ES8311 codec, onboard mic, NS4150B amp)
 *
 * Pin map is taken from Waveshare's schematic and official examples.
 * See README.md for source URLs.
 *
 * Flow:
 *   1. Init I2C, I2S, and the ES8311 (plus the speaker amp on GPIO53).
 *   2. Wait for a press of the BOOT button (GPIO35, active low).
 *      The first cycle also starts on its own after a few seconds so the
 *      test still runs if the button is awkward to use.
 *   3. Beep briefly, record ~3 s at 16 kHz 16-bit into PSRAM, play it back
 *      at about 70% volume. Steps are logged on the USB-UART console.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"

#include "esp_check.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "es8311_codec.h"

static const char *TAG = "p4_audio";

/* -------------------------------------------------------------------------- */
/* Board pins — Waveshare ESP32-P4-Module-DEV-KIT                             */
/*                                                                            */
/* Official sources (also listed in the README):                              */
/*  - Schematic:                                                              */
/*    https://files.waveshare.com/wiki/ESP32-P4-Module-DEV-KIT/ESP32-P4-Module-DEV-KIT.pdf */
/*  - 12_I2SCodec example_config.h (ESP32P4 branch of the #if):               */
/*    https://github.com/waveshareteam/ESP32-P4-Platform/blob/main/examples/esp-idf/12_I2SCodec/main/example_config.h */
/*  - BSP header waveshare/esp32_p4_platform:                                 */
/*    https://github.com/waveshareteam/Waveshare-ESP32-components/blob/master/bsp/esp32_p4_platform/include/bsp/esp32_p4_platform.h */
/* -------------------------------------------------------------------------- */

/* I2C0 to the ES8311 (shared with the DSI touch controller and camera SCCB). */
#define I2C_PORT            I2C_NUM_0
#define I2C_SDA_IO          GPIO_NUM_7      /* ESP_I2C_SDA */
#define I2C_SCL_IO          GPIO_NUM_8      /* ESP_I2C_SCL */
#define I2C_FREQ_HZ         100000

/*
 * ES8311 7-bit address is 0x18 when CE is pulled low (datasheet).
 * esp_codec_dev uses the 8-bit form: ES8311_CODEC_DEFAULT_ADDR (0x30).
 */
#define ES8311_I2C_ADDR     ES8311_CODEC_DEFAULT_ADDR

/* I2S0 to the ES8311. DOUT is P4 -> codec DSDIN; DIN is codec ASDOUT -> P4. */
#define I2S_PORT            I2S_NUM_0
#define I2S_MCLK_IO         GPIO_NUM_13
#define I2S_BCLK_IO         GPIO_NUM_12
#define I2S_WS_IO           GPIO_NUM_10
#define I2S_DOUT_IO         GPIO_NUM_9      /* I2S_DSDIN on the schematic */
#define I2S_DIN_IO          GPIO_NUM_11     /* I2S_ASDOUT on the schematic */

/* NS4150B amplifier enable. Active high, via R52 (0 ohm) as PA_CTRL. */
#define PA_ENABLE_IO        GPIO_NUM_53

/*
 * BOOT is Key2 on the silkscreen. The schematic nets it to GPIO35, and the
 * CH343P auto-download circuit also drives this pin during flashing.
 * GPIO35 is also RMII TXD1 (R45, 0 ohm) to the Ethernet PHY. This program
 * does not start Ethernet, so the BOOT button can be used as a user key.
 */
#define BOOT_BTN_IO         GPIO_NUM_35
#define BOOT_BTN_ACTIVE_LEVEL  0

/* Audio format. The mic and amp are mono; I2S is run in stereo (Philips)
 * to match Waveshare's official 12_I2SCodec example. The same sample is
 * written to both slots. */
#define SAMPLE_RATE_HZ      16000
#define BITS_PER_SAMPLE     16
#define I2S_CHANNELS        2
#define MCLK_MULTIPLE       256
#define RECORD_SECONDS      3
#define PLAYBACK_VOLUME     70          /* 0–100, ~70% as requested */
#define MIC_GAIN_DB         24.0f       /* same default as Waveshare's BSP echo path */
#define BEEP_FREQ_HZ        1000
#define BEEP_MS             200
#define BEEP_AMPLITUDE      8000        /* quiet-ish 16-bit amplitude */

#define RECORD_BYTES        (SAMPLE_RATE_HZ * (BITS_PER_SAMPLE / 8) * I2S_CHANNELS * RECORD_SECONDS)

static i2c_master_bus_handle_t s_i2c_bus;
static i2s_chan_handle_t s_i2s_tx;
static i2s_chan_handle_t s_i2s_rx;
static esp_codec_dev_handle_t s_codec;

static esp_err_t init_i2c(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_PORT,
        .sda_io_num = I2C_SDA_IO,
        .scl_io_num = I2C_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags = {
            .enable_internal_pullup = true,
        },
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &s_i2c_bus), TAG, "I2C bus init failed");

    /* 0x18 is the 7-bit address the host sees on the wire. */
    esp_err_t probe = i2c_master_probe(s_i2c_bus, 0x18, 100);
    if (probe == ESP_OK) {
        ESP_LOGI(TAG, "ES8311 acknowledged at I2C 0x18");
    } else {
        ESP_LOGW(TAG, "No ACK at I2C 0x18 (%s). Continuing anyway — check the codec wiring if audio fails.",
                 esp_err_to_name(probe));
    }
    return ESP_OK;
}

static esp_err_t init_i2s(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_PORT, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, &s_i2s_tx, &s_i2s_rx), TAG, "I2S channel alloc failed");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE_HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_MCLK_IO,
            .bclk = I2S_BCLK_IO,
            .ws = I2S_WS_IO,
            .dout = I2S_DOUT_IO,
            .din = I2S_DIN_IO,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    std_cfg.clk_cfg.mclk_multiple = MCLK_MULTIPLE;

    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_i2s_tx, &std_cfg), TAG, "I2S TX init failed");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_i2s_rx, &std_cfg), TAG, "I2S RX init failed");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_i2s_tx), TAG, "I2S TX enable failed");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_i2s_rx), TAG, "I2S RX enable failed");
    return ESP_OK;
}

static esp_err_t init_codec(void)
{
    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = I2S_PORT,
        .tx_handle = s_i2s_tx,
        .rx_handle = s_i2s_rx,
    };
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);
    ESP_RETURN_ON_FALSE(data_if, ESP_FAIL, TAG, "I2S data interface failed");

    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = I2C_PORT,
        .addr = ES8311_I2C_ADDR,
        .bus_handle = s_i2c_bus,
    };
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    ESP_RETURN_ON_FALSE(ctrl_if, ESP_FAIL, TAG, "ES8311 I2C control interface failed");

    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    ESP_RETURN_ON_FALSE(gpio_if, ESP_FAIL, TAG, "codec GPIO interface failed");

    /* Use WORK_MODE_BOTH (ADC+DAC). Do not copy the BSP's speaker init, which
     * mistakenly passed ESP_CODEC_DEV_TYPE_OUT as codec_mode and produced
     * silence: https://github.com/waveshareteam/ESP32-P4-Platform/issues/15 */
    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .pa_pin = PA_ENABLE_IO,
        .pa_reverted = false,
        .master_mode = false,       /* ES8311 is the I2S slave; the P4 is master */
        .use_mclk = true,
        .digital_mic = false,       /* onboard mic is analog, into MIC1P/MIC1N */
        .invert_mclk = false,
        .invert_sclk = false,
        .hw_gain = {
            .pa_voltage = 5.0,
            .codec_dac_voltage = 3.3,
        },
        .no_dac_ref = true,
        .mclk_div = MCLK_MULTIPLE,
    };
    const audio_codec_if_t *codec_if = es8311_codec_new(&es_cfg);
    ESP_RETURN_ON_FALSE(codec_if, ESP_FAIL, TAG, "es8311_codec_new failed");

    esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN_OUT,
        .codec_if = codec_if,
        .data_if = data_if,
    };
    s_codec = esp_codec_dev_new(&dev_cfg);
    ESP_RETURN_ON_FALSE(s_codec, ESP_FAIL, TAG, "esp_codec_dev_new failed");

    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = BITS_PER_SAMPLE,
        .channel = I2S_CHANNELS,
        .sample_rate = SAMPLE_RATE_HZ,
        .mclk_multiple = MCLK_MULTIPLE,
    };
    ESP_RETURN_ON_ERROR(esp_codec_dev_open(s_codec, &fs), TAG, "esp_codec_dev_open failed");
    ESP_RETURN_ON_ERROR(esp_codec_dev_set_out_vol(s_codec, PLAYBACK_VOLUME), TAG, "set volume failed");
    ESP_RETURN_ON_ERROR(esp_codec_dev_set_in_gain(s_codec, MIC_GAIN_DB), TAG, "set mic gain failed");
    ESP_RETURN_ON_ERROR(esp_codec_dev_set_out_mute(s_codec, false), TAG, "unmute failed");
    return ESP_OK;
}

static void init_boot_button(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << BOOT_BTN_IO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
}

static bool boot_button_is_pressed(void)
{
    return gpio_get_level(BOOT_BTN_IO) == BOOT_BTN_ACTIVE_LEVEL;
}

/* Wait until BOOT is pressed and released, or until timeout_ms elapses.
 * timeout_ms == portMAX_DELAY waits forever. Returns true if the button
 * was pressed, false on timeout. */
static bool wait_for_boot_or_timeout(TickType_t timeout_ticks)
{
    const TickType_t start = xTaskGetTickCount();
    bool pressed = false;

    while (true) {
        if (boot_button_is_pressed()) {
            vTaskDelay(pdMS_TO_TICKS(40));
            if (boot_button_is_pressed()) {
                pressed = true;
                while (boot_button_is_pressed()) {
                    vTaskDelay(pdMS_TO_TICKS(20));
                }
                vTaskDelay(pdMS_TO_TICKS(40));
                break;
            }
        }
        if (timeout_ticks != portMAX_DELAY) {
            if ((xTaskGetTickCount() - start) >= timeout_ticks) {
                break;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return pressed;
}

static void fill_beep(int16_t *buf, size_t samples_per_channel)
{
    const float step = 2.0f * (float)M_PI * (float)BEEP_FREQ_HZ / (float)SAMPLE_RATE_HZ;
    for (size_t i = 0; i < samples_per_channel; i++) {
        int16_t s = (int16_t)(sinf(step * (float)i) * (float)BEEP_AMPLITUDE);
        buf[2 * i] = s;
        buf[2 * i + 1] = s;
    }
}

static esp_err_t play_beep(void)
{
    const size_t frames = SAMPLE_RATE_HZ * BEEP_MS / 1000;
    const size_t bytes = frames * I2S_CHANNELS * (BITS_PER_SAMPLE / 8);
    int16_t *beep = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!beep) {
        beep = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    ESP_RETURN_ON_FALSE(beep, ESP_ERR_NO_MEM, TAG, "beep buffer alloc failed");

    fill_beep(beep, frames);
    ESP_LOGI(TAG, "Beep (%d ms, %d Hz)...", BEEP_MS, BEEP_FREQ_HZ);
    int ret = esp_codec_dev_write(s_codec, beep, (int)bytes);
    free(beep);
    if (ret != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "beep write failed: %d", ret);
        return ESP_FAIL;
    }
    /* Let the last DMA block drain before we start recording. */
    vTaskDelay(pdMS_TO_TICKS(BEEP_MS + 50));
    return ESP_OK;
}

static esp_err_t record_then_playback(int16_t *buf, size_t nbytes)
{
    memset(buf, 0, nbytes);

    ESP_LOGI(TAG, "Recording %d seconds at %d Hz, 16-bit, stereo I2S (%u bytes). Speak now.",
             RECORD_SECONDS, SAMPLE_RATE_HZ, (unsigned)nbytes);
    int ret = esp_codec_dev_read(s_codec, buf, (int)nbytes);
    if (ret != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "record failed: %d", ret);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Recording done.");

    /* A short gap so playback does not run into the end of the capture. */
    vTaskDelay(pdMS_TO_TICKS(200));

    ESP_LOGI(TAG, "Playing back at volume %d%%...", PLAYBACK_VOLUME);
    ret = esp_codec_dev_write(s_codec, buf, (int)nbytes);
    if (ret != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "playback failed: %d", ret);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Playback done.");
    return ESP_OK;
}

void app_main(void)
{
    ESP_LOGI(TAG, "ESP32-P4 desk-robot audio test starting");
    ESP_LOGI(TAG, "I2S  MCLK=%d BCLK=%d WS=%d DOUT=%d DIN=%d",
             I2S_MCLK_IO, I2S_BCLK_IO, I2S_WS_IO, I2S_DOUT_IO, I2S_DIN_IO);
    ESP_LOGI(TAG, "I2C  SDA=%d SCL=%d  ES8311 addr=0x%02x (8-bit) / 0x18 (7-bit)",
             I2C_SDA_IO, I2C_SCL_IO, ES8311_I2C_ADDR);
    ESP_LOGI(TAG, "PA enable GPIO%d (active high), BOOT button GPIO%d (active low)",
             PA_ENABLE_IO, BOOT_BTN_IO);

    init_boot_button();

    if (init_i2c() != ESP_OK || init_i2s() != ESP_OK || init_codec() != ESP_OK) {
        ESP_LOGE(TAG, "Audio init failed. Check the USB-UART log above, the speaker plug, and 5 V power.");
        return;
    }
    ESP_LOGI(TAG, "Codec ready. Plug the 8 ohm speaker into the MX1.25 SPK connector.");

    int16_t *rec = heap_caps_malloc(RECORD_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!rec) {
        ESP_LOGE(TAG, "Could not allocate %u bytes in PSRAM for the recording", (unsigned)RECORD_BYTES);
        return;
    }
    ESP_LOGI(TAG, "Allocated %u byte record buffer in PSRAM", (unsigned)RECORD_BYTES);

    bool first = true;
    while (true) {
        if (first) {
            ESP_LOGI(TAG, "Press BOOT to start, or wait 8 seconds for the first cycle to start on its own.");
            (void)wait_for_boot_or_timeout(pdMS_TO_TICKS(8000));
            first = false;
        } else {
            ESP_LOGI(TAG, "Press BOOT to record and play again.");
            (void)wait_for_boot_or_timeout(portMAX_DELAY);
        }

        if (play_beep() != ESP_OK) {
            ESP_LOGE(TAG, "Beep failed. If you heard nothing, check the SPK plug and PA_CTRL (GPIO53).");
        }
        if (record_then_playback(rec, RECORD_BYTES) != ESP_OK) {
            ESP_LOGE(TAG, "Record/playback cycle failed.");
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
}
