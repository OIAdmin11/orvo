// audio_p4.c -- ES8311 microphone + speaker for the Wyoming satellite.
// Codec setup follows the verified p4-audio test (Waveshare 12_I2SCodec pins),
// but reuses the BSP's I2C bus (the display BSP already owns SDA7/SCL8 for the backlight/touch).
#include "audio_p4.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "es8311_codec.h"
#include "bsp/esp32_p4_platform.h"

static const char *TAG = "audio";

#define I2S_PORT I2S_NUM_0
#define I2S_MCLK_IO GPIO_NUM_13
#define I2S_BCLK_IO GPIO_NUM_12
#define I2S_WS_IO GPIO_NUM_10
#define I2S_DOUT_IO GPIO_NUM_9    // P4 -> codec DSDIN
#define I2S_DIN_IO GPIO_NUM_11    // codec ASDOUT -> P4
#define PA_ENABLE_IO GPIO_NUM_53  // NS4150B enable, active high
#define RATE 16000
#define MCLK_MULTIPLE 256
#define MAX_FRAMES 1024

static i2s_chan_handle_t s_tx, s_rx;
static esp_codec_dev_handle_t s_codec;
static int16_t *s_rx_st, *s_tx_st;     // stereo scratch
static int s_volume;
// One speaker, two users: the voice satellite (replies, wake blip) and Orvo's UI chimes.
// begin() takes the speaker, end() gives it back; chimes only play when it's free.
static SemaphoreHandle_t s_spk_sem;
static volatile TaskHandle_t s_spk_owner;
// Music (fw 1.4) is a third, lowest-priority user: it only takes a free speaker and lets go as
// soon as Orvo's voice asks for it (s_spk_want), so a reply never waits behind a song.
static volatile bool s_spk_want, s_music_has;
static SemaphoreHandle_t s_music_mu;     // serialises the music writer against its release
static int16_t *s_mx_st;                 // music stereo scratch
void audio_music_release(void);

esp_err_t audio_init(int volume_percent, float mic_gain_db)
{
    s_volume = volume_percent;
    if (!s_spk_sem) { s_spk_sem = xSemaphoreCreateBinary(); xSemaphoreGive(s_spk_sem); }
    if (!s_music_mu) s_music_mu = xSemaphoreCreateMutex();
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (!bus) {
        ESP_RETURN_ON_ERROR(bsp_i2c_init(), TAG, "BSP I2C init failed");
        bus = bsp_i2c_get_handle();
    }
    if (i2c_master_probe(bus, 0x18, 100) != ESP_OK) ESP_LOGW(TAG, "ES8311 did not ACK at 0x18 -- check the board");

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_PORT, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, &s_tx, &s_rx), TAG, "I2S channels");
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_MCLK_IO, .bclk = I2S_BCLK_IO, .ws = I2S_WS_IO, .dout = I2S_DOUT_IO, .din = I2S_DIN_IO},
    };
    std_cfg.clk_cfg.mclk_multiple = MCLK_MULTIPLE;
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_tx, &std_cfg), TAG, "I2S TX");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_rx, &std_cfg), TAG, "I2S RX");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_tx), TAG, "I2S TX enable");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_rx), TAG, "I2S RX enable");

    audio_codec_i2s_cfg_t i2s_cfg = {.port = I2S_PORT, .tx_handle = s_tx, .rx_handle = s_rx};
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);
    audio_codec_i2c_cfg_t i2c_cfg = {.port = BSP_I2C_NUM, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = bus};
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    ESP_RETURN_ON_FALSE(data_if && ctrl_if && gpio_if, ESP_FAIL, TAG, "codec interfaces");
    // WORK_MODE_BOTH (ADC + DAC). Don't copy the BSP speaker init (Waveshare issue #15: silent speaker).
    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .pa_pin = PA_ENABLE_IO,
        .pa_reverted = false,
        .master_mode = false,
        .use_mclk = true,
        .digital_mic = false,
        .hw_gain = {.pa_voltage = 5.0, .codec_dac_voltage = 3.3},
        .no_dac_ref = true,
        .mclk_div = MCLK_MULTIPLE,
    };
    const audio_codec_if_t *codec_if = es8311_codec_new(&es_cfg);
    ESP_RETURN_ON_FALSE(codec_if, ESP_FAIL, TAG, "es8311_codec_new");
    esp_codec_dev_cfg_t dev_cfg = {.dev_type = ESP_CODEC_DEV_TYPE_IN_OUT, .codec_if = codec_if, .data_if = data_if};
    s_codec = esp_codec_dev_new(&dev_cfg);
    ESP_RETURN_ON_FALSE(s_codec, ESP_FAIL, TAG, "esp_codec_dev_new");
    esp_codec_dev_sample_info_t fs = {.bits_per_sample = 16, .channel = 2, .sample_rate = RATE, .mclk_multiple = MCLK_MULTIPLE};
    ESP_RETURN_ON_ERROR(esp_codec_dev_open(s_codec, &fs), TAG, "codec open");
    esp_codec_dev_set_out_vol(s_codec, volume_percent);
    esp_codec_dev_set_in_gain(s_codec, mic_gain_db);
    esp_codec_dev_set_out_mute(s_codec, true);          // unmuted only while Orvo talks

    s_rx_st = heap_caps_malloc(MAX_FRAMES * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    s_tx_st = heap_caps_malloc(MAX_FRAMES * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    s_mx_st = heap_caps_malloc(MAX_FRAMES * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    ESP_RETURN_ON_FALSE(s_rx_st && s_tx_st && s_mx_st, ESP_ERR_NO_MEM, TAG, "audio buffers");
    ESP_LOGI(TAG, "ES8311 ready: 16 kHz full duplex, volume %d%%, mic gain %.0f dB", volume_percent, mic_gain_db);
    return ESP_OK;
}

int audio_mic_read(int16_t *mono, int n, void *ctx)
{
    (void)ctx;
    int done = 0;
    while (done < n) {
        int k = n - done > MAX_FRAMES ? MAX_FRAMES : n - done;
        if (esp_codec_dev_read(s_codec, s_rx_st, k * 4) != ESP_CODEC_DEV_OK) return done;
        for (int i = 0; i < k; i++) mono[done + i] = s_rx_st[2 * i];   // ES8311 ADC -> left slot
        done += k;
    }
    return done;
}

int audio_spk_write(const int16_t *mono, int n, void *ctx)
{
    (void)ctx;
    int done = 0;
    while (done < n) {
        int k = n - done > MAX_FRAMES ? MAX_FRAMES : n - done;
        for (int i = 0; i < k; i++) s_tx_st[2 * i] = s_tx_st[2 * i + 1] = mono[done + i];
        if (esp_codec_dev_write(s_codec, s_tx_st, k * 4) != ESP_CODEC_DEV_OK) return done;
        done += k;
    }
    return done;
}

static bool spk_take(TickType_t wait)
{
    TaskHandle_t me = xTaskGetCurrentTaskHandle();
    if (s_spk_owner == me) return true;
    if (!s_spk_sem || xSemaphoreTake(s_spk_sem, wait) != pdTRUE) return false;
    s_spk_owner = me;
    return true;
}

static void spk_give(void)
{
    if (s_spk_owner != xTaskGetCurrentTaskHandle()) return;
    s_spk_owner = NULL;
    xSemaphoreGive(s_spk_sem);
}

void audio_spk_begin(void *ctx)
{
    (void)ctx;
    s_spk_want = true;                      // music: let go now
    if (s_music_has && s_spk_owner != xTaskGetCurrentTaskHandle()) audio_music_release();
    spk_take(pdMS_TO_TICKS(2000));          // a chime is at most ~0.4 s, music lets go within ~40 ms
    s_spk_want = false;
    esp_codec_dev_set_out_mute(s_codec, false);
}

void audio_spk_end(void *ctx)
{
    (void)ctx;
    // push ~60 ms of silence so the DMA tail isn't cut, then mute (no idle hiss)
    memset(s_tx_st, 0, MAX_FRAMES * 4);
    esp_codec_dev_write(s_codec, s_tx_st, MAX_FRAMES * 4);
    esp_codec_dev_set_out_mute(s_codec, true);
    spk_give();
}

bool audio_play_chime(const int16_t *pcm, int n)
{
    if (!s_codec || !spk_take(0)) return false;     // Orvo is talking: skip the chime
    esp_codec_dev_set_out_mute(s_codec, false);
    audio_spk_write(pcm, n, NULL);
    audio_spk_end(NULL);
    return true;
}

/* ---------------------------------------------------------------- music (lowest priority) */
bool audio_music_acquire(void)
{
    if (!s_codec || !s_spk_sem) return false;
    if (s_music_has) return true;
    if (s_spk_want || xSemaphoreTake(s_spk_sem, 0) != pdTRUE) return false;
    s_spk_owner = NULL;                     // not a task: the music writer and its idle release share it
    s_music_has = true;
    esp_codec_dev_set_out_mute(s_codec, false);
    return true;
}

void audio_music_release(void)
{
    if (!s_music_has) return;
    xSemaphoreTake(s_music_mu, portMAX_DELAY);
    if (s_music_has) {
        memset(s_mx_st, 0, MAX_FRAMES * 4);
        esp_codec_dev_write(s_codec, s_mx_st, 256 * 4);     // 16 ms of silence: no click
        esp_codec_dev_set_out_mute(s_codec, true);
        s_music_has = false;
        xSemaphoreGive(s_spk_sem);
    }
    xSemaphoreGive(s_music_mu);
}

bool audio_music_wanted(void) { return s_spk_want; }

int audio_music_write(const int16_t *mono, int n)
{
    if (!s_music_has) return 0;
    xSemaphoreTake(s_music_mu, portMAX_DELAY);
    int done = 0;
    while (s_music_has && done < n && !s_spk_want) {
        int k = n - done > MAX_FRAMES ? MAX_FRAMES : n - done;
        for (int i = 0; i < k; i++) s_mx_st[2 * i] = s_mx_st[2 * i + 1] = mono[done + i];
        if (esp_codec_dev_write(s_codec, s_mx_st, k * 4) != ESP_CODEC_DEV_OK) break;
        done += k;
    }
    xSemaphoreGive(s_music_mu);
    return done;
}

int audio_out_latency_ms(void)
{
    // default I2S DMA: 6 descriptors x 240 frames at 16 kHz = 90 ms queued after a write returns
    return 90;
}
