// sui_cal.c -- calendar model. The home hub pushes events to Orvo (POST /calendar), so Orvo
// needs no account or token: see homeassistant/packages/orvo_screen.yaml.
#include "screen_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"

static const uint32_t k_palette[] = {0x3FD3A6, 0xE9A55C, 0xF27C7C, 0x6FB6F2, 0xB59CF0, 0xF2CF5B, 0x7ADB8A, 0xF29AC9};

static int64_t days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

int64_t sui_parse_iso(const char *s, bool *all_day)
{
    if (all_day) *all_day = false;
    if (!s) return 0;
    int Y = 0, M = 0, D = 0, h = 0, mi = 0, se = 0, n = 0;
    if (sscanf(s, "%4d-%2d-%2d%n", &Y, &M, &D, &n) != 3) return 0;
    const char *p = s + n;
    if (*p != 'T' && *p != ' ') {                              // date only: all-day, local midnight
        if (all_day) *all_day = true;
        struct tm tm = {.tm_year = Y - 1900, .tm_mon = M - 1, .tm_mday = D, .tm_isdst = -1};
        return (int64_t)mktime(&tm);
    }
    p++;
    int k = 0;
    if (sscanf(p, "%2d:%2d%n", &h, &mi, &k) != 2) return 0;
    p += k;
    if (*p == ':') { p++; se = atoi(p); while (*p >= '0' && *p <= '9') p++; }
    if (*p == '.') { p++; while (*p >= '0' && *p <= '9') p++; }
    if (*p == 'Z' || *p == '+' || *p == '-') {
        int off = 0;
        if (*p != 'Z') {
            int sign = *p == '-' ? -1 : 1, oh = 0, om = 0;
            p++;
            oh = (p[0] - '0') * 10 + (p[1] - '0');
            p += 2;
            if (*p == ':') p++;
            if (p[0] >= '0' && p[0] <= '9') om = (p[0] - '0') * 10 + (p[1] - '0');
            off = sign * (oh * 3600 + om * 60);
        }
        return days_from_civil(Y, (unsigned)M, (unsigned)D) * 86400 + h * 3600 + mi * 60 + se - off;
    }
    struct tm tm = {.tm_year = Y - 1900, .tm_mon = M - 1, .tm_mday = D, .tm_hour = h, .tm_min = mi, .tm_sec = se, .tm_isdst = -1};
    return (int64_t)mktime(&tm);
}

static uint32_t hash_color(const char *id)
{
    uint32_t h = 2166136261u;
    for (; *id; id++) h = (h ^ (uint8_t)*id) * 16777619u;
    return k_palette[h % (sizeof(k_palette) / sizeof(k_palette[0]))];
}

static int find_cal(sui_calendar_t *c, const char *id)
{
    for (int i = 0; i < c->n_cals; i++) if (!strcmp(c->cals[i].id, id)) return i;
    if (c->n_cals >= SUI_CAL_MAX_CALS) return -1;
    sui_cal_src_t *s = &c->cals[c->n_cals];
    memset(s, 0, sizeof(*s));
    snprintf(s->id, sizeof(s->id), "%s", id);
    const char *nm = strchr(id, '.') ? strchr(id, '.') + 1 : id;
    snprintf(s->name, sizeof(s->name), "%s", nm);
    s->color = k_palette[c->n_cals % (sizeof(k_palette) / sizeof(k_palette[0]))];
    (void)hash_color;
    s->selected = true;
    return c->n_cals++;
}

static int cmp_ev(const void *a, const void *b)
{
    const sui_event_t *x = a, *y = b;
    if (x->all_day != y->all_day && x->start / 86400 == y->start / 86400) return x->all_day ? -1 : 1;
    return x->start < y->start ? -1 : (x->start > y->start ? 1 : 0);
}

static void copy_clean(char *dst, size_t n, const char *src)
{
    size_t o = 0;
    for (; src && *src && o + 1 < n; src++) dst[o++] = (*src == '\n' || *src == '\r' || *src == '\t') ? ' ' : *src;
    dst[o] = 0;
    // don't leave a cut UTF-8 sequence at the end
    while (o > 0 && ((unsigned char)dst[o - 1] & 0xC0) == 0x80) o--;
    if (o > 0 && ((unsigned char)dst[o - 1] & 0xC0) == 0xC0) dst[o - 1] = 0;
}

int sui_calendar_parse(sui_calendar_t *c, const char *json, int64_t *now_out)
{
    if (now_out) *now_out = 0;
    cJSON *root = cJSON_Parse(json);
    if (!root) return -1;
    sui_calendar_t *n = calloc(1, sizeof(*n));
    if (!n) { cJSON_Delete(root); return -1; }
    // keep the previous selection flags
    cJSON *now = cJSON_GetObjectItem(root, "now");
    if (cJSON_IsNumber(now) && now_out) *now_out = (int64_t)now->valuedouble;
    cJSON *cals = cJSON_GetObjectItem(root, "calendars"), *it;
    cJSON_ArrayForEach(it, cals) {
        cJSON *id = cJSON_GetObjectItem(it, "id"), *nm = cJSON_GetObjectItem(it, "name"), *col = cJSON_GetObjectItem(it, "color");
        if (!cJSON_IsString(id)) continue;
        int k = find_cal(n, id->valuestring);
        if (k < 0) continue;
        if (cJSON_IsString(nm) && nm->valuestring[0]) copy_clean(n->cals[k].name, sizeof(n->cals[k].name), nm->valuestring);
        if (cJSON_IsString(col) && col->valuestring[0] == '#') n->cals[k].color = (uint32_t)strtoul(col->valuestring + 1, NULL, 16);
    }
    cJSON *evs = cJSON_GetObjectItem(root, "events");
    cJSON_ArrayForEach(it, evs) {
        if (n->n_events >= SUI_CAL_MAX_EVENTS) break;
        cJSON *cal = cJSON_GetObjectItem(it, "cal"), *sm = cJSON_GetObjectItem(it, "summary");
        cJSON *st = cJSON_GetObjectItem(it, "start"), *en = cJSON_GetObjectItem(it, "end");
        cJSON *loc = cJSON_GetObjectItem(it, "location");
        if (!cJSON_IsString(st)) continue;
        sui_event_t *e = &n->ev[n->n_events];
        bool ad = false, ad2 = false;
        e->start = sui_parse_iso(st->valuestring, &ad);
        if (!e->start) continue;
        e->end = cJSON_IsString(en) ? sui_parse_iso(en->valuestring, &ad2) : e->start + (ad ? 86400 : 3600);
        if (e->end < e->start) e->end = e->start;
        e->all_day = ad;
        int k = find_cal(n, cJSON_IsString(cal) ? cal->valuestring : "calendar.default");
        e->cal = (uint8_t)(k < 0 ? 0 : k);
        copy_clean(e->title, sizeof(e->title), cJSON_IsString(sm) && sm->valuestring[0] ? sm->valuestring : "Busy");
        copy_clean(e->where, sizeof(e->where), cJSON_IsString(loc) ? loc->valuestring : "");
        n->n_events++;
    }
    cJSON_Delete(root);
    qsort(n->ev, n->n_events, sizeof(n->ev[0]), cmp_ev);
    // carry over which calendars were switched off
    for (int i = 0; i < n->n_cals; i++)
        for (int j = 0; j < c->n_cals; j++)
            if (!strcmp(n->cals[i].id, c->cals[j].id)) n->cals[i].selected = c->cals[j].selected;
    n->updated = now_out && *now_out ? *now_out : (int64_t)time(NULL);
    int count = n->n_events;
    *c = *n;
    free(n);
    return count;
}

void sui_calendar_select(sui_calendar_t *c, const char *csv)
{
    for (int i = 0; i < c->n_cals; i++) {
        if (!csv || !*csv) { c->cals[i].selected = true; continue; }
        const char *p = strstr(csv, c->cals[i].id);
        size_t l = strlen(c->cals[i].id);
        bool hit = false;
        while (p) {
            bool startok = p == csv || p[-1] == ',' || p[-1] == ' ';
            bool endok = p[l] == 0 || p[l] == ',';
            if (startok && endok) { hit = true; break; }
            p = strstr(p + 1, c->cals[i].id);
        }
        c->cals[i].selected = hit;
    }
}
