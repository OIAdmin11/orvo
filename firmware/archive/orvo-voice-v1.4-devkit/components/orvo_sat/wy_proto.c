// wy_proto.c -- Wyoming event reader/writer (see wy_proto.h).
#include "wy_proto.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

void wy_reader_init(wy_reader_t *r, int fd)
{
    r->fd = fd;
    r->len = r->pos = 0;
}

bool wy_reader_has_buffered(const wy_reader_t *r) { return r->pos < r->len; }

static int fill(wy_reader_t *r)
{
    if (r->pos > 0 && r->pos == r->len) r->pos = r->len = 0;
    if (r->len == (int)sizeof(r->buf)) {          // compact
        memmove(r->buf, r->buf + r->pos, r->len - r->pos);
        r->len -= r->pos;
        r->pos = 0;
    }
    for (;;) {
        ssize_t n = recv(r->fd, r->buf + r->len, sizeof(r->buf) - r->len, 0);
        if (n > 0) { r->len += (int)n; return 1; }
        if (n == 0) return 0;
        if (errno == EINTR) continue;
        return -1;
    }
}

static int read_exact(wy_reader_t *r, uint8_t *dst, size_t n)
{
    size_t got = 0;
    while (got < n) {
        if (r->pos == r->len) {
            r->pos = r->len = 0;
            int f = fill(r);
            if (f <= 0) return f == 0 ? -1 : -1;
        }
        size_t take = (size_t)(r->len - r->pos);
        if (take > n - got) take = n - got;
        memcpy(dst + got, r->buf + r->pos, take);
        r->pos += (int)take;
        got += take;
    }
    return 1;
}

// read a '\n'-terminated line into a malloc'd, NUL-terminated buffer
static int read_line(wy_reader_t *r, char **out)
{
    size_t cap = 512, n = 0;
    char *line = malloc(cap);
    if (!line) return -1;
    for (;;) {
        if (r->pos == r->len) {
            r->pos = r->len = 0;
            int f = fill(r);
            if (f <= 0) { free(line); return (f == 0 && n == 0) ? 0 : -1; }
        }
        uint8_t *start = r->buf + r->pos;
        uint8_t *nl = memchr(start, '\n', r->len - r->pos);
        size_t take = nl ? (size_t)(nl - start) : (size_t)(r->len - r->pos);
        if (n + take + 1 > WY_MAX_LINE) { free(line); return -1; }
        if (n + take + 1 > cap) {
            while (n + take + 1 > cap) cap *= 2;
            char *nb = realloc(line, cap);
            if (!nb) { free(line); return -1; }
            line = nb;
        }
        memcpy(line + n, start, take);
        n += take;
        r->pos += (int)take + (nl ? 1 : 0);
        if (nl) break;
    }
    line[n] = 0;
    *out = line;
    return 1;
}

int wy_read_event(wy_reader_t *r, wy_event_t *ev)
{
    memset(ev, 0, sizeof(*ev));
    char *line = NULL;
    int rc;
    do {                                       // skip blank lines
        free(line);
        line = NULL;
        rc = read_line(r, &line);
        if (rc <= 0) return rc;
    } while (line[0] == 0 || (line[0] == '\r' && line[1] == 0));

    cJSON *hdr = cJSON_Parse(line);
    free(line);
    if (!hdr || !cJSON_IsObject(hdr)) { cJSON_Delete(hdr); return -1; }
    const cJSON *jt = cJSON_GetObjectItemCaseSensitive(hdr, "type");
    if (!cJSON_IsString(jt)) { cJSON_Delete(hdr); return -1; }
    snprintf(ev->type, sizeof(ev->type), "%s", jt->valuestring);

    cJSON *data = cJSON_DetachItemFromObjectCaseSensitive(hdr, "data");
    if (!data || !cJSON_IsObject(data)) { cJSON_Delete(data); data = cJSON_CreateObject(); }
    const cJSON *jdl = cJSON_GetObjectItemCaseSensitive(hdr, "data_length");
    const cJSON *jpl = cJSON_GetObjectItemCaseSensitive(hdr, "payload_length");
    long dl = cJSON_IsNumber(jdl) ? (long)jdl->valuedouble : 0;
    long pl = cJSON_IsNumber(jpl) ? (long)jpl->valuedouble : 0;
    cJSON_Delete(hdr);
    if (dl < 0 || dl > WY_MAX_DATA || pl < 0 || pl > WY_MAX_PAYLOAD) { cJSON_Delete(data); return -1; }

    if (dl > 0) {
        char *db = malloc((size_t)dl + 1);
        if (!db || read_exact(r, (uint8_t *)db, (size_t)dl) <= 0) { free(db); cJSON_Delete(data); return -1; }
        db[dl] = 0;
        cJSON *extra = cJSON_Parse(db);
        free(db);
        if (cJSON_IsObject(extra)) {           // merge, like wyoming's data_dict.update()
            cJSON *it = extra->child;
            while (it) {
                cJSON *next = it->next;
                cJSON *item = cJSON_DetachItemViaPointer(extra, it);
                cJSON_DeleteItemFromObjectCaseSensitive(data, item->string);
                cJSON_AddItemToObject(data, item->string, item);
                it = next;
            }
        }
        cJSON_Delete(extra);
    }
    ev->data = data;
    if (pl > 0) {
        ev->payload = malloc((size_t)pl);
        if (!ev->payload || read_exact(r, ev->payload, (size_t)pl) <= 0) { wy_event_free(ev); return -1; }
        ev->payload_len = (uint32_t)pl;
    }
    return 1;
}

void wy_event_free(wy_event_t *ev)
{
    cJSON_Delete(ev->data);
    free(ev->payload);
    ev->data = NULL;
    ev->payload = NULL;
    ev->payload_len = 0;
}

static int send_all(int fd, const void *buf, size_t n)
{
    const uint8_t *p = buf;
    while (n) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

int wy_write_event(int fd, const char *type, const cJSON *data, const void *payload, uint32_t payload_len)
{
    if (fd < 0) return -1;
    char *data_s = NULL;
    size_t data_n = 0;
    if (data && data->child) {
        data_s = cJSON_PrintUnformatted(data);
        if (!data_s) return -1;
        data_n = strlen(data_s);
    }
    char hdr[256];
    int hn = snprintf(hdr, sizeof(hdr), "{\"type\":\"%s\",\"version\":\"%s\"", type, WY_VERSION);
    if (data_n) hn += snprintf(hdr + hn, sizeof(hdr) - hn, ",\"data_length\":%u", (unsigned)data_n);
    if (payload && payload_len) hn += snprintf(hdr + hn, sizeof(hdr) - hn, ",\"payload_length\":%u", (unsigned)payload_len);
    hn += snprintf(hdr + hn, sizeof(hdr) - hn, "}\n");
    int rc = send_all(fd, hdr, (size_t)hn);
    if (!rc && data_n) rc = send_all(fd, data_s, data_n);
    if (!rc && payload && payload_len) rc = send_all(fd, payload, payload_len);
    free(data_s);
    return rc;
}

const char *wy_get_str(const wy_event_t *ev, const char *key, const char *dflt)
{
    const cJSON *j = ev->data ? cJSON_GetObjectItemCaseSensitive(ev->data, key) : NULL;
    return cJSON_IsString(j) ? j->valuestring : dflt;
}

double wy_get_num(const wy_event_t *ev, const char *key, double dflt)
{
    const cJSON *j = ev->data ? cJSON_GetObjectItemCaseSensitive(ev->data, key) : NULL;
    return cJSON_IsNumber(j) ? j->valuedouble : dflt;
}
