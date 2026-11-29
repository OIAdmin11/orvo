// orvo_music.cpp -- Orvo as a player for the home music server (see orvo_music.h).
//
// Threads:
//   "music" task      runs client.loop() (all listener callbacks except the two below), the command
//                     queue, the voice pause/resume logic and the speaker idle release
//   sendspin sync     PlayerRoleListener::on_audio_write(): resample + write to the speaker
//   sendspin artwork  ArtworkRoleListener::on_image_decode(): copy the JPEG for the screen
#include "orvo_music.h"
#include "orvo_music_dsp.h"

#include <algorithm>
#include <cctype>
#include <strings.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs.h"

#include "sendspin/artwork_role.h"
#include "sendspin/client.h"
#include "sendspin/controller_role.h"
#include "sendspin/metadata_role.h"
#include "sendspin/player_role.h"

using namespace sendspin;

static const char *TAG = "music";

namespace {

constexpr uint16_t PORT = SendspinClientConfig::DEFAULT_SERVER_PORT;   // 8928
constexpr uint16_t CTRL_PORT = 32771;          // our web page's httpd uses 32769
constexpr size_t MAX_FRAMES = 1536;            // per on_audio_write() slice (32 ms @ 48 kHz)
constexpr size_t ART_MAX = 128 * 1024;
constexpr uint32_t BOOK_MS = 20u * 60u * 1000u;  // items this long are treated as audiobooks
constexpr int64_t RESUME_DELAY_US = 1200000;   // after the reply, before the music resumes
constexpr int64_t IDLE_RELEASE_US = 350000;    // no audio for this long: give the speaker back

struct Cmd {
    orvo_music_cmd_t c;
    int arg;
};

SemaphoreHandle_t s_mu;                        // s_st, art buffers
orvo_music_state_t s_st;
orvo_music_cfg_t s_cfg;
orvo_music_settings_t s_set = {.pause_for_voice = true, .guest_access = true, .start_volume = 50};
QueueHandle_t s_cmdq;
char s_token[96];
char s_client_id[64];

std::atomic<bool> s_conv{false}, s_dont_resume{false}, s_duck{false};
std::atomic<int> s_rate{48000}, s_ch{1}, s_bits{16};
std::atomic<int> s_vol{50};
std::atomic<bool> s_muted{false}, s_vol_dirty{true};
std::atomic<bool> s_holding{false};
std::atomic<bool> s_group_playing{false}, s_streaming{false};
std::atomic<int64_t> s_last_write_us{0};
std::atomic<uint32_t> s_underruns{0};
std::atomic<bool> s_bad_format_logged{false};

odsp_dec_t s_dec;                              // writer thread only
int16_t *s_in, *s_out;                         // writer scratch (internal RAM)

uint8_t *s_art, *s_art_pend;                   // PSRAM JPEG buffers
size_t s_art_n, s_art_pend_n;

SendspinClient *s_client;
PlayerRole *s_player;
ControllerRole *s_ctrl;
MetadataRole *s_meta;
ArtworkRole *s_artr;
std::vector<SendspinControllerCommand> s_supported;   // music task only
float s_speed = 1.f;

void lock() { xSemaphoreTake(s_mu, portMAX_DELAY); }
void unlock() { xSemaphoreGive(s_mu); }

void copy_opt(char *dst, size_t n, const std::optional<std::string> &v)
{
    if (!v) { dst[0] = 0; return; }
    snprintf(dst, n, "%s", v->c_str());
}

bool supports(SendspinControllerCommand c)
{
    return std::find(s_supported.begin(), s_supported.end(), c) != s_supported.end();
}

bool send(SendspinControllerCommand c)
{
    if (!s_ctrl || !supports(c)) return false;
    ClientCommandControllerObject o{};
    o.command = c;
    return s_ctrl->send_command(o);
}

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

bool looks_like_book(const orvo_music_state_t &s)
{
    if (s.dur_ms >= BOOK_MS) return true;
    return strncasecmp(s.title, "chapter", 7) == 0 || strstr(s.title, " Chapter ") != nullptr;
}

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

/* ---------------------------------------------------------------- settings */
void load_settings()
{
    nvs_handle_t h;
    if (nvs_open("orvo_mcfg", NVS_READONLY, &h) != ESP_OK) return;
    uint8_t v;
    if (nvs_get_u8(h, "pause", &v) == ESP_OK) s_set.pause_for_voice = v;
    if (nvs_get_u8(h, "guest", &v) == ESP_OK) s_set.guest_access = v;
    if (nvs_get_u8(h, "vol", &v) == ESP_OK && v <= 100) s_set.start_volume = v;
    nvs_close(h);
}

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

}  // namespace

/* ================================================================ C API */
extern "C" esp_err_t orvo_music_start(const orvo_music_cfg_t *cfg)
{
    if (s_client) return ESP_ERR_INVALID_STATE;
    if (!cfg || !cfg->audio.spk_write || !cfg->audio.spk_acquire || !cfg->audio.spk_release) return ESP_ERR_INVALID_ARG;
    s_cfg = *cfg;
    s_mu = xSemaphoreCreateMutex();
    s_cmdq = xQueueCreate(16, sizeof(Cmd));
    s_in = (int16_t *)heap_caps_malloc(MAX_FRAMES * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    s_out = (int16_t *)heap_caps_malloc((MAX_FRAMES / ODSP_RATIO + 4) * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    s_art = (uint8_t *)heap_caps_malloc(ART_MAX, MALLOC_CAP_SPIRAM);
    s_art_pend = (uint8_t *)heap_caps_malloc(ART_MAX, MALLOC_CAP_SPIRAM);
    if (!s_mu || !s_cmdq || !s_in || !s_out || !s_art || !s_art_pend) return ESP_ERR_NO_MEM;
    load_settings();
    odsp_init(&s_dec);
    s_vol = s_set.start_volume;
    memset(&s_st, 0, sizeof(s_st));
    s_st.volume = s_set.start_volume;

    SendspinClient::set_log_level(LogLevel::WARN);
    SendspinClientConfig cc;
    cc.name = cfg->name && *cfg->name ? cfg->name : "Orvo";
    cc.product_name = std::string("Orvo");
    cc.manufacturer = std::string("Orvo");
    if (cfg->version) cc.software_version = std::string(cfg->version);
    cc.httpd_ctrl_port = CTRL_PORT;
    cc.server_port = PORT;
    cc.server_max_connections = 2;
    cc.pairing_psk_locations = {"device"};
    s_client = new SendspinClient(std::move(cc));

    PlayerRoleConfig pc;
    // one rate + channel count: the server resamples / downmixes for us, Orvo's speaker is mono
    pc.audio_formats = {{SendspinCodecFormat::FLAC, 1, 48000, 16}, {SendspinCodecFormat::PCM, 1, 48000, 16}};
    s_player = &s_client->add_player(pc);
    s_player->set_listener(&s_player_l);
    s_player->update_volume(s_set.start_volume);
    s_ctrl = &s_client->add_controller();
    s_ctrl->set_listener(&s_ctrl_l);
    s_meta = &s_client->add_metadata();
    s_meta->set_listener(&s_meta_l);
    ArtworkRoleConfig ac;
    ImageSlotPreference slot{};
    slot.source = SendspinImageSource::ALBUM;
    slot.format = SendspinImageFormat::JPEG;
    slot.width = 280;
    slot.height = 280;
    slot.max_image_bytes = ART_MAX;
    ac.preferred_formats = {slot};
    s_artr = &s_client->add_artwork(ac);
    s_artr->set_listener(&s_art_l);

    s_persist.open();
    s_client->set_listener(&s_client_l);
    s_client->set_network_provider(&s_net);
    s_client->set_persistence_provider(&s_persist);
    s_client->set_unpaired_access_enabled(s_set.guest_access);
    if (!s_client->start()) {
        ESP_LOGE(TAG, "music player failed to start");
        return ESP_FAIL;
    }
    s_st.started = true;
    // advertise for the music server (server-initiated connections)
    mdns_txt_item_t txt[] = {{"path", "/sendspin"}, {"name", s_cfg.name ? s_cfg.name : "Orvo"}};
    esp_err_t me = mdns_service_add(s_cfg.name ? s_cfg.name : "Orvo", "_sendspin", "_tcp", PORT, txt, 2);
    if (me != ESP_OK) ESP_LOGW(TAG, "mDNS _sendspin._tcp failed: %s", esp_err_to_name(me));
    xTaskCreatePinnedToCore(music_task, "music", 8192, nullptr, 4, nullptr, 0);
    ESP_LOGI(TAG, "music player ready on port %u (guest access %s, %s for voice)", PORT, s_set.guest_access ? "on" : "off",
             s_set.pause_for_voice ? "pause" : "mute");
    return ESP_OK;
}

extern "C" void orvo_music_get(orvo_music_state_t *out)
{
    if (!s_mu) { memset(out, 0, sizeof(*out)); return; }
    lock();
    *out = s_st;
    unlock();
    out->playing = out->playing && out->active;
}

extern "C" size_t orvo_music_art_jpeg(uint8_t *dst, size_t cap, uint32_t *version)
{
    if (!s_mu) return 0;
    lock();
    size_t n = s_art_n <= cap ? s_art_n : 0;
    if (n && dst) memcpy(dst, s_art, n);
    if (version) *version = s_st.art_version;
    unlock();
    return n;
}

extern "C" bool orvo_music_command(orvo_music_cmd_t c, int arg)
{
    if (!s_cmdq || !s_client || !s_client->is_connected()) return false;
    Cmd m = {c, arg};
    return xQueueSend(s_cmdq, &m, 0) == pdTRUE;
}

extern "C" bool orvo_music_cmd_parse(const char *s, orvo_music_cmd_t *out)
{
    static const struct { const char *n; orvo_music_cmd_t c; } k[] = {
        {"play", ORVO_MUSIC_PLAY}, {"resume", ORVO_MUSIC_PLAY}, {"pause", ORVO_MUSIC_PAUSE}, {"toggle", ORVO_MUSIC_TOGGLE},
        {"play_pause", ORVO_MUSIC_TOGGLE}, {"stop", ORVO_MUSIC_STOP}, {"next", ORVO_MUSIC_NEXT}, {"skip", ORVO_MUSIC_NEXT},
        {"previous", ORVO_MUSIC_PREV}, {"prev", ORVO_MUSIC_PREV}, {"back", ORVO_MUSIC_PREV}, {"seek", ORVO_MUSIC_SEEK_REL},
        {"volume", ORVO_MUSIC_VOLUME}, {"volume_step", ORVO_MUSIC_VOLUME_STEP}, {"mute", ORVO_MUSIC_MUTE},
    };
    if (!s) return false;
    for (auto &e : k)
        if (!strcasecmp(s, e.n)) { *out = e.c; return true; }
    return false;
}

extern "C" void orvo_music_set_conversation(bool in_conversation) { s_conv = in_conversation; }

extern "C" void orvo_music_note_transcript(const char *t)
{
    if (!t || !*t) return;
    char low[160];
    size_t n = std::min(strlen(t), sizeof(low) - 1);
    for (size_t i = 0; i < n; i++) low[i] = (char)tolower((unsigned char)t[i]);
    low[n] = 0;
    if (strstr(low, "photo") || strstr(low, "slide") || strstr(low, "picture")) return;
    static const char *stop[] = {"pause", "stop", "quiet", "silence", "turn off the music", "turn the music off",
                                 "that's enough", "enough music", "shut up", "turn it off", "mute"};
    for (const char *w : stop)
        if (strstr(low, w)) { s_dont_resume = true; return; }
}

extern "C" void orvo_music_get_settings(orvo_music_settings_t *out) { *out = s_set; }

extern "C" esp_err_t orvo_music_set_settings(const orvo_music_settings_t *s)
{
    if (!s || s->start_volume > 100) return ESP_ERR_INVALID_ARG;
    bool guest_changed = s->guest_access != s_set.guest_access;
    s_set = *s;
    nvs_handle_t h;
    esp_err_t e = nvs_open("orvo_mcfg", NVS_READWRITE, &h);
    if (e != ESP_OK) return e;
    nvs_set_u8(h, "pause", s->pause_for_voice);
    nvs_set_u8(h, "guest", s->guest_access);
    nvs_set_u8(h, "vol", s->start_volume);
    e = nvs_commit(h);
    nvs_close(h);
    if (guest_changed && s_client) s_client->set_unpaired_access_enabled(s->guest_access);
    return e;
}

extern "C" bool orvo_music_pairing_token(char *out, size_t n)
{
    if (!s_token[0]) return false;
    snprintf(out, n, "%s", s_token);
    return true;
}

extern "C" const char *orvo_music_client_id(void) { return s_client_id; }
