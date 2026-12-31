/* Download counts and star ratings. Every call here except stats_apply, stats_mine and stats_remember uses the
   network, so those run on the job thread. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "net.h"
#include "repo.h"
#include "store.h"
#include "stats.h"

static bool known;
static char device[33];
static char last_app[40]; static int last_value;   /* the rating last looked up, so screens can ask every frame */

bool stats_known(void) { return known; }

char *stats_fetch(size_t *len)
{
    u8 *body = NULL; char err[80] = "";
    if (http_get(STATS_URL "/stats", 256 * 1024, &body, len, NULL, err, sizeof err)) { free(body); return NULL; }
    return (char *)body;
}

void stats_apply(const char *json, size_t len)
{
    json_error_t e; json_t *root = json_loadb(json, len, 0, &e); if (!root) return;
    json_t *all = json_object_get(root, "apps");
    if (json_is_object(all)) {
        for (int i = 0; i < napps; i++) {
            json_t *v = json_object_get(all, apps[i].id);                 /* [downloads, ratings, star total] */
            apps[i].downloads = apps[i].osc_downloads + (int)json_integer_value(json_array_get(v, 0));
            apps[i].votes = (int)json_integer_value(json_array_get(v, 1));
            apps[i].stars = (int)json_integer_value(json_array_get(v, 2));
        }
        known = true;
    }
    json_decref(root);
}

/* Reads the Wii's number, or makes one the first time. */
static bool device_load(void)
{
    if (device[0]) return true;
    FILE *f = fopen(P_ID, "r");
    if (f) { char ln[40] = ""; if (fgets(ln, sizeof ln, f) && strspn(ln, "0123456789abcdef") == 32) { memcpy(device, ln, 32); device[32] = 0; } fclose(f); }
    if (device[0]) return true;
    u8 r[16];
    if (net_random(r, sizeof r)) return false;
    for (int i = 0; i < 16; i++) snprintf(device + i * 2, 3, "%02x", r[i]);
    f = fopen(P_ID, "w"); if (f) { fprintf(f, "%s\n", device); fclose(f); }
    return true;
}

static int post(const char *path, const char *app, int stars)
{
    if (!device_load()) return -1;
    char url[80], body[160], err[80] = ""; u8 *out = NULL; size_t n = 0;
    snprintf(url, sizeof url, STATS_URL "%s", path);
    int len = snprintf(body, sizeof body, "app=%s&device=%s", app, device);
    if (stars) len += snprintf(body + len, sizeof body - len, "&stars=%d", stars);
    HttpReq q; memset(&q, 0, sizeof q);
    q.method = "POST"; q.url = url; q.ctype = "application/x-www-form-urlencoded"; q.body = (const u8 *)body; q.body_len = len;
    q.max_bytes = 1024; q.out = &out; q.outlen = &n; q.err = err; q.errlen = sizeof err;
    int r = http_do(&q); free(out);
    return r;
}

/* Installs waiting to be reported. The job thread adds them and the picture thread sends them. */
#define QUEUE 64
static char queue[QUEUE][40]; static volatile unsigned q_in, q_out;
void stats_installed(const char *app)
{
    if (q_in - q_out >= QUEUE) return;
    snprintf(queue[q_in % QUEUE], sizeof queue[0], "%s", app);
    q_in++;
}
bool stats_pending(void) { return q_in != q_out; }
void stats_send_pending(void)
{
    if (!stats_pending()) return;
    post("/install", queue[q_out % QUEUE], 0);
    q_out++;
}
int stats_rate(const char *app, int stars) { return post("/rate", app, stars); }

/* ratings.txt holds one "app stars" line per rating; the last line for an app wins. */
int stats_mine(const char *app)
{
    if (!strcmp(last_app, app)) return last_value;
    snprintf(last_app, sizeof last_app, "%s", app); last_value = 0;
    FILE *f = fopen(P_RATINGS, "r"); if (!f) return 0;
    char id[40]; int s;
    while (fscanf(f, "%39s %d", id, &s) == 2) if (!strcmp(id, app) && s >= 1 && s <= 5) last_value = s;
    fclose(f);
    return last_value;
}

void stats_remember(const char *app, int stars)
{
    int old = stats_mine(app);
    for (int i = 0; i < napps; i++) if (!strcmp(apps[i].id, app)) {      /* show the new totals straight away */
        if (!old) apps[i].votes++;
        apps[i].stars += stars - old;
    }
    FILE *f = fopen(P_RATINGS, "a"); if (f) { fprintf(f, "%s %d\n", app, stars); fclose(f); }
    last_value = stars; snprintf(last_app, sizeof last_app, "%s", app);
}
