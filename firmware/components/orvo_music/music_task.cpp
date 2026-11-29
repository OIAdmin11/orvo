// music_task.cpp -- the "music" task: runs the sendspin client loop, the command queue, pausing for
// Orvo's voice replies (and resuming after), and giving the speaker back when idle.
#include "music_priv.hpp"

static const char *TAG = "music";

namespace omus {
namespace {
/* ---------------------------------------------------------------- commands */
void run_cmd(const Cmd &c)
{
    using SC = SendspinControllerCommand;
    switch (c.c) {
    case ORVO_MUSIC_PLAY: send(SC::PLAY); break;
    case ORVO_MUSIC_PAUSE: if (!send(SC::PAUSE)) send(SC::STOP); break;
    case ORVO_MUSIC_TOGGLE:
        if (s_group_playing) { if (!send(SC::PAUSE)) send(SC::STOP); }
        else send(SC::PLAY);
        break;
    case ORVO_MUSIC_STOP: send(SC::STOP); break;
    case ORVO_MUSIC_NEXT: send(SC::NEXT); break;
    case ORVO_MUSIC_PREV: send(SC::PREVIOUS); break;
    case ORVO_MUSIC_SEEK_REL: {
        if (!s_ctrl) break;
        ClientCommandControllerObject o{};
        if (supports(SC::SEEK_RELATIVE)) {
            o.command = SC::SEEK_RELATIVE;
            o.offset_ms = c.arg * 1000;
        } else if (supports(SC::SEEK)) {
            int64_t p = (int64_t)(s_meta ? s_meta->get_track_progress_ms() : 0) + (int64_t)c.arg * 1000;
            o.command = SC::SEEK;
            o.position_ms = (uint32_t)std::max<int64_t>(0, p);
        } else break;
        s_ctrl->send_command(o);
        break;
    }
    case ORVO_MUSIC_VOLUME:
    case ORVO_MUSIC_VOLUME_STEP: {
        int v = c.c == ORVO_MUSIC_VOLUME ? c.arg : s_vol + c.arg;
        v = std::max(0, std::min(100, v));
        s_vol = v;
        s_vol_dirty = true;
        if (s_player) s_player->update_volume((uint8_t)v);
        lock();
        s_st.volume = (uint8_t)v;
        s_st.version++;
        unlock();
        break;
    }
    case ORVO_MUSIC_MUTE:
        s_muted = c.arg != 0;
        s_vol_dirty = true;
        if (s_player) s_player->update_muted(c.arg != 0);
        lock();
        s_st.muted = c.arg != 0;
        s_st.version++;
        unlock();
        break;
    }
}
}  // namespace

/* ---------------------------------------------------------------- main loop */
void music_task(void *)
{
    bool prev_conv = false, we_paused = false;
    int64_t resume_at = 0;
    bool token_done = false;
    for (;;) {
        s_client->loop();
        Cmd c;
        while (xQueueReceive(s_cmdq, &c, 0) == pdTRUE) run_cmd(c);

        int64_t now = esp_timer_get_time();
        // ---- wake word / Orvo talking: pause (or mute) the music, resume after the reply
        bool conv = s_conv;
        if (conv != prev_conv) {
            prev_conv = conv;
            if (conv) {
                s_duck = true;
                s_dont_resume = false;
                resume_at = 0;
                if (s_set.pause_for_voice && s_group_playing && !we_paused) {
                    we_paused = send(SendspinControllerCommand::PAUSE);
                    if (we_paused) ESP_LOGI(TAG, "paused for Orvo's conversation");
                }
            } else {
                s_duck = false;
                if (we_paused) resume_at = now + RESUME_DELAY_US;
            }
        }
        if (we_paused && resume_at && now >= resume_at) {
            if (!s_dont_resume && !s_group_playing) {
                send(SendspinControllerCommand::PLAY);
                ESP_LOGI(TAG, "resuming the music");
            }
            we_paused = false;
            resume_at = 0;
        }
        // ---- nothing arriving: give the speaker back (Orvo's chimes work again)
        if (now - s_last_write_us > IDLE_RELEASE_US) {
            s_cfg.audio.spk_release();                    // no-op unless music holds it
            s_holding = false;
        }
        // ---- snapshot
        lock();
        s_st.connected = s_client->is_connected();
        s_st.ducked = s_duck;
        s_st.underruns = s_underruns;
        s_st.pos_ms = s_meta ? s_meta->get_track_progress_ms() : 0;
        // playing = the group plays and the clock moves (a paused item reports speed 0)
        s_st.playing = s_group_playing && (s_st.dur_ms == 0 || s_speed > 0.f);
        unlock();
        if (!token_done && s_client->is_started()) {
            if (auto t = s_client->pairing_token()) {
                snprintf(s_token, sizeof(s_token), "%s", t->c_str());
                snprintf(s_client_id, sizeof(s_client_id), "%s", s_client->client_id().c_str());
                token_done = true;
                ESP_LOGI(TAG, "music player id %s", s_client_id);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
}  // namespace omus
