#include <stdlib.h>
#include <string.h>
#include <gccore.h>
#include <tremor/ivorbisfile.h>
#include "assets.h"
#include "audio.h"
#include "sfx.h"

typedef struct { const unsigned char *d; unsigned n; } Clip;
static Clip clips[5][6];
static int nclip[5] = { 3, 3, 3, 3, 6 };
static int last[5];
static bool on = true, ready;

/* The loading and finished sounds are stored as Ogg Vorbis and unpacked into memory once, at start. */
typedef struct { s16 *lr; u32 frames; } Stereo;
static Stereo snd_wait, snd_done;
typedef struct { const unsigned char *d; size_t n, at; } Mem;
static size_t mem_read(void *out, size_t size, size_t count, void *src)
{
    Mem *m = src; size_t want = size * count, left = m->n - m->at;
    if (want > left) want = left;
    memcpy(out, m->d + m->at, want); m->at += want;
    return size ? want / size : 0;
}
static Stereo unpack(const unsigned char *d, unsigned n)
{
    Stereo s = { NULL, 0 }; Mem m = { d, n, 0 }; OggVorbis_File vf;
    ov_callbacks cb = { mem_read, NULL, NULL, NULL };
    if (ov_open_callbacks(&m, &vf, NULL, 0, cb) != 0) return s;
    size_t cap = 48000 * 8 * 4, len = 0; char *pcm = malloc(cap); int section = 0;
    while (pcm) {
        if (cap - len < 4096) { char *more = realloc(pcm, cap *= 2); if (!more) break; pcm = more; }
        long got = ov_read(&vf, pcm + len, 4096, &section);
        if (got <= 0) break;
        len += got;
    }
    ov_clear(&vf);
    s.lr = (s16 *)pcm; s.frames = pcm ? len / 4 : 0;
    return s;
}

void sfx_init(void)
{
    clips[0][0] = (Clip){ sfx_select_1_raw, sfx_select_1_raw_size };
    clips[0][1] = (Clip){ sfx_select_2_raw, sfx_select_2_raw_size };
    clips[0][2] = (Clip){ sfx_select_3_raw, sfx_select_3_raw_size };
    clips[1][0] = (Clip){ sfx_page_1_raw, sfx_page_1_raw_size };
    clips[1][1] = (Clip){ sfx_page_2_raw, sfx_page_2_raw_size };
    clips[1][2] = (Clip){ sfx_page_3_raw, sfx_page_3_raw_size };
    clips[2][0] = (Clip){ sfx_back_1_raw, sfx_back_1_raw_size };
    clips[2][1] = (Clip){ sfx_back_2_raw, sfx_back_2_raw_size };
    clips[2][2] = (Clip){ sfx_back_3_raw, sfx_back_3_raw_size };
    clips[3][0] = (Clip){ sfx_toggle_1_raw, sfx_toggle_1_raw_size };
    clips[3][1] = (Clip){ sfx_toggle_2_raw, sfx_toggle_2_raw_size };
    clips[3][2] = (Clip){ sfx_toggle_3_raw, sfx_toggle_3_raw_size };
    clips[4][0] = (Clip){ sfx_key_1_raw, sfx_key_1_raw_size };
    clips[4][1] = (Clip){ sfx_key_2_raw, sfx_key_2_raw_size };
    clips[4][2] = (Clip){ sfx_key_3_raw, sfx_key_3_raw_size };
    clips[4][3] = (Clip){ sfx_key_4_raw, sfx_key_4_raw_size };
    clips[4][4] = (Clip){ sfx_key_5_raw, sfx_key_5_raw_size };
    clips[4][5] = (Clip){ sfx_key_6_raw, sfx_key_6_raw_size };
    snd_wait = unpack(snd_wait_ogg, snd_wait_ogg_size);
    snd_done = unpack(snd_done_ogg, snd_done_ogg_size);
    audio_init_once();
    ready = true;
}

void sfx_enable(bool v) { on = v; }

void sfx_play(int kind)
{
    if (!on || !ready || kind < 0 || kind > 4) return;
    int n = nclip[kind], t = rand() % n;
    if (t == last[kind]) t = (t + 1 + rand() % (n - 1)) % n;       /* never the same take twice in a row */
    last[kind] = t;
    int pitch = 1000 + ((rand() % 61) - 30);                 /* up to 3 percent pitch drift */
    audio_play_pcm((const s16 *)clips[kind][t].d, clips[kind][t].n / 2, pitch);
}

void sfx_waiting(bool waiting)
{
    static bool was;
    if (waiting && on && ready) audio_wait_loop(snd_wait.lr, snd_wait.frames);
    else if (was) audio_wait_end();
    was = waiting && on && ready;
}
void sfx_downloading(bool downloading) { audio_music_duck(downloading, snd_done.lr); }
void sfx_done(void) { if (on && ready) audio_play_stereo(snd_done.lr, snd_done.frames); }
