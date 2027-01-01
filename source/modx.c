#include <archive.h>
#include <archive_entry.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "modx.h"

#define MAX_FILES 8500                       /* the install record holds 9000 lines, folders included */
#define MAX_TOTAL (3LL * 1024 * 1024 * 1024)
#define BUF 65536

/* A copy of the name with forward slashes and no leading "./". */
static void tidy(const char *in, char *out, size_t n)
{
    while (in[0] == '.' && (in[1] == '/' || in[1] == '\\')) in += 2;
    size_t o = 0;
    for (; *in && o + 1 < n; in++) out[o++] = *in == '\\' ? '/' : *in;
    out[o] = 0;
}

int modx_sd;

int modx_find_root(const char *name, char *prefix, size_t n, int *depth)
{
    char s[512]; tidy(name, s, sizeof s);
    size_t len = strlen(s);
    if (len < 4 || strcasecmp(s + len - 4, ".xml")) return 0;
    if (strstr(s, "__MACOSX/")) return 0;
    int level = 0;
    for (const char *p = s; p; p = strchr(p, '/'), p = p ? p + 1 : NULL, level++) {
        /* riivolution/x.xml with nothing in between */
        if (!strncasecmp(p, "riivolution/", 12) && !strchr(p + 12, '/')) {
            if (*depth >= 0 && level >= *depth) return 0;          /* keep the one nearest the top */
            if ((size_t)(p - s) >= n) return 0;
            memcpy(prefix, s, (size_t)(p - s)); prefix[p - s] = 0; *depth = level;
            return 1;
        }
    }
    return 0;
}

int modx_target(const char *name, const char *prefix, char *out, size_t n)
{
    static const char *const OFF[] = { "apps", "private", "title", "ticket", "shared1", "shared2", "sys", "tmp", "import",
                                       "meta", "wbfs", "games", "wad", "wads", "depanneur", "__MACOSX", "" };
    char s[512]; tidy(name, s, sizeof s);
    size_t pl = strlen(prefix);
    if (strncasecmp(s, prefix, pl)) return 0;
    char *rel = s + pl;
    for (char *p = rel; *p; p++) if (*p == '?') *p = '_';      /* the card cannot hold a ? in a name */
    size_t len = strlen(rel);
    if (!len || rel[len - 1] == '/') return 0;
    if (!zip_name_ok(rel, out, n)) return -1;
    char *slash = strchr(out, '/');
    if (!slash) return 0;                                      /* loose files are read me files and pictures */
    size_t top = (size_t)(slash - out);
    if (!strncasecmp(out, "apps/depanneur/", 15)) return 0;
    for (int i = modx_sd ? 1 : 0; OFF[i][0]; i++) if (strlen(OFF[i]) == top && !strncasecmp(out, OFF[i], top)) return 0;
    if (!strncasecmp(out, "riivolution/save/", 17) || !strncasecmp(out, "riivolution/config/", 19)) {
        return 0;                                              /* the player's own saves and choices */
    }
    return 1;
}

/* ---- reading the archive from the card ---- */
typedef struct { FILE *f; unsigned char buf[BUF]; } Src;
static la_ssize_t src_read(struct archive *a, void *c, const void **out)
{
    (void)a; Src *s = c; *out = s->buf;
    size_t got = fread(s->buf, 1, BUF, s->f);
    return got == 0 && ferror(s->f) ? -1 : (la_ssize_t)got;
}
static la_int64_t src_seek(struct archive *a, void *c, la_int64_t off, int whence)
{
    (void)a; Src *s = c;
    if (fseek(s->f, (long)off, whence)) return ARCHIVE_FATAL;
    return ftell(s->f);
}

static struct archive *open_it(const char *path, Src *s)
{
    s->f = fopen(path, "rb"); if (!s->f) return NULL;
    struct archive *a = archive_read_new();
    if (!a) { fclose(s->f); return NULL; }
    archive_read_support_format_zip(a);
    archive_read_support_format_7zip(a);
    archive_read_support_format_rar(a);
    archive_read_support_format_rar5(a);
    archive_read_set_read_callback(a, src_read);
    archive_read_set_seek_callback(a, src_seek);
    archive_read_set_callback_data(a, s);
    if (archive_read_open1(a) != ARCHIVE_OK) { archive_read_free(a); fclose(s->f); return NULL; }
    return a;
}
static void close_it(struct archive *a, Src *s) { archive_read_free(a); fclose(s->f); }

static const char *entry_name(struct archive_entry *e)
{
    const char *n = archive_entry_pathname_utf8(e);
    return n ? n : archive_entry_pathname(e);
}

/* Makes every folder above rel and reports the new ones. */
static int make_dirs(const char *root, const char *rel, zip_log_fn log, void *ctx)
{
    char part[512], path[768];
    for (size_t i = 1; rel[i]; i++) {
        if (rel[i] != '/') continue;
        memcpy(part, rel, i); part[i] = 0;
        snprintf(path, sizeof path, "%s%s", root, part);
        struct stat st;
        if (stat(path, &st) == 0) { if (!S_ISDIR(st.st_mode)) return -1; continue; }
        if (mkdir(path, 0777)) return -1;
        if (log) log(ctx, 'd', part);
    }
    return 0;
}

static int fail(ZipInfo *info, const char *what, const char *why)
{
    snprintf(info->err, sizeof info->err, why ? "%s: %.70s" : "%s", what, why);
    return -1;
}

int modx_extract(const char *archive, const char *root, modx_keep_fn keep, zip_log_fn log, void *ctx, zip_prog_fn prog, volatile int *cancel, ZipInfo *info)
{
    memset(info, 0, sizeof *info);
    Src *src = malloc(sizeof *src); unsigned char *buf = malloc(BUF);
    char prefix[256] = ""; int depth = -1, count = 0, done_n = 0, rc = -1;
    if (!src || !buf) { fail(info, "Out of memory", NULL); goto done; }

    /* first pass: find the pack inside the archive and check every name before anything is written */
    struct archive *a = open_it(archive, src);
    if (!a) { fail(info, "This isn't a zip, 7z or rar file", NULL); goto done; }
    struct archive_entry *e; int r;
    while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        const char *n = entry_name(e); count++;
        if (cancel && *cancel) { close_it(a, src); fail(info, "Stopped", NULL); goto done; }
        if (!n) { close_it(a, src); fail(info, "A file name in this pack can't be read", NULL); goto done; }
        if (archive_entry_filetype(e) != AE_IFDIR) modx_find_root(n, prefix, sizeof prefix, &depth);
        if (archive_entry_is_encrypted(e)) { close_it(a, src); fail(info, "This pack needs a password", NULL); goto done; }
    }
    if (r != ARCHIVE_EOF) { fail(info, "The pack is damaged or uses something Depanneur can't read", archive_error_string(a)); close_it(a, src); goto done; }
    close_it(a, src);
    if (depth < 0 && !modx_sd) { fail(info, "There is no Riivolution XML in this pack", NULL); goto done; }

    a = open_it(archive, src);
    if (!a) { fail(info, "Can't read the download from the SD card", NULL); goto done; }
    while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        const char *n = entry_name(e); done_n++;
        if (cancel && *cancel) { fail(info, "Stopped", NULL); goto close; }
        if (!n || archive_entry_filetype(e) != AE_IFREG) continue;      /* folders are made as needed; links are left out */
        char rel[240], path[512];
        int t = modx_target(n, prefix, rel, sizeof rel);
        if (t < 0) { fail(info, "Refused: unsafe file name", n); goto close; }
        if (!t) continue;
        if (info->files >= MAX_FILES) { fail(info, "This pack has too many files", NULL); goto close; }
        if (make_dirs(root, rel, log, ctx)) { fail(info, "Can't create a folder on the SD card", NULL); goto close; }
        snprintf(path, sizeof path, "%s%s", root, rel);
        int theirs = keep ? keep(ctx, rel) : 0;
        FILE *o = fopen(path, "wb");
        if (!o) { fail(info, "Can't write to the SD card", rel); goto close; }
        if (!theirs && log) log(ctx, 'f', rel);                 /* listed first, so a failed install can take it back */
        for (;;) {
            la_ssize_t got = archive_read_data(a, buf, BUF);
            if (got == 0) break;
            if (got < 0) { if (archive_errno(a) == ENOMEM) fail(info, "This pack needs more memory than the Wii has", NULL); else fail(info, "Couldn't unpack", archive_error_string(a)); fclose(o); remove(path); goto close; }
            info->bytes += got;
            if (info->bytes > MAX_TOTAL) { fail(info, "The pack is bigger than Depanneur will unpack", NULL); fclose(o); remove(path); goto close; }
            if (fwrite(buf, 1, (size_t)got, o) != (size_t)got) { fail(info, "The SD card is full or can't be written", NULL); fclose(o); remove(path); goto close; }
            if (cancel && *cancel) { fail(info, "Stopped", NULL); fclose(o); remove(path); goto close; }
        }
        if (fclose(o)) { fail(info, "The SD card is full or can't be written", NULL); remove(path); goto close; }
        info->files++;
        if (prog) prog(done_n, count);
    }
    if (r != ARCHIVE_EOF) { fail(info, "The pack is damaged", archive_error_string(a)); goto close; }
    if (!info->files) { fail(info, "There was nothing to install in this pack", NULL); goto close; }
    info->total = info->files; rc = 0;
close:
    close_it(a, src);
done:
    free(src); free(buf);
    return rc;
}
