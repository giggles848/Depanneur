#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef HOST_TEST
#include <fat.h>
#endif
#include "store.h"

static bool sd_ok = false;
int set_clicks = 1, set_padx = -1, set_pady = -1, set_sort = 0, set_rumble = 1, set_music = 1;
char list_url[300] = DEFAULT_LIST_URL;

void mkdirs(const char *path)
{
    char tmp[300]; snprintf(tmp, sizeof tmp, "%s", path);
    size_t start = strlen(SD_ROOT);
    for (char *p = tmp + start; *p; p++) if (*p == '/') { *p = 0; mkdir(tmp, 0777); *p = '/'; }
    mkdir(tmp, 0777);
}

bool store_init(void)
{
#ifndef HOST_TEST
    if (!fatInitDefault()) return false;
#endif
    mkdirs(ROOT); mkdirs(CACHE_DIR); mkdirs(ICON_DIR); mkdirs(INST_DIR);
    struct stat st; sd_ok = stat(INST_DIR, &st) == 0;
    if (sd_ok) { settings_load(); list_url_load(); }
    return sd_ok;
}
bool store_ok(void) { return sd_ok; }

static void chomp(char *s) { size_t n = strlen(s); while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = 0; }

void settings_load(void)
{
    FILE *f = fopen(ROOT "/settings.txt", "r"); if (!f) return; char ln[100]; int v;
    while (fgets(ln, sizeof ln, f)) {
        if (sscanf(ln, "clicks=%d", &v) == 1) set_clicks = v ? 1 : 0;
        else if (sscanf(ln, "music=%d", &v) == 1) set_music = v ? 1 : 0;
        else if (sscanf(ln, "rumble=%d", &v) == 1) set_rumble = v ? 1 : 0;
        else if (sscanf(ln, "marginx=%d", &v) == 1 && v >= 0 && v <= 15) set_padx = v;
        else if (sscanf(ln, "marginy=%d", &v) == 1 && v >= 0 && v <= 15) set_pady = v;
        else if (sscanf(ln, "sort=%d", &v) == 1 && (v == 0 || v == 1)) set_sort = v;
    }
    fclose(f);
}

void settings_save(void)
{
    if (!sd_ok) return;
    FILE *f = fopen(ROOT "/settings.txt", "w"); if (!f) return;
    fprintf(f, "clicks=%d\nmusic=%d\nrumble=%d\nmarginx=%d\nmarginy=%d\nsort=%d\n", set_clicks, set_music, set_rumble, set_padx < 0 ? 0 : set_padx, set_pady < 0 ? 0 : set_pady, set_sort);
    fclose(f);
}

void list_url_load(void)
{
    FILE *f = fopen(ROOT "/list_url.txt", "r"); if (!f) return;
    char ln[300]; if (fgets(ln, sizeof ln, f)) {
        chomp(ln);
        if (!strncmp(ln, "https://", 8) && strlen(ln) > 12) snprintf(list_url, sizeof list_url, "%s", ln);   /* only https is accepted */
    }
    fclose(f);
}
