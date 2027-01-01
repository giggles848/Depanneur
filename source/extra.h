#ifndef EXTRA_H
#define EXTRA_H
#include "gb.h"

/* Mods that are not on GameBanana. Each one is downloaded from the link its makers publish, and its picture and
   description are read from their own page, so both show exactly what the makers wrote. */

typedef struct {
    const char *name, *author, *game, *picture, *page;
    const char *after, *from, *until;  /* the description on that page: after the first, from the second up to the third */
    int dark;                          /* the picture is white, made for a dark background */
    const char *handle, *key;          /* the makers' MEGA link */
    const char *play;                  /* how it is started */
    long long added;                   /* release date, in Unix time */
} Extra;

#define EXTRA_ID 900000000             /* their ids start here, far above GameBanana's */
extern const Extra EXTRAS[];
extern const int EXTRAS_N;
const Extra *extra_of(const GbMod *m); /* NULL for a GameBanana mod */
int extra_list(GbMod *list, int max);  /* puts them at the start of the list; returns how many */
void extra_version(const char *file_name, char *out, size_t n);
#endif
