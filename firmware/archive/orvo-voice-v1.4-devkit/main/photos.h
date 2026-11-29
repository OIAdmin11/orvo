#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "esp_err.h"

// Orvo's photo library: JPEGs on the microSD card (/sdcard/orvo/photos) or, without a card,
// on the "photos" FAT partition in flash (/photos). Uploaded from Orvo's web page (the page
// resizes every photo to 880x528 baseline JPEG first) or with curl (any baseline JPEG).
esp_err_t photos_init(void);
const char *photos_storage(void);              // "sd", "flash" or "none"
const char *photos_dir(void);
int photos_count(void);
uint32_t photos_version(void);                 // bumps on every add / delete
bool photos_name(int idx, char *out, size_t n);
int photos_find(const char *name);             // -1 if missing
void photos_space(uint64_t *total, uint64_t *free_bytes);
// upload: open a new file (name is sanitised; *final gets the stored name), write, then commit
FILE *photos_create(const char *name, char *final_name, size_t n);
esp_err_t photos_commit(const char *final_name, bool ok);
esp_err_t photos_delete(const char *name);
esp_err_t photos_delete_all(void);
// decode photo idx into dst (SUI_PHOTO_W x SUI_PHOTO_H RGB565, cover-scaled). dst must come from
// photos_alloc_frame() so the hardware decoder can DMA straight into it.
esp_err_t photos_decode(int idx, uint16_t *dst);
uint16_t *photos_alloc_frame(void);
// decode a JPEG in memory (cover art) and cover-scale it into dst (dw x dh RGB565, any memory)
esp_err_t photos_decode_jpeg(const uint8_t *jpg, size_t n, uint16_t *dst, int dw, int dh);
