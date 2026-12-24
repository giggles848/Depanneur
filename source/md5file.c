#include <stdio.h>
#include <stdlib.h>
#include <mbedtls/md5.h>
#include "md5file.h"

#define BUF 32768

int md5_file(const char *path, char hex[33], volatile int *cancel, void (*prog)(long long done, long long total))
{
    FILE *f = fopen(path, "rb"); if (!f) return -1;
    unsigned char *b = malloc(BUF), d[16];
    if (!b) { fclose(f); return -1; }
    fseek(f, 0, SEEK_END); long long total = ftell(f), done = 0; fseek(f, 0, SEEK_SET);
    mbedtls_md5_context c; mbedtls_md5_init(&c);
    int rc = mbedtls_md5_starts(&c) ? -1 : 0;
    size_t n;
    while (!rc && (n = fread(b, 1, BUF, f)) > 0) {
        if (cancel && *cancel) rc = -2;
        else if (mbedtls_md5_update(&c, b, n)) rc = -1;
        done += (long long)n; if (prog) prog(done, total);
    }
    if (!rc && (ferror(f) || mbedtls_md5_finish(&c, d))) rc = -1;
    if (!rc) for (int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    mbedtls_md5_free(&c); fclose(f); free(b);
    return rc;
}
