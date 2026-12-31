#ifndef REPO_H
#define REPO_H
#include <stdbool.h>
#include <stddef.h>

/* The app list is one JSON file written by hand (see repo/README.md for the format). Every text field is cut to
   fit and reduced to plain ASCII, and entries with a missing or unsafe id, address or checksum are skipped. */
#define MAX_APPS 800

/* Apps from Open Shop Channel are added after the ones in the list. */
#define OSC_LIST_URL "https://hbb1.oscwii.org/api/v4/contents"

typedef struct {
    char id[40];            /* letters, digits, - and _ only: it names the install record on the SD card */
    char folder[40];        /* the folder below apps/ that the package creates, used to spot copies installed by hand */
    char name[40], author[40], version[24], category[24], license[24], date[12];
    char shortd[110], longd[760], needs[100], source[160];
    char zip[240], icon[240], sha[65];
    long long size;         /* bytes of the zip, 0 if not given */
    long long unpacked;     /* bytes once unpacked, 0 if not given */
    bool nand;              /* the app says it writes to the Wii's internal memory */
    char md5[33];           /* used in place of sha for Open Shop Channel apps */
    char dirs[1024];         /* folders to create after unpacking, one per line, no leading slash */
    bool osc;               /* from Open Shop Channel */
    int downloads, osc_downloads, votes, stars;   /* from the counting server (stars is the total of all ratings); downloads for Open Shop apps come from their list */
} App;

extern App *apps;
extern int napps;
extern char list_title[48];      /* the name the list gives itself */
extern char list_date[12];       /* the day the list says it was updated */
extern int list_skipped;         /* entries ignored because they were not valid */

/* Parses a list. Returns the number of apps (may be 0) or a negative number with a reason in err. */
int repo_parse(const char *json, size_t len, char *err, size_t errlen);
bool repo_cache_save(const char *json, size_t len);
bool repo_cache_load(char *err, size_t errlen);           /* parses the saved copy */
/* Adds the Open Shop Channel list to the apps already loaded, leaving out any the list already has.
   Returns the number added, or -1 if the text is not that list. */
int  repo_add_osc(const char *json, size_t len);
bool repo_osc_cache_save(const char *json, size_t len);
bool repo_osc_cache_load(void);
void repo_sort(int *order, int n, int mode);               /* 0 name, 1 newest, 2 most downloaded, 3 top rated */
void ascii_fold(const char *in, char *out, size_t n);
int  ver_cmp(const char *a, const char *b);                /* <0 if a is older than b, 0 same, >0 newer */
#endif
