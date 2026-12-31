#ifndef INST_H
#define INST_H
#include <stdbool.h>
#include <stddef.h>
#include "repo.h"

/* One small text file per installed app (apps/depanneur/installed/<id>.txt, on the same drive as the app) lists the version and every file and folder the
   package created, so an app can be removed again and an update can clean up files the new version no longer has. */
enum { IS_NONE, IS_OTHER, IS_OK, IS_UPDATE };

/* An app counts as installed when there is an install record, or when its folder on the card holds a boot.dol or
   boot.elf, however it got there. IS_OTHER: the folder exists but has no program in it. */
int  inst_state(const App *a);
/* The version on the card: from the install record, or from the app's meta.xml. Empty if neither says. */
void inst_card_version(const App *a, char *buf, size_t n);
bool inst_version(const char *id, char *buf, size_t n);          /* the installed version, false if there is no record */

/* Installing: begin, pass inst_log to zip_extract as the log callback, then commit (or abort if it failed). */
typedef struct InstTx InstTx;
InstTx *inst_begin(const App *a);
void    inst_log(void *tx, char kind, const char *rel);
bool    inst_commit(InstTx *t, const App *a, char *err, size_t errlen);   /* writes the record, removes files an older version left behind */
void    inst_abort(InstTx *t);                                            /* forgets the attempt; files already unpacked stay, like a copy made by hand */

/* For mods. inst_foreign says whether a file that is about to be written is already on the card and was not put
   there by this package; such a file is left out of the record. inst_undo takes back a failed install. */
int     inst_foreign(void *tx, const char *rel);
void    inst_undo(InstTx *t);

/* Removes everything the record lists. Returns the number of files deleted, or -1 if there is no record. */
int  inst_remove(const char *id);
#endif
