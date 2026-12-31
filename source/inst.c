#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "inst.h"
#include "store.h"
#include "zipx.h"

#define MAX_LINES 9000

static int by_len_desc(const void *a, const void *b);

/* Apps live on the drive chosen in Settings. Mods (ids starting with gbmod-) live where Riivolution reads them. */
static const char *drive_of(const char *id) { return strncmp(id, "gbmod-", 6) ? app_drive : mod_drive(); }
static void rec_path(const char *id, char *out, size_t n) { snprintf(out, n, "%sapps/depanneur/installed/%s.txt", drive_of(id), id); }
static void new_path(const char *id, char *out, size_t n) { snprintf(out, n, "%sapps/depanneur/installed/newrec.tmp", drive_of(id)); }

typedef struct { char **v; int n; } Lines;
static void lines_add(Lines *l, const char *s) { if (l->n < MAX_LINES) { char *d = strdup(s); if (d) l->v[l->n++] = d; } }
static bool lines_has(const Lines *l, const char *s) { for (int i = 0; i < l->n; i++) if (!strcasecmp(l->v[i], s)) return true;          /* the card ignores case */ return false; }
static void lines_free(Lines *l) { for (int i = 0; i < l->n; i++) free(l->v[i]); free(l->v); l->v = NULL; l->n = 0; }
static bool lines_init(Lines *l) { l->n = 0; l->v = calloc(MAX_LINES, sizeof(char *)); return l->v != NULL; }

/* Reads a record. Version goes to ver (may be NULL); file lines go to files, folder lines to dirs (either may be NULL). */
static bool rec_read(const char *id, char *ver, size_t vn, Lines *files, Lines *dirs)
{
    char p[160]; rec_path(id, p, sizeof p);
    FILE *f = fopen(p, "r"); if (!f) return false;
    char ln[260]; bool head = false;
    while (fgets(ln, sizeof ln, f)) {
        size_t n = strlen(ln); while (n && (ln[n - 1] == '\n' || ln[n - 1] == '\r')) ln[--n] = 0;
        if (!head) { if (strcmp(ln, "depanneur-install 1")) { fclose(f); return false; } head = true; continue; }
        if (!strncmp(ln, "version ", 8)) { if (ver) snprintf(ver, vn, "%s", ln + 8); }
        else if (!strncmp(ln, "f ", 2) && files) lines_add(files, ln + 2);
        else if (!strncmp(ln, "d ", 2) && dirs) lines_add(dirs, ln + 2);
    }
    fclose(f); return head;
}

bool inst_version(const char *id, char *buf, size_t n) { buf[0] = 0; return rec_read(id, buf, n, NULL, NULL); }

static bool card_file(const App *a, const char *name, char *p, size_t n)
{
    snprintf(p, n, "%sapps/%s/%s", drive_of(a->id), a->folder, name);
    struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

/* The <version> line of the app's meta.xml, the same one the Homebrew Channel shows. */
static void meta_version(const App *a, char *buf, size_t n)
{
    buf[0] = 0;
    char p[200]; if (!card_file(a, "meta.xml", p, sizeof p)) return;
    FILE *f = fopen(p, "rb"); if (!f) return;
    char x[4096]; size_t got = fread(x, 1, sizeof x - 1, f); fclose(f); x[got] = 0;
    const char *s = strstr(x, "<version>"); if (!s) return;
    s += 9;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    const char *e = strchr(s, '<'); if (!e) return;
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) e--;
    snprintf(buf, n, "%.*s", (int)(e - s), s);
}

void inst_card_version(const App *a, char *buf, size_t n)
{
    if (!inst_version(a->id, buf, n)) meta_version(a, buf, n);
}

int inst_state(const App *a)
{
    char v[24];
    if (inst_version(a->id, v, sizeof v)) return ver_cmp(a->version, v) > 0 ? IS_UPDATE : IS_OK;
    char p[200]; snprintf(p, sizeof p, "%sapps/%s", drive_of(a->id), a->folder);
    struct stat st; if (stat(p, &st) || !S_ISDIR(st.st_mode)) return IS_NONE;
    if (!card_file(a, "boot.dol", p, sizeof p) && !card_file(a, "boot.elf", p, sizeof p)) return IS_OTHER;
    meta_version(a, v, sizeof v);
    /* without a number on both sides there is nothing to compare, so no update is offered */
    return strpbrk(v, "0123456789") && ver_cmp(a->version, v) > 0 ? IS_UPDATE : IS_OK;
}

struct InstTx { FILE *f; char id[40]; char tmp[96]; Lines old; bool loaded; };

InstTx *inst_begin(const App *a)
{
    InstTx *t = calloc(1, sizeof *t); if (!t) return NULL;
    snprintf(t->id, sizeof t->id, "%s", a->id);
    new_path(t->id, t->tmp, sizeof t->tmp);
    t->f = fopen(t->tmp, "w");
    if (!t->f) { free(t); return NULL; }
    return t;
}

void inst_log(void *tx, char kind, const char *rel)
{
    InstTx *t = tx; if (t && t->f) { fprintf(t->f, "%c %s\n", kind, rel); fflush(t->f); }     /* on the card at once, so a full card can still be cleaned up */
}

void inst_abort(InstTx *t) { if (!t) return; if (t->f) fclose(t->f); remove(t->tmp); if (t->old.v) lines_free(&t->old); free(t); }

int inst_foreign(void *tx, const char *rel)
{
    InstTx *t = tx; if (!t) return 0;
    char p[300]; snprintf(p, sizeof p, "%s%s", drive_of(t->id), rel);
    struct stat st; if (stat(p, &st)) return 0;
    if (!t->loaded) { t->loaded = true; if (lines_init(&t->old)) rec_read(t->id, NULL, 0, &t->old, NULL); }
    return !(t->old.v && lines_has(&t->old, rel));
}

void inst_undo(InstTx *t)
{
    if (!t) return;
    if (t->f) fclose(t->f);
    t->f = NULL;
    Lines had, dirs, hadd;
    if (lines_init(&had) && lines_init(&dirs) && lines_init(&hadd)) {
        rec_read(t->id, NULL, 0, &had, &hadd);
        FILE *f = fopen(t->tmp, "r"); char ln[260], p[300];
        while (f && fgets(ln, sizeof ln, f)) {
            size_t n = strlen(ln); while (n && (ln[n - 1] == '\n' || ln[n - 1] == '\r')) ln[--n] = 0;
            if (!strncmp(ln, "f ", 2) && !lines_has(&had, ln + 2)) { snprintf(p, sizeof p, "%s%s", drive_of(t->id), ln + 2); remove(p); }
            else if (!strncmp(ln, "d ", 2)) lines_add(&dirs, ln + 2);
        }
        if (f) fclose(f);
        qsort(dirs.v, (size_t)dirs.n, sizeof(char *), by_len_desc);
        for (int i = 0; i < dirs.n; i++) { snprintf(p, sizeof p, "%s%s", drive_of(t->id), dirs.v[i]); rmdir(p); }
        lines_free(&had); lines_free(&dirs); lines_free(&hadd);
    }
    inst_abort(t);
}

bool inst_commit(InstTx *t, const App *a, char *err, size_t errlen)
{
    if (!t) return false;
    fclose(t->f); t->f = NULL;
    Lines nf, nd, of, od; bool ok = lines_init(&nf) && lines_init(&nd) && lines_init(&of) && lines_init(&od);
    if (!ok) { snprintf(err, errlen, "Out of memory"); inst_abort(t); return false; }
    /* new entries from this install */
    FILE *f = fopen(t->tmp, "r"); char ln[260];
    while (f && fgets(ln, sizeof ln, f)) { size_t n = strlen(ln); while (n && (ln[n - 1] == '\n' || ln[n - 1] == '\r')) ln[--n] = 0; if (!strncmp(ln, "f ", 2)) lines_add(&nf, ln + 2); else if (!strncmp(ln, "d ", 2)) lines_add(&nd, ln + 2); }
    if (f) fclose(f);
    /* what an earlier version left: files the new one no longer has are removed, folders are kept in the record */
    if (rec_read(a->id, NULL, 0, &of, &od)) {
        for (int i = 0; i < of.n; i++) if (!lines_has(&nf, of.v[i])) {
            char clean[220], p[300];
            if (!zip_name_ok(of.v[i], clean, sizeof clean)) continue;
            snprintf(p, sizeof p, "%s%s", drive_of(a->id), clean); remove(p);
        }
        for (int i = 0; i < od.n; i++) if (!lines_has(&nd, od.v[i])) lines_add(&nd, od.v[i]);
    }
    /* the record is written to a temporary name first, then moved into place */
    char rp[160], tp[170]; rec_path(a->id, rp, sizeof rp); snprintf(tp, sizeof tp, "%s.tmp", rp);
    FILE *o = fopen(tp, "w");
    if (!o) { snprintf(err, errlen, "Cannot save the install record on the drive"); ok = false; }
    else {
        fprintf(o, "depanneur-install 1\nversion %s\nname %s\n", a->version, a->name);
        for (int i = 0; i < nd.n; i++) fprintf(o, "d %s\n", nd.v[i]);
        for (int i = 0; i < nf.n; i++) fprintf(o, "f %s\n", nf.v[i]);
        ok = fclose(o) == 0;
        if (ok) { remove(rp); ok = rename(tp, rp) == 0; }
        if (!ok) { remove(tp); snprintf(err, errlen, "Cannot save the install record on the drive"); }
    }
    lines_free(&nf); lines_free(&nd); lines_free(&of); lines_free(&od);
    remove(t->tmp); if (t->old.v) lines_free(&t->old); free(t);
    return ok;
}

static int by_len_desc(const void *a, const void *b) { return (int)strlen(*(char *const *)b) - (int)strlen(*(char *const *)a); }

int inst_remove(const char *id)
{
    Lines fl, dl; if (!lines_init(&fl) || !lines_init(&dl)) return -1;
    int removed = 0;
    if (!rec_read(id, NULL, 0, &fl, &dl)) { lines_free(&fl); lines_free(&dl); return -1; }
    for (int i = 0; i < fl.n; i++) {
        char clean[220], p[300];
        if (!zip_name_ok(fl.v[i], clean, sizeof clean)) continue;         /* the record is a plain file on the card, so every path is checked again */
        snprintf(p, sizeof p, "%s%s", drive_of(id), clean);
        if (remove(p) == 0) removed++;
    }
    qsort(dl.v, (size_t)dl.n, sizeof(char *), by_len_desc);
    for (int i = 0; i < dl.n; i++) {                                       /* deepest first; a folder that still holds the app's own saves is left alone */
        char clean[220], p[300];
        if (!zip_name_ok(dl.v[i], clean, sizeof clean)) continue;
        snprintf(p, sizeof p, "%s%s", drive_of(id), clean); rmdir(p);
    }
    char rp[160]; rec_path(id, rp, sizeof rp); remove(rp);
    lines_free(&fl); lines_free(&dl);
    return removed;
}
