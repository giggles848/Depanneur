#ifndef GB_H
#define GB_H
#include <stdbool.h>
#include <stddef.h>

/* Mods come straight from GameBanana's public API (gamebanana.com/apiv11). These functions build the addresses
   and read the answers; the caller does the downloading. */

typedef struct { int id; const char *name; } GbGame;
typedef struct { int id; char name[64]; char author[32]; } GbMod;
typedef struct {
    long long file_id, size;
    char name[64], md5[33], version[24], about[400];
} GbFile;

#define GB_FILES_MAX 6                  /* how many files of one mod are looked into */

void gb_url_list(char *out, size_t n, int game, bool all, int page);   /* all: every mod, else a search for Riivolution */
void gb_url_games(char *out, size_t n, const char *query);
void gb_url_page(char *out, size_t n, int mod);                        /* the mod's files */
void gb_url_about(char *out, size_t n, int mod);                       /* the mod's description */
void gb_url_names(char *out, size_t n, long long file_id);             /* the names inside one file */
void gb_url_download(char *out, size_t n, long long file_id);
void gb_url_web(char *out, size_t n, int mod);

/* Adds the mods of one answer to list. Mods with a content rating are left out. Returns the number added, or -1
   if the text is not a list; *more says whether there is another page. */
int gb_parse_list(const char *json, size_t len, GbMod *list, int have, int max, bool *more);
int gb_parse_games(const char *json, size_t len, int *ids, char (*names)[64], int max);
/* The downloadable archives of a mod, newest first: scanned clean, zip, 7z or rar. */
int gb_parse_files(const char *json, size_t len, GbFile *out, int max);
void gb_parse_about(const char *json, size_t len, char *out, size_t n);
/* Do these names hold riivolution/something.xml? */
bool gb_names_are_pack(const char *names, size_t len);

extern const GbGame GB_GAMES[];
extern const int GB_NGAMES;
#endif
