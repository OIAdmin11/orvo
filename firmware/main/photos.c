// photos.c -- photo storage (microSD or flash FAT) + hardware JPEG decode for the slideshow.
#include "photos.h"
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/jpeg_decode.h"
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#include "sdmmc_cmd.h"
#include "screen_ui.h"
#include "sdkconfig.h"

static const char *TAG = "photos";

#define MAX_PHOTOS SUI_SHOW_MAX
#define NAME_MAX_LEN 48
#define MAX_JPEG_BYTES (6 * 1024 * 1024)
#define MAX_DECODE_PIXELS (3072 * 2304)

static SemaphoreHandle_t s_mu;
static char (*s_names)[NAME_MAX_LEN];
static int s_count;
static volatile uint32_t s_version;
static const char *s_storage = "none";
static char s_dir[40];
static char s_root[16];
static jpeg_decoder_handle_t s_jpeg;
static sdmmc_card_t *s_card;

/* ---------------------------------------------------------------- mounting */
// ESP-Hosted (Wi-Fi via the C6) already owns the SDMMC host for slot 1; slot 0 is the TF card.
// The stock mount would fail on "host already initialised" and then de-initialise the host
// (killing Wi-Fi), so share it: init tolerates INVALID_STATE, deinit is a no-op.
static esp_err_t host_init_shared(void)
{
    esp_err_t e = sdmmc_host_init();
    return e == ESP_ERR_INVALID_STATE ? ESP_OK : e;
}
static esp_err_t host_deinit_noop(void) { return ESP_OK; }

static esp_err_t mount_sd(void)
{
#if CONFIG_ORVO_PHOTOS_SDCARD
    esp_vfs_fat_sdmmc_mount_config_t mc = {.format_if_mount_failed = false, .max_files = 4, .allocation_unit_size = 64 * 1024};
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
    host.init = host_init_shared;
    host.flags &= ~SDMMC_HOST_FLAG_DEINIT_ARG;
    host.deinit = host_deinit_noop;
    sd_pwr_ctrl_ldo_config_t ldo = {.ldo_chan_id = 4};          // same as the Waveshare BSP
    sd_pwr_ctrl_handle_t pwr = NULL;
    if (sd_pwr_ctrl_new_on_chip_ldo(&ldo, &pwr) != ESP_OK) return ESP_FAIL;
    host.pwr_ctrl_handle = pwr;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.cd = SDMMC_SLOT_NO_CD;
    slot.wp = SDMMC_SLOT_NO_WP;
    esp_err_t e = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot, &mc, &s_card);
    if (e != ESP_OK) {
        sd_pwr_ctrl_del_on_chip_ldo(pwr);
        return e;
    }
    ESP_LOGI(TAG, "microSD card mounted: %s, %llu MB", s_card->cid.name,
             (unsigned long long)s_card->csd.capacity * s_card->csd.sector_size / (1024 * 1024));
    snprintf(s_root, sizeof(s_root), "/sdcard");
    snprintf(s_dir, sizeof(s_dir), "/sdcard/orvo");
    mkdir(s_dir, 0775);
    snprintf(s_dir, sizeof(s_dir), "/sdcard/orvo/photos");
    mkdir(s_dir, 0775);
    s_storage = "sd";
    return ESP_OK;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

static esp_err_t mount_flash(void)
{
    static wl_handle_t wl = WL_INVALID_HANDLE;
    esp_vfs_fat_mount_config_t mc = {.format_if_mount_failed = true, .max_files = 4, .allocation_unit_size = 4096};
    esp_err_t e = esp_vfs_fat_spiflash_mount_rw_wl("/photos", "photos", &mc, &wl);
    if (e != ESP_OK) return e;
    snprintf(s_root, sizeof(s_root), "/photos");
    snprintf(s_dir, sizeof(s_dir), "/photos");
    s_storage = "flash";
    ESP_LOGI(TAG, "photos on the internal flash partition (no microSD card)");
    return ESP_OK;
}

static int cmp_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

static bool is_jpeg_name(const char *n)
{
    const char *dot = strrchr(n, '.');
    return dot && (!strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg"));
}

static void rescan(void)
{
    xSemaphoreTake(s_mu, portMAX_DELAY);
    s_count = 0;
    DIR *d = s_dir[0] ? opendir(s_dir) : NULL;
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) && s_count < MAX_PHOTOS) {
            if (de->d_name[0] == '.' || !is_jpeg_name(de->d_name) || strlen(de->d_name) >= NAME_MAX_LEN) continue;
            snprintf(s_names[s_count++], NAME_MAX_LEN, "%s", de->d_name);
        }
        closedir(d);
    }
    qsort(s_names, s_count, NAME_MAX_LEN, cmp_name);
    s_version++;
    xSemaphoreGive(s_mu);
    ESP_LOGI(TAG, "%d photo(s) in %s", s_count, s_dir[0] ? s_dir : "(no storage)");
}

esp_err_t photos_init(void)
{
    s_mu = xSemaphoreCreateMutex();
    s_names = heap_caps_calloc(MAX_PHOTOS, NAME_MAX_LEN, MALLOC_CAP_SPIRAM);
    if (!s_mu || !s_names) return ESP_ERR_NO_MEM;
    esp_err_t e = mount_sd();
    if (e != ESP_OK) {
        if (e != ESP_ERR_NOT_SUPPORTED) ESP_LOGI(TAG, "no microSD card (%s)", esp_err_to_name(e));
        e = mount_flash();
        if (e != ESP_OK) ESP_LOGW(TAG, "no photo storage: no card and no 'photos' partition (%s) -- flash the v1.3 partition table", esp_err_to_name(e));
    }
    jpeg_decode_engine_cfg_t jc = {.intr_priority = 0, .timeout_ms = 2000};
    if (jpeg_new_decoder_engine(&jc, &s_jpeg) != ESP_OK) ESP_LOGE(TAG, "hardware JPEG decoder unavailable");
    rescan();
    return ESP_OK;
}

const char *photos_storage(void) { return s_storage; }
const char *photos_dir(void) { return s_dir; }
int photos_count(void) { return s_count; }
uint32_t photos_version(void) { return s_version; }

bool photos_name(int idx, char *out, size_t n)
{
    bool ok = false;
    xSemaphoreTake(s_mu, portMAX_DELAY);
    if (idx >= 0 && idx < s_count) { snprintf(out, n, "%s", s_names[idx]); ok = true; }
    xSemaphoreGive(s_mu);
    return ok;
}

int photos_find(const char *name)
{
    int r = -1;
    xSemaphoreTake(s_mu, portMAX_DELAY);
    for (int i = 0; i < s_count; i++) if (!strcmp(s_names[i], name)) { r = i; break; }
    xSemaphoreGive(s_mu);
    return r;
}

void photos_space(uint64_t *total, uint64_t *free_bytes)
{
    *total = *free_bytes = 0;
    if (s_root[0]) esp_vfs_fat_info(s_root, total, free_bytes);
}

static void sanitize(const char *in, char *out, size_t n)
{
    // keep [A-Za-z0-9_-], max ~30 chars, force .jpg; prefix with a time stamp so the order = upload order
    char base[32];
    size_t o = 0;
    for (const char *p = in; *p && o < sizeof(base) - 1; p++) {
        if (*p == '.') { if (strchr(p + 1, '.') == NULL) break; continue; }
        char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') base[o++] = c;
        else if (c == ' ' && o && base[o - 1] != '_') base[o++] = '_';
    }
    base[o] = 0;
    if (!o) snprintf(base, sizeof(base), "photo");
    uint32_t stamp = (uint32_t)(esp_timer_get_time() / 1000) ^ (uint32_t)time(NULL);
    snprintf(out, n, "%08lx_%s.jpg", (unsigned long)stamp, base);
}

FILE *photos_create(const char *name, char *final_name, size_t n)
{
    if (!s_dir[0]) return NULL;
    if (s_count >= MAX_PHOTOS) return NULL;
    sanitize(name ? name : "photo", final_name, n);
    char path[96];
    snprintf(path, sizeof(path), "%s/%s.part", s_dir, final_name);
    return fopen(path, "wb");
}

esp_err_t photos_commit(const char *final_name, bool ok)
{
    char tmp[96], path[96];
    snprintf(tmp, sizeof(tmp), "%s/%s.part", s_dir, final_name);
    snprintf(path, sizeof(path), "%s/%s", s_dir, final_name);
    if (!ok) { unlink(tmp); return ESP_FAIL; }
    if (rename(tmp, path) != 0) { unlink(tmp); return ESP_FAIL; }
    rescan();
    return ESP_OK;
}

static bool safe_name(const char *n) { return n && *n && !strchr(n, '/') && !strstr(n, "..") && is_jpeg_name(n); }

esp_err_t photos_delete(const char *name)
{
    if (!safe_name(name)) return ESP_ERR_INVALID_ARG;
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", s_dir, name);
    if (unlink(path) != 0) return ESP_ERR_NOT_FOUND;
    rescan();
    return ESP_OK;
}

esp_err_t photos_delete_all(void)
{
    char name[NAME_MAX_LEN], path[96];
    for (int i = photos_count() - 1; i >= 0; i--)
        if (photos_name(i, name, sizeof(name))) { snprintf(path, sizeof(path), "%s/%s", s_dir, name); unlink(path); }
    rescan();
    return ESP_OK;
}

/* ---------------------------------------------------------------- decode */
uint16_t *photos_alloc_frame(void)
{
    jpeg_decode_memory_alloc_cfg_t mc = {.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER};
    size_t got = 0;
    return (uint16_t *)jpeg_alloc_decoder_mem(SUI_PHOTO_W * SUI_PHOTO_H * 2, &mc, &got);
}

// cover-scale src (sw x sh, stride ss) into dst (dw x dh), bilinear
static void cover_scale(const uint16_t *src, int sw, int sh, int ss, uint16_t *dst, int dw, int dh)
{
    float s = (float)dw / sw;
    if ((float)dh / sh > s) s = (float)dh / sh;
    float cw = dw / s, ch = dh / s;
    float ox = (sw - cw) / 2.f, oy = (sh - ch) / 2.f;
    int32_t step = (int32_t)(65536.f / s);
    for (int y = 0; y < dh; y++) {
        float fy = oy + (y + 0.5f) / s - 0.5f;
        if (fy < 0) fy = 0;
        int y0 = (int)fy, y1 = y0 + 1 < sh ? y0 + 1 : y0;
        int wy = (int)((fy - y0) * 256);
        const uint16_t *r0 = src + (size_t)y0 * ss, *r1 = src + (size_t)y1 * ss;
        int32_t fx = (int32_t)((ox + 0.5f / s - 0.5f) * 65536.f);
        uint16_t *d = dst + (size_t)y * dw;
        for (int x = 0; x < dw; x++, fx += step) {
            int x0 = fx < 0 ? 0 : fx >> 16, x1 = x0 + 1 < sw ? x0 + 1 : x0;
            int wx = fx < 0 ? 0 : (fx >> 8) & 255;
            uint16_t a = r0[x0], b = r0[x1], c = r1[x0], e = r1[x1];
            int R = ((((a >> 11) * (256 - wx) + (b >> 11) * wx) * (256 - wy)) + (((c >> 11) * (256 - wx) + (e >> 11) * wx) * wy)) >> 16;
            int G = (((((a >> 5) & 63) * (256 - wx) + ((b >> 5) & 63) * wx) * (256 - wy)) + ((((c >> 5) & 63) * (256 - wx) + ((e >> 5) & 63) * wx) * wy)) >> 16;
            int B = ((((a & 31) * (256 - wx) + (b & 31) * wx) * (256 - wy)) + (((c & 31) * (256 - wx) + (e & 31) * wx) * wy)) >> 16;
            d[x] = (uint16_t)((R << 11) | (G << 5) | B);
        }
    }
}

esp_err_t photos_decode(int idx, uint16_t *dst)
{
    if (!s_jpeg) return ESP_ERR_INVALID_STATE;
    char name[NAME_MAX_LEN], path[96];
    if (!photos_name(idx, name, sizeof(name))) return ESP_ERR_NOT_FOUND;
    snprintf(path, sizeof(path), "%s/%s", s_dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 4 || n > MAX_JPEG_BYTES) { fclose(f); return ESP_ERR_INVALID_SIZE; }
    jpeg_decode_memory_alloc_cfg_t inc = {.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER};
    size_t in_cap = 0;
    uint8_t *in = jpeg_alloc_decoder_mem(n, &inc, &in_cap);
    if (!in) { fclose(f); return ESP_ERR_NO_MEM; }
    size_t rd = fread(in, 1, n, f);
    fclose(f);
    esp_err_t e = ESP_OK;
    int64_t t0 = esp_timer_get_time();
    jpeg_decode_picture_info_t info;
    if (rd != (size_t)n || jpeg_decoder_get_info(in, n, &info) != ESP_OK || !info.width || !info.height) {
        e = ESP_ERR_INVALID_RESPONSE;
        goto done;
    }
    jpeg_decode_cfg_t dc = {.output_format = JPEG_DECODE_OUT_FORMAT_RGB565, .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR,
                            .conv_std = JPEG_YUV_RGB_CONV_STD_BT601};
    uint32_t aw = (info.width + 15) & ~15u, ah = (info.height + 15) & ~15u, out_n = 0;
    if (info.width == SUI_PHOTO_W && info.height == SUI_PHOTO_H) {
        // what Orvo's web page uploads: decode straight into the slideshow slot
        e = jpeg_decoder_process(s_jpeg, &dc, in, n, (uint8_t *)dst, SUI_PHOTO_W * SUI_PHOTO_H * 2, &out_n);
    } else if ((uint64_t)aw * ah > MAX_DECODE_PIXELS) {
        ESP_LOGW(TAG, "%s is %lux%lu: too big (resize to 880x528 or upload from Orvo's page)", name,
                 (unsigned long)info.width, (unsigned long)info.height);
        e = ESP_ERR_INVALID_SIZE;
    } else {
        jpeg_decode_memory_alloc_cfg_t oc = {.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER};
        size_t cap = 0;
        uint16_t *big = jpeg_alloc_decoder_mem(aw * ah * 2, &oc, &cap);
        if (!big) e = ESP_ERR_NO_MEM;
        else {
            e = jpeg_decoder_process(s_jpeg, &dc, in, n, (uint8_t *)big, cap, &out_n);
            if (e == ESP_OK) cover_scale(big, info.width, info.height, aw, dst, SUI_PHOTO_W, SUI_PHOTO_H);
            free(big);
        }
    }
    if (e == ESP_OK) ESP_LOGI(TAG, "decoded %s (%lux%lu) in %lld ms", name, (unsigned long)info.width, (unsigned long)info.height,
                              (esp_timer_get_time() - t0) / 1000);
    else ESP_LOGW(TAG, "can't decode %s: %s (progressive JPEG? Orvo needs baseline)", name, esp_err_to_name(e));
done:
    free(in);
    return e;
}

esp_err_t photos_decode_jpeg(const uint8_t *jpg, size_t n, uint16_t *dst, int dw, int dh)
{
    if (!s_jpeg) return ESP_ERR_INVALID_STATE;
    if (!jpg || n <= 4 || n > MAX_JPEG_BYTES || jpg[0] != 0xFF || jpg[1] != 0xD8) return ESP_ERR_INVALID_ARG;
    jpeg_decode_picture_info_t info;
    if (jpeg_decoder_get_info(jpg, n, &info) != ESP_OK || !info.width || !info.height) return ESP_ERR_INVALID_RESPONSE;
    uint32_t aw = (info.width + 15) & ~15u, ah = (info.height + 15) & ~15u, out_n = 0;
    if ((uint64_t)aw * ah > MAX_DECODE_PIXELS) return ESP_ERR_INVALID_SIZE;
    jpeg_decode_memory_alloc_cfg_t inc = {.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER};
    jpeg_decode_memory_alloc_cfg_t oc = {.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER};
    size_t in_cap = 0, cap = 0;
    uint8_t *in = jpeg_alloc_decoder_mem(n, &inc, &in_cap);
    uint16_t *big = jpeg_alloc_decoder_mem(aw * ah * 2, &oc, &cap);
    esp_err_t e = ESP_ERR_NO_MEM;
    if (in && big) {
        memcpy(in, jpg, n);
        jpeg_decode_cfg_t dc = {.output_format = JPEG_DECODE_OUT_FORMAT_RGB565, .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR,
                                .conv_std = JPEG_YUV_RGB_CONV_STD_BT601};
        e = jpeg_decoder_process(s_jpeg, &dc, in, n, (uint8_t *)big, cap, &out_n);
        if (e == ESP_OK) cover_scale(big, info.width, info.height, aw, dst, dw, dh);
    }
    free(in);
    free(big);
    return e;
}
