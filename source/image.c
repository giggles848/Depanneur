#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <jpeglib.h>
#include <png.h>
#include <webp/decode.h>
#include "image.h"

typedef struct { struct jpeg_error_mgr pub; jmp_buf jb; } JErr;
static void jerr_exit(j_common_ptr c) { longjmp(((JErr *)c->err)->jb, 1); }
static void jerr_msg(j_common_ptr c, int lvl) { (void)c; (void)lvl; }

static void put_px(GRRLIB_texImg *t, int x, int y, u8 r, u8 g, u8 b, u8 a)
{
    /* RGBA8 texture, 4x4 tiles of 64 bytes: AR pairs then GB pairs */
    int w4 = (t->w + 3) & ~3; u8 *tile = (u8 *)t->data + ((y >> 2) * (w4 >> 2) + (x >> 2)) * 64; int i = ((y & 3) << 2) | (x & 3);
    tile[i * 2] = a; tile[i * 2 + 1] = r; tile[32 + i * 2] = g; tile[32 + i * 2 + 1] = b;
}
void img_free(Img *im) { if (im->tex) GRRLIB_FreeTexture(im->tex); im->tex = NULL; im->w = im->h = 0; }

#define MAX_PIXELS 1200000u

/* A texture from RGBA pixels of any size. Textures are made of 4x4 tiles, so the sides are rounded up and the
   extra is left clear. Pictures larger than maxdim are shrunk by averaging blocks of pixels. */
static bool from_rgba(const u8 *px, int sw, int sh, int maxdim, Img *out)
{
    int k = 1; while ((sw > sh ? sw : sh) / k > maxdim) k++;
    int w = sw / k, h = sh / k; if (w < 1 || h < 1) return false;
    GRRLIB_texImg *t = GRRLIB_CreateEmptyTexture((w + 3) & ~3, (h + 3) & ~3);
    if (!t) return false;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned r = 0, g = 0, b = 0, a = 0;
            for (int j = 0; j < k; j++)
                for (int i = 0; i < k; i++) {
                    const u8 *p = px + ((size_t)(y * k + j) * sw + x * k + i) * 4;
                    r += p[0] * p[3]; g += p[1] * p[3]; b += p[2] * p[3]; a += p[3];
                }
            if (a) put_px(t, x, y, r / a, g / a, b / a, a / (k * k));
        }
    GRRLIB_FlushTex(t); out->tex = t; out->w = w; out->h = h; return true;
}

bool img_load(const unsigned char *d, size_t len, int maxdim, Img *out, char *err, size_t errlen)
{
    memset(out, 0, sizeof *out);
    if (len > 3 && d[0] == 0xFF && d[1] == 0xD8) {
        struct jpeg_decompress_struct ci; JErr je; ci.err = jpeg_std_error(&je.pub); je.pub.error_exit = jerr_exit; je.pub.emit_message = jerr_msg;
        GRRLIB_texImg *tex = NULL; int w = 0, h = 0; JSAMPARRAY row = NULL;
        if (setjmp(je.jb)) { jpeg_destroy_decompress(&ci); if (tex) GRRLIB_FreeTexture(tex); snprintf(err, errlen, "Couldn't open this picture"); return false; }
        jpeg_create_decompress(&ci); jpeg_mem_src(&ci, d, (unsigned long)len); jpeg_read_header(&ci, TRUE);
        int denom = 1; while (denom < 8 && (int)(ci.image_width > ci.image_height ? ci.image_width : ci.image_height) / denom > maxdim) denom *= 2;
        ci.scale_num = 1; ci.scale_denom = denom; ci.out_color_space = JCS_RGB; ci.dct_method = JDCT_IFAST; ci.do_fancy_upsampling = FALSE;
        jpeg_start_decompress(&ci); w = (int)ci.output_width; h = (int)ci.output_height;
        tex = GRRLIB_CreateEmptyTexture((w + 3) & ~3, (h + 3) & ~3);
        if (!tex) { jpeg_destroy_decompress(&ci); snprintf(err, errlen, "Out of memory"); return false; }
        row = (*ci.mem->alloc_sarray)((j_common_ptr)&ci, JPOOL_IMAGE, ci.output_width * 3, 1);
        while ((int)ci.output_scanline < h) { int y = ci.output_scanline; jpeg_read_scanlines(&ci, row, 1); for (int x = 0; x < w; x++) put_px(tex, x, y, row[0][x * 3], row[0][x * 3 + 1], row[0][x * 3 + 2], 255); }
        jpeg_finish_decompress(&ci); jpeg_destroy_decompress(&ci);
        GRRLIB_FlushTex(tex); out->tex = tex; out->w = w; out->h = h; return true;
    }
    if (len > 24 && !memcmp(d, "\x89PNG\r\n\x1a\n", 8)) {
        png_image png; memset(&png, 0, sizeof png); png.version = PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_memory(&png, d, len)) { snprintf(err, errlen, "Couldn't open this picture"); return false; }
        if (png.width > 1600 || png.height > 1600 || png.width * png.height > MAX_PIXELS) { png_image_free(&png); snprintf(err, errlen, "This picture is too large for the Wii"); return false; }
        png.format = PNG_FORMAT_RGBA;
        u8 *px = malloc(PNG_IMAGE_SIZE(png));
        bool ok = px && png_image_finish_read(&png, NULL, px, 0, NULL) && from_rgba(px, (int)png.width, (int)png.height, maxdim, out);
        png_image_free(&png); free(px);
        if (!ok) snprintf(err, errlen, "Couldn't open this picture");
        return ok;
    }
    if (len > 16 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WEBP", 4)) {
        int w = 0, h = 0;
        if (!WebPGetInfo(d, len, &w, &h) || w > 1600 || h > 1600 || (unsigned)w * (unsigned)h > MAX_PIXELS) { snprintf(err, errlen, "Couldn't open this picture"); return false; }
        u8 *px = WebPDecodeRGBA(d, len, &w, &h);
        bool ok = px && from_rgba(px, w, h, maxdim, out);
        WebPFree(px);
        if (!ok) snprintf(err, errlen, "Couldn't open this picture");
        return ok;
    }
    snprintf(err, errlen, "This picture format isn't supported yet"); return false;
}
