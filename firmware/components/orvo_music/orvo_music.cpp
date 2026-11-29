// orvo_music.cpp -- Orvo as a player for the home music server (see orvo_music.h).
//
// Threads:
//   "music" task      runs client.loop() (all listener callbacks except the two below), the command
//                     queue, the voice pause/resume logic and the speaker idle release
//   sendspin sync     PlayerRoleListener::on_audio_write(): resample + write to the speaker
//   sendspin artwork  ArtworkRoleListener::on_image_decode(): copy the JPEG for the screen
//   (listeners: music_listeners.cpp, task + commands: music_task.cpp)
#include "music_priv.hpp"

static const char *TAG = "music";

namespace omus {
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
}  // namespace omus

using namespace omus;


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
    attach_player(s_player);
    s_player->update_volume(s_set.start_volume);
    s_ctrl = &s_client->add_controller();
    s_meta = &s_client->add_metadata();
    ArtworkRoleConfig ac;
    ImageSlotPreference slot{};
    slot.source = SendspinImageSource::ALBUM;
    slot.format = SendspinImageFormat::JPEG;
    slot.width = 280;
    slot.height = 280;
    slot.max_image_bytes = ART_MAX;
    ac.preferred_formats = {slot};
    s_artr = &s_client->add_artwork(ac);
    attach_roles(s_ctrl, s_meta, s_artr);

    attach_client(s_client);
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
