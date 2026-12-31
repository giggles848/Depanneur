#include <stdio.h>
#include <string.h>
#include "launch.h"

static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3]; }
static bool in_mem1(unsigned long a, unsigned long n) { return a >= 0x80003400ul && a < 0x81800000ul && n <= 0x81800000ul - a; }

bool dol_ok(const unsigned char *d, size_t size)
{
    if (size < 0x100) return false;
    unsigned long entry = be32(d + 0xE0); bool entry_loaded = false;
    for (int i = 0; i < 18; i++) {
        unsigned long off = be32(d + 4 * i), addr = be32(d + 0x48 + 4 * i), len = be32(d + 0x90 + 4 * i);
        if (!len) continue;
        if (off < 0x100 || off > size || len > size - off || !in_mem1(addr, len)) return false;
        if (i < 7 && entry >= addr && entry - addr + 8 <= len) entry_loaded = true;
    }
    unsigned long bss = be32(d + 0xD8), blen = be32(d + 0xDC);
    if (blen && !in_mem1(bss, blen)) return false;
    return entry_loaded;
}

size_t launch_args(const char *program, const char *meta, char *out, size_t n)
{
    size_t used = strlen(program) + 1;
    if (used > n) return 0;
    memcpy(out, program, used);
    const char *s = meta ? strstr(meta, "<arguments>") : NULL;
    const char *end = s ? strstr(s, "</arguments>") : NULL;
    while (s && end) {
        s = strstr(s, "<arg>"); if (!s || s > end) break;
        s += 5;
        const char *e = strstr(s, "</arg>"); if (!e || e > end) break;
        size_t len = (size_t)(e - s);
        if (used + len + 1 > n) break;
        /* the five standard XML escapes */
        static const struct { const char *from; char to; } X[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } };
        while (s < e) {
            int k; for (k = 0; k < 5; k++) if (!strncmp(s, X[k].from, strlen(X[k].from))) break;
            if (k < 5) { out[used++] = X[k].to; s += strlen(X[k].from); } else out[used++] = *s++;
        }
        out[used++] = 0;
    }
    return used;
}
