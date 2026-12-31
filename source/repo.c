#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <jansson.h>
#include "repo.h"
#include "store.h"

App *apps = NULL;
int napps = 0, list_skipped = 0;
char list_title[48] = "", list_date[12] = "";

/* UTF-8 to plain ASCII, so every character can be drawn with the built-in fonts. Line breaks become spaces. */
void ascii_fold(const char *in, char *out, size_t n)
{
    static const char L1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    size_t o = 0; const unsigned char *p = (const unsigned char *)in;
    while (*p && o + 1 < n) {
        unsigned cp; int len;
        if (*p < 0x80) { cp = *p; len = 1; }
        else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { cp = ((*p & 0x1F) << 6) | (p[1] & 0x3F); len = 2; }
        else if ((*p & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) { cp = ((*p & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); len = 3; }
        else if ((*p & 0xF8) == 0xF0) { cp = 0xFFFF; len = 4; }
        else { cp = 0xFFFF; len = 1; }
        for (int i = 1; i < len; i++) if (!p[i]) { len = i; break; }
        p += len;
        char c;
        if (cp == '\n' || cp == '\r' || cp == '\t') c = ' ';
        else if (cp >= 32 && cp < 127) c = (char)cp;
        else if (cp >= 0xC0 && cp <= 0xFF) c = L1[cp - 0xC0];
        else if (cp == 0x2018 || cp == 0x2019) c = '\'';
        else if (cp == 0x201C || cp == 0x201D) c = '"';
        else if (cp == 0x2013 || cp == 0x2014) c = '-';
        else if (cp == 0x2026) { if (o + 4 < n) { out[o++] = '.'; out[o++] = '.'; } c = '.'; }
        else c = '?';
        if ((c == ' ' && (!o || out[o - 1] == ' ')) || (c == '?' && o && out[o - 1] == '?')) continue;
        out[o++] = c;
    }
    while (o && out[o - 1] == ' ') o--;
    out[o] = 0;
}

static void jstr(json_t *obj, const char *key, char *dst, size_t n)
{
    dst[0] = 0; json_t *v = json_object_get(obj, key);
    if (json_is_string(v)) ascii_fold(json_string_value(v), dst, n);
}

static bool id_ok(const char *s)
{
    size_t n = strlen(s); if (n == 0 || n >= 40) return false;
    for (size_t i = 0; i < n; i++) if (!isalnum((unsigned char)s[i]) && s[i] != '-' && s[i] != '_') return false;
    return true;
}

static bool url_ok(const char *s) { return !strncmp(s, "https://", 8) && strlen(s) > 12 && !strpbrk(s, " \t\r\n\"<>\\"); }

static bool hex64(const char *s)
{
    if (strlen(s) != 64) return false;
    for (int i = 0; i < 64; i++) if (!isxdigit((unsigned char)s[i])) return false;
    return true;
}

static void needs_text(json_t *arr, char *dst, size_t n)
{
    dst[0] = 0; if (!json_is_array(arr)) return;
    size_t i; json_t *v;
    json_array_foreach(arr, i, v) {
        if (!json_is_string(v)) continue;
        char t[40]; ascii_fold(json_string_value(v), t, sizeof t); if (!t[0]) continue;
        size_t l = strlen(dst); if (l + strlen(t) + 3 >= n) break;
        snprintf(dst + l, n - l, "%s%s", l ? ", " : "", t);
    }
}

bool repo_osc_cache_load(void);

int repo_parse(const char *json, size_t len, char *err, size_t errlen)
{
    json_error_t je;
    json_t *root = json_loadb(json, len, 0, &je);
    if (!root) { snprintf(err, errlen, "The app list is not valid JSON (line %d)", je.line); return -1; }
    json_t *arr = json_object_get(root, "apps");
    if (!json_is_object(root) || !json_is_array(arr)) { json_decref(root); snprintf(err, errlen, "The app list has no \"apps\" array"); return -1; }
    json_t *fm = json_object_get(root, "format");
    if (!json_is_integer(fm) || json_integer_value(fm) != 1) { json_decref(root); snprintf(err, errlen, "The app list uses a format this version cannot read"); return -1; }
    free(apps); apps = calloc(MAX_APPS, sizeof(App)); napps = 0; list_skipped = 0;
    if (!apps) { json_decref(root); snprintf(err, errlen, "Out of memory"); return -1; }
    jstr(root, "name", list_title, sizeof list_title); jstr(root, "updated", list_date, sizeof list_date);
    size_t i; json_t *e;
    json_array_foreach(arr, i, e) {
        if (!json_is_object(e)) { list_skipped++; continue; }
        if (napps >= MAX_APPS) { list_skipped++; continue; }
        App *a = &apps[napps];
        jstr(e, "id", a->id, sizeof a->id); jstr(e, "name", a->name, sizeof a->name);
        jstr(e, "zip", a->zip, sizeof a->zip); jstr(e, "sha256", a->sha, sizeof a->sha);
        for (char *p = a->sha; *p; p++) *p = (char)tolower((unsigned char)*p);
        if (!id_ok(a->id) || !a->name[0] || !url_ok(a->zip) || !hex64(a->sha)) { list_skipped++; memset(a, 0, sizeof *a); continue; }
        bool dup = false; for (int k = 0; k < napps; k++) if (!strcmp(apps[k].id, a->id)) dup = true;
        if (dup) { list_skipped++; memset(a, 0, sizeof *a); continue; }
        jstr(e, "folder", a->folder, sizeof a->folder);
        if (!strncmp(a->folder, "apps/", 5)) memmove(a->folder, a->folder + 5, strlen(a->folder + 5) + 1);
        if (!id_ok(a->folder)) snprintf(a->folder, sizeof a->folder, "%s", a->id);
        jstr(e, "author", a->author, sizeof a->author); jstr(e, "version", a->version, sizeof a->version);
        jstr(e, "category", a->category, sizeof a->category); if (!a->category[0]) snprintf(a->category, sizeof a->category, "Other");
        jstr(e, "license", a->license, sizeof a->license); jstr(e, "date", a->date, sizeof a->date);
        jstr(e, "short", a->shortd, sizeof a->shortd); jstr(e, "long", a->longd, sizeof a->longd);
        if (!a->longd[0]) snprintf(a->longd, sizeof a->longd, "%s", a->shortd);
        jstr(e, "source", a->source, sizeof a->source); if (!url_ok(a->source)) a->source[0] = 0;
        jstr(e, "icon", a->icon, sizeof a->icon); if (!url_ok(a->icon)) a->icon[0] = 0;
        needs_text(json_object_get(e, "needs"), a->needs, sizeof a->needs);
        json_t *sz = json_object_get(e, "size"); a->size = json_is_integer(sz) && json_integer_value(sz) > 0 ? (long long)json_integer_value(sz) : 0;
        json_t *nd = json_object_get(e, "writes_to_nand"); a->nand = json_is_true(nd);
        napps++;
    }
    json_decref(root);
    return napps;
}

static bool save_copy(const char *json, size_t len, const char *path);
bool repo_cache_save(const char *json, size_t len) { return save_copy(json, len, P_LIST); }

bool repo_cache_load(char *err, size_t errlen)
{
    FILE *f = fopen(P_LIST, "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 1024 * 1024) { fclose(f); return false; }
    char *b = malloc((size_t)n); if (!b) { fclose(f); return false; }
    bool ok = fread(b, 1, (size_t)n, f) == (size_t)n; fclose(f);
    int rc = ok ? repo_parse(b, (size_t)n, err, errlen) : -1; free(b);
    if (rc >= 0) repo_osc_cache_load();
    return rc >= 0;
}

static void url_of(json_t *asset, char *dst, size_t n)
{
    jstr(asset, "url", dst, n); if (!url_ok(dst)) dst[0] = 0;
}

static const char *device_name(const char *s)
{
    static const char *N[][2] = { { "wii_remote", "Wii Remote" }, { "nunchuk", "Nunchuk" }, { "classic_controller", "Classic Controller" },
        { "gamecube_controller", "GameCube Controller" }, { "usb_keyboard", "USB Keyboard" }, { "sdhc", "SDHC" }, { "wii_zapper", "Wii Zapper" } };
    for (size_t i = 0; i < sizeof N / sizeof N[0]; i++) if (!strcmp(s, N[i][0])) return N[i][1];
    return NULL;
}

/* The folders an app wants on the card. A folder that only repeats the zip's own wrapper (it has an apps folder
   inside it) is left out. */
static void osc_dirs(json_t *arr, char *dst, size_t n)
{
    dst[0] = 0; if (!json_is_array(arr)) return;
    size_t i, j; json_t *v, *w;
    for (int inside = 0; inside < 2; inside++)          /* folders outside apps first, in case they do not all fit */
    json_array_foreach(arr, i, v) {
        const char *d = json_string_value(v); if (!d) continue;
        while (*d == '/') d++;
        if (!*d || inside != !strncmp(d, "apps/", 5)) continue;
        size_t top = strcspn(d, "/"); bool wrapper = false;
        json_array_foreach(arr, j, w) {
            const char *o = json_string_value(w); if (!o) continue;
            while (*o == '/') o++;
            if (strncmp(d, "apps", top) && !strncmp(o, d, top) && !strncmp(o + top, "/apps", 5) && (o[top + 5] == 0 || o[top + 5] == '/')) wrapper = true;
        }
        size_t l = strlen(dst);
        if (!wrapper && l + strlen(d) + 2 < n) snprintf(dst + l, n - l, "%s\n", d);
    }
}

int repo_add_osc(const char *json, size_t len)
{
    json_error_t je;
    json_t *arr = json_loadb(json, len, 0, &je);
    if (!json_is_array(arr) || !apps) { json_decref(arr); return -1; }
    int own = napps, added = 0;
    size_t i, k; json_t *e, *v;
    json_array_foreach(arr, i, e) {
        if (napps >= MAX_APPS) { list_skipped++; continue; }
        App *a = &apps[napps];
        memset(a, 0, sizeof *a);
        json_t *as = json_object_get(e, "assets"), *zip = json_object_get(as, "archive");
        jstr(e, "slug", a->id, sizeof a->id); jstr(e, "name", a->name, sizeof a->name);
        url_of(zip, a->zip, sizeof a->zip); url_of(json_object_get(as, "icon"), a->icon, sizeof a->icon);
        jstr(zip, "hash", a->md5, sizeof a->md5);
        for (char *p = a->md5; *p; p++) *p = (char)tolower((unsigned char)*p);
        if (!id_ok(a->id) || !a->name[0] || !a->zip[0] || strlen(a->md5) != 32 || !strcasecmp(a->id, "depanneur")) continue;
        bool skip = false;
        for (int n = 0; n < napps; n++) if (!strcasecmp(apps[n].id, a->id) || (n < own && !strcasecmp(apps[n].folder, a->id))) skip = true;
        json_array_foreach(json_object_get(e, "flags"), k, v) {
            const char *f = json_string_value(v); if (!f) continue;
            if (!strcmp(f, "WRITES_TO_NAND")) a->nand = true;
            if (!strcmp(f, "DEPRECATED")) skip = true;
        }
        if (skip) continue;
        a->osc = true;
        a->downloads = a->osc_downloads = (int)json_integer_value(json_object_get(e, "downloads"));     /* Open Shop Channel counts its own */
        snprintf(a->folder, sizeof a->folder, "%s", a->id);
        jstr(e, "author", a->author, sizeof a->author); jstr(e, "version", a->version, sizeof a->version);
        jstr(e, "category", a->category, sizeof a->category);
        if (a->category[0]) a->category[0] = (char)toupper((unsigned char)a->category[0]);
        else snprintf(a->category, sizeof a->category, "Other");
        json_t *d = json_object_get(e, "description");
        char text[700];
        jstr(d, "short", a->shortd, sizeof a->shortd); jstr(d, "long", text, sizeof text);
        snprintf(a->longd, sizeof a->longd, "%s", text[0] ? text : a->shortd);
        snprintf(a->source, sizeof a->source, "https://oscwii.org/library/app/%s", a->id);
        json_array_foreach(json_object_get(e, "peripherals"), k, v) {
            const char *p = json_string_value(v), *nm = p ? device_name(p) : NULL;
            size_t l = strlen(a->needs);
            if (nm && !strstr(a->needs, nm) && l + strlen(nm) + 3 < sizeof a->needs) snprintf(a->needs + l, sizeof a->needs - l, "%s%s", l ? ", " : "", nm);
        }
        json_t *sz = json_object_get(zip, "size"); if (json_is_integer(sz) && json_integer_value(sz) > 0) a->size = (long long)json_integer_value(sz);
        json_t *us = json_object_get(e, "uncompressed_size"); if (json_is_integer(us) && json_integer_value(us) > 0) a->unpacked = (long long)json_integer_value(us);
        json_t *rd = json_object_get(e, "release_date");
        if (json_is_integer(rd) && json_integer_value(rd) > 0) {
            time_t t = (time_t)json_integer_value(rd); struct tm *tm = gmtime(&t);
            if (tm) strftime(a->date, sizeof a->date, "%Y-%m-%d", tm);
        }
        osc_dirs(json_object_get(e, "subdirectories"), a->dirs, sizeof a->dirs);
        napps++; added++;
    }
    json_decref(arr);
    return added;
}

static bool save_copy(const char *json, size_t len, const char *path)
{
    FILE *f = fopen(P_LIST_TMP, "wb"); if (!f) return false;
    bool ok = fwrite(json, 1, len, f) == len; ok = fclose(f) == 0 && ok;
    if (!ok) { remove(P_LIST_TMP); return false; }
    remove(path);
    return rename(P_LIST_TMP, path) == 0;
}

bool repo_osc_cache_save(const char *json, size_t len) { return save_copy(json, len, P_OSC); }

bool repo_osc_cache_load(void)
{
    FILE *f = fopen(P_OSC, "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 2 * 1024 * 1024) { fclose(f); return false; }
    char *b = malloc((size_t)n); if (!b) { fclose(f); return false; }
    bool ok = fread(b, 1, (size_t)n, f) == (size_t)n; fclose(f);
    int rc = ok ? repo_add_osc(b, (size_t)n) : -1; free(b);
    return rc >= 0;
}

static int cmp_name_idx(const void *a, const void *b) { return strcasecmp(apps[*(const int *)a].name, apps[*(const int *)b].name); }
static int cmp_new_idx(const void *a, const void *b)
{
    int c = strcmp(apps[*(const int *)b].date, apps[*(const int *)a].date);       /* ISO dates sort as text, newest first */
    return c ? c : cmp_name_idx(a, b);
}
static int cmp_popular_idx(const void *a, const void *b)
{
    int d = apps[*(const int *)b].downloads - apps[*(const int *)a].downloads;
    return d ? d : cmp_name_idx(a, b);
}
/* Highest average first, then most ratings. Apps nobody has rated go last. */
static int cmp_rated_idx(const void *a, const void *b)
{
    const App *x = &apps[*(const int *)a], *y = &apps[*(const int *)b];
    if (!x->votes != !y->votes) return x->votes ? -1 : 1;
    if (x->votes) {
        long long d = (long long)y->stars * x->votes - (long long)x->stars * y->votes;
        if (d) return d > 0 ? 1 : -1;
        if (x->votes != y->votes) return y->votes - x->votes;
    }
    return cmp_popular_idx(a, b);
}
void repo_sort(int *order, int n, int mode)
{
    int (*by[4])(const void *, const void *) = { cmp_name_idx, cmp_new_idx, cmp_popular_idx, cmp_rated_idx };
    qsort(order, (size_t)n, sizeof *order, by[mode >= 0 && mode < 4 ? mode : 0]);
}

int ver_cmp(const char *a, const char *b)
{
    while (*a || *b) {
        while (*a && !isdigit((unsigned char)*a)) a++;
        while (*b && !isdigit((unsigned char)*b)) b++;
        long x = 0, y = 0;
        while (isdigit((unsigned char)*a)) x = x * 10 + (*a++ - '0');
        while (isdigit((unsigned char)*b)) y = y * 10 + (*b++ - '0');
        if (x != y) return x < y ? -1 : 1;
        if (!*a && !*b) break;
    }
    return 0;
}
