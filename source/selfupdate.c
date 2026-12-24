#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <jansson.h>
#include "selfupdate.h"
#include "repo.h"
#include "store.h"
#include "sha256.h"
#include "zipx.h"

#define RELEASE_URL "https://api.github.com/repos/giggles848/Depanneur/releases/latest"
#define ZIP_NAME    "Depanneur.zip"
#define SELF_ZIP    CACHE_DIR "/self.zip"
#define STAGE       CACHE_DIR "/self/"
#define STAGED_APP  CACHE_DIR "/self/apps/depanneur"

bool release_parse(const char *json, size_t len, const char *current, Release *out)
{
    json_error_t e;
    json_t *root = json_loadb(json, len, 0, &e);
    if (!root) return false;
    bool found = false;
    const char *tag = json_string_value(json_object_get(root, "tag_name"));
    if (tag && (*tag == 'v' || *tag == 'V')) tag++;
    if (tag && *tag && strlen(tag) < sizeof out->version && ver_cmp(tag, current) > 0) {
        json_t *assets = json_object_get(root, "assets"), *a; size_t i;
        json_array_foreach(assets, i, a) {
            const char *name = json_string_value(json_object_get(a, "name"));
            const char *url = json_string_value(json_object_get(a, "browser_download_url"));
            const char *digest = json_string_value(json_object_get(a, "digest"));
            if (!name || !url || !digest || strcmp(name, ZIP_NAME)) continue;
            if (strncmp(url, "https://", 8) || strlen(url) >= sizeof out->url) continue;
            if (strncmp(digest, "sha256:", 7) || strlen(digest + 7) != 64) continue;
            snprintf(out->version, sizeof out->version, "%s", tag);
            snprintf(out->url, sizeof out->url, "%s", url);
            snprintf(out->sha, sizeof out->sha, "%s", digest + 7);
            found = true;
            break;
        }
    }
    json_decref(root);
    return found;
}

bool selfupdate_check(Release *out)
{
    u8 *body = NULL; size_t len = 0; char err[120];
    if (http_get(RELEASE_URL, 64 * 1024, &body, &len, NULL, err, sizeof err) || !body) { free(body); return false; }
    bool newer = release_parse((const char *)body, len, APP_VERSION, out);
    free(body);
    return newer;
}

/* Moves every file under from into to. boot.dol is left for last, so a failure earlier keeps the old program. */
static bool move_tree(const char *from, const char *to, bool top)
{
    DIR *d = opendir(from);
    if (!d) return false;
    bool ok = true;
    struct dirent *e;
    while (ok && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || (top && !strcasecmp(e->d_name, "boot.dol"))) continue;
        char a[400], b[400]; struct stat st;
        snprintf(a, sizeof a, "%s/%s", from, e->d_name);
        snprintf(b, sizeof b, "%s/%s", to, e->d_name);
        if (stat(a, &st)) { ok = false; break; }
        if (S_ISDIR(st.st_mode)) { mkdir(b, 0777); ok = move_tree(a, b, false); }
        else { remove(b); ok = rename(a, b) == 0; }
    }
    closedir(d);
    return ok;
}

static bool swap_program(void)
{
    const char *fresh = STAGED_APP "/boot.dol", *live = ROOT "/boot.dol", *old = ROOT "/boot.dol.old";
    struct stat st;
    if (stat(fresh, &st)) return false;
    remove(old);
    bool had = rename(live, old) == 0;
    if (rename(fresh, live)) { if (had) rename(old, live); return false; }
    remove(old);
    return true;
}

int selfupdate_install(const Release *r, volatile int *phase, net_progress_fn dl,
                       void (*sha)(long long, long long), void (*unz)(int, int), char *err, size_t errlen)
{
    *phase = 1;
    remove(SELF_ZIP);
    int rc = http_save(r->url, SELF_ZIP, dl, err, errlen);
    if (rc || net_cancel) { remove(SELF_ZIP); if (rc) return rc; snprintf(err, errlen, "Stopped"); return -404; }
    *phase = 2;
    char h[65]; int s = sha256_file(SELF_ZIP, h, &net_cancel, sha);
    if (s == -2) { remove(SELF_ZIP); snprintf(err, errlen, "Stopped"); return -404; }
    if (s) { remove(SELF_ZIP); snprintf(err, errlen, "Cannot read the download from the SD card"); return -401; }
    if (strcasecmp(h, r->sha)) { remove(SELF_ZIP); snprintf(err, errlen, "The download does not match the checksum on GitHub, so nothing was changed."); return -701; }
    *phase = 3;
    mkdirs(STAGE "x");
    ZipInfo zi; int z = zip_extract(SELF_ZIP, STAGE, NULL, NULL, NULL, unz, &net_cancel, &zi);
    remove(SELF_ZIP);
    if (z) { snprintf(err, errlen, "%s", zi.err); return strcmp(zi.err, "Stopped") ? -702 : -404; }
    if (!move_tree(STAGED_APP, ROOT, true) || !swap_program()) { snprintf(err, errlen, "The new files could not be written to the SD card."); return -401; }
    return 0;
}
