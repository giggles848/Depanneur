#ifndef MODX_H
#define MODX_H
#include "zipx.h"

/* Unpacks a Riivolution pack (zip, 7z or rar) onto the SD card.

   A pack is laid out like an SD card: a riivolution folder holding the XML, next to the folders the XML points at.
   It may sit one or more folders down inside the archive. Loose files beside those folders (read me files and the
   like) are left out, and nothing is written to apps/ or to the folders the Wii and the loaders own. */

/* Called before a file is written: returns 0 if it was not on the card before, or belongs to this mod already. */
typedef int (*modx_keep_fn)(void *ctx, const char *rel);

/* Set for packs that are copied onto the card whole, as their makers say to: they may add apps/ folders, and need
   no Riivolution XML. */
extern int modx_sd;

/* root must end with a slash. New folders, and files that keep() says are this mod's, are reported to log.
   Returns 0 on success, with the reason in info->err otherwise. */
int modx_extract(const char *archive, const char *root, modx_keep_fn keep, zip_log_fn log, void *ctx, zip_prog_fn prog, volatile int *cancel, ZipInfo *info);

/* The folder inside the archive that holds riivolution/, worked out from a list of names. prefix is "" for the top
   of the archive and ends with a slash otherwise. Returns 0 if no name is riivolution/something.xml. */
int modx_find_root(const char *name, char *prefix, size_t n, int *depth);

/* Where a file of the pack goes on the card: 1 with the path in out, 0 if it is left out, -1 if the name is unsafe. */
int modx_target(const char *name, const char *prefix, char *out, size_t n);
#endif
