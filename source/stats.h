#ifndef STATS_H
#define STATS_H
#include <stdbool.h>
#include <stddef.h>

/* Download counts and star ratings, kept by the small server in server/worker.js. The Wii is known to it only
   by a random number saved in apps/depanneur/id.txt. */
#define STATS_URL "https://api.depanneur.workers.dev"

/* Downloads the counts. Returns a malloc'd answer for stats_apply, or NULL if the server cannot be reached. */
char *stats_fetch(size_t *len);
/* Copies the counts in an answer into the loaded apps. */
void  stats_apply(const char *json, size_t len);
bool  stats_known(void);                      /* true once counts have been received */
void  stats_installed(const char *app);       /* notes a finished install, to be reported later so nothing waits on it */
bool  stats_pending(void);
void  stats_send_pending(void);               /* uses the network: sends one noted install; failures are ignored */
int   stats_rate(const char *app, int stars); /* 0 on success */
int   stats_mine(const char *app);            /* this Wii's rating, 0 if none */
void  stats_remember(const char *app, int stars);
#endif
