#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <gccore.h>
#include <ogc/machine/processor.h>
#include "audio.h"

#define NBUF 24
#define CHUNK 8192                       /* bytes: 2048 stereo frames (about 43 ms) */
#define NSV 6
static lwp_t thr; static volatile bool running, hw_up, primed, finished, paused, thr_live;
static u8 *bufs[NBUF], *dma[3]; static volatile int rd, wr, filled; static int hwi;
static volatile int vol = 4; static volatile bool music_on;
static AudioSrc cur; static volatile u32 played;
volatile int audio_gaps, audio_peak; static volatile int next_tag, cur_tag;
void audio_tag_next(int t) { next_tag = t; }
int audio_cur_tag(void) { return music_on ? cur_tag : 0; }
/* pos counts frames in 16.16 fixed point. It is 64-bit because a 32-bit one wraps after 65536 frames
   (1.4 seconds), and a longer sound would then start over and never end. */
typedef struct { const s16 *d; u32 n, step; u64 pos; bool stereo; } SV;
static SV sv[NSV];
/* The waiting loop, played at one steady level: WAIT_GAIN / 256 times the recording. */
#define WAIT_GAIN 384
static const s16 *volatile wait_d; static volatile u32 wait_n, wait_pos; static volatile bool wait_stop;
/* While something loads or downloads the music drops to 17 percent. It stays there until the finished sound has
   played, then comes back up. Levels are 16.16 fixed point, and a full change takes half a second. */
#define DUCK_FULL (256 << 16)
#define DUCK_LOW  (44 << 16)
#define DUCK_STEP ((DUCK_FULL - DUCK_LOW) / 24000)
static volatile bool duck_on; static const s16 *volatile duck_hold; static int duck_level = DUCK_FULL;
void audio_music_duck(bool on, const s16 *finished_sound) { duck_hold = finished_sound; duck_on = on; }
static int clip16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static void mix_wait(s16 *o, int frames)
{
    if (!wait_d) return;
    for (int f = 0; f < frames; f++) {
        int gf = wait_stop ? WAIT_GAIN * (frames - f) / frames : WAIT_GAIN;   /* ramps to silence on stop, no click */
        o[2 * f] = (s16)clip16(o[2 * f] + ((wait_d[2 * wait_pos] * gf) >> 8));
        o[2 * f + 1] = (s16)clip16(o[2 * f + 1] + ((wait_d[2 * wait_pos + 1] * gf) >> 8));
        if (++wait_pos >= wait_n) wait_pos = 0;
    }
    if (wait_stop) wait_d = NULL;
}

static void fill_dma(u8 *out)
{
    s16 *o = (s16 *)out; const int frames = CHUNK / 4, samples = CHUNK / 2;
    if (music_on && !paused && primed && filled > 0) {
        memcpy(out, bufs[rd], CHUNK); rd = (rd + 1) % NBUF; filled--; played += frames;
        int v = vol * 51; if (v != 255) for (int i = 0; i < samples; i++) o[i] = (s16)((o[i] * v) >> 8);
        bool low = duck_on;
        for (int k = 0; k < NSV; k++) if (sv[k].d && sv[k].d == duck_hold) low = true;
        int goal = low ? DUCK_LOW : DUCK_FULL;
        if (duck_level != DUCK_FULL || low)
            for (int f = 0; f < frames; f++) {
                if (duck_level > goal) { duck_level -= DUCK_STEP; if (duck_level < goal) duck_level = goal; }
                else if (duck_level < goal) { duck_level += DUCK_STEP; if (duck_level > goal) duck_level = goal; }
                int g = duck_level >> 16;
                o[2 * f] = (s16)((o[2 * f] * g) >> 8); o[2 * f + 1] = (s16)((o[2 * f + 1] * g) >> 8);
            }
    } else {
        memset(out, 0, CHUNK);
        if (music_on && !paused && primed && !finished) audio_gaps++;
    }
    for (int k = 0; k < NSV; k++) {
        SV *s = &sv[k]; if (!s->d) continue;
        for (int f = 0; f < frames; f++) {
            u32 p = (u32)(s->pos >> 16); if (p >= s->n) { s->d = NULL; break; }
            int l = s->stereo ? s->d[2 * p] * 3 : (s->d[p] * 230) >> 8, r = s->stereo ? s->d[2 * p + 1] * 3 : l;
            o[2 * f] = (s16)clip16(o[2 * f] + l); o[2 * f + 1] = (s16)clip16(o[2 * f + 1] + r);
            s->pos += s->step;
        }
    }
    mix_wait(o, frames);
    DCFlushRange(out, CHUNK);
}
/* Three DMA buffers. The hardware plays one and has the next one queued, so the ISR must only ever
   rewrite the third buffer. Rewriting a buffer the DMA is reading
   puts a click at every chunk boundary. */
static void dma_cb(void) { hwi = (hwi + 1) % 3; AUDIO_InitDMA((u32)dma[hwi], CHUNK); fill_dma(dma[(hwi + 1) % 3]); }

void audio_init_once(void)
{
    if (hw_up) return;
    for (int i = 0; i < 3; i++) { dma[i] = memalign(32, CHUNK); memset(dma[i], 0, CHUNK); DCFlushRange(dma[i], CHUNK); }
    AUDIO_Init(NULL); AUDIO_SetDSPSampleRate(AI_SAMPLERATE_48KHZ); AUDIO_RegisterDMACallback(dma_cb);
    hwi = 0; AUDIO_InitDMA((u32)dma[0], CHUNK); AUDIO_StartDMA(); hw_up = true;
}
void audio_shutdown(void)
{
    if (!hw_up) return;
    AUDIO_StopDMA(); AUDIO_RegisterDMACallback(NULL); hw_up = false;
}
static void start_voice(const s16 *d, u32 frames, u32 step, bool stereo)
{
    if (!hw_up) return;
    u32 level; _CPU_ISR_Disable(level);
    for (int k = 0; k < NSV; k++) if (!sv[k].d) { sv[k].pos = 0; sv[k].n = frames; sv[k].step = step; sv[k].stereo = stereo; sv[k].d = d; break; }
    _CPU_ISR_Restore(level);
}
void audio_play_pcm(const s16 *d, u32 frames, int pitch) { start_voice(d, frames, (u32)(65536 * pitch / 1000), false); }
void audio_play_stereo(const s16 *lr, u32 frames) { start_voice(lr, frames, 65536, true); }
void audio_wait_loop(const s16 *lr, u32 frames)
{
    if (!hw_up || !frames) return;
    u32 level; _CPU_ISR_Disable(level);
    if (!wait_d || wait_stop) { wait_n = frames; wait_pos = 0; wait_stop = false; wait_d = lr; }
    _CPU_ISR_Restore(level);
}
void audio_wait_end(void) { wait_stop = true; }

/* ---- resampler: any source rate to 48 kHz, linear ---- */
#define IBN 6000
static s16 ib[IBN * 2]; static int in_n, ipos; static u32 frac, step = 65536; static int cur_rate = 48000; static bool src_end;
static volatile int seek_ms = -1; static volatile float seek_frac = 0;
static void do_seek(void)
{
    int ms = seek_ms; if (ms < 0) return;
    if (cur.seek) cur.seek(&cur, ms, seek_frac);
    in_n = ipos = 0; frac = 0; src_end = false;
    u32 level; _CPU_ISR_Disable(level); rd = wr; filled = 0; played = (u32)((u64)ms * 48); primed = false; finished = false; _CPU_ISR_Restore(level);
    seek_ms = -1;
}
static bool more_input(void)
{
    if (src_end) return false;
    int keep = in_n - ipos; if (keep < 0) keep = 0;
    if (keep) memmove(ib, ib + ipos * 2, keep * 4); in_n = keep; ipos = 0;
    for (int tries = 0; running; ) {
        int rate = cur_rate, r = cur.decode(&cur, ib + in_n * 2, IBN - in_n > 2400 ? 2400 : IBN - in_n, &rate);
        if (r == -2) { if (seek_ms >= 0) { do_seek(); tries = 0; continue; } if (++tries > 2000) { src_end = true; return false; } usleep(5000); continue; }
        if (r <= 0) { src_end = true; return false; }
        if (rate > 0 && rate != cur_rate) { cur_rate = rate; step = (u32)(((u64)rate << 16) / 48000); }
        in_n += r; return true;
    }
    return false;
}
static bool next_pair(s16 *l, s16 *r)
{
    while (ipos + 1 >= in_n) { if (!more_input()) { if (ipos < in_n) { *l = ib[ipos * 2]; *r = ib[ipos * 2 + 1]; ipos++; return true; } return false; } }
    int a = ib[ipos * 2], b = ib[ipos * 2 + 2], c = ib[ipos * 2 + 1], d = ib[ipos * 2 + 3]; int f = (int)(frac >> 1);
    *l = (s16)(a + (((b - a) * f) >> 15)); *r = (s16)(c + (((d - c) * f) >> 15));
    frac += step; ipos += frac >> 16; frac &= 0xFFFF; return true;
}
static void *decode_thread(void *arg)
{
    (void)arg;
    while (running) {
        if (seek_ms >= 0) do_seek();
        if (filled >= NBUF - 1) { usleep(4000); continue; }
        s16 *o = (s16 *)bufs[wr]; bool ended = false;
        for (int i = 0; i < CHUNK / 4; i++) { s16 l, r; if (!ended && next_pair(&l, &r)) { o[2 * i] = l; o[2 * i + 1] = r; } else { ended = true; o[2 * i] = o[2 * i + 1] = 0; } }
        { int pk = audio_peak; for (int i = 0; i < CHUNK / 2; i += 7) { int v = o[i] < 0 ? -o[i] : o[i]; if (v > pk) pk = v; } audio_peak = pk; }
        DCFlushRange(o, CHUNK); wr = (wr + 1) % NBUF;
        u32 level; _CPU_ISR_Disable(level); filled++; _CPU_ISR_Restore(level);
        if (!primed && filled >= 6) primed = true;
        if (ended) { finished = true; primed = true; while (running && filled > 0) usleep(20000); break; }
    }
    return NULL;
}
bool audio_music_start(AudioSrc *src)
{
    audio_music_stop();
    cur_tag = next_tag; next_tag = 0;
    cur = *src; in_n = ipos = 0; frac = 0; cur_rate = 48000; step = 65536; src_end = false;
    played = 0; audio_gaps = 0; finished = false; primed = false; paused = false;
    for (int i = 0; i < NBUF; i++) if (!bufs[i]) bufs[i] = memalign(32, CHUNK);
    rd = wr = filled = 0; running = true; music_on = true;
    audio_init_once();
    thr_live = (LWP_CreateThread(&thr, decode_thread, NULL, NULL, 64 * 1024, 100) == 0);
    return thr_live;
}
void audio_music_stop(void)
{
    music_on = false;
    if (thr_live) { running = false; LWP_JoinThread(thr, NULL); thr_live = false; if (cur.close) cur.close(&cur); memset(&cur, 0, sizeof cur); }
    running = false;
}
void audio_music_pause(bool p) { paused = p; }
bool audio_music_seek(int ms, float frac)
{
    if (!music_on || !running || !thr_live || finished) return false;
    seek_frac = frac < 0 ? 0 : frac > 1 ? 1 : frac; seek_ms = ms < 0 ? 0 : ms;
    for (int i = 0; i < 400 && seek_ms >= 0 && running; i++) usleep(5000);
    return seek_ms < 0;
}
void audio_set_ms(int ms) { played = (u32)((u64)(ms < 0 ? 0 : ms) * 48); }
void audio_music_volume(int v) { vol = v < 0 ? 0 : v > 5 ? 5 : v; }
int audio_seconds(void) { return (int)(played / 48000); }
int audio_ms(void) { return (int)((u64)played * 1000 / 48000); }
bool audio_done(void) { return finished && filled == 0; }

