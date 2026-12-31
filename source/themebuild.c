/* Rebuilds a Wii Menu theme from the menu file and a theme pack. See themebuild.h.

   The menu file is a U8 archive. Many of its files are themselves compressed (ASH0 or LZ77) U8 archives. First every
   file in it, at every depth, is listed under its full path. Then the pack, which describes the theme as a tree, is
   walked: each entry is either "copy this from the menu file" or "start from this menu file and apply these changes".
   The result is the same file, byte for byte, as the theme the pack was made from.

   Pack layout (numbers are big-endian): "DTPK", version, SHA-256 of the menu file, SHA-256 of the result, result
   size, size of the tree, then the tree compressed with zlib. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <zlib.h>
#include "themebuild.h"
#include "sha256.h"

#define MAX_ITEMS 6000
#define MAX_OUT (48u << 20)

typedef unsigned char u8_;
typedef struct { char *key; const u8_ *raw; size_t raw_len; const u8_ *data; size_t len; } Item;
typedef struct { Item *items; int n; u8_ **owned; int nowned; } Index;
typedef struct { u8_ *p; size_t n, cap; int bad; } Buf;

static unsigned be32(const u8_ *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static void buf_add(Buf *b, const void *d, size_t n)
{
    if (b->bad || n > MAX_OUT || b->n + n > MAX_OUT) { b->bad = 1; return; }
    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap : 65536; while (cap < b->n + n) cap *= 2;
        u8_ *q = realloc(b->p, cap); if (!q) { b->bad = 1; return; }
        b->p = q; b->cap = cap;
    }
    if (d) memcpy(b->p + b->n, d, n); else memset(b->p + b->n, 0, n);
    b->n += n;
}

/* ------------------------------------------------------------------ the two kinds of compression */
typedef struct { const u8_ *d; size_t len, bit; } Bits;
static unsigned bits(Bits *b, int n)
{
    unsigned v = 0;
    while (n--) { v <<= 1; if ((b->bit >> 3) < b->len) v |= b->d[b->bit >> 3] >> (7 - (b->bit & 7)) & 1; b->bit++; }
    return v;
}
typedef struct { unsigned short child[2][4096]; int n; } Tree;          /* values below 0x8000 are nodes */
static unsigned tree_read(Tree *t, Bits *b, int width, int depth)
{
    if (depth > 40 || t->n >= 4095 || (b->bit >> 3) >= b->len) return 0x8000;
    if (!bits(b, 1)) return 0x8000 | bits(b, width);
    int me = t->n++;
    t->child[0][me] = tree_read(t, b, width, depth + 1);
    t->child[1][me] = tree_read(t, b, width, depth + 1);
    return me;
}
static unsigned tree_walk(const Tree *t, unsigned root, Bits *b)
{
    int guard = 0;
    while (!(root & 0x8000) && guard++ < 64) root = t->child[bits(b, 1)][root];
    return root & 0x7FFF;
}
static u8_ *ash_open(const u8_ *d, size_t len, size_t *out_len)
{
    if (len < 16) return NULL;
    size_t size = be32(d + 4) & 0xFFFFFF, split = be32(d + 8), n = 0;
    if (!size || split >= len) return NULL;
    u8_ *o = malloc(size); Tree *ts = calloc(1, sizeof *ts), *td = calloc(1, sizeof *td);
    if (o && ts && td) {
        Bits s = { d, len, 12 * 8 }, x = { d, len, split * 8 };
        unsigned rs = tree_read(ts, &s, 9, 0), rd = tree_read(td, &x, 11, 0);
        while (n < size && (s.bit >> 3) <= len) {
            unsigned c = tree_walk(ts, rs, &s);
            if (c < 256) { o[n++] = c; continue; }
            size_t back = tree_walk(td, rd, &x) + 1, run = (c & 0xFF) + 3;
            if (back > n) break;
            while (run-- && n < size) { o[n] = o[n - back]; n++; }
        }
    }
    free(ts); free(td);
    if (n != size) { free(o); return NULL; }
    *out_len = size; return o;
}
static u8_ *lz_open(const u8_ *d, size_t len, size_t *out_len)
{
    size_t size = d[5] | d[6] << 8 | (size_t)d[7] << 16, n = 0, i = 8;
    u8_ *o = size ? malloc(size) : NULL; if (!o) return NULL;
    while (n < size && i < len) {
        unsigned flags = d[i++];
        for (int k = 0; k < 8 && n < size; k++) {
            if (flags & (0x80 >> k)) {
                if (i + 2 > len) goto bad;
                size_t run = (d[i] >> 4) + 3, back = ((d[i] & 15) << 8 | d[i + 1]) + 1; i += 2;
                if (back > n) goto bad;
                while (run-- && n < size) { o[n] = o[n - back]; n++; }
            } else { if (i >= len) goto bad; o[n++] = d[i++]; }
        }
    }
    if (n == size) { *out_len = size; return o; }
bad:
    free(o); return NULL;
}
/* Writes d as LZ77 using the choices recorded from the original file, so the bytes come out the same. */
static int lz_replay(Buf *out, const u8_ *d, size_t len, const u8_ *tok, size_t ntok)
{
    u8_ head[8] = { 'L', 'Z', '7', '7', 0x10, len & 0xFF, (len >> 8) & 0xFF, (len >> 16) & 0xFF };
    buf_add(out, head, 8);
    size_t at = 0, t = 0;
    while (at < len) {
        if (t >= ntok) return -1;
        unsigned flags = tok[t++]; u8_ group[1 + 8 * 2]; int g = 1; group[0] = flags;
        for (int k = 0; k < 8 && at < len; k++) {
            if (flags & (0x80 >> k)) {
                if (t + 2 > ntok) return -1;
                size_t run = (tok[t] >> 4) + 3, back = ((tok[t] & 15) << 8 | tok[t + 1]) + 1;
                if (back > at || run > len - at) return -1;
                for (size_t j = 0; j < run; j++) if (d[at + j] != d[at + j - back]) return -1;
                group[g++] = tok[t++]; group[g++] = tok[t++]; at += run;
            } else group[g++] = d[at++];
        }
        buf_add(out, group, g);
    }
    return t == ntok ? 0 : -1;
}

/* ------------------------------------------------------------------ listing the menu file */
static int index_archive(Index *x, const u8_ *d, size_t len, const char *prefix, int depth);
static int index_file(Index *x, const char *key, const u8_ *raw, size_t raw_len, int depth)
{
    if (x->n >= MAX_ITEMS) return -1;
    const u8_ *data = raw; size_t len = raw_len; u8_ *mine = NULL;
    if (raw_len > 16 && !memcmp(raw, "ASH0", 4)) mine = ash_open(raw, raw_len, &len);
    else if (raw_len > 8 && !memcmp(raw, "LZ77\x10", 5)) mine = lz_open(raw, raw_len, &len);
    if (mine) { data = mine; x->owned[x->nowned++] = mine; } else len = raw_len;
    Item *it = &x->items[x->n++];
    it->key = strdup(key); it->raw = raw; it->raw_len = raw_len; it->data = data; it->len = len;
    if (!it->key) return -1;
    if (depth < 3 && len > 32 && be32(data) == 0x55AA382D) return index_archive(x, data, len, key, depth + 1);
    return 0;
}
static int index_archive(Index *x, const u8_ *d, size_t len, const char *prefix, int depth)
{
    size_t root = be32(d + 4); if (root + 12 > len) return -1;
    size_t count = be32(d + root + 8), strings = root + count * 12;
    if (count < 1 || count > MAX_ITEMS || strings > len) return -1;
    char path[256]; size_t end[16], plen[16]; int sp = 0;
    snprintf(path, sizeof path, "%s", prefix);
    for (size_t i = 1; i < count; i++) {
        const u8_ *nd = d + root + i * 12;
        size_t name_at = strings + (be32(nd) & 0xFFFFFF), off = be32(nd + 4), size = be32(nd + 8);
        if (name_at >= len || !memchr(d + name_at, 0, len - name_at)) return -1;
        while (sp && i >= end[sp - 1]) path[plen[--sp]] = 0;
        size_t at = strlen(path);
        if (snprintf(path + at, sizeof path - at, "%s%s", at ? "/" : "", (const char *)d + name_at) >= (int)(sizeof path - at)) return -1;
        if (nd[0] == 1) { if (sp >= 16) return -1; end[sp] = size; plen[sp++] = at; }
        else {
            if (off > len || size > len - off) return -1;
            if (index_file(x, path, d + off, size, depth)) return -1;
            path[at] = 0;
        }
    }
    return 0;
}
static int by_key(const void *a, const void *b) { return strcmp(((const Item *)a)->key, ((const Item *)b)->key); }
static const Item *find(const Index *x, const char *key)
{
    Item want; want.key = (char *)key;
    return bsearch(&want, x->items, x->n, sizeof(Item), by_key);
}

/* ------------------------------------------------------------------ writing the theme from the pack's tree */
typedef struct { const u8_ *p; size_t n, at; int bad; } Rd;
static const u8_ *take(Rd *r, size_t n) { if (r->bad || n > r->n - r->at) { r->bad = 1; return NULL; } const u8_ *p = r->p + r->at; r->at += n; return p; }
static unsigned rd8(Rd *r) { const u8_ *p = take(r, 1); return p ? *p : 0; }
static unsigned rd32(Rd *r) { const u8_ *p = take(r, 4); return p ? be32(p) : 0; }
static void rdstr(Rd *r, char *out, size_t n)
{
    const u8_ *p = take(r, 2); size_t len = p ? (size_t)(p[0] << 8 | p[1]) : 0;
    const u8_ *s = take(r, len);
    if (!s || len >= n) { r->bad = 1; out[0] = 0; return; }
    memcpy(out, s, len); out[len] = 0;
}

/* One entry: 0 copies a menu file as it is, 1 is an archive (its pieces in order), 2 is a file made from changes.
   Entries 1 and 2 may be compressed again afterwards. Appends the result to out. */
static void entry(Rd *r, const Index *x, Buf *out, int depth)
{
    unsigned kind = rd8(r); char key[256];
    if (r->bad || depth > 10) { r->bad = 1; return; }
    if (kind == 0) {
        rdstr(r, key, sizeof key); const Item *it = find(x, key);
        if (!it) { r->bad = 1; return; }
        buf_add(out, it->raw, it->raw_len); return;
    }
    unsigned packed = rd8(r);
    const u8_ *tok = NULL, *tail = NULL; size_t ntok = 0, ntail = 0;
    if (packed) { ntok = rd32(r); tok = take(r, ntok); ntail = rd32(r); tail = take(r, ntail); }
    Buf body = { 0 };
    if (kind == 2) {
        rdstr(r, key, sizeof key); const Item *it = key[0] ? find(x, key) : NULL;
        if (key[0] && !it) { r->bad = 1; return; }
        for (;;) {
            unsigned op = rd8(r);
            if (r->bad || !op) break;
            if (op == 1) { size_t n = rd32(r); const u8_ *p = take(r, n); if (p) buf_add(&body, p, n); }
            else if (op == 2) { size_t off = rd32(r), n = rd32(r); if (!it || off > it->len || n > it->len - off) r->bad = 1; else buf_add(&body, it->data + off, n); }
            else r->bad = 1;
        }
    } else if (kind == 1) {
        size_t count = rd32(r);
        if (count > MAX_ITEMS * 2) r->bad = 1;
        for (size_t i = 0; i < count && !r->bad && !body.bad; i++) entry(r, x, &body, depth + 1);
    } else r->bad = 1;
    if (body.bad) out->bad = 1;
    else if (!r->bad) {
        if (!packed) buf_add(out, body.p, body.n);
        else if (lz_replay(out, body.p, body.n, tok, ntok)) r->bad = 1;
        else buf_add(out, tail, ntail);
    }
    free(body.p);
}

static void digest(const u8_ *d, size_t n, u8_ out[32])
{
    char hex[65]; sha256_mem(d, n, hex);
    for (int i = 0; i < 32; i++) { unsigned v = 0; sscanf(hex + i * 2, "%2x", &v); out[i] = v; }
}

unsigned char *theme_build(const unsigned char *base, size_t base_len, const unsigned char *pack, size_t pack_len,
                           size_t *out_len, char *err, size_t errlen)
{
    u8_ h[32];
    if (pack_len < 80 || memcmp(pack, "DTPK", 4) || be32(pack + 4) != 2) { snprintf(err, errlen, "This theme pack can't be read"); return NULL; }
    digest(base, base_len, h);
    if (base_len < 32 || memcmp(h, pack + 8, 32)) { snprintf(err, errlen, "The menu file isn't the one this theme is made for"); return NULL; }
    size_t want = be32(pack + 72); uLongf tree_len = be32(pack + 76);
    if (!tree_len || tree_len > MAX_OUT || want > MAX_OUT) { snprintf(err, errlen, "This theme pack can't be read"); return NULL; }
    u8_ *tree = malloc(tree_len);
    Index x = { calloc(MAX_ITEMS, sizeof(Item)), 0, calloc(MAX_ITEMS, sizeof(u8_ *)), 0 };
    Buf out = { 0 }; int ok = 0;
    if (!tree || !x.items || !x.owned) snprintf(err, errlen, "Out of memory");
    else if (uncompress(tree, &tree_len, pack + 80, pack_len - 80) != Z_OK) snprintf(err, errlen, "This theme pack can't be read");
    else if (index_archive(&x, base, base_len, "", 0)) snprintf(err, errlen, "The menu file couldn't be opened");
    else {
        qsort(x.items, x.n, sizeof(Item), by_key);
        Rd r = { tree, tree_len, 0, 0 };
        entry(&r, &x, &out, 0);
        if (r.bad || out.bad || out.n != want) snprintf(err, errlen, out.bad ? "Out of memory" : "The theme didn't come out right, so it wasn't saved");
        else { digest(out.p, out.n, h); if (memcmp(h, pack + 40, 32)) snprintf(err, errlen, "The theme didn't come out right, so it wasn't saved"); else ok = 1; }
    }
    for (int i = 0; i < x.n; i++) free(x.items[i].key);
    for (int i = 0; i < x.nowned; i++) free(x.owned[i]);
    free(x.items); free(x.owned); free(tree);
    if (!ok) { free(out.p); return NULL; }
    *out_len = out.n; return out.p;
}
