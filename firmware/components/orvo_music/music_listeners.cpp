// music_listeners.cpp -- sendspin providers (NVS persistence, network) and the role listeners:
// connection state, audio write (resample + speaker), controller, metadata and artwork.
#include "music_priv.hpp"

static const char *TAG = "music";

namespace omus {
namespace {
/* ---------------------------------------------------------------- providers */
struct NvsPersistence : SendspinPersistenceProvider {
    nvs_handle_t h = 0;
    bool ok = false;
    void open() { ok = nvs_open("orvo_music", NVS_READWRITE, &h) == ESP_OK; }
    std::optional<std::vector<uint8_t>> load_blob(const std::string &key) override
    {
        size_t n = 0;
        if (!ok || nvs_get_blob(h, key.c_str(), nullptr, &n) != ESP_OK || n == 0) return std::nullopt;
        std::vector<uint8_t> v(n);
        if (nvs_get_blob(h, key.c_str(), v.data(), &n) != ESP_OK) return std::nullopt;
        return v;
    }
    bool save_blob(const std::string &key, const uint8_t *data, size_t len) override
    {
        if (!ok) return false;
        if (!data || !len) {
            esp_err_t e = nvs_erase_key(h, key.c_str());
            return e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND;
        }
        return nvs_set_blob(h, key.c_str(), data, len) == ESP_OK;
    }
    bool commit() override { return ok && nvs_commit(h) == ESP_OK; }
};

struct Network : SendspinNetworkProvider {
    bool is_network_ready() override { return s_cfg.net_ready ? s_cfg.net_ready() : true; }
};

/* ---------------------------------------------------------------- listeners */
struct ClientL : SendspinClientListener {
    void on_group_update(const GroupUpdateObject &g) override
    {
        lock();
        if (g.playback_state) s_group_playing = *g.playback_state == SendspinPlaybackState::PLAYING;
        if (g.group_name) snprintf(s_st.server, sizeof(s_st.server), "%s", g.group_name->c_str());
        s_st.version++;
        unlock();
    }
    void on_pairing_started(const std::string &) override { ESP_LOGI(TAG, "music server is pairing with Orvo"); }
    void on_pairing_succeeded(const std::string &) override { ESP_LOGI(TAG, "paired with the music server"); }
    void on_pairing_failed(const std::string &, SendspinPairAbortReason r) override
    {
        ESP_LOGW(TAG, "pairing with the music server failed (reason %d)", (int)r);
    }
    void on_trust_changed(ConnectionTrust t) override
    {
        lock();
        s_st.paired = t == ConnectionTrust::USER;
        s_st.version++;
        unlock();
    }
};

struct PlayerL : PlayerRoleListener {
    size_t on_audio_write(uint8_t *data, size_t length, uint32_t timeout_ms) override
    {
        const int ch = s_ch, bits = s_bits, rate = s_rate;
        const int bpf = ch * (bits / 8);
        if (bpf <= 0) return length;
        size_t frames = std::min(length / (size_t)bpf, MAX_FRAMES);
        if (!frames) return length;
        const size_t bytes = frames * bpf;
        const uint32_t dur_ms = (uint32_t)(frames * 1000u / (uint32_t)(rate > 0 ? rate : 48000));
        bool silent = s_duck || (s_cfg.audio.spk_wanted && s_cfg.audio.spk_wanted());
        bool ok_fmt = bits == 16 && rate == 48000 && (ch == 1 || ch == 2);
        if (!ok_fmt && !s_bad_format_logged.exchange(true))
            ESP_LOGW(TAG, "unexpected stream format %d Hz / %d ch / %d bit: muted", rate, ch, bits);
        // (re)take the speaker every slice: Orvo's voice may have taken it back in between
        bool have = false, fresh = false;
        if (!silent && ok_fmt) {
            have = s_cfg.audio.spk_acquire();
            fresh = have && !s_holding;
            if (fresh) s_vol_dirty = true;
        }
        s_holding = have;
        if (!have) {
            if (silent) s_cfg.audio.spk_release();
            // nothing comes out, but keep the stream (and its clock) moving in real time
            vTaskDelay(pdMS_TO_TICKS(std::max<uint32_t>(1, std::min(dur_ms, timeout_ms))));
            if (s_player) s_player->notify_audio_played((uint32_t)frames, esp_timer_get_time());
            return bytes;
        }
        int64_t t0 = esp_timer_get_time();
        if (!fresh && s_last_write_us && t0 - s_last_write_us > 200000) s_underruns++;
        s_last_write_us = t0;                               // (keeps the idle release away)
        if (s_vol_dirty.exchange(false)) odsp_set_volume(&s_dec, s_vol, s_muted);
        memcpy(s_in, data, bytes);                          // aligned copy
        int n = odsp_process(&s_dec, s_in, (int)frames, ch, s_out);
        if (n > 0) s_cfg.audio.spk_write(s_out, n);
        int64_t now = esp_timer_get_time();
        s_last_write_us = now;
        if (s_player) s_player->notify_audio_played((uint32_t)frames, now + (int64_t)s_cfg.audio.out_latency_ms * 1000);
        return bytes;
    }
    void on_stream_start() override
    {
        const ServerPlayerStreamObject &p = s_player->get_current_stream_params();
        s_rate = (int)p.sample_rate.value_or(48000);
        s_ch = (int)p.channels.value_or(1);
        s_bits = (int)p.bit_depth.value_or(16);
        s_bad_format_logged = false;
        odsp_reset(&s_dec);
        s_streaming = true;
        lock();
        s_st.streaming = true;
        s_st.rate = s_rate;
        s_st.channels = s_ch;
        s_st.version++;
        unlock();
        ESP_LOGI(TAG, "stream start: %d Hz, %d ch, %d bit", (int)s_rate, (int)s_ch, (int)s_bits);
    }
    void on_stream_end() override
    {
        s_streaming = false;
        lock();
        s_st.streaming = false;
        s_st.version++;
        unlock();
    }
    void on_volume_changed(uint8_t v) override
    {
        s_vol = v;
        s_vol_dirty = true;
        lock();
        s_st.volume = v;
        s_st.version++;
        unlock();
    }
    void on_mute_changed(bool m) override
    {
        s_muted = m;
        s_vol_dirty = true;
        lock();
        s_st.muted = m;
        s_st.version++;
        unlock();
    }
};

struct ControllerL : ControllerRoleListener {
    void on_controller_state(const ServerStateControllerObject &st) override
    {
        s_supported = st.supported_commands;
        lock();
        s_st.can_next = supports(SendspinControllerCommand::NEXT);
        s_st.can_prev = supports(SendspinControllerCommand::PREVIOUS);
        s_st.can_seek = supports(SendspinControllerCommand::SEEK_RELATIVE) || supports(SendspinControllerCommand::SEEK);
        s_st.can_pause = supports(SendspinControllerCommand::PAUSE) || supports(SendspinControllerCommand::STOP);
        s_st.version++;
        unlock();
    }
    void on_controller_state_clear() override
    {
        s_supported.clear();
        lock();
        s_st.can_next = s_st.can_prev = s_st.can_seek = s_st.can_pause = false;
        s_st.version++;
        unlock();
    }
};

}  // namespace
bool looks_like_book(const orvo_music_state_t &s)
{
    if (s.dur_ms >= BOOK_MS) return true;
    return strncasecmp(s.title, "chapter", 7) == 0 || strstr(s.title, " Chapter ") != nullptr;
}

namespace {
struct MetadataL : MetadataRoleListener {
    void on_metadata(const ServerMetadataStateObject &m) override
    {
        lock();
        copy_opt(s_st.title, sizeof(s_st.title), m.title);
        copy_opt(s_st.artist, sizeof(s_st.artist), m.artist);
        if (!s_st.artist[0]) copy_opt(s_st.artist, sizeof(s_st.artist), m.album_artist);
        copy_opt(s_st.album, sizeof(s_st.album), m.album);
        if (m.progress) {
            s_st.dur_ms = m.progress->track_duration;
            s_speed = m.progress->playback_speed / 1000.f;
        } else {
            s_st.dur_ms = 0;
        }
        s_st.active = s_st.title[0] || s_st.album[0] || s_st.artist[0];
        s_st.book = looks_like_book(s_st);
        s_st.version++;
        unlock();
        ESP_LOGI(TAG, "now playing: %s / %s / %s", s_st.title, s_st.artist, s_st.album);
    }
    void on_metadata_clear() override
    {
        lock();
        s_st.title[0] = s_st.artist[0] = s_st.album[0] = 0;
        s_st.dur_ms = s_st.pos_ms = 0;
        s_st.active = false;
        s_st.book = false;
        s_st.version++;
        unlock();
    }
};

struct ArtworkL : ArtworkRoleListener {
    void on_image_decode(uint8_t, const uint8_t *data, size_t length, SendspinImageFormat format) override
    {
        if (format != SendspinImageFormat::JPEG || !data || length < 4 || length > ART_MAX) return;
        lock();
        memcpy(s_art_pend, data, length);
        s_art_pend_n = length;
        unlock();
    }
    void on_image_display(uint8_t, uint32_t) override
    {
        lock();
        if (s_art_pend_n) {
            std::swap(s_art, s_art_pend);
            s_art_n = s_art_pend_n;
            s_art_pend_n = 0;
            s_st.art_version++;
            s_st.has_art = true;
        }
        unlock();
    }
    void on_image_clear(uint8_t) override
    {
        lock();
        s_art_n = s_art_pend_n = 0;
        s_st.has_art = false;
        s_st.art_version++;
        unlock();
    }
};

NvsPersistence s_persist;
Network s_net;
ClientL s_client_l;
PlayerL s_player_l;
ControllerL s_ctrl_l;
MetadataL s_meta_l;
ArtworkL s_art_l;
}  // namespace

void attach_player(PlayerRole *p) { p->set_listener(&s_player_l); }
void attach_roles(ControllerRole *c, MetadataRole *m, ArtworkRole *a)
{
    c->set_listener(&s_ctrl_l);
    m->set_listener(&s_meta_l);
    a->set_listener(&s_art_l);
}
void attach_client(SendspinClient *c)
{
    s_persist.open();
    c->set_listener(&s_client_l);
    c->set_network_provider(&s_net);
    c->set_persistence_provider(&s_persist);
}
}  // namespace omus
