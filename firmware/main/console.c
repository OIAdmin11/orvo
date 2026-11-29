// console.c -- serial console commands (":wifi", ":status", ":face", ":screen", ":music", ":diag",
// ":tap") and the help text. Lines arrive from input.c (UART console task).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "console.h"
#include "diag.h"
#include "face_core.h"
#include "input.h"
#include "music_app.h"
#include "net.h"
#include "audio_p4.h"
#include "orvo_sat.h"
#include "screen_app.h"
#include "screen_ui.h"

void console_print_help(void)
{
    printf("\n=== Orvo controls ===\n"
           "  q       next expression (in order) + reset random timer   (BOOT button does the same%s)\n"
           "  1..6    jump: 1 happy, 2 fierce, 3 sleepy, 4 talking, 5 drinking, 6 thinking\n"
           "  7 / 8   preview the voice faces: 7 listening, 8 confused\n"
           "  p       pause / resume the random scheduler\n"
           "  r       pick a random expression now\n"
           "  h or ?  this help\n"
           "  :wifi <ssid> <password>   save Wi-Fi credentials (NVS) and reconnect\n"
           "  :forget                   erase saved Wi-Fi credentials (the screen opens Settings > Wi-Fi)\n"
           "  :status                   network / Home Assistant status\n"
           "  :face <name> [seconds]    show a face (%s; 'idle' = back to normal)\n"
           "  :screen [status|config]   screen mode status / settings (JSON)\n"
           "  :screen <face|photos|calendar|music|settings> [pin]   show a screen;  :screen <next|prev|pause|resume|pin|unpin|clear>\n"
           "  :music [status|config]    music player state;  :music <play|pause|next|prev|stop>, :music volume 40, :music seek -30\n"
           "  :ramble [now|off|rarely|sometimes|often]   Orvo's stories: tell one now / how often\n"
           "  :quiet [on|off]  quiet mode: no voice, chimes or stories (wake word still listens)\n"
           "  :listen [off|short|normal|patient]  how long Orvo waits for you to start talking\n"
           "  :diag                     last restart reason, free RAM / PSRAM, stack left per task\n"
           "  :audio                    speaker / mic gain chain and levels since the last :audio\n"
           "  :link [ps|proto|bw|probe]  Wi-Fi link details / tuning; probe on = log slow pings to the router\n"
           "  :tap <x> <y>, :long <x> <y>, :swipe <left|right|up|down>   touch the screen from the console (tests)\n"
           "Voice: say \"%s\" (wake word is chosen in your HA Assist pipeline).\n"
           "Web: http://orvo.local/ (dashboard)  --  API: /status, /face?e=<name>&hold=<s>, /screen?mode=<m>\n\n",
#if CONFIG_ORVO_NET_ETHERNET
           " -- disabled with Ethernet",
#else
           "",
#endif
           app_face_names(),
           !strcmp(WAKE_NAME, "hey_orvo") ? "Hey Orvo" : (!strcmp(WAKE_NAME, "okay_nabu") ? "Okay Nabu" : "Hey Jarvis"));
}

// Strip one pair of surrounding double quotes (":wifi MyWiFi \"pa ss\"" -> pa ss) and
// trailing CR/LF. Everything else (spaces, symbols, inner quotes) is kept verbatim.
static void unquote(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        memmove(s, s + 1, n - 2);
        s[n - 2] = 0;
    }
}

static void on_line(const char *line)
{
    while (*line == ' ') line++;
    if (!strncmp(line, "wifi ", 5)) {
        char ssid[33] = {0}, pass[66] = {0};
        const char *p = line + 5;
        while (*p == ' ') p++;
        int i = 0;
        if (*p == '"') {                   // :wifi "My Network" password
            p++;
            while (*p && *p != '"' && i < 32) ssid[i++] = *p++;
            if (*p == '"') p++;
        } else {
            while (*p && *p != ' ' && i < 32) ssid[i++] = *p++;
        }
        while (*p == ' ') p++;
        snprintf(pass, sizeof(pass), "%s", p);
        unquote(pass);                     // :wifi MyWiFi "my pass"  ==  :wifi MyWiFi my pass
        if (!ssid[0]) { printf("usage: :wifi <ssid> <password>   (quote either one if it has spaces)\n"); return; }
        if (strlen(pass) > 64) { printf("password too long (max 64 characters)\n"); return; }
        if (pass[0] && strlen(pass) < 8) printf("warning: WPA passwords are 8..64 characters; got %u\n", (unsigned)strlen(pass));
        printf("saving Wi-Fi \"%s\" (password %u characters)\n", ssid, (unsigned)strlen(pass));
        net_set_wifi(ssid, pass);
    } else if (!strcmp(line, "forget")) {
        net_forget_wifi();
    } else if (!strcmp(line, "status")) {
        net_print_status();
        printf("home assistant: %s, wake word hint: %s, timers: %d, face: %s\n",
               orvo_sat_connected() ? (orvo_sat_streaming() ? "connected, streaming" : "connected") : "not connected",
               WAKE_NAME, orvo_sat_active_timers(), face_expr_name(app_face_current()));
    } else if (!strncmp(line, "face", 4) && (line[4] == ' ' || line[4] == 0)) {
        char name[32] = {0};
        float hold = -1.f;
        const char *p = line + 4;
        while (*p == ' ') p++;
        int i = 0;
        while (*p && *p != ' ' && i < (int)sizeof(name) - 1) name[i++] = *p++;
        while (*p == ' ') p++;
        if (*p) hold = strtof(p, NULL);
        face_expr_t e;
        if (!name[0] || !app_face_parse(name, &e)) {
            printf("usage: :face <name> [seconds]   names: %s, idle\n", app_face_names());
            return;
        }
        app_face_request(e, hold, "console :face");
    } else if (!strncmp(line, "screen", 6) && (line[6] == ' ' || line[6] == 0)) {
        const char *p = line + 6;
        while (*p == ' ') p++;
        char msg[96];
        if (!*p || !strcmp(p, "status")) {
            char *s = screen_app_status_json();
            printf("%s\n", s ? s : "{}");
            free(s);
            return;
        }
        if (!strcmp(p, "config")) {
            char *s = screen_app_config_json();
            printf("%s\n", s ? s : "{}");
            free(s);
            return;
        }
        bool is_mode = !strncmp(p, "face", 4) || !strncmp(p, "photos", 6) || !strncmp(p, "calendar", 8) || !strncmp(p, "music", 5) ||
                       !strncmp(p, "settings", 8) || !strncmp(p, "wifi", 4);
        bool pin = strstr(p, " pin") != NULL;
        char word[16] = {0};
        sscanf(p, "%15s", word);
        esp_err_t e = screen_app_command(is_mode ? word : NULL, is_mode ? NULL : word, is_mode ? (pin ? 1 : -1) : -1, 0.f,
                                         "remote", msg, sizeof(msg));
        printf("screen: %s%s\n", e == ESP_OK ? "" : "error: ", msg);
    } else if (!strncmp(line, "music", 5) && (line[5] == ' ' || line[5] == 0)) {
        const char *p = line + 5;
        while (*p == ' ') p++;
        if (!*p || !strcmp(p, "status") || !strcmp(p, "config")) {
            char *s = !strcmp(p, "config") ? music_app_config_json() : music_app_status_json();
            printf("%s\n", s ? s : "{}");
            free(s);
            return;
        }
        char word[16] = {0};
        int arg = 0;
        sscanf(p, "%15s %d", word, &arg);
        char msg[96];
        esp_err_t e = music_app_command(word, arg, msg, sizeof(msg));
        printf("music: %s%s\n", e == ESP_OK ? "" : "error: ", msg);
    } else if (!strncmp(line, "ramble", 6) && (line[6] == ' ' || line[6] == 0)) {
        const char *p = line + 6;
        while (*p == ' ') p++;
        uint8_t f;
        if (!strcmp(p, "now")) { scr_ramble_now(); printf("story time\n"); return; }
        if (sui_ramble_parse(p, &f)) {
            char js[48], err[64];
            snprintf(js, sizeof(js), "{\"ramble\":\"%s\"}", sui_ramble_name(f));
            screen_app_config_set(js, err, sizeof(err));
            printf("stories: %s (%s)\n", sui_ramble_name(f), err);
            return;
        }
        char *s = screen_app_status_json();
        const char *st = s ? strstr(s, "\"stories\"") : NULL;
        printf("%s\nusage: :ramble now | off | rarely | sometimes | often\n", st ? st : "(screen not ready)");
        free(s);
    } else if (!strncmp(line, "listen", 6) && (line[6] == ' ' || line[6] == 0)) {
        const char *p = line + 6;
        while (*p == ' ') p++;
        uint8_t w;
        if (sui_listen_parse(p, &w)) {
            char js[48], err[64];
            snprintf(js, sizeof(js), "{\"listen_wait\":\"%s\"}", sui_listen_name(w));
            screen_app_config_set(js, err, sizeof(err));
            printf("time to speak: %s (%s)\n", sui_listen_name(w), err);
            return;
        }
        char *s = screen_app_config_json();
        const char *st = s ? strstr(s, "\"listen_wait\"") : NULL;
        printf("%s\nusage: :listen off | short | normal | patient\n", st ? st : "(screen not ready)");
        free(s);
    } else if (!strncmp(line, "quiet", 5) && (line[5] == ' ' || line[5] == 0)) {
        const char *p = line + 5;
        while (*p == ' ') p++;
        if (!strcmp(p, "on") || !strcmp(p, "off")) screen_app_set_quiet(p[1] == 'n', "console");
        char *s = screen_app_status_json();
        printf("quiet mode: %s\n", s && strstr(s, "\"quiet\":true") ? "on" : "off");
        free(s);
    } else if (!strncmp(line, "link", 4) && (line[4] == ' ' || line[4] == 0)) {
        net_link_cmd(line + 4);
    } else if (!strcmp(line, "audio")) {
        audio_print_levels();
    } else if (!strcmp(line, "diag")) {
        diag_print();
    } else if (!strncmp(line, "tap ", 4) || !strncmp(line, "long ", 5)) {
        // test hook: a touch without a finger, in screen coordinates (800 x 480, landscape)
        float x = 0, y = 0;
        bool lng = line[0] == 'l';
        if (sscanf(line + (lng ? 5 : 4), "%f %f", &x, &y) != 2) { printf("usage: :tap <x> <y>   (or :long <x> <y>)\n"); return; }
        screen_app_inject(lng ? SUI_G_LONG : SUI_G_TAP, x, y);
    } else if (!strncmp(line, "swipe ", 6)) {
        const char *d = line + 6;
        sui_gkind_t k = *d == 'l' ? SUI_G_SWIPE_L : *d == 'r' ? SUI_G_SWIPE_R : *d == 'u' ? SUI_G_SWIPE_U : *d == 'd' ? SUI_G_SWIPE_D : SUI_G_NONE;
        if (k == SUI_G_NONE) { printf("usage: :swipe <left|right|up|down> [x y]\n"); return; }
        float x = 400, y = 240;
        sscanf(d, "%*s %f %f", &x, &y);
        screen_app_inject(k, x, y);
    } else {
        printf("unknown command ':%s' (try :wifi, :forget, :status, :face, :screen, :music, :diag, :tap)\n", line);
    }
}

void console_start(void) { input_set_line_handler(on_line); }
