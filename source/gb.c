#define _GNU_SOURCE 1
#include <ctype.h>
#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "gb.h"
#include "modx.h"
#include "repo.h"

#define API "https://gamebanana.com/apiv11/"

/* GameBanana's ids for Wii games with mods. The ones people mod most come first. Any other game can be found
   by name from the Mods screen. */
const GbGame GB_GAMES[] = {
    { 6247, "New Super Mario Bros. Wii" }, { 5896, "Mario Kart Wii" }, { 6491, "Animal Crossing: City Folk" },
    { 5678, "Super Smash Bros. Brawl" }, { 5950, "Super Mario Galaxy" }, { 6867, "Super Mario Galaxy 2" },
    { 8250, "Captain Rainbow" }, { 17821, "Dance Dance Revolution: Hottest Party 3" },
    { 20207, "Dance Dance Revolution: Hottest Party 5" }, { 9731, "Donkey Kong Country Returns" },
    { 8600, "Fire Emblem: Radiant Dawn" }, { 6987, "Fortune Street" }, { 11286, "Godzilla: Unleashed" },
    { 7108, "Kirby's Epic Yarn" }, { 6231, "Kirby's Return to Dream Land" }, { 15748, "Klonoa" },
    { 6569, "Mario Party 8" }, { 6248, "Mario Party 9" }, { 6978, "Mario Sports Mix" },
    { 6982, "Mario Strikers Charged" }, { 7032, "Mario Super Sluggers" }, { 7031, "Metroid: Other M" },
    { 23937, "Metroid Prime: Trilogy" }, { 19161, "Punch-Out!!" }, { 24296, "Rayman Origins" },
    { 17068, "Resident Evil: The Darkside Chronicles" }, { 23239, "Resident Evil: The Umbrella Chronicles" },
    { 6511, "Sonic and the Black Knight" }, { 6243, "Sonic Colors" }, { 9598, "Sonic Unleashed" },
    { 6576, "Super Paper Mario" }, { 18201, "Teenage Mutant Ninja Turtles: Smash-Up" },
    { 6305, "The Legend of Zelda: Skyward Sword" }, { 6167, "The Legend of Zelda: Twilight Princess" },
    { 8353, "Wii Music" }, { 8351, "Wii Fit Plus" }, { 6370, "Wii Party" }, { 6333, "Wii Play" },
    { 6532, "Wii Sports" }, { 6332, "Wii Sports Resort" },
};
const int GB_NGAMES = (int)(sizeof GB_GAMES / sizeof GB_GAMES[0]);

void gb_url_list(char *out, size_t n, int game, bool all, int page)
{
    if (all) snprintf(out, n, API "Mod/Index?_nPerpage=30&_aFilters%%5BGeneric_Game%%5D=%d&_nPage=%d", game, page);
    else snprintf(out, n, API "Util/Search/Results?_sModelName=Mod&_sSearchString=riivolution&_idGameRow=%d&_nPage=%d", game, page);
}
void gb_url_games(char *out, size_t n, const char *query)
{
    size_t o = (size_t)snprintf(out, n, API "Util/Game/NameMatch?_sName=");
    for (const char *p = query; *p && o + 4 < n; p++) {
        if (isalnum((unsigned char)*p)) out[o++] = *p;
        else o += (size_t)snprintf(out + o, n - o, "%%%02X", (unsigned char)*p);
    }
    out[o < n ? o : n - 1] = 0;
}
void gb_url_page(char *out, size_t n, int mod) { snprintf(out, n, API "Mod/%d/DownloadPage", mod); }
void gb_url_about(char *out, size_t n, int mod) { snprintf(out, n, API "Mod/%d?_csvProperties=_sText", mod); }
void gb_url_names(char *out, size_t n, long long f) { snprintf(out, n, API "File/%lld/RawFileList", f); }
void gb_url_download(char *out, size_t n, long long f) { snprintf(out, n, "https://gamebanana.com/dl/%lld", f); }
void gb_url_web(char *out, size_t n, int mod) { snprintf(out, n, "https://gamebanana.com/mods/%d", mod); }

static const char *str(const json_t *o, const char *k) { const char *s = json_string_value(json_object_get(o, k)); return s ? s : ""; }

/* Titles that should not be listed even when the site has put no rating on them. */
static bool name_ok(const char *s)
{
    static const char *const NO[] = { "nude", "naked", "nsfw", "porn", "hentai" };
    for (size_t i = 0; i < sizeof NO / sizeof NO[0]; i++) if (strcasestr(s, NO[i])) return false;
    return true;
}

int gb_parse_list(const char *json, size_t len, GbMod *list, int have, int max, bool *more)
{
    *more = false;
    json_t *root = json_loadb(json, len, 0, NULL); json_t *rec = json_object_get(root, "_aRecords");
    if (!json_is_array(rec)) { json_decref(root); return -1; }
    json_t *meta = json_object_get(root, "_aMetadata");
    *more = json_is_false(json_object_get(meta, "_bIsComplete"));
    int added = 0; size_t i; json_t *m;
    json_array_foreach(rec, i, m) {
        if (have + added >= max) { *more = false; break; }
        int id = (int)json_integer_value(json_object_get(m, "_idRow"));
        if (id <= 0 || strcmp(str(m, "_sModelName"), "Mod")) continue;
        if (json_is_true(json_object_get(m, "_bHasContentRatings")) || !name_ok(str(m, "_sName"))) continue;
        if (json_is_false(json_object_get(m, "_bHasFiles"))) continue;
        const char *vis = str(m, "_sInitialVisibility"); if (vis[0] && strcmp(vis, "show")) continue;
        bool seen = false; for (int k = 0; k < have + added; k++) if (list[k].id == id) seen = true;
        if (seen) continue;
        GbMod *d = &list[have + added];
        d->id = id;
        ascii_fold(str(m, "_sName"), d->name, sizeof d->name);
        ascii_fold(str(json_object_get(m, "_aSubmitter"), "_sName"), d->author, sizeof d->author);
        if (!d->name[0]) snprintf(d->name, sizeof d->name, "Mod %d", id);
        added++;
    }
    json_decref(root);
    return added;
}

int gb_parse_games(const char *json, size_t len, int *ids, char (*names)[64], int max)
{
    json_t *root = json_loadb(json, len, 0, NULL); json_t *rec = json_object_get(root, "_aRecords");
    int n = 0; size_t i; json_t *g;
    if (!json_is_array(rec)) { json_decref(root); return 0; }     /* no match gives an error object */
    json_array_foreach(rec, i, g) {
        int id = (int)json_integer_value(json_object_get(g, "_idRow"));
        if (id <= 0 || n >= max) continue;
        ids[n] = id; ascii_fold(str(g, "_sName"), names[n], sizeof names[n]); n++;
    }
    json_decref(root);
    return n;
}

int gb_parse_files(const char *json, size_t len, GbFile *out, int max)
{
    json_t *root = json_loadb(json, len, 0, NULL); json_t *files = json_object_get(root, "_aFiles");
    if (!json_is_array(files)) { json_decref(root); return -1; }
    if (json_is_true(json_object_get(root, "_bIsTrashed")) || json_is_true(json_object_get(root, "_bIsWithheld"))) { json_decref(root); return 0; }
    int n = 0; size_t i; json_t *f;
    json_array_foreach(files, i, f) {
        if (n >= max) break;
        const char *file = str(f, "_sFile"), *md5 = str(f, "_sMd5Checksum"), *dot = strrchr(file, '.');
        if (!dot || (strcasecmp(dot, ".zip") && strcasecmp(dot, ".7z") && strcasecmp(dot, ".rar"))) continue;
        if (strcmp(str(f, "_sAvResult"), "clean") || strlen(md5) != 32 || json_is_true(json_object_get(f, "_bIsArchived"))) continue;
        GbFile *d = &out[n];
        d->file_id = json_integer_value(json_object_get(f, "_idRow"));
        d->size = json_integer_value(json_object_get(f, "_nFilesize"));
        if (d->file_id <= 0 || d->size <= 0) continue;
        ascii_fold(file, d->name, sizeof d->name);
        ascii_fold(str(f, "_sVersion"), d->version, sizeof d->version);
        ascii_fold(str(f, "_sDescription"), d->about, sizeof d->about);
        for (int k = 0; k < 33; k++) d->md5[k] = (char)tolower((unsigned char)md5[k]);
        n++;
    }
    json_decref(root);
    return n;
}

/* The description is a piece of HTML. Tags are dropped, and line breaks and paragraphs become spaces. */
void gb_parse_about(const char *json, size_t len, char *out, size_t n)
{
    out[0] = 0;
    json_t *root = json_loadb(json, len, 0, NULL);
    const char *s = str(root, "_sText");
    size_t cap = strlen(s) + 1; char *t = malloc(cap);
    if (t) {
        size_t o = 0; bool tag = false, space = true;
        while (*s) {
            char c = *s;
            if (c == '<') { tag = true; s++; continue; }
            if (tag) { s++; if (c == '>') { tag = false; if (!space) { t[o++] = ' '; space = true; } } continue; }
            static const struct { const char *in; char out; } ENT[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&#39;", '\'' }, { "&nbsp;", ' ' } };
            int used = 0;
            for (size_t k = 0; k < sizeof ENT / sizeof ENT[0]; k++) if (!strncmp(s, ENT[k].in, strlen(ENT[k].in))) { c = ENT[k].out; used = (int)strlen(ENT[k].in); break; }
            s += used ? used : 1;
            if (c == '\n' || c == '\r' || c == '\t') c = ' ';
            if (c == ' ' && space) continue;
            space = c == ' ';
            t[o++] = c;
        }
        t[o] = 0;
        ascii_fold(t, out, n);
        free(t);
    }
    json_decref(root);
}

bool gb_names_are_pack(const char *names, size_t len)
{
    char line[512], prefix[256]; int depth = -1; size_t o = 0;
    for (size_t i = 0; i <= len; i++) {
        if (i == len || names[i] == '\n') {
            line[o] = 0; while (o && line[o - 1] == '\r') line[--o] = 0;
            if (o && modx_find_root(line, prefix, sizeof prefix, &depth)) return true;
            o = 0;
        } else if (o + 1 < sizeof line) line[o++] = names[i];
    }
    return false;
}
