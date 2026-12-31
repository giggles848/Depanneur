#ifndef STORE_H
#define STORE_H
#include <stdbool.h>
#include <stddef.h>

/* Everything Depanneur saves lives on the SD card under apps/depanneur. Nothing about you is sent anywhere:
   the requests are for the newest release, the app lists, icons, and the apps and mods you look at or pick. */
#ifndef SD_ROOT
#define SD_ROOT "sd:/"
#endif
#define ROOT        SD_ROOT "apps/depanneur"
#define CACHE_DIR   ROOT "/cache"
#define ICON_DIR    ROOT "/cache/icons"
#define INST_DIR    ROOT "/installed"

#define APP_VERSION "0.3"        /* also in app/meta.xml */

/* Where the app list is read from when list_url.txt does not exist. */
#define DEFAULT_LIST_URL "https://raw.githubusercontent.com/giggles848/Depanneur/main/repo/apps.json"

bool store_init(void);                  /* mounts the SD card and makes the folders; false if there is no card */
bool store_ok(void);
void mkdirs(const char *path);          /* makes every folder on the way to path, which must start with SD_ROOT */
void settings_load(void);
void settings_save(void);
extern int set_clicks;                  /* click sounds on or off */
extern int set_music;                   /* background song on or off */
extern int set_rumble;                  /* Wii Remote buzz when pointing at a button */
extern int set_padx, set_pady;          /* screen margins in percent, -1 while not chosen yet */
extern int set_sort;                    /* 0 A to Z, 1 newest */
extern char list_url[300];              /* the address the app list is fetched from */
void list_url_load(void);               /* reads ROOT/list_url.txt if it exists */
#endif
