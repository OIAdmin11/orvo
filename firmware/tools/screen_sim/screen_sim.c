// screen_sim.c -- renders Orvo's screen modes on a PC with the exact firmware code.
#include "sim_priv.h"

static uint16_t face_fb[FACE_W * FACE_H], photo_fb[SUI_W * SUI_H], cal_fb[SUI_W * SUI_H], out_fb[SUI_W * SUI_H], backdrop[SUI_W * SUI_H];
static uint8_t scratch[FACE_W * FACE_H];
static float rowcov[FACE_W + 2];
static face_renderer_t R;
static face_scene_t scene;
face_anim_t A;
static uint8_t *tmp;
sui_img_t slotA, slotB;
static uint16_t *photos[2];
sui_show_t show;
sui_calendar_t cal;
sui_mgr_t M;
sui_ctx_t C;
static uint16_t mus_fb[SUI_W * SUI_H], mus_static[SUI_W * SUI_H], mus_bg[SUI_W * SUI_H];
static uint16_t *art_album, *art_book;
sui_music_t MU;
static uint16_t set_fb[SUI_W * SUI_H], set_static[SUI_W * SUI_H];
sui_wifi_t W;

// sample Wi-Fi world (made up, except the home network's name)
void wifi_sample(bool connected, bool scanning)
{
    static uint32_t ver;
    memset(&W, 0, sizeof(W));
    W.version = ver += 10;
    W.available = true;
    W.connected = connected;
    W.connecting = !connected;
    snprintf(W.ssid, sizeof(W.ssid), "Home Wi-Fi");
    snprintf(W.ip, sizeof(W.ip), connected ? "192.0.2.50" : "-");
    W.rssi = connected ? -54 : 0;
    snprintf(W.host, sizeof(W.host), "orvo.local");
    W.port = 10700;
    snprintf(W.fw, sizeof(W.fw), "1.5.1");
    snprintf(W.mac, sizeof(W.mac), "02:00:00:12:34:56");
    snprintf(W.source_url, sizeof(W.source_url), "https://github.com/OIAdmin11/orvo");
    W.reason_text = "";
    W.scanned = !scanning;
    W.scanning = scanning;
    static const struct { const char *s; int r; bool sec; } nets[] = {
        {"Home Wi-Fi", -54, true}, {"Guest Wi-Fi", -61, true}, {"NETGEAR-5G", -70, true},
        {"Corner Cafe", -76, false}, {"DIRECT-HP-Printer", -80, true}, {"xfinitywifi", -84, false},
        {"Linksys04871", -88, true},
    };
    if (!scanning) {
        W.n = (int)(sizeof(nets) / sizeof(nets[0]));
        for (int i = 0; i < W.n; i++) {
            snprintf(W.nets[i].ssid, sizeof(W.nets[i].ssid), "%s", nets[i].s);
            W.nets[i].rssi = (int8_t)nets[i].r; W.nets[i].secure = nets[i].sec;
        }
    }
    W.version++;
}
void type_text(const char *s)
{
    for (; *s; s++) {
        int c = (unsigned char)*s;
        float x, y;
        bool upper = c >= 'A' && c <= 'Z';
        bool letter = upper || (c >= 'a' && c <= 'z');
        bool digit = c >= '0' && c <= '9';
        if (upper && M.set.layer != 1 && M.set.layer != 2) { sui_settings_key_pos(M.set.layer, 1, &x, &y); tap(x, y); }
        if (!letter && !digit && c != ' ' && c != '@' && c != '.' && c != '_' && M.set.layer != 3) { sui_settings_key_pos(M.set.layer, 2, &x, &y); tap(x, y); }
        if ((letter) && M.set.layer == 3) { sui_settings_key_pos(3, 2, &x, &y); tap(x, y); }
        if (!upper && letter && M.set.layer == 2) { sui_settings_key_pos(2, 1, &x, &y); tap(x, y); }
        if (sui_settings_key_pos(M.set.layer, c, &x, &y)) tap(x, y);
        M.set.shift_tap_t = 1.f;
        M.set.last_key_t = 9.f;
    }
}

static uint16_t *load_art(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing %s (run make_samples.py)\n", path); exit(1); }
    uint16_t *p = malloc(SUI_ART_W * SUI_ART_H * 2);
    if (fread(p, 2, SUI_ART_W * SUI_ART_H, f) != SUI_ART_W * SUI_ART_H) { fprintf(stderr, "short %s\n", path); exit(1); }
    fclose(f);
    return p;
}

// sample tracks (made up)
void music_song(bool playing)
{
    memset(&MU, 0, sizeof(MU));
    MU.active = true; MU.connected = true; MU.playing = playing; MU.book = false;
    MU.can_prev = MU.can_next = MU.can_seek = true;
    snprintf(MU.title, sizeof(MU.title), "Golden Hour Drive");
    snprintf(MU.artist, sizeof(MU.artist), "The Lanterns");
    snprintf(MU.album, sizeof(MU.album), "Night Roads");
    MU.pos_ms = 83000; MU.dur_ms = 214000; MU.volume = 55;
    MU.art = art_album; MU.art_version = 1; MU.version++;
}

void music_book(bool playing)
{
    memset(&MU, 0, sizeof(MU));
    MU.active = true; MU.connected = true; MU.playing = playing; MU.book = true;
    MU.can_prev = MU.can_next = MU.can_seek = true;
    snprintf(MU.title, sizeof(MU.title), "Chapter 7: The Lighthouse Keeper\xE2\x80\x99s Log");
    snprintf(MU.artist, sizeof(MU.artist), "M. A. Reyes");
    snprintf(MU.album, sizeof(MU.album), "The Tidekeeper");
    MU.pos_ms = 1234000; MU.dur_ms = 2711000; MU.volume = 40;
    MU.art = art_book; MU.art_version = 2; MU.version += 7;
}

static uint16_t *load565(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing %s (run make_samples.py)\n", path); exit(1); }
    uint16_t *p = malloc(SUI_PHOTO_W * SUI_PHOTO_H * 2);
    if (fread(p, 2, SUI_PHOTO_W * SUI_PHOTO_H, f) != SUI_PHOTO_W * SUI_PHOTO_H) { fprintf(stderr, "short %s\n", path); exit(1); }
    fclose(f);
    return p;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc(n + 1);
    if (fread(b, 1, n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    b[n] = 0;
    fclose(f);
    return b;
}

void to_rgb(const uint16_t *fb, uint8_t *rgb)
{
    for (int i = 0; i < SUI_W * SUI_H; i++) {
        uint16_t c = fb[i];
        int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        rgb[i * 3] = (uint8_t)((r << 3) | (r >> 2));
        rgb[i * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
        rgb[i * 3 + 2] = (uint8_t)((b << 3) | (b >> 2));
    }
}

void write_ppm(const char *path, const uint16_t *fb)
{
    static uint8_t rgb[SUI_W * SUI_H * 3];
    to_rgb(fb, rgb);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", SUI_W, SUI_H);
    fwrite(rgb, 1, sizeof(rgb), f);
    fclose(f);
    fprintf(stderr, "wrote %s\n", path);
}

// a tiny "loader": decodes instantly from the two samples (the device does this in a task)
static void loader(void)
{
    if (show.want >= 0 && (show.nxt->idx != show.want || !show.nxt->ok)) {
        memcpy(show.nxt->px, photos[show.want % 2], SUI_PHOTO_W * SUI_PHOTO_H * 2);
        show.nxt->idx = show.want;
        show.nxt->ok = true;
    }
}

time_t base_now;
static void setup(const char *samples)
{
    setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
    tzset();
    struct tm tm = {.tm_year = 126, .tm_mon = 10, .tm_mday = 16, .tm_hour = 8, .tm_min = 12, .tm_isdst = -1};
    base_now = mktime(&tm);                              // Monday Nov 16 2026, 8:12 AM Chicago
    size_t pool_n = face_can_cache_bytes();
    face_renderer_init(&R, face_fb, scratch, rowcov, malloc(pool_n), pool_n);
    face_anim_init(&A, EXPR_HAPPY, 42u);
    tmp = malloc(sui_gfx_tmp_bytes());
    char p[512];
    snprintf(p, sizeof(p), "%s/sunset.rgb565", samples); photos[0] = load565(p);
    snprintf(p, sizeof(p), "%s/beach.rgb565", samples); photos[1] = load565(p);
    slotA.px = malloc(SUI_PHOTO_W * SUI_PHOTO_H * 2);
    slotB.px = malloc(SUI_PHOTO_W * SUI_PHOTO_H * 2);
    sui_show_init(&show, &slotA, &slotB, 7);
    sui_show_reset(&show, 24, false);
    snprintf(p, sizeof(p), "%s/calendar.json", samples);
    char *js = slurp(p);
    int64_t now_hint;
    int n = sui_calendar_parse(&cal, js, &now_hint);
    cal.updated = base_now - 4 * 60;
    fprintf(stderr, "calendar: %d events, %d calendars\n", n, cal.n_cals);
    free(js);
    sui_gfx_t g;
    sui_gfx_init(&g, backdrop, tmp);
    sui_view_backdrop(&g, 0.f);
    sui_cfg_t cfg;
    sui_cfg_defaults(&cfg);
    sui_mgr_init(&M, &cfg);
    memset(&C, 0, sizeof(C));
    C.face = face_fb; C.photo_frame = photo_fb; C.cal_frame = cal_fb; C.out = out_fb; C.backdrop = backdrop; C.tmp = tmp;
    C.cal = &cal; C.cal_version = 1; C.show = &show; C.addr = "http://orvo.local"; C.now = base_now;
    snprintf(p, sizeof(p), "%s/album.rgb565", samples); art_album = load_art(p);
    snprintf(p, sizeof(p), "%s/book.rgb565", samples); art_book = load_art(p);
    C.music = &MU; C.music_frame = mus_fb; C.music_static = mus_static; C.music_bg = mus_bg;
    wifi_sample(true, false);
    M.wifi = &W; C.wifi = &W; C.set_frame = set_fb; C.set_static = set_static;
}

static bool face_frame(float dt)
{
    face_anim_update(&A, dt);
    face_anim_set_hud(&A, M.cfg.quiet ? FACE_HUD_QUIET : FACE_HUD_SPEAKER, SUI_QUIET_X, SUI_QUIET_Y, SUI_QUIET_R);
    face_anim_build(&A, &scene);
    face_rect_t d;
    return face_render(&R, &scene, &d);
}

const uint16_t *step(float dt, bool conv, bool hold)
{
    bool fc = face_frame(dt);
    if (MU.active && MU.playing && MU.dur_ms) { MU.pos_ms += (uint32_t)(dt * 1000.f); if (MU.pos_ms > MU.dur_ms) MU.pos_ms = MU.dur_ms; }
    sui_mgr_set_music(&M, MU.active, MU.playing, MU.book, MU.volume);
    sui_mgr_tick(&M, dt, conv, hold, show.n);
    sui_show_tick(&show, dt, M.shown == SUI_MODE_PHOTOS, M.paused, M.cfg.photo_s);
    loader();
    bool ch;
    return sui_compose(&M, &C, dt, fc, &ch);
}

int main(int argc, char **argv)
{
    const char *samples = getenv("SAMPLES") ? getenv("SAMPLES") : "samples";
    setup(samples);
    if (argc >= 2 && !strcmp(argv[1], "test")) return cmd_test();
    if (argc >= 3 && !strcmp(argv[1], "stills")) return cmd_stills(argv[2]);
    if (argc >= 2 && !strcmp(argv[1], "story")) return cmd_story();
    if (argc >= 2 && !strcmp(argv[1], "music-story")) return cmd_music_story();
    if (argc >= 3 && !strcmp(argv[1], "weather")) return cmd_weather_stills(argv[2], argc >= 4 ? atoi(argv[3]) : 0);
    fprintf(stderr, "usage: screen_sim stills <dir> | weather <dir> [frames] | story | music-story | test\n");
    return 2;
}
