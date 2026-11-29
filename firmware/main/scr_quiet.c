// scr_quiet.c -- quiet mode: one tap on the face's speaker button (or Settings > Sound, the console, HA,
// "Orvo, be quiet") and Orvo makes no sound: no voice, chimes, timer beeps, music or stories. The wake
// word still listens; replies still play out on the face (mouth + captions), just silently.
#include "screen_app_priv.h"
#include "audio_p4.h"
#include "esp_log.h"

static const char *TAG = "quiet";

// render task: the face draws the speaker button (once setup is done)
face_hud_t screen_app_hud(float *x, float *y, float *r)
{
    *x = SUI_QUIET_X; *y = SUI_QUIET_Y; *r = SUI_QUIET_R;
    if (!screen_app_ready() || !s_setup_done) return FACE_HUD_NONE;
    return s_mgr.cfg.quiet ? FACE_HUD_QUIET : FACE_HUD_SPEAKER;
}

// any task (console, voice, HA via /screen/config): saved + applied like any other setting
void screen_app_set_quiet(bool on, const char *why)
{
    char err[64];
    screen_app_config_set(on ? "{\"quiet\":true}" : "{\"quiet\":false}", err, sizeof(err));
    ESP_LOGI(TAG, "quiet mode %s (%s)", on ? "on" : "off", why);
}

// render task: the speaker button was tapped (m->cfg.quiet already flipped)
void scr_quiet_tapped(void)
{
    scr_cfg_from_screen();
    ESP_LOGI(TAG, "quiet mode %s (touch)", s_mgr.cfg.quiet ? "on" : "off");
}
