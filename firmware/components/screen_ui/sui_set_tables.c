// sui_set_tables.c -- static tables: time zones, languages, open-source notices.
#include "sui_settings_priv.h"

// sui_prefs.inc -- included at the end of sui_settings.c (shares its helpers and geometry).
// Everything in Settings besides the Wi-Fi page, and the first-run setup wizard:
//
//   Settings:  tabs  Wi-Fi | Sound | Display | Voice | Time | Home Assistant | About | Reset
//              rows of toggles / sliders / segmented choices / pickers in one glass card;
//              sub pages: time zone picker, screen schedule (+ rule editor), licenses,
//              "what Orvo sends", factory-reset confirmation.
//   Setup:     Welcome > Language > Wi-Fi > Time zone > Home Assistant > Privacy > Finish
//
// Changes go into m->cfg and raise SUI_WIFI_REQ_CFG; the device applies + saves them.

/* ---------------------------------------------------------------- tables */
const sui_tz_t k_tz[] = {
    {"America/Chicago", "Central Time (Chicago)", "CST6CDT,M3.2.0,M11.1.0"},
    {"America/New_York", "Eastern Time (New York)", "EST5EDT,M3.2.0,M11.1.0"},
    {"America/Denver", "Mountain Time (Denver)", "MST7MDT,M3.2.0,M11.1.0"},
    {"America/Phoenix", "Arizona (Phoenix)", "MST7"},
    {"America/Los_Angeles", "Pacific Time (Los Angeles)", "PST8PDT,M3.2.0,M11.1.0"},
    {"America/Anchorage", "Alaska (Anchorage)", "AKST9AKDT,M3.2.0,M11.1.0"},
    {"Pacific/Honolulu", "Hawaii (Honolulu)", "HST10"},
    {"America/Halifax", "Atlantic Time (Halifax)", "AST4ADT,M3.2.0,M11.1.0"},
    {"America/St_Johns", "Newfoundland (St. John's)", "NST3:30NDT,M3.2.0,M11.1.0"},
    {"America/Mexico_City", "Mexico City", "CST6"},
    {"America/Bogota", "Bogot\xC3\xA1, Lima", "<-05>5"},
    {"America/Sao_Paulo", "S\xC3\xA3o Paulo", "<-03>3"},
    {"America/Argentina/Buenos_Aires", "Buenos Aires", "<-03>3"},
    {"Atlantic/Reykjavik", "Reykjav\xC3\xADk (UTC)", "GMT0"},
    {"UTC", "UTC", "UTC0"},
    {"Europe/London", "London, Dublin, Lisbon", "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Europe/Paris", "Paris, Berlin, Rome, Madrid", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Europe/Athens", "Athens, Helsinki, Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"Africa/Johannesburg", "Johannesburg", "SAST-2"},
    {"Africa/Lagos", "Lagos", "WAT-1"},
    {"Africa/Nairobi", "Nairobi", "EAT-3"},
    {"Europe/Istanbul", "Istanbul", "<+03>-3"},
    {"Europe/Moscow", "Moscow", "MSK-3"},
    {"Asia/Dubai", "Dubai", "<+04>-4"},
    {"Asia/Karachi", "Karachi", "PKT-5"},
    {"Asia/Kolkata", "India (Kolkata)", "IST-5:30"},
    {"Asia/Bangkok", "Bangkok, Jakarta", "<+07>-7"},
    {"Asia/Shanghai", "Beijing, Shanghai", "CST-8"},
    {"Asia/Singapore", "Singapore", "<+08>-8"},
    {"Asia/Tokyo", "Tokyo", "JST-9"},
    {"Asia/Seoul", "Seoul", "KST-9"},
    {"Australia/Perth", "Perth", "AWST-8"},
    {"Australia/Brisbane", "Brisbane", "AEST-10"},
    {"Australia/Sydney", "Sydney, Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"Pacific/Auckland", "Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
};
int sui_tz_count(void) { return (int)(sizeof(k_tz) / sizeof(k_tz[0])); }
const sui_tz_t *sui_tz_get(int i) { return i >= 0 && i < sui_tz_count() ? &k_tz[i] : NULL; }
int sui_tz_find(const char *id)
{
    if (!id || !id[0]) return -1;
    for (int i = 0; i < sui_tz_count(); i++) if (!strcmp(k_tz[i].id, id)) return i;
    return -1;
}

const sui_lang_t k_lang[] = {{"en", "English"}};
int sui_lang_count(void) { return (int)(sizeof(k_lang) / sizeof(k_lang[0])); }
const sui_lang_t *sui_lang_get(int i) { return i >= 0 && i < sui_lang_count() ? &k_lang[i] : NULL; }

// keep in step with THIRD_PARTY_NOTICES.md
// keep in sync with THIRD_PARTY_NOTICES.md
const sui_notice_t k_notice[] = {
    {"Orvo firmware", "MIT"},
    {"ESP-IDF (FreeRTOS, lwIP, mbedTLS, ...)", "Apache-2.0 / MIT / BSD"},
    {"Waveshare ESP32-P4 board support", "Apache-2.0"},
    {"ESP-Hosted, esp_wifi_remote", "Apache-2.0"},
    {"esp_codec_dev, ST7701, GT911, mDNS", "Apache-2.0"},
    {"LVGL graphics library", "MIT"},
    {"esp_lvgl_adapter, esp_lv_decoder", "Apache-2.0"},
    {"libpng, zlib", "libpng / zlib"},
    {"sendspin-cpp, micro-flac (music)", "Apache-2.0"},
    {"libsodium, noise-c (music)", "ISC / MIT"},
    {"cJSON", "MIT"},
    {"Nunito typeface", "SIL Open Font License 1.1"},
    {"Wyoming protocol", "MIT"},
};
int sui_notice_count(void) { return (int)(sizeof(k_notice) / sizeof(k_notice[0])); }
const sui_notice_t *sui_notice_get(int i) { return i >= 0 && i < sui_notice_count() ? &k_notice[i] : NULL; }
