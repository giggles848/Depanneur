#include <sys/statvfs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#ifndef HOST_TEST
#include <fat.h>
#include <ogc/usbstorage.h>
#endif
#include "store.h"

static bool sd_ok = false;
int set_clicks = 1, set_padx = -1, set_pady = -1, set_sort = 0, set_rumble = 1, set_music = 1, set_saver;
char list_url[300] = DEFAULT_LIST_URL;

char P_ROOT[64], P_ICONS[64], P_SETTINGS[64], P_LIST_URL[64], P_LIST[64], P_LIST_TMP[64], P_OSC[64], P_ID[64], P_RATINGS[64], P_FAVS[64],
     P_PKG[64], P_MOD_PKG[64], P_SELF_ZIP[64], P_STAGE[64], P_STAGED_APP[64], P_BOOT[64], P_BOOT_OLD[64];
char app_drive[8] = "sd:/";
int has_sd, has_usb;
static char home[8] = "sd:/";

void mkdirs(const char *path)
{
    char tmp[300]; snprintf(tmp, sizeof tmp, "%s", path);
    char *slash = strchr(tmp, '/'); if (!slash) return;
    for (char *p = slash + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(tmp, 0777); *p = '/'; }
    mkdir(tmp, 0777);
}

static int drive_there(const char *d) { DIR *h = opendir(d); if (h) closedir(h); return h != NULL; }

/* A USB hard drive can take a few seconds to spin up, so it is given up to five when it is needed. */
static void wait_for_usb(void)
{
#ifndef HOST_TEST
    for (int i = 0; i < 20 && !has_usb; i++) {
        usleep(250000);
        if (__io_usbstorage.startup() && __io_usbstorage.isInserted()) fatMountSimple("usb", &__io_usbstorage);
        has_usb = drive_there("usb:/");
    }
#endif
}

static void mount_drives(void)
{
#ifndef HOST_TEST
    fatInitDefault();
#endif
    has_sd = drive_there("sd:/"); has_usb = drive_there("usb:/");
}

/* True if the settings on the SD card ask for apps to go to the USB drive. */
static int wants_usb(void)
{
    FILE *f = fopen("sd:/apps/depanneur/settings.txt", "r"); if (!f) return 0;
    char ln[100]; int yes = 0;
    while (fgets(ln, sizeof ln, f)) if (!strncmp(ln, "drive=usb", 9)) yes = 1;
    fclose(f); return yes;
}

static void set_paths(void)
{
#define P(var, rest) snprintf(var, sizeof var, "%sapps/depanneur" rest, home)
    P(P_ROOT, ""); P(P_ICONS, "/cache/icons"); P(P_SETTINGS, "/settings.txt"); P(P_LIST_URL, "/list_url.txt"); P(P_ID, "/id.txt"); P(P_RATINGS, "/ratings.txt"); P(P_FAVS, "/favorites.txt");
    P(P_LIST, "/cache/list.json"); P(P_LIST_TMP, "/cache/list.tmp"); P(P_OSC, "/cache/osc.json");
    P(P_PKG, "/cache/package.zip"); P(P_MOD_PKG, "/cache/mod.bin"); P(P_SELF_ZIP, "/cache/self.zip");
    P(P_STAGE, "/cache/self/"); P(P_STAGED_APP, "/cache/self/apps/depanneur");
    P(P_BOOT, "/boot.dol"); P(P_BOOT_OLD, "/boot.dol.old");
#undef P
}

void look_for_drives(void)     /* for a drive that was slow to start or plugged in later */
{
    if (!has_sd) has_sd = drive_there("sd:/");
    if (!has_usb) wait_for_usb();
}

long long drive_free(const char *path)
{
    char d[8]; const char *colon = strchr(path, ':');
    struct statvfs v;
    if (!colon || colon - path > 4) snprintf(d, sizeof d, "/");
    else snprintf(d, sizeof d, "%.*s:/", (int)(colon - path), path);
    if (statvfs(d, &v)) return -1;
    return (long long)v.f_bfree * (long long)(v.f_frsize ? v.f_frsize : v.f_bsize);
}

const char *mod_drive(void) { return has_sd ? "sd:/" : "usb:/"; }

static void make_drive_folders(const char *d)
{
    char p[64];
    snprintf(p, sizeof p, "%sapps/depanneur/installed", d); mkdirs(p);
}

bool store_init(const char *program)
{
    int from_usb = program && !strncasecmp(program, "usb", 3);
    mount_drives();
    if (!has_usb && (from_usb || !has_sd || wants_usb())) wait_for_usb();
    if (!has_sd && !has_usb) return false;
    strcpy(home, from_usb && has_usb ? "usb:/" : has_sd ? "sd:/" : "usb:/");
    set_paths();
    mkdirs(P_ICONS);
    struct stat st; sd_ok = stat(P_ICONS, &st) == 0;
    if (!sd_ok) return false;
    strcpy(app_drive, home);
    settings_load(); list_url_load();
    make_drive_folders(app_drive);
    if (strcmp(mod_drive(), app_drive)) make_drive_folders(mod_drive());
    return true;
}

void set_app_drive(const char *drive)
{
    snprintf(app_drive, sizeof app_drive, "%s", drive);
    make_drive_folders(app_drive);
    settings_save();
}
bool store_ok(void) { return sd_ok; }

static void chomp(char *s) { size_t n = strlen(s); while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = 0; }

void settings_load(void)
{
    FILE *f = fopen(P_SETTINGS, "r"); if (!f) return; char ln[100]; int v;
    while (fgets(ln, sizeof ln, f)) {
        if (sscanf(ln, "clicks=%d", &v) == 1) set_clicks = v ? 1 : 0;
        else if (sscanf(ln, "music=%d", &v) == 1) set_music = v ? 1 : 0;
        else if (sscanf(ln, "rumble=%d", &v) == 1) set_rumble = v ? 1 : 0;
        else if (sscanf(ln, "screensaver=%d", &v) == 1 && (v == 0 || v == 1 || v == 5 || v == 10 || v == 30)) set_saver = v;
        else if (sscanf(ln, "marginx=%d", &v) == 1 && v >= 0 && v <= 15) set_padx = v;
        else if (sscanf(ln, "marginy=%d", &v) == 1 && v >= 0 && v <= 15) set_pady = v;
        else if (sscanf(ln, "sort=%d", &v) == 1 && v >= 0 && v <= 3) set_sort = v;
        else if (!strncmp(ln, "drive=usb", 9) && has_usb) strcpy(app_drive, "usb:/");
        else if (!strncmp(ln, "drive=sd", 8) && has_sd) strcpy(app_drive, "sd:/");
    }
    fclose(f);
}

void settings_save(void)
{
    if (!sd_ok) return;
    FILE *f = fopen(P_SETTINGS, "w"); if (!f) return;
    fprintf(f, "clicks=%d\nmusic=%d\nrumble=%d\nmarginx=%d\nmarginy=%d\nsort=%d\ndrive=%s\nscreensaver=%d\n", set_clicks, set_music, set_rumble, set_padx < 0 ? 0 : set_padx, set_pady < 0 ? 0 : set_pady, set_sort, app_drive[0] == 'u' ? "usb" : "sd", set_saver);
    fclose(f);
}

void list_url_load(void)
{
    FILE *f = fopen(P_LIST_URL, "r"); if (!f) return;
    char ln[300]; if (fgets(ln, sizeof ln, f)) {
        chomp(ln);
        if (!strncmp(ln, "https://", 8) && strlen(ln) > 12) snprintf(list_url, sizeof list_url, "%s", ln);   /* only https is accepted */
    }
    fclose(f);
}
