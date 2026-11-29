// sui_set_rows.c -- the Settings rows model: which rows each tab / sub page shows, and their geometry.
#include "sui_settings_priv.h"

void sset_fmt_hm(char *o, size_t n, int min, bool h24)
{
    int h = (min / 60) % 24, mm = min % 60;
    if (h24) snprintf(o, n, "%02d:%02d", h, mm);
    else snprintf(o, n, "%d:%02d %s", h % 12 ? h % 12 : 12, mm, h < 12 ? "AM" : "PM");
}

static void fmt_days(char *o, size_t n, uint8_t d)
{
    static const char *nm[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    d &= 0x7F;
    if (d == 0x7F) { snprintf(o, n, "Every day"); return; }
    if (d == 0x3E) { snprintf(o, n, "Weekdays"); return; }
    if (d == 0x41) { snprintf(o, n, "Weekends"); return; }
    if (!d) { snprintf(o, n, "No days"); return; }
    o[0] = 0;
    for (int i = 0; i < 7; i++) if (d & (1u << i)) {
        size_t l = strlen(o);
        snprintf(o + l, n - l, "%s%s", l ? " " : "", nm[i]);
    }
}

static const char *mode_word(int md)
{
    return md == SUI_MODE_PHOTOS ? "Photos" : md == SUI_MODE_CALENDAR ? "Calendar" : md == SUI_MODE_MUSIC ? "Now Playing" : "Orvo's face";
}

static void rule_line(const sui_cfg_t *c, int i, char *o, size_t n)
{
    char a[16], b[16], d[40];
    const sui_rule_t *r = &c->rules[i];
    sset_fmt_hm(a, sizeof(a), r->start_min, c->h24);
    sset_fmt_hm(b, sizeof(b), r->end_min, c->h24);
    fmt_days(d, sizeof(d), r->days);
    if (r->start_min == r->end_min) snprintf(o, n, "All day \xC2\xB7 %s", d);
    else snprintf(o, n, "%s \xE2\x80\x93 %s \xC2\xB7 %s", a, b, d);
}

int sset_sub_rows_vis(const sui_set_t *s)
{
    if (s->sub == SUI_SUB_TZ) return 10;                   // two columns of five
    if (s->sub == SUI_SUB_LICENSE) return 7;
    return s->sub ? 4 : 5;
}

// the rows of the current section / sub page
int sset_build_rows(const sui_mgr_t *m, const sui_wifi_t *w, row_t *r, int max)
{
    const sui_set_t *s = &m->set;
    const sui_cfg_t *c = &m->cfg;
    int n = 0;
#define NEW(kind, ident, lbl) (memset(&r[n], 0, sizeof(r[n])), r[n].k = (kind), r[n].id = (ident), r[n].label = (lbl), &r[n++])
    row_t *x;
    if (s->sub == SUI_SUB_TZ) {
        for (int i = 0; i < sui_tz_count() && n < max; i++) {
            x = NEW(R_PICK, RID_TZ0 + i, k_tz[i].label);
            x->on = !strcmp(c->tz, k_tz[i].id);
        }
        return n;
    }
    if (s->sub == SUI_SUB_SCHED) {
        for (int i = 0; i < c->n_rules && n < max - 1; i++) {
            x = NEW(R_TOGGLE, RID_RULE0 + i, mode_word(c->rules[i].mode));
            rule_line(c, i, x->sub, sizeof(x->sub));
            x->on = c->rules[i].on;
            x->edit = true;
        }
        if (c->n_rules < SUI_MAX_RULES) {
            x = NEW(R_NAV, RID_RULE_ADD, "Add a time");
            snprintf(x->val, sizeof(x->val), c->n_rules ? "" : "e.g. photos every evening");
        }
        return n;
    }
    if (s->sub == SUI_SUB_RULE) {
        const sui_rule_t *ru = &c->rules[s->rule < c->n_rules ? s->rule : 0];
        x = NEW(R_SEG, RID_R_MODE, "Show");
        x->opts[0] = "Orvo"; x->opts[1] = "Photos"; x->opts[2] = "Calendar"; x->opts[3] = "Music"; x->n_opts = 4;
        x->sel = ru->mode == SUI_MODE_PHOTOS ? 1 : ru->mode == SUI_MODE_CALENDAR ? 2 : ru->mode == SUI_MODE_MUSIC ? 3 : 0;
        x = NEW(R_STEP, RID_R_FROM, "From");
        sset_fmt_hm(x->val, sizeof(x->val), ru->start_min, c->h24);
        x = NEW(R_STEP, RID_R_UNTIL, "Until");
        sset_fmt_hm(x->val, sizeof(x->val), ru->end_min, c->h24);
        if (ru->start_min == ru->end_min) snprintf(x->sub, sizeof(x->sub), "Same as From = all day");
        x = NEW(R_DAYS, RID_R_DAYS, "Days");
        x->v = ru->days;
        return n;
    }
    if (s->sub == SUI_SUB_LICENSE) {
        for (int i = 0; i < sui_notice_count() && n < max; i++) {
            x = NEW(R_INFO, 0, k_notice[i].name);
            snprintf(x->val, sizeof(x->val), "%s", k_notice[i].license);
        }
        return n;
    }
    switch (s->sec) {
    case SUI_SEC_SOUND:
        x = NEW(R_SLIDER, RID_VOLUME, "Volume");
        x->v = c->volume; x->lo = 0; x->hi = 100; x->step = 10;
        snprintf(x->val, sizeof(x->val), "%d%%", c->volume);
        x = NEW(R_TOGGLE, RID_SOUNDS, "Sound effects");
        snprintf(x->sub, sizeof(x->sub), "Little chimes for taps, swipes and keys");
        x->on = c->sounds;
        x = NEW(R_NAV, RID_TEST, "Test the speaker");
        snprintf(x->val, sizeof(x->val), "Play a sound");
        x = NEW(R_TOGGLE, RID_QUIET, "Quiet mode");
        snprintf(x->sub, sizeof(x->sub), "No voice, sounds or stories; replies on screen");
        x->on = c->quiet;
        break;
    case SUI_SEC_DISPLAY: {
        x = NEW(R_SLIDER, RID_BRIGHT, "Brightness");
        x->v = c->brightness; x->lo = 10; x->hi = 100; x->step = 10;
        snprintf(x->val, sizeof(x->val), "%d%%", c->brightness);
        x = NEW(R_TOGGLE, RID_IDLE, "Photo slideshow");
        snprintf(x->sub, sizeof(x->sub), "Shows your photos when nobody is using Orvo");
        x->on = c->idle_photos;
        x = NEW(R_SEG, RID_IDLE_AFTER, "Start it after");
        x->opts[0] = "1 min"; x->opts[1] = "5 min"; x->opts[2] = "15 min"; x->opts[3] = "30 min"; x->n_opts = 4;
        x->sel = 3;
        for (int i = 0; i < 4; i++) if (c->idle_s <= k_idle_opts[i]) { x->sel = i; break; }
        x->dim = !c->idle_photos;
        x = NEW(R_TOGGLE, RID_PCLOCK, "Clock on photos");
        x->on = c->photo_clock;
        x = NEW(R_TOGGLE, RID_SCHED_ON, "Screen schedule");
        snprintf(x->sub, sizeof(x->sub), "Switch screens by the time of day");
        x->on = c->schedule_on;
        x = NEW(R_NAV, RID_SCHED_EDIT, "Edit the schedule");
        if (c->n_rules == 1) snprintf(x->val, sizeof(x->val), "1 time");
        else snprintf(x->val, sizeof(x->val), "%d times", c->n_rules);
        x->dim = !c->schedule_on;
        break;
    }
    case SUI_SEC_VOICE:
        x = NEW(R_TOGGLE, RID_MIC, "Microphone");
        snprintf(x->sub, sizeof(x->sub), "%s", c->privacy ? "Off while privacy mode is on" :
                 (c->mic_off ? "Off: Orvo can't hear anything" : "On: Orvo can hear the wake word"));
        x->on = !c->mic_off && !c->privacy;
        x->dim = c->privacy;
        x = NEW(R_TOGGLE, RID_WAKE, "Wake word");
        snprintf(x->sub, sizeof(x->sub), "%s", c->wake_on ? "Say the wake word to talk to Orvo" : "Off: tap Orvo's face to talk");
        x->on = c->wake_on;
        x = NEW(R_SEG, RID_LISTEN, "Time to speak");
        for (int i = 0; i < SUI_LISTEN_COUNT; i++) x->opts[i] = sui_listen_label(i);
        x->n_opts = SUI_LISTEN_COUNT;
        x->sel = c->listen_wait < SUI_LISTEN_COUNT ? c->listen_wait : SUI_LISTEN_OFF;
        snprintf(x->sub, sizeof(x->sub), "%s",
                 c->listen_wait == SUI_LISTEN_OFF ? "Off: start talking right after the wake word"
                                                  : "How long Orvo waits for you to start talking");
        x = NEW(R_TOGGLE, RID_PRIV, "Privacy mode");
        snprintf(x->sub, sizeof(x->sub), "Mic off, no captions, nothing sent");
        x->on = c->privacy;
        x = NEW(R_NAV, RID_PRIV_INFO, "What Orvo sends");
        snprintf(x->val, sizeof(x->val), "Read");
        x = NEW(R_SEG, RID_RAMBLE, "Stories");
        for (int i = 0; i < SUI_RAMBLE_COUNT; i++) x->opts[i] = sui_ramble_label(i);
        x->n_opts = SUI_RAMBLE_COUNT;
        x->sel = c->ramble < SUI_RAMBLE_COUNT ? c->ramble : SUI_RAMBLE_SOMETIMES;
        x = NEW(R_TOGGLE, RID_RAMBLE_QUIET, "Quiet at night");
        {
            char a[16], b[16];
            sset_fmt_hm(a, sizeof(a), c->quiet_start_min, c->h24);
            sset_fmt_hm(b, sizeof(b), c->quiet_end_min, c->h24);
            snprintf(x->sub, sizeof(x->sub), "No stories from %s to %s", a, b);
        }
        x->on = c->ramble_quiet;
        x->dim = c->ramble == SUI_RAMBLE_OFF;
        x = NEW(R_NAV, RID_RAMBLE_NOW, "Tell me one now");
        snprintf(x->val, sizeof(x->val), c->quiet ? "Quiet mode is on" : "Story time");
        x->dim = c->quiet;
        break;
    case SUI_SEC_TIME: {
        x = NEW(R_NAV, RID_TZ, "Time zone");
        int z = sui_tz_find(c->tz);
        snprintf(x->val, sizeof(x->val), "%s", z >= 0 ? k_tz[z].label : "Custom");
        x = NEW(R_TOGGLE, RID_H24, "24-hour clock");
        snprintf(x->sub, sizeof(x->sub), "%s", c->h24 ? "Times look like 21:30" : "Times look like 9:30 PM");
        x->on = c->h24;
        x = NEW(R_INFO, RID_TIME, "It's now");
        if (m->time_valid) {
            char t[16];
            sset_fmt_hm(t, sizeof(t), m->minute, c->h24);
            snprintf(x->val, sizeof(x->val), "%s \xC2\xB7 set from the internet", t);
        } else snprintf(x->val, sizeof(x->val), "Waiting for the internet\xE2\x80\xA6");
        break;
    }
    case SUI_SEC_HA: {
        bool conn = w && w->connected;
        x = NEW(R_INFO, RID_HA_STATUS, "Status");
        snprintf(x->val, sizeof(x->val), "%s", w && w->ha_paired ? "Connected" : (conn ? "Waiting for Home Assistant" : "Orvo is offline"));
        x->on = w && w->ha_paired;
        x = NEW(R_INFO, RID_HA_HOST, "Host");
        snprintf(x->val, sizeof(x->val), "%s", conn ? w->ip : "\xE2\x80\x94");
        x = NEW(R_INFO, RID_HA_PORT, "Port");
        snprintf(x->val, sizeof(x->val), "%d", w && w->port ? w->port : 10700);
        x = NEW(R_INFO, RID_HA_NAME, "Name on your network");
        snprintf(x->val, sizeof(x->val), "%s", w && w->host[0] ? w->host : "orvo.local");
        x = NEW(R_NAV, RID_HA_HOW, "How to pair");
        snprintf(x->val, sizeof(x->val), "Wyoming Protocol");
        break;
    }
    case SUI_SEC_ABOUT:
        x = NEW(R_INFO, RID_AB_NAME, "Name");
        snprintf(x->val, sizeof(x->val), "Orvo");
        x = NEW(R_INFO, RID_AB_FW, "Firmware");
        snprintf(x->val, sizeof(x->val), "%s", w && w->fw[0] ? w->fw : "\xE2\x80\x94");
        x = NEW(R_INFO, RID_AB_IP, "IP address");
        snprintf(x->val, sizeof(x->val), "%s", w && w->connected ? w->ip : "Not connected");
        x = NEW(R_INFO, RID_AB_MAC, "MAC address");
        snprintf(x->val, sizeof(x->val), "%s", w && w->mac[0] ? w->mac : "\xE2\x80\x94");
        x = NEW(R_INFO, RID_AB_SRC, "Source code");
        snprintf(x->val, sizeof(x->val), "%s", w && w->source_url[0] ? w->source_url : "github.com");
        x = NEW(R_NAV, RID_AB_LIC, "Open-source licenses");
        snprintf(x->val, sizeof(x->val), "%d notices", sui_notice_count());
        break;
    default: break;
    }
#undef NEW
    return n;
}

void sset_seg_geom(const row_t *r, float *xs, float *ws)
{
    float x = CTL_R;
    for (int i = r->n_opts - 1; i >= 0; i--) {
        float w = sui_text_w(&g_sui_font_small, r->opts[i]) + 36;
        if (w < 72) w = 72;
        x -= w;
        xs[i] = x; ws[i] = w;
        x -= 6;
    }
}
