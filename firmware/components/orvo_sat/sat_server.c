// sat_server.c -- TCP server for Home Assistant.
//
// Home Assistant opens two kinds of connections to a Wyoming satellite:
//   * the satellite connection (sends run-satellite, then streams the pipeline), and
//   * short side connections from its device coordinator every ~30 s: describe -> info -> close.
// fw <= 1.5.1 treated every new connection as a replacement, so each info poll dropped the
// satellite (and any reply that was playing). Now a new connection is a "side" connection until
// it asks for more than describe/ping; only then does it take over the satellite role.
#include "sat_priv.h"
#include <sys/time.h>

#define SIDE_IDLE_MS 10000          // close a quiet side connection after this

static struct {
    int fd;
    wy_reader_t *rd;
    int64_t last_ms;
} s_side = {.fd = -1};

static void drop_client(const char *why)
{
    pthread_mutex_lock(&g_sat.wmu);
    if (g_sat.client_fd >= 0) {
        close(g_sat.client_fd);
        g_sat.client_fd = -1;
    }
    g_sat.generation++;
    pthread_mutex_unlock(&g_sat.wmu);
    g_sat.streaming = false;
    g_sat.sat_running = false;
    g_sat.rerun_at_ms = 0;
    pthread_mutex_lock(&g_sat.rmu);
    bool had_remote = g_sat.remote_active;
    g_sat.remote_active = g_sat.remote_stop_pending = false;
    sat_ring_clear_locked();
    pthread_mutex_unlock(&g_sat.rmu);
    sat_log("Home Assistant disconnected (%s)%s", why, had_remote ? ", reply audio dropped" : "");
    sat_post(FV_EV_DISCONNECTED, NULL);
}

static void set_client(int fd, wy_reader_t *rd)
{
    pthread_mutex_lock(&g_sat.wmu);
    g_sat.client_fd = fd;
    g_sat.generation++;
    pthread_mutex_unlock(&g_sat.wmu);
    rd->fd = fd;
}

static void side_close(void)
{
    if (s_side.fd >= 0) close(s_side.fd);
    s_side.fd = -1;
}

// one event on a side connection: answer describe/ping there; anything else promotes it
static void side_event(wy_reader_t **rdp)
{
    wy_event_t ev;
    int rc = wy_read_event(s_side.rd, &ev);
    if (rc <= 0) { side_close(); return; }
    s_side.last_ms = sat_now_ms();
    if (!strcmp(ev.type, "describe") || !strcmp(ev.type, "ping")) {
        cJSON *d = !strcmp(ev.type, "describe") ? sat_info_json() : cJSON_CreateObject();
        if (wy_write_event(s_side.fd, !strcmp(ev.type, "describe") ? "info" : "pong", d, NULL, 0)) side_close();
        cJSON_Delete(d);
        wy_event_free(&ev);
        return;
    }
    // the side connection wants to be the satellite (e.g. HA restarted and the old link is stale)
    if (g_sat.client_fd >= 0) drop_client("replaced by new connection");
    int fd = s_side.fd;
    s_side.fd = -1;
    struct timeval tv = {0, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    wy_reader_t *tmp = *rdp;            // swap the readers: keeps what is already buffered
    *rdp = s_side.rd;
    s_side.rd = tmp;
    set_client(fd, *rdp);
    sat_log("Home Assistant took over the satellite connection");
    sat_handle_event(&ev);
    wy_event_free(&ev);
}

static void accept_one(wy_reader_t *rd)
{
    struct sockaddr_in peer;
    socklen_t pl = sizeof(peer);
    int nfd = accept(g_sat.listen_fd, (struct sockaddr *)&peer, &pl);
    if (nfd < 0) return;
    int one = 1;
    setsockopt(nfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    uint32_t ip = ntohl(peer.sin_addr.s_addr);
    if (g_sat.client_fd < 0) {
        wy_reader_init(rd, nfd);
        set_client(nfd, rd);
        sat_log("Home Assistant connected from %u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16) & 255,
                (unsigned)(ip >> 8) & 255, (unsigned)ip & 255);
        return;
    }
    side_close();                       // at most one side connection
    struct timeval tv = {2, 0};         // a side peer can never stall the server thread for long
    setsockopt(nfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    wy_reader_init(s_side.rd, nfd);
    s_side.fd = nfd;
    s_side.last_ms = sat_now_ms();
}

static void client_event(wy_reader_t *rd)
{
    wy_event_t ev;
    int rc = wy_read_event(rd, &ev);
    if (rc <= 0) drop_client(rc == 0 ? "closed" : "read error");
    else { sat_handle_event(&ev); wy_event_free(&ev); }
}

static void housekeeping(int64_t n)
{
    if (g_sat.rerun_at_ms && n >= g_sat.rerun_at_ms) {
        g_sat.rerun_at_ms = 0;
        if (g_sat.sat_running) sat_send_run_pipeline();
    }
    if (g_sat.alarm_until_ms) {
        if (n >= g_sat.alarm_until_ms) g_sat.alarm_until_ms = 0;
        else if (n >= g_sat.alarm_next_ms) {
            sat_push_tone(988.f, 1319.f, 260, 9000.f);
            g_sat.alarm_next_ms = n + 700;
        }
    }
    if (s_side.fd >= 0 && n - s_side.last_ms > SIDE_IDLE_MS) side_close();
}

void *sat_server_thread(void *arg)
{
    (void)arg;
    wy_reader_t *rd = calloc(1, sizeof(*rd));
    s_side.rd = calloc(1, sizeof(*s_side.rd));
    if (!rd || !s_side.rd) { sat_log("server: out of memory"); return NULL; }
    for (;;) {
        housekeeping(sat_now_ms());
        int cfd = g_sat.client_fd;
        if (cfd >= 0 && wy_reader_has_buffered(rd)) { client_event(rd); continue; }
        if (s_side.fd >= 0 && wy_reader_has_buffered(s_side.rd)) { side_event(&rd); continue; }
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(g_sat.listen_fd, &rf);
        int maxfd = g_sat.listen_fd;
        if (cfd >= 0) { FD_SET(cfd, &rf); if (cfd > maxfd) maxfd = cfd; }
        if (s_side.fd >= 0) { FD_SET(s_side.fd, &rf); if (s_side.fd > maxfd) maxfd = s_side.fd; }
        struct timeval tv = {0, 100 * 1000};
        int sr = select(maxfd + 1, &rf, NULL, NULL, &tv);
        if (sr < 0) { if (errno != EINTR) usleep(100 * 1000); continue; }
        if (sr == 0) continue;
        if (FD_ISSET(g_sat.listen_fd, &rf)) accept_one(rd);
        if (cfd >= 0 && cfd == g_sat.client_fd && FD_ISSET(cfd, &rf)) client_event(rd);
        if (s_side.fd >= 0 && FD_ISSET(s_side.fd, &rf)) side_event(&rd);
    }
    return NULL;
}
