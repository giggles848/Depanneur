#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <jansson.h>
#include <mbedtls/aes.h>
#include <mbedtls/base64.h>
#include "mega.h"
#include "net.h"

/* base64 the way MEGA writes it: - and _ for + and /, with no = at the end */
static int unb64(const char *in, unsigned char *out, size_t max)
{
    size_t n = strlen(in), got = 0;
    if (n > 600) return -1;
    char t[608]; size_t i;
    for (i = 0; i < n; i++) t[i] = in[i] == '-' ? '+' : in[i] == '_' ? '/' : in[i];
    while (i % 4) t[i++] = '=';
    if (mbedtls_base64_decode(out, max, &got, (unsigned char *)t, i)) return -1;
    return (int)got;
}

/* A file key is 32 bytes: the AES key is the two halves XORed, then 8 bytes of counter start and 8 of check code. */
static bool split_key(const char *key, unsigned char aes[16], unsigned char nonce[8], unsigned char mac[8])
{
    unsigned char raw[36];
    if (unb64(key, raw, sizeof raw) != 32) return false;
    for (int i = 0; i < 16; i++) aes[i] = raw[i] ^ raw[16 + i];
    if (nonce) memcpy(nonce, raw + 16, 8);
    if (mac) memcpy(mac, raw + 24, 8);
    return true;
}

int mega_info(const char *handle, const char *key, MegaFile *out, char *err, size_t errlen)
{
    memset(out, 0, sizeof *out);
    unsigned char aes[16];
    if (!split_key(key, aes, NULL, NULL)) { snprintf(err, errlen, "Bad MEGA link"); return -201; }
    char req[96]; snprintf(req, sizeof req, "[{\"a\":\"g\",\"g\":1,\"ssl\":2,\"p\":\"%.16s\"}]", handle);
    u8 *body = NULL; size_t len = 0;
    HttpReq q; memset(&q, 0, sizeof q);
    q.method = "POST"; q.url = "https://g.api.mega.co.nz/cs?id=1"; q.ctype = "application/json";
    q.body = (const u8 *)req; q.body_len = strlen(req); q.max_bytes = 8192; q.out = &body; q.outlen = &len; q.err = err; q.errlen = errlen;
    int rc = http_do(&q);
    if (rc) { free(body); return rc; }
    json_t *root = json_loadb((char *)body, len, 0, NULL); free(body);
    json_t *f = json_array_get(root, 0);
    long long code = json_is_integer(f) ? json_integer_value(f) : json_integer_value(root);
    const char *url = json_string_value(json_object_get(f, "g")), *at = json_string_value(json_object_get(f, "at"));
    out->size = json_integer_value(json_object_get(f, "s"));
    if (!url || !at || out->size <= 0 || strncmp(url, "https://", 8) || strlen(url) >= sizeof out->url) {
        snprintf(err, errlen, "%s", code == -17 ? "MEGA's download limit is used up for now. Try again in a few hours." :
                                      code == -9 ? "The maker's file is gone from MEGA." : "MEGA didn't give a download");
        json_decref(root); return -201;
    }
    snprintf(out->url, sizeof out->url, "%s", url);
    /* the file's name is inside the encrypted attributes: MEGA{"n":"..."} */
    unsigned char enc[448], dec[449], iv[16] = { 0 };
    int n = unb64(at, enc, sizeof enc);
    if (n > 0 && n % 16 == 0) {
        mbedtls_aes_context c; mbedtls_aes_init(&c); mbedtls_aes_setkey_dec(&c, aes, 128);
        mbedtls_aes_crypt_cbc(&c, MBEDTLS_AES_DECRYPT, (size_t)n, iv, enc, dec); mbedtls_aes_free(&c);
        dec[n] = 0;
        if (!strncmp((char *)dec, "MEGA{", 5)) {
            json_t *a = json_loads((char *)dec + 4, JSON_DISABLE_EOF_CHECK, NULL);
            const char *name = json_string_value(json_object_get(a, "n"));
            if (name) snprintf(out->name, sizeof out->name, "%s", name);
            json_decref(a);
        }
    }
    json_decref(root);
    return 0;
}

struct MegaDec {
    mbedtls_aes_context aes;
    unsigned char ctr[16], stream[16], iv[8], want[8];
    size_t off;                                   /* where the counter mode is inside a block */
    unsigned char chunk[16], file[16];            /* the running check codes */
    unsigned long chunk_len, chunk_size; int fill;
};

static void chunk_start(MegaDec *d)
{
    memcpy(d->chunk, d->iv, 8); memcpy(d->chunk + 8, d->iv, 8);
    d->chunk_len = 0; d->fill = 0;
}
static void chunk_end(MegaDec *d)
{
    if (d->fill) mbedtls_aes_crypt_ecb(&d->aes, MBEDTLS_AES_ENCRYPT, d->chunk, d->chunk);
    for (int i = 0; i < 16; i++) d->file[i] ^= d->chunk[i];
    mbedtls_aes_crypt_ecb(&d->aes, MBEDTLS_AES_ENCRYPT, d->file, d->file);
    if (d->chunk_size < 0x100000) d->chunk_size += 0x20000;        /* 128 KB, 256 KB ... then 1 MB each */
    chunk_start(d);
}

MegaDec *mega_dec_new(const char *key)
{
    MegaDec *d = calloc(1, sizeof *d);
    unsigned char aes[16];
    if (!d || !split_key(key, aes, d->iv, d->want)) { free(d); return NULL; }
    mbedtls_aes_init(&d->aes); mbedtls_aes_setkey_enc(&d->aes, aes, 128);
    memcpy(d->ctr, d->iv, 8);
    d->chunk_size = 0x20000; chunk_start(d);
    return d;
}

void mega_dec_feed(void *dec, unsigned char *data, size_t n)
{
    MegaDec *d = dec;
    mbedtls_aes_crypt_ctr(&d->aes, n, &d->off, d->ctr, d->stream, data, data);
    for (size_t i = 0; i < n; i++) {
        d->chunk[d->fill++] ^= data[i]; d->chunk_len++;
        if (d->fill == 16) { mbedtls_aes_crypt_ecb(&d->aes, MBEDTLS_AES_ENCRYPT, d->chunk, d->chunk); d->fill = 0; }
        if (d->chunk_len == d->chunk_size) chunk_end(d);
    }
}

int mega_dec_end(MegaDec *d)
{
    if (d->chunk_len) chunk_end(d);
    int ok = 1;
    for (int i = 0; i < 4; i++) ok &= (d->file[i] ^ d->file[4 + i]) == d->want[i] && (d->file[8 + i] ^ d->file[12 + i]) == d->want[4 + i];
    mbedtls_aes_free(&d->aes); free(d);
    return ok;
}
