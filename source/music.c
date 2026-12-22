/* The background song: an Ogg Vorbis file built into the app, decoded with Tremor and looped. */
#include <stdio.h>
#include <string.h>
#include <tremor/ivorbisfile.h>
#include "assets.h"
#include "audio.h"
#include "music.h"

static OggVorbis_File vf;
static size_t at;
static int playing;

static size_t mem_read(void *out, size_t size, size_t count, void *src)
{
    (void)src;
    size_t left = theme_ogg_size - at, n = size * count;
    if (n > left) n = left;
    memcpy(out, theme_ogg + at, n);
    at += n;
    return size ? n / size : 0;
}
static int mem_seek(void *src, ogg_int64_t off, int whence)
{
    (void)src;
    ogg_int64_t p = whence == SEEK_SET ? off : whence == SEEK_CUR ? (ogg_int64_t)at + off : (ogg_int64_t)theme_ogg_size + off;
    if (p < 0 || p > (ogg_int64_t)theme_ogg_size) return -1;
    at = (size_t)p;
    return 0;
}
static long mem_tell(void *src) { (void)src; return (long)at; }

/* The song is stereo at 48 kHz. Reaching the end rewinds, so this never reports the end. */
static int decode(AudioSrc *s, s16 *out, int max, int *rate)
{
    (void)s;
    *rate = 48000;
    for (int tries = 0; tries < 8; tries++) {
        int section = 0;
        long got = ov_read(&vf, (char *)out, max * 4, &section);
        if (got > 0) return (int)(got / 4);
        if (got == 0 && ov_pcm_seek(&vf, 0) != 0) break;
    }
    return -1;
}
static void close_song(AudioSrc *s) { (void)s; ov_clear(&vf); }

void music_start(void)
{
    if (playing) return;
    ov_callbacks cb = { mem_read, mem_seek, NULL, mem_tell };
    at = 0;
    if (ov_open_callbacks(&vf, &vf, NULL, 0, cb) != 0) return;
    AudioSrc src = { decode, close_song, NULL, -1, NULL };
    playing = audio_music_start(&src);
    if (!playing) ov_clear(&vf);
}
void music_stop(void)
{
    audio_music_stop();
    playing = 0;
}
