// audio_p4.c -- microphone + speaker for the Wyoming satellite.
// Board: ESP32-P4-WIFI6-Touch-LCD-4.3. Speaker: ES8311 DAC -> NS4150B. Microphones: ES7210 ADC
// (two onboard mics). Both codecs share one full-duplex I2S port (same GPIOs as the dev kit) and
// the BSP's I2C bus (SDA7/SCL8, also used by the GT911 touch).
// The dev-kit build used the ES8311 for both directions; on this board the ES8311 is DAC-only.
#include "audio_p4.h"
#include <stdio.h>
#include "audio_dsp.h"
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
#include "es7210_adc.h"
#include "bsp/esp-bsp.h"
#include "board.h"

static const char *TAG = "audio";

#define I2S_PORT I2S_NUM_0
#define I2S_MCLK_IO ORVO_I2S_MCLK
#define I2S_BCLK_IO ORVO_I2S_BCLK
#define I2S_WS_IO ORVO_I2S_WS
#define I2S_DOUT_IO ORVO_I2S_DOUT   // P4 -> ES8311 DSDIN
#define I2S_DIN_IO ORVO_I2S_DIN     // ES7210 SDOUT -> P4
#define PA_ENABLE_IO ORVO_PA_ENABLE // NS4150B enable, active high
#define RATE 24000          // I2S / speaker. Mic is decimated to 16 kHz for HA.
#define MCLK_MULTIPLE 256
#define MAX_FRAMES 1536     // 64 ms at 24 kHz; 1024 samples at 16 kHz need 1536 input frames
#if CONFIG_ORVO_MIC_CHANNEL_LEFT
#define MIC_WHICH 1
#define MIC_NAME "MIC1 only"
#elif CONFIG_ORVO_MIC_CHANNEL_RIGHT
#define MIC_WHICH 2
#define MIC_NAME "MIC2 only"
#else
#define MIC_WHICH 0
#define MIC_NAME "MIC1+MIC2 averaged"
#endif

static i2s_chan_handle_t s_tx, s_rx;
static esp_codec_dev_handle_t s_codec;     // speaker (ES8311, OUT)
static esp_codec_dev_handle_t s_mic;       // microphones (ES7210, IN)
static int16_t *s_rx_st, *s_tx_st;     // stereo scratch
static int s_volume;
static volatile bool s_quiet;           // quiet mode (Settings > Sound, the face's speaker button)
static float s_mic_pga_db;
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
    if (i2c_master_probe(bus, ORVO_ES8311_ADDR_7BIT, 100) != ESP_OK) ESP_LOGW(TAG, "ES8311 did not ACK at 0x%02x -- check the board", ORVO_ES8311_ADDR_7BIT);
    if (i2c_master_probe(bus, ORVO_ES7210_ADDR_7BIT, 100) != ESP_OK) ESP_LOGW(TAG, "ES7210 did not ACK at 0x%02x -- check the board", ORVO_ES7210_ADDR_7BIT);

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
    // ES8311: DAC only (the mics are on the ES7210). Settings otherwise as the verified dev-kit setup.
    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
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
    esp_codec_dev_cfg_t dev_cfg = {.dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = codec_if, .data_if = data_if};
    s_codec = esp_codec_dev_new(&dev_cfg);
    ESP_RETURN_ON_FALSE(s_codec, ESP_FAIL, TAG, "esp_codec_dev_new (ES8311)");

    // ES7210: MIC1 + MIC2, I2S slave on the shared clocks, plain I2S (MIC1 left, MIC2 right).
    audio_codec_i2c_cfg_t mic_i2c_cfg = {.port = BSP_I2C_NUM, .addr = ES7210_CODEC_DEFAULT_ADDR, .bus_handle = bus};
    const audio_codec_ctrl_if_t *mic_ctrl_if = audio_codec_new_i2c_ctrl(&mic_i2c_cfg);
    ESP_RETURN_ON_FALSE(mic_ctrl_if, ESP_FAIL, TAG, "ES7210 ctrl interface");
    es7210_codec_cfg_t mic_cfg = {
        .ctrl_if = mic_ctrl_if,
        .master_mode = false,
        .mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2,
        .mclk_src = ES7210_MCLK_FROM_PAD,
        .mclk_div = MCLK_MULTIPLE,
    };
    const audio_codec_if_t *mic_if = es7210_codec_new(&mic_cfg);
    ESP_RETURN_ON_FALSE(mic_if, ESP_FAIL, TAG, "es7210_codec_new");
    esp_codec_dev_cfg_t mic_dev_cfg = {.dev_type = ESP_CODEC_DEV_TYPE_IN, .codec_if = mic_if, .data_if = data_if};
    s_mic = esp_codec_dev_new(&mic_dev_cfg);
    ESP_RETURN_ON_FALSE(s_mic, ESP_FAIL, TAG, "esp_codec_dev_new (ES7210)");

    esp_codec_dev_sample_info_t fs = {.bits_per_sample = 16, .channel = 2, .channel_mask = 0x03,
                                      .sample_rate = RATE, .mclk_multiple = MCLK_MULTIPLE};
    ESP_RETURN_ON_ERROR(esp_codec_dev_open(s_codec, &fs), TAG, "ES8311 open");
    ESP_RETURN_ON_ERROR(esp_codec_dev_open(s_mic, &fs), TAG, "ES7210 open");
    esp_codec_dev_vol_map_t pts[ADSP_VOL_POINTS];
    memcpy(pts, adsp_vol_curve, sizeof(pts));
    esp_codec_dev_vol_curve_t curve = {.vol_map = pts, .count = ADSP_VOL_POINTS};
    esp_codec_dev_set_vol_curve(s_codec, &curve);       // 100 % = full ES8311 output (no cap)
    esp_codec_dev_set_out_vol(s_codec, volume_percent);
    s_mic_pga_db = mic_gain_db;
    esp_codec_dev_set_in_gain(s_mic, mic_gain_db);      // ES7210 PGA: 0..37.5 dB
    adsp_set_mic_gain_db(CONFIG_ORVO_MIC_DIGITAL_GAIN_DB);
    esp_codec_dev_set_out_mute(s_codec, true);          // unmuted only while Orvo talks

    s_rx_st = heap_caps_malloc(MAX_FRAMES * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    s_tx_st = heap_caps_malloc(MAX_FRAMES * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    s_mx_st = heap_caps_malloc(MAX_FRAMES * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    ESP_RETURN_ON_FALSE(s_rx_st && s_tx_st && s_mx_st, ESP_ERR_NO_MEM, TAG, "audio buffers");
    adsp_spk_init(RATE);
    adsp_mic_24to16_reset();
    ESP_LOGI(TAG, "ES8311 + ES7210 ready: 24 kHz I2S (mic decimated to 16 kHz), volume %d%%, mic gain %.0f dB + %d dB digital",
             volume_percent, mic_gain_db, CONFIG_ORVO_MIC_DIGITAL_GAIN_DB);
    return ESP_OK;
}

int audio_mic_read(int16_t *mono, int n, void *ctx)
{
    (void)ctx;
    // I2S is 24 kHz; HA / the wake word want 16 kHz (3:2). Read 3 input frames
    // for every 2 output samples, mix to mono, then decimate. A static 24 kHz
    // mix buffer keeps the 6 KB mic-thread stack small.
    static int16_t mix24[MAX_FRAMES];
    int done = 0;
    while (done < n) {
        int want = n - done;
        if (want > (MAX_FRAMES * 2) / 3) want = (MAX_FRAMES * 2) / 3;
        int need = (want * 3 + 1) / 2;          // enough 24 kHz frames to fill want
        if (need < 3) need = 3;
        if (need > MAX_FRAMES) need = MAX_FRAMES;
        if (esp_codec_dev_read(s_mic, s_rx_st, need * 4) != ESP_CODEC_DEV_OK) return done;
        adsp_mic_mix(s_rx_st, mix24, need, MIC_WHICH);
        int got = adsp_mic_24to16(mix24, need, mono + done, n - done);
        if (got <= 0) break;
        done += got;
    }
    return done;
}

int audio_spk_write(const int16_t *mono, int n, void *ctx)
{
    (void)ctx;
    int done = 0;
    while (done < n) {
        int k = n - done > MAX_FRAMES ? MAX_FRAMES : n - done;
        if (s_quiet) memset(s_tx_st, 0, k * 4);                 // quiet mode: silence (nothing metered either)
        else {
            // EQ + limiter into the left channel first, then duplicate to stereo
            adsp_spk_process(mono + done, s_tx_st, k);
            for (int i = k - 1; i >= 0; i--) s_tx_st[2 * i] = s_tx_st[2 * i + 1] = s_tx_st[i];
        }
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
    adsp_spk_reset();
    esp_codec_dev_set_out_mute(s_codec, s_quiet);       // quiet mode: amp stays off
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
    if (!s_codec || s_quiet || !spk_take(0)) return false;   // quiet mode / Orvo is talking: skip the chime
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
        if (s_quiet) memset(s_mx_st, 0, k * 4);
        else for (int i = 0; i < k; i++) s_mx_st[2 * i] = s_mx_st[2 * i + 1] = mono[done + i];
        if (esp_codec_dev_write(s_codec, s_mx_st, k * 4) != ESP_CODEC_DEV_OK) break;
        done += k;
    }
    xSemaphoreGive(s_music_mu);
    return done;
}

int audio_out_latency_ms(void)
{
    // default I2S DMA: 6 descriptors x 240 frames at 24 kHz = 60 ms queued after a write returns
    return 60;
}

// Settings > Sound: speaker volume for Orvo's voice, timers and chimes (any task)
void audio_set_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    s_volume = percent;
    if (s_codec) esp_codec_dev_set_out_vol(s_codec, percent);
}

int audio_get_volume(void) { return s_volume; }

void audio_set_quiet(bool on)
{
    if (s_quiet == on) return;
    s_quiet = on;
    if (on && s_codec) esp_codec_dev_set_out_mute(s_codec, true);   // mid-reply: silence now
}

// console `:audio`: the gain chain as configured, then what the meters saw since the last call
void audio_print_levels(void)
{
    printf("audio: speaker volume %d%% = %.1f dB below full ES8311 output (%s); "
           "mic ES7210 PGA %.1f dB + %d dB digital, %s, soft limiter above -3 dBFS\n",
           s_volume, -adsp_vol_db(s_volume), s_quiet ? "QUIET MODE: PA off, silence" : "PA on while playing",
           s_mic_pga_db, CONFIG_ORVO_MIC_DIGITAL_GAIN_DB, MIC_NAME);
    adsp_print_levels();
}
