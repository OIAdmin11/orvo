// scr_ramble.c -- Orvo's goofy "old buddy" stories on the device: decides WHEN (the sui_ramble timer,
// only while nobody is using Orvo), picks one of the built-in stories (sui_stories*.c, in flash; a
// shuffle bag kept in NVS so none repeats until all have been told) and has Home Assistant say it.
// No AI and no tokens: the story text is fixed, Home Assistant only turns it into speech.
//
// How a story gets told (Orvo holds no Home Assistant token):
//   1. render task: the timer fires, or "Tell me one now" / `:ramble now` / POST /screen?action=story
//      (a request that arrives while Orvo is talking waits up to a minute for him to finish)
//   2. the face goes to "thinking" (FV_EV_RAMBLE) and the "scrwork" worker POSTs a local-only webhook
//      http://<HA>:8123/api/webhook/orvo_ramble  {"story": "..."}
//      (<HA> = the address Home Assistant's satellite connection comes from)
//   3. HA (homeassistant/packages/orvo_ramble.yaml) plays it with assist_satellite.announce (local TTS)
//   4. the announcement arrives as normal satellite audio: the normal talking face tells it
#include "screen_app_priv.h"
#include <arpa/inet.h>
#include "esp_random.h"
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static const char *TAG = "ramble";
#define IDLE_MIN_S 60.f            // the face has been left alone this long
#define NOW_WAIT_US 60000000LL     // an asked-for story waits this long for Orvo to stop talking

static sui_ramble_t s_rt;           // render task only
static bool s_rt_init;
static volatile int64_t s_now_us;   // "tell one now" from any task: when it was asked (0 = none)
static volatile int64_t s_last_us;  // when the last story was asked for (0 = never)
static volatile int s_last_rc;      // HTTP status of the last request (0 none, -1 no HA / network)

void scr_ramble_now(void) { s_now_us = esp_timer_get_time() | 1; }

static void start(const char *why)
{
    ESP_LOGI(TAG, "story time (%s)", why);
    face_voice_post(s_voice, FV_EV_RAMBLE, NULL);
    scr_work(WORK_RAMBLE, 0);
}

// render task, every frame
void scr_ramble_tick(float dt, bool conv, bool hold)
{
    sui_mgr_t *m = &s_mgr;
    const sui_cfg_t *c = &m->cfg;
    if (!s_rt_init) { sui_ramble_init(&s_rt, c->ramble, esp_random() | 1u); s_rt_init = true; }
    bool reachable = orvo_sat_connected() && !c->privacy;          // privacy mode: nothing is sent
    bool busy = conv || hold || (s_voice && face_voice_busy(s_voice));
    int64_t now_us = s_now_us;
    if (now_us) {
        bool late = esp_timer_get_time() - now_us > NOW_WAIT_US;
        if (reachable && !busy && !c->quiet) { s_now_us = 0; start("asked"); sui_ramble_restart(&s_rt); }
        else if (c->quiet || !reachable || late) {
            s_now_us = 0;
            ESP_LOGW(TAG, "no story now: %s", c->quiet ? "quiet mode is on" : !reachable ? "Home Assistant is not connected"
                                                                                       : "Orvo stayed busy");
        }
    }
    bool shown_ok = !m->in_tr && !m->menu && ((m->shown == SUI_MODE_FACE && m->idle_s >= IDLE_MIN_S) || m->shown == SUI_MODE_PHOTOS);
    bool idle = reachable && !busy && shown_ok && !s_mus.playing && !c->quiet;   // quiet mode: no stories
    if (sui_ramble_tick(&s_rt, dt, c->ramble, idle, m->time_valid ? m->minute : -1, c->ramble_quiet, c->quiet_start_min,
                        c->quiet_end_min))
        start("timer");
}

/* ------------------------------------------------------------------ worker side (blocking I/O) */
static int connect_to(uint32_t ip, int port, int timeout_ms)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(ip)};
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    int rc = connect(fd, (struct sockaddr *)&a, sizeof(a));
    if (rc < 0 && errno == EINPROGRESS) {
        fd_set wf;
        FD_ZERO(&wf);
        FD_SET(fd, &wf);
        struct timeval tv = {timeout_ms / 1000, (timeout_ms % 1000) * 1000};
        int err = 0;
        socklen_t el = sizeof(err);
        rc = (select(fd + 1, NULL, &wf, NULL, &tv) == 1 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) == 0 && !err) ? 0 : -1;
    }
    if (rc < 0) { close(fd); return -1; }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) & ~O_NONBLOCK);
    struct timeval tv = {3, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    return fd;
}

// POST the webhook; returns the HTTP status (or -1)
static int post_webhook(uint32_t ip, const char *body)
{
    static EXT_RAM_BSS_ATTR char req[1536];                   // worker only; PSRAM
    int n = snprintf(req, sizeof(req),
                     "POST /api/webhook/%s HTTP/1.1\r\nHost: %u.%u.%u.%u:%d\r\nContent-Type: application/json\r\n"
                     "Content-Length: %d\r\nConnection: close\r\n\r\n%s",
                     CONFIG_ORVO_RAMBLE_WEBHOOK, (unsigned)(ip >> 24), (unsigned)(ip >> 16) & 255, (unsigned)(ip >> 8) & 255,
                     (unsigned)ip & 255, CONFIG_ORVO_HA_PORT, (int)strlen(body), body);
    if (n <= 0 || n >= (int)sizeof(req)) return -1;
    int fd = connect_to(ip, CONFIG_ORVO_HA_PORT, 3000);
    if (fd < 0) return -1;
    int status = -1;
    if (send(fd, req, n, 0) == n) {
        char rx[48];
        int got = recv(fd, rx, sizeof(rx) - 1, 0);
        if (got > 12) { rx[got] = 0; sscanf(rx, "HTTP/%*s %d", &status); }
    }
    close(fd);
    return status;
}

// next story from the shuffle bag (kept in NVS so a restart doesn't start the round over); worker only
static int next_story(void)
{
    sui_story_bag_t bag = {0};
    size_t len = sizeof(bag);
    nvs_handle_t h;
    bool open = nvs_open("orvo_scr", NVS_READWRITE, &h) == ESP_OK;
    if (!open || nvs_get_blob(h, "story_bag", &bag, &len) != ESP_OK || len != sizeof(bag)) {
        memset(&bag, 0, sizeof(bag));
        bag.seed = esp_random() | 1u;
        bag.idx = 0xFF;                                     // fresh: start a new round
        bag.last = 0xFF;
    }
    int i = sui_story_bag_next(&bag, sui_story_count());
    if (open) {
        if (nvs_set_blob(h, "story_bag", &bag, sizeof(bag)) == ESP_OK) nvs_commit(h);
        nvs_close(h);
    }
    return i;
}

// copy s into a JSON string body (the stories are plain text; quotes/backslashes escaped just in case)
static void json_story(char *out, size_t cap, const char *s)
{
    size_t n = (size_t)snprintf(out, cap, "{\"story\":\"");
    for (; *s && n + 4 < cap; s++) {
        if (*s == '"' || *s == '\\') out[n++] = '\\';
        out[n++] = (*s == '\n' || *s == '\r') ? ' ' : *s;
    }
    snprintf(out + n, cap - n, "\"}");
}

static volatile int s_last_story = -1;

// scrwork task: WORK_RAMBLE
void scr_ramble_send(int arg)
{
    (void)arg;
    static EXT_RAM_BSS_ATTR char body[1200];                 // worker only; PSRAM
    s_last_us = esp_timer_get_time();
    uint32_t ip = orvo_sat_ha_ip();
    int rc = -1, i = -1;
    if (ip) {
        i = next_story();
        json_story(body, sizeof(body), sui_story(i));
        rc = post_webhook(ip, body);
    }
    s_last_rc = rc;
    s_last_story = i;
    if (rc >= 200 && rc < 300) { ESP_LOGI(TAG, "told Home Assistant to say story %d of %d (HTTP %d)", i + 1, sui_story_count(), rc); return; }
    ESP_LOGW(TAG, "Home Assistant didn't take the story (%s %d)", ip ? "HTTP" : "no HA address", rc);
    face_voice_post(s_voice, FV_EV_RAMBLE, "fail");
}

void scr_ramble_status(cJSON *j)
{
    cJSON *o = cJSON_AddObjectToObject(j, "stories");
    cJSON_AddStringToObject(o, "frequency", sui_ramble_name(s_cfg.ui.ramble));
    cJSON_AddBoolToObject(o, "quiet_at_night", s_cfg.ui.ramble_quiet);
    char t[8];
    snprintf(t, sizeof(t), "%02d:%02d", s_cfg.ui.quiet_start_min / 60, s_cfg.ui.quiet_start_min % 60);
    cJSON_AddStringToObject(o, "quiet_start", t);
    snprintf(t, sizeof(t), "%02d:%02d", s_cfg.ui.quiet_end_min / 60, s_cfg.ui.quiet_end_min % 60);
    cJSON_AddStringToObject(o, "quiet_end", t);
    if (s_rt_init && s_cfg.ui.ramble != SUI_RAMBLE_OFF) cJSON_AddNumberToObject(o, "next_check_min", (int)(s_rt.left_s / 60.f));
    int64_t last = s_last_us;
    if (last) cJSON_AddNumberToObject(o, "last_s_ago", (double)((esp_timer_get_time() - last) / 1000000));
    cJSON_AddNumberToObject(o, "last_http", s_last_rc);
    cJSON_AddNumberToObject(o, "library", sui_story_count());
    if (s_last_story >= 0) cJSON_AddNumberToObject(o, "last_story", s_last_story + 1);
}
