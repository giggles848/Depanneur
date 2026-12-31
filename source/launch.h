#ifndef LAUNCH_H
#define LAUNCH_H
#include <stdbool.h>
#include <stddef.h>

/* Opening an installed app. launch_load reads the app's boot.dol and arguments while Depanneur is still running,
   so a problem can be shown on screen. launch_run is called last, after everything else has shut down. */
bool launch_load(const char *drive, const char *folder, char *err, size_t errlen);
bool launch_has(const char *drive, const char *folder);       /* true if the folder holds a boot.dol */
void launch_run(void);                                        /* does not return */

/* Checks a DOL header: every part must fit in the file and load into the Wii's main memory. */
bool dol_ok(const unsigned char *dol, size_t size);
/* Builds the command line: the program's path, then each <arg> from its meta.xml, each ending in a zero byte.
   meta may be NULL. Returns the number of bytes, or 0 if the path alone does not fit. */
size_t launch_args(const char *program, const char *meta, char *out, size_t n);
#endif
