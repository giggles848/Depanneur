#ifndef STORE_H
#define STORE_H
#include <stdbool.h>
#include <stddef.h>

/* Everything Depanneur saves lives under apps/depanneur. Nothing about you is sent anywhere:
   the requests are for the newest release, the app lists, icons, and the apps and mods you look at or pick. */
/* Depanneur keeps its own files on the drive it was started from (the "home" drive). Apps are installed to the
   drive picked in Settings, and Riivolution mods to the SD card when there is one. A drive is "sd:/" or "usb:/".
   These paths are filled in by store_init. */
extern char P_ROOT[64], P_ICONS[64], P_SETTINGS[64], P_LIST_URL[64], P_LIST[64], P_LIST_TMP[64], P_OSC[64], P_ID[64], P_RATINGS[64], P_FAVS[64],
            P_PKG[64], P_MOD_PKG[64], P_SELF_ZIP[64], P_STAGE[64], P_STAGED_APP[64], P_BOOT[64], P_BOOT_OLD[64];

extern char app_drive[8];                /* where apps are installed: "sd:/" or "usb:/" */
extern int has_sd, has_usb;
const char *mod_drive(void);             /* where mods are installed */
void set_app_drive(const char *drive);   /* also saves the choice */
long long drive_free(const char *path);   /* free bytes on the drive the path is on, -1 if unknown */
void look_for_drives(void);          /* looks again for a drive that was not there at start */

#define APP_VERSION "0.4"        /* also in app/meta.xml */

/* Where the app list is read from when list_url.txt does not exist. */
#define DEFAULT_LIST_URL "https://raw.githubusercontent.com/giggles848/Depanneur/main/repo/apps.json"

bool store_init(const char *program);   /* mounts the drives; program is argv[0]. False if there is no drive to use. */
bool store_ok(void);
void mkdirs(const char *path);          /* makes every folder on the way to path, which starts with a drive name */
void settings_load(void);
void settings_save(void);
extern int set_clicks;                  /* click sounds on or off */
extern int set_music;                   /* background song on or off */
extern int set_rumble;                  /* Wii Remote buzz when pointing at a button */
extern int set_padx, set_pady;          /* screen margins in percent, -1 while not chosen yet */
extern int set_wiiwarn;             /* the Wii theme warning was turned off with "don't show this again" */
extern int set_sort;                    /* 0 A to Z, 1 newest, 2 most downloaded, 3 top rated */
extern char list_url[300];              /* the address the app list is fetched from */
void list_url_load(void);               /* reads list_url.txt if it exists */
#endif
