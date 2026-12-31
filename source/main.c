#define _GNU_SOURCE 1
/* Depanneur: a store for Wii homebrew. It installs apps from its own list and from Open Shop Channel to the
   SD card, and Riivolution mods from GameBanana. See repo/README.md for the list format. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <grrlib.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <wiiuse/wpad.h>
#include <ogc/conf.h>
#include <ogc/system.h>
#include <ogc/lwp_watchdog.h>
#include <wiikeyboard/keyboard.h>
#include "assets.h"
#include "sfx.h"
#include "audio.h"
#include "pads.h"
#include "music.h"
#include "net.h"
#include "store.h"
#include "launch.h"
#include <network.h>
#include "repo.h"
#include "stats.h"
#include "md5file.h"
#include "inst.h"
#include "zipx.h"
#include "sha256.h"
#include "image.h"
#include "qrcodegen.h"
#include "selfupdate.h"
#include "gb.h"
#include "modx.h"

#define RGB(r, g, b) RGBA(r, g, b, 255)
#define C_BLUE   RGB(0, 198, 255)      /* background */
#define C_DEEP   RGB(0, 115, 175)      /* signs that are not selected */
#define C_DEEP2  RGB(0, 138, 200)      /* the same, pointed at */
#define C_NAVY   RGB(7, 38, 77)
#define C_WHITE  RGB(245, 249, 252)      /* surfaces and text; pure white blooms on a CRT */
#define C_YELLOW RGB(255, 214, 0)
#define C_PALE   RGB(228, 236, 242)
#define C_EDGE   RGB(190, 216, 233)    /* the lower edge of a box */
#define C_SHADE  RGB(0, 104, 160)      /* drop shadow */
#define C_GREY   RGB(78, 100, 128)     /* small text on white */
#define C_SHADOW RGB(5, 22, 48)

static float W = 640, OFX = 0;
static float LM = 32, RM = 608, CX = 320;
#define CWD (RM - LM)
static float mx = 0, my = 0;
static int pad_x(void) { return set_padx >= 0 ? set_padx : 0; }
static int pad_y(void) { return set_pady >= 0 ? set_pady : 0; }
static void fit_apply(int px_, int py_) { mx = W * px_ / 100.0f; my = 480.0f * py_ / 100.0f; }
static void apply_view(void)
{
    Mtx44 p;
    guOrtho(p, -my, 480 + my, -mx, W + mx, 0, 1000);
    GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
}

#include "ui_core.h"

/* ------------------------------------------------------------------ icons and pictures */
enum { I_SEARCH, I_BACK, I_REFRESH, I_DOWN, I_OK, I_TRASH, I_GEAR, I_INFO, I_WARN, I_WIFI, I_CLOUD, I_HOUR, I_SHIELD, I_BKSP, I_SHIFT, I_X, I_HOUSE,
       I_FOLDER, I_GAME, I_WRENCH, I_DESKTOP, I_FILM, I_ROCKET, I_ALL, I_STAR, I_DISC, I_LOCK, I_COUNT };
static GRRLIB_texImg *IC[I_COUNT], *T_cursor, *T_title;
static GRRLIB_texImg *ld(const unsigned char *d) { return GRRLIB_LoadTexturePNG(d); }
/* GRRLIB places a picture by the top left corner of its scaled size and turns it about that corner, so the
   corner is worked out from where the middle has to end up. */
static void icon_c(int i, float cx, float cy, float size, u32 col, float deg)
{
    if (!IC[i]) return;
    float s = size / IC[i]->w, a = deg * 3.14159265f / 180, h = size / 2;
    GRRLIB_DrawImg(floorf(X(cx) - h * (cosf(a) - sinf(a)) + 0.5f), floorf(cy - h * (sinf(a) + cosf(a)) + 0.5f), IC[i], deg, s, s, col);
}
static int cat_icon(const char *c)
{
    if (!strcasecmp(c, "games")) return I_GAME;
    if (!strcasecmp(c, "utilities") || !strcasecmp(c, "tools")) return I_WRENCH;
    if (!strcasecmp(c, "emulators")) return I_DESKTOP;
    if (!strcasecmp(c, "media") || !strcasecmp(c, "video") || !strcasecmp(c, "music")) return I_FILM;
    if (!strcasecmp(c, "demos")) return I_ROCKET;
    return I_DISC;
}

/* Button hints use the real Wii Remote pictures (Xelu, CC0) for A, B, + and -, the rest stays text. */
enum { G_A, G_B, G_PLUS, G_MINUS, G_HOME, G_DPAD, G_UP, G_DOWN, G_LEFT, G_RIGHT, G_COUNT };
static GRRLIB_texImg *WGL[G_COUNT];
static int glyph_word(const char *w)
{
    static const struct { const char *n; int g; } M[] = { { "A", G_A }, { "B", G_B }, { "+", G_PLUS }, { "-", G_MINUS }, { "Up", G_UP }, { "Down", G_DOWN }, { "D-pad", G_DPAD } };
    for (size_t i = 0; i < sizeof M / sizeof M[0]; i++) if (!strcmp(w, M[i].n)) return M[i].g;
    return -1;
}
static void keyrun(const char *l, float x, float y, int sz, u32 col, const char *anchor)
{
    struct { int g; char t[80]; float w, gap; } sg[24]; int n = 0; float gs = (float)sz + 13;
    const char *p = l;
    while (*p && n < 23) {
        int sp = 0; while (*p == ' ') { sp++; p++; } if (!*p) break;
        char wd[40]; int k = 0; while (*p && *p != ' ' && k < 39) wd[k++] = *p++; wd[k] = 0;
        int g = glyph_word(wd);
        if (g >= 0) { sg[n].g = g; sg[n].t[0] = 0; sg[n].w = gs; sg[n].gap = n ? (sp >= 2 ? 22.0f : 6.0f) : 0; n++; }
        else if (n && sg[n - 1].g < 0 && sp < 2) { size_t cl = strlen(sg[n - 1].t); snprintf(sg[n - 1].t + cl, sizeof sg[0].t - cl, " %s", wd); }
        else { sg[n].g = -1; snprintf(sg[n].t, sizeof sg[0].t, "%s", wd); sg[n].gap = n ? (sp >= 2 ? 22.0f : 6.0f) : 0; n++; }
    }
    float tot = 0; for (int i = 0; i < n; i++) { if (sg[i].g < 0) sg[i].w = tw(F_SEMI, sz, sg[i].t); tot += sg[i].w + sg[i].gap; }
    float cx = anchor[0] == 'r' ? x - tot : anchor[0] == 'm' ? x - tot / 2 : x;
    for (int i = 0; i < n; i++) {
        cx += sg[i].gap;
        if (sg[i].g >= 0) { if (WGL[sg[i].g]) circ(cx + gs / 2, y, gs / 2 - 1, C_WHITE); if (WGL[sg[i].g]) GRRLIB_DrawImg(floorf(X(cx)), floorf(y - gs / 2), WGL[sg[i].g], 0, gs / WGL[sg[i].g]->w, gs / WGL[sg[i].g]->w, RGBA(255, 255, 255, 255)); }
        else text(F_SEMI, sz, sg[i].t, cx, y, col, "lm");
        cx += sg[i].w;
    }
}

/* ------------------------------------------------------------------ small helpers */
static void screen_fill(u32 c) { GRRLIB_Rectangle(-mx - 4, -my - 4, W + 2 * mx + 8, 480 + 2 * my + 8, c, true); }
static u32 mixc(u32 a, u32 b, float t)
{
    u32 r = 0; for (int k = 0; k < 3; k++) { int sh = 24 - 8 * k; float va = (a >> sh) & 255, vb = (b >> sh) & 255; r |= (u32)(va + (vb - va) * t) << sh; }
    return r | 255;
}
static void fmt_size(long long b, char *o, size_t n)
{
    if (b <= 0) snprintf(o, n, "not listed");
    else if (b >= 1073741824LL) snprintf(o, n, "%.1f GB", b / 1073741824.0);
    else if (b >= 1048576) snprintf(o, n, "%.1f MB", b / 1048576.0);
    else if (b >= 1024) snprintf(o, n, "%lld KB", b / 1024);
    else snprintf(o, n, "%lld bytes", b);
}
static int wrap_lines(char lines[][80], int maxl, int f, int sz, const char *s, float maxw)
{
    int n = 0; char cur[80] = ""; char word[80];
    const char *p = s;
    while (*p && n < maxl) {
        int k = 0; while (*p && *p != ' ' && k < 78) word[k++] = *p++; word[k] = 0; while (*p == ' ') p++;
        char t[160]; snprintf(t, sizeof t, "%s%s%s", cur, cur[0] ? " " : "", word);
        if (!cur[0] || (tw(f, sz, t) <= maxw && strlen(t) < 79)) snprintf(cur, sizeof cur, "%s", t);
        else { snprintf(lines[n++], 80, "%s", cur); snprintf(cur, sizeof cur, "%s", word); }
    }
    if (cur[0] && n < maxl) snprintf(lines[n++], 80, "%s", cur);
    return n;
}
static void qr_draw(const char *txt, float cx, float cy, int mod)
{
    static uint8_t tmp[qrcodegen_BUFFER_LEN_MAX], qr[qrcodegen_BUFFER_LEN_MAX];
    if (!qrcodegen_encodeText(txt, tmp, qr, qrcodegen_Ecc_LOW, 1, 12, qrcodegen_Mask_AUTO, true)) return;
    int n = qrcodegen_getSize(qr); float tot = (float)((n + 4) * mod), x0 = floorf(cx - tot / 2), y0 = floorf(cy - tot / 2);
    rect(x0, y0, tot, tot, C_WHITE);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) if (qrcodegen_getModule(qr, x, y)) rect(x0 + (x + 2) * mod, y0 + (y + 2) * mod, (float)mod, (float)mod, C_NAVY);
}

/* ------------------------------------------------------------------ app state */
enum { S_STORE, S_APP, S_BUSY, S_KEYB, S_SETTINGS, S_ABOUT, S_FIT, S_ERROR, S_CONFIRM, S_NOSD, S_SELF, S_MGAMES, S_MLIST, S_MOD, S_MINST, S_MCONFIRM, S_TITLE, S_BOOT, S_THEMES, S_THEME, S_TWARN };
static int scr = S_TITLE;
static bool running = true; static int exit_kind = 0; static bool menu_open = false, exit_confirm = false;
static char toast[90] = ""; static int toast_t = 0;
static void say(const char *m) { snprintf(toast, sizeof toast, "%s", m); toast_t = 150; }
static void on_power(void) { exit_kind = 1; running = false; }
static void on_reset(u32 irq, void *ctx) { (void)irq; (void)ctx; exit_kind = 0; running = false; }
static void on_wpad_power(s32 chan) { (void)chan; exit_kind = 1; running = false; }
static int app_t = 0;
static int rumble_t, last_scr = -1, fade_t;
static u32 last_hover;

static bool open_app;                                  /* leave the loop and start the app launch_load read */
static int sel = -1;                                   /* the app whose page is open (index into apps) */
static int st_[MAX_APPS];                              /* install state of every app */
static bool can_open[MAX_APPS];                        /* installed and has a boot.dol */
static int n_upd, n_inst;
static long long room = -1; static char room_on;        /* free bytes on the app drive, asked again after each job */
static int view[MAX_APPS], nview, page, aisle, rail_off;
enum { A_ALL, A_NEW, A_UPDATES, A_INSTALLED, A_FAVS, A_QUEUE, A_MODS, A_THEMES, A_CATS };          /* the tabs; categories follow */
#define NEW_COUNT 14                                            /* the New tab: the most recently added or updated */
static char query[40] = "";
static char cats[12][24]; static int ncats, cat_n[12];
static int shelf_cols = 3, per_page = 9;
static int desc_scroll;
static float slide_x, slide_y;                  /* the grid glides into place after a page or category change */

/* ------------------------------------------------------------------ icons for the boxes: loaded in the background */
typedef struct { Img im; u8 *data; size_t len; volatile int st; } IconSlot;     /* st: 0 none, 1 wanted, 5 loading, 2 bytes ready, 3 picture ready, 4 none available */
static IconSlot ics[MAX_APPS];
static volatile bool net_up = false, th_run = false, th_pause = false, th_busy = false;
static volatile int job_state = 0;
static int vis_stamp[MAX_APPS], vis_gen = 1;
static lwp_t th_t;

static u32 fnv(const char *s) { u32 h = 2166136261u; while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; } return h; }
static void icon_path(const App *a, char *out, size_t n) { snprintf(out, n, "%s/%s_%08x.png", P_ICONS, a->id, (unsigned)fnv(a->icon)); }

static void icons_reset(void)
{
    for (int i = 0; i < MAX_APPS; i++) { if (ics[i].im.tex) img_free(&ics[i].im); free(ics[i].data); ics[i].data = NULL; ics[i].st = 0; }
}
static const Img *icon_get(int i)
{
    IconSlot *s = &ics[i];
    if (s->st == 2 && s->data) { char e[60]; if (img_load(s->data, s->len, 160, &s->im, e, sizeof e)) s->st = 3; else s->st = 4; free(s->data); s->data = NULL; }
    if (s->st == 0) s->st = apps[i].icon[0] ? 1 : 4;
    return s->st == 3 ? &s->im : NULL;
}
static void icons_trim(void)       /* keeps only the pictures of the boxes on this page */
{
    for (int i = 0; i < MAX_APPS; i++) {
        if (vis_stamp[i] == vis_gen) continue;
        if (ics[i].st == 3) { img_free(&ics[i].im); ics[i].st = 0; }
        else if (ics[i].st == 2) { free(ics[i].data); ics[i].data = NULL; ics[i].st = 0; }
        else if (ics[i].st == 1) ics[i].st = 0;
    }
}
static void *icon_thread(void *a)
{
    (void)a;
    while (th_run) {
        if (net_up && job_state != 1 && stats_pending()) { stats_send_pending(); continue; }
        th_busy = true;
        if (th_pause) { th_busy = false; usleep(20000); continue; }
        int pick = -1;
        for (int i = 0; i < napps; i++) if (ics[i].st == 1 && vis_stamp[i] == vis_gen) { pick = i; ics[i].st = 5; break; }
        if (pick < 0) { th_busy = false; usleep(30000); continue; }
        App ap = apps[pick]; char path[200]; icon_path(&ap, path, sizeof path);
        u8 *buf = NULL; size_t len = 0;
        FILE *f = fopen(path, "rb");
        if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n > 100 && n < 65536 && (buf = malloc((size_t)n))) { if (fread(buf, 1, (size_t)n, f) == (size_t)n) len = (size_t)n; else { free(buf); buf = NULL; } } fclose(f); }
        if (!buf) {
            if (!net_up || job_state == 1) { ics[pick].st = 1; th_busy = false; usleep(150000); continue; }      /* the connection is busy or not up yet */
            char err[80]; int rc = http_get(ap.icon, 65536, &buf, &len, NULL, err, sizeof err);
            if (rc == 0 && buf && len > 100 && !memcmp(buf, "\x89PNG", 4)) { FILE *o = fopen(path, "wb"); if (o) { fwrite(buf, 1, len, o); fclose(o); } }
            else { free(buf); buf = NULL; len = 0; }
        }
        if (pick < napps && !th_pause && buf && !strcmp(apps[pick].id, ap.id)) { ics[pick].data = buf; ics[pick].len = len; ics[pick].st = 2; }
        else { free(buf); ics[pick].st = 4; }
        th_busy = false;
    }
    return NULL;
}
static void icons_start(void) { if (th_run) return; th_run = true; LWP_CreateThread(&th_t, icon_thread, NULL, NULL, 96 * 1024, 40); }

/* ------------------------------------------------------------------ filtering, categories, pages */
static void refresh_states(void)
{
    n_upd = n_inst = 0;
    for (int i = 0; i < napps; i++) {
        st_[i] = inst_state(&apps[i]);
        can_open[i] = (st_[i] == IS_OK || st_[i] == IS_UPDATE) && strcasecmp(apps[i].folder, "depanneur") && launch_has(app_drive, apps[i].folder);
        if (st_[i] == IS_UPDATE) n_upd++; if (st_[i] == IS_OK || st_[i] == IS_UPDATE) n_inst++;
    }
}
static void build_cats(void)
{
    ncats = 0;
    for (int i = 0; i < napps; i++) {
        int k; for (k = 0; k < ncats; k++) if (!strcasecmp(cats[k], apps[i].category)) break;
        if (k == ncats && ncats < 12) snprintf(cats[ncats++], sizeof cats[0], "%s", apps[i].category);
    }
    for (int a = 1; a < ncats; a++) { char t[24]; snprintf(t, sizeof t, "%s", cats[a]); int b = a - 1; while (b >= 0 && strcasecmp(cats[b], t) > 0) { memcpy(cats[b + 1], cats[b], sizeof cats[0]); b--; } snprintf(cats[b + 1], sizeof cats[0], "%s", t); }
    for (int k = 0; k < ncats; k++) { cat_n[k] = 0; for (int i = 0; i < napps; i++) if (!strcasecmp(apps[i].category, cats[k])) cat_n[k]++; }
}
static bool query_match(const App *a)
{
    if (!query[0]) return true;
    return strcasestr(a->name, query) || strcasestr(a->author, query) || strcasestr(a->shortd, query) || strcasestr(a->category, query);
}
#include "lists_ui.h"
static void build_view(void)
{
    if (aisle >= A_CATS + ncats) aisle = 0;
    nview = 0;
    for (int i = 0; i < napps; i++) {
        bool ok = aisle == A_ALL || (aisle == A_NEW && apps[i].date[0]) || (aisle == A_UPDATES && st_[i] == IS_UPDATE) ||
                  (aisle == A_INSTALLED && (st_[i] == IS_OK || st_[i] == IS_UPDATE)) || (aisle == A_FAVS && list_find(&favs, apps[i].id) >= 0) ||
                  (aisle == A_QUEUE && list_find(&queue, apps[i].id) >= 0) || (aisle >= A_CATS && !strcasecmp(apps[i].category, cats[aisle - A_CATS]));
        if (ok && query_match(&apps[i])) view[nview++] = i;
    }
    repo_sort(view, nview, aisle == A_NEW ? 1 : set_sort);
    if (aisle == A_NEW && nview > NEW_COUNT) nview = NEW_COUNT;
    int pages = nview ? (nview + per_page - 1) / per_page : 1;
    if (page >= pages) page = pages - 1; if (page < 0) page = 0;
    vis_gen++; for (int k = page * per_page; k < nview && k < (page + 1) * per_page; k++) vis_stamp[view[k]] = vis_gen;
    icons_trim();
}
static void go_page(int d)
{
    int pages = nview ? (nview + per_page - 1) / per_page : 1; int np = page + d;
    if (np < 0 || np >= pages) return;
    page = np; slide_x = d > 0 ? 40 : -40; build_view(); sfx_note(SFX_PAGE);
}
static void set_aisle(int a) { aisle = a; page = 0; slide_y = 18; build_view(); sfx_note(SFX_PAGE); }

/* ------------------------------------------------------------------ background jobs: refresh the list, install, update */
enum { J_LIST, J_INSTALL, J_UPDATEALL, J_CHECK, J_SELF, J_QUEUE, J_GAMES, J_MODLIST, J_MODINFO, J_MODGET, J_RATE, J_THEME, J_WTHEME };
static int m_want = -1, m_want_kind;                /* a mod download waiting for the running job to end */
#define PKG P_PKG
static int job_kind, job_idx, job_rc; static char job_err[160]; static bool job_bg = false, cancelled = false;
static volatile int job_phase, job_df, job_tf;       /* 0 connecting, 1 downloading, 2 checking, 3 unpacking */
static volatile size_t job_got; static volatile double job_total;
static int job_i, rate_stars; static char job_name[48], rate_app[40];
static char *g_stats = NULL; static size_t g_slen = 0; static int upd_list[MAX_APPS], upd_n, upd_done;
static lwp_t jthr; static bool jthr_live = false;
static char *g_body = NULL; static size_t g_blen = 0; static char *g_osc = NULL; static size_t g_olen = 0; static bool list_pending = false, list_offline = false;
static int err_code, err_retry = -1, err_back = S_STORE, err_arg;
static Release newer; static bool have_newer, self_done;

static void dl_prog(size_t got, double total) { job_got = got; job_total = total; }
static void sha_prog(long long d, long long t) { job_got = (size_t)d; job_total = (double)t; }
static void unz_prog(int d, int t) { job_df = d; job_tf = t; }

static int do_list(void)
{
    free(g_body); g_body = NULL; g_blen = 0; int rc = 0;
    for (int t = 0; t < 3; t++) {
        job_err[0] = 0;
        rc = http_get(list_url, 1024 * 1024, (u8 **)&g_body, &g_blen, dl_prog, job_err, sizeof job_err);
        if ((rc != -103 && rc != -102) || net_cancel) break;
        usleep(500000);
    }
    /* Open Shop Channel next. If it cannot be reached, the saved copy of its list is used. */
    free(g_osc); g_osc = NULL; g_olen = 0;
    if (!rc && !net_cancel) {
        char err[120] = "";
        if (http_get(OSC_LIST_URL, 2 * 1024 * 1024, (u8 **)&g_osc, &g_olen, dl_prog, err, sizeof err)) { free(g_osc); g_osc = NULL; }
    }
    free(g_stats); g_stats = NULL; g_slen = 0;
    if (!rc && !net_cancel) g_stats = stats_fetch(&g_slen);
    return rc;
}
/* Creates the folders an app asks for (for ROMs, saves and so on) and notes the new ones in the install record. */
static void make_app_dirs(const App *a, InstTx *tx)
{
    for (const char *p = a->dirs; *p;) {
        const char *e = strchr(p, '\n'); size_t len = e ? (size_t)(e - p) : strlen(p);
        char raw[200], rel[200], path[220];
        if (len < sizeof raw) {
            memcpy(raw, p, len); raw[len] = 0;
            if (zip_name_ok(raw, rel, sizeof rel)) {
                for (size_t i = 1; i <= strlen(rel); i++) {
                    if (rel[i] != '/' && rel[i]) continue;
                    char c = rel[i]; rel[i] = 0;
                    snprintf(path, sizeof path, "%s%s", app_drive, rel);
                    if (mkdir(path, 0777) == 0) inst_log(tx, 'd', rel);
                    rel[i] = c;
                }
            }
        }
        p += len + (e ? 1 : 0);
    }
}

/* Room needed on the drive for the download and for the unpacked files. 0 = it fits (or the drive cannot say). */
static long long space_short(const App *a, char *drive_name, size_t n)
{
    long long zip = a->size, out = a->unpacked > 0 ? a->unpacked : a->size, spare = 1024 * 1024;
    bool one = !strncmp(PKG, app_drive, 3);
    long long free_app = drive_free(app_drive), free_pkg = drive_free(PKG);
    if (free_app >= 0 && free_app < out + (one ? zip : 0) + spare) { snprintf(drive_name, n, "%s", app_drive[0] == 'u' ? "USB" : "SD"); return out + (one ? zip : 0); }
    if (!one && free_pkg >= 0 && free_pkg < zip + spare) { snprintf(drive_name, n, "%s", PKG[0] == 'u' ? "USB" : "SD"); return zip; }
    return 0;
}
#include "themes.h"
static int install_one(const App *a)
{
    { char dn[8]; long long need = space_short(a, dn, sizeof dn);
      if (need) { char s[24]; fmt_size(need, s, sizeof s); snprintf(job_err, sizeof job_err, "%s needs about %s free on the %s drive.", a->name, s, dn); return -403; } }
    job_phase = 1; job_got = 0; job_total = a->size > 0 ? (double)a->size : -1;
    remove(PKG);
    int rc = http_save(a->zip, PKG, dl_prog, job_err, sizeof job_err);
    if (rc) { remove(PKG); return rc; }
    if (net_cancel) { remove(PKG); snprintf(job_err, sizeof job_err, "Stopped"); return -404; }
    job_phase = 2; job_got = 0; job_total = -1;
    char h[65]; int r = a->osc ? md5_file(PKG, h, &net_cancel, sha_prog) : sha256_file(PKG, h, &net_cancel, sha_prog);
    if (r == -2) { remove(PKG); snprintf(job_err, sizeof job_err, "Stopped"); return -404; }
    if (r) { remove(PKG); snprintf(job_err, sizeof job_err, "Can't read the download from the drive"); return -401; }
    if (strcmp(h, a->osc ? a->md5 : a->sha)) { remove(PKG); snprintf(job_err, sizeof job_err, "The download doesn't match the checksum in the list, so nothing was installed."); return -701; }
    job_phase = 3; job_df = 0; job_tf = 0;
    InstTx *tx = inst_begin(a);
    if (!tx) { remove(PKG); snprintf(job_err, sizeof job_err, "Can't write to the drive"); return -401; }
    ZipInfo zi; r = zip_extract(PKG, app_drive, a->osc ? NULL : a->folder, inst_log, tx, unz_prog, &net_cancel, &zi);
    remove(PKG);
    if (r) { inst_abort(tx); snprintf(job_err, sizeof job_err, "%s", zi.err); return strcmp(zi.err, "Stopped") ? -702 : -404; }
    make_app_dirs(a, tx);
    if (!inst_commit(tx, a, job_err, sizeof job_err)) return -401;
    if (strncmp(a->id, "theme-", 6)) stats_installed(a->id);
    return 0;
}
#include "mods_jobs.h"
#include "wtheme_jobs.h"
/* A Homebrew Channel theme installs the way an app does; only its three files are taken from the zip. */
static int install_theme(int i)
{
    static App t; const HbcTheme *h = &HBC_THEMES[i];
    memset(&t, 0, sizeof t);
    snprintf(t.id, sizeof t.id, "theme-%s", h->key); snprintf(t.folder, sizeof t.folder, "theme-%s", h->key);
    snprintf(t.name, sizeof t.name, "%s", h->name); snprintf(t.version, sizeof t.version, "1");
    snprintf(t.zip, sizeof t.zip, "%s", h->url); snprintf(t.sha, sizeof t.sha, "%s", h->sha); t.size = h->size;
    zip_theme = 1; int rc = install_one(&t); zip_theme = 0;
    return rc;
}
static void *job_thread(void *arg)
{
    (void)arg; job_err[0] = 0; job_rc = 0;
    if (!net_up) { job_rc = net_setup(job_err, sizeof job_err); if (!job_rc) net_up = true; }
    if (!job_rc) {
        if (job_kind == J_LIST) job_rc = do_list();
        else if (job_kind == J_INSTALL) { job_rc = install_one(&apps[job_idx]); }
        else if (job_kind == J_THEME) job_rc = install_theme(job_idx);
        else if (job_kind == J_WTHEME) job_rc = wtheme_job(job_idx / 4, job_idx % 4);
        else if (job_kind == J_RATE) job_rc = stats_rate(rate_app, rate_stars);
        else if (job_kind == J_GAMES) job_rc = mods_games_job();
        else if (job_kind == J_MODLIST) job_rc = mods_list_job();
        else if (job_kind == J_MODINFO) job_rc = mods_info_job();
        else if (job_kind == J_MODGET) job_rc = mods_install_job();
        else if (job_kind == J_CHECK) have_newer = selfupdate_check(&newer);
        else if (job_kind == J_SELF) job_rc = selfupdate_install(&newer, &job_phase, dl_prog, sha_prog, unz_prog, job_err, sizeof job_err);
        else {
            for (job_i = 0; job_i < upd_n && !job_rc; job_i++) {
                const App *a = &apps[upd_list[job_i]]; snprintf(job_name, sizeof job_name, "%s", a->name);
                job_rc = install_one(a); if (!job_rc) upd_done++;
            }
        }
    }
    job_state = 2; return NULL;
}
static void job_start(int kind, int idx, bool bg)
{
    if (jthr_live) { LWP_JoinThread(jthr, NULL); jthr_live = false; }
    job_kind = kind; job_idx = idx; job_bg = bg; job_state = 1; job_phase = 0; job_got = 0; job_total = -1; job_df = job_tf = 0; net_cancel = 0; cancelled = false;
    if (kind != J_RATE) sfx_waiting(true);          /* start the loading sound now, not after this frame is drawn */
    if (kind == J_THEME) snprintf(job_name, sizeof job_name, "%s", HBC_THEMES[idx].name);
    if (kind == J_WTHEME) snprintf(job_name, sizeof job_name, "%s", WII_THEMES[idx / 4].name);
    if (kind == J_INSTALL) snprintf(job_name, sizeof job_name, "%s", apps[idx].name);
    if (kind == J_SELF) snprintf(job_name, sizeof job_name, "Depanneur");
    if (kind == J_MODGET) snprintf(job_name, sizeof job_name, "%.47s", m_cur.name);
    if (kind == J_QUEUE) { upd_n = 0; upd_done = 0; for (int i = 0; i < napps; i++) if (list_find(&queue, apps[i].id) >= 0) upd_list[upd_n++] = i; job_i = 0; }
    if (kind == J_UPDATEALL) { upd_n = 0; upd_done = 0; for (int i = 0; i < napps; i++) if (st_[i] == IS_UPDATE) upd_list[upd_n++] = i; job_i = 0; }
    LWP_CreateThread(&jthr, job_thread, NULL, NULL, 256 * 1024, 64);
    jthr_live = true;
}
static void show_error(int rc, int retry_kind, int retry_arg, int back) { err_code = rc; err_retry = retry_kind; err_arg = retry_arg; err_back = back; scr = S_ERROR; }

static void apply_list(void)
{
    th_pause = true; while (th_busy) usleep(1000);
    char keep[40] = ""; if (sel >= 0 && sel < napps) snprintf(keep, sizeof keep, "%s", apps[sel].id);
    char err[120] = ""; int n = g_body ? repo_parse(g_body, g_blen, err, sizeof err) : -1;
    if (n >= 0) {
        repo_cache_save(g_body, g_blen);
        if (g_osc && repo_add_osc(g_osc, g_olen) >= 0) repo_osc_cache_save(g_osc, g_olen);
        else repo_osc_cache_load();
        if (g_stats) stats_apply(g_stats, g_slen);
    }
    free(g_body); g_body = NULL; free(g_osc); g_osc = NULL; free(g_stats); g_stats = NULL; list_pending = false;
    icons_reset(); sel = -1;
    if (n < 0) say(err[0] ? err : "The app list couldn't be read");
    else for (int i = 0; i < napps; i++) if (keep[0] && !strcmp(apps[i].id, keep)) sel = i;
    refresh_states(); build_cats(); build_view();
    th_pause = false;
}

/* Shows the saved copy at once if there is one, and fetches the current list. */
static void start_list(void)
{
    char err[120] = "";
    if (repo_cache_load(err, sizeof err)) { refresh_states(); build_cats(); build_view(); scr = S_STORE; icons_start(); job_start(J_LIST, 0, true); }
    else { scr = S_BUSY; icons_start(); job_start(J_LIST, 0, false); }
}

/* Starting up: look for a new Depanneur and a new app list, then show the title screen. */
static bool booting; static int boot_rc, title_t0;
static void boot_start(void)
{
    char err[120] = "";
    booting = true; scr = S_BOOT;
    sfx_waiting(true);                              /* before reading the saved list, which takes a moment */
    if (repo_cache_load(err, sizeof err)) { refresh_states(); build_cats(); build_view(); }
    icons_start(); job_start(J_CHECK, 0, false);
}
static void boot_step(void)
{
    if (job_kind == J_CHECK && !cancelled) { job_start(J_LIST, 0, false); return; }
    if (cancelled) { }                                   /* skipped: carry on with the saved list */
    else if (job_rc == 0 && g_body) apply_list();
    else { boot_rc = job_rc; list_offline = true; if (napps > 0) say("Couldn't reach the list. Showing the saved copy."); }
    booting = false; scr = S_TITLE; title_t0 = app_t;
}

static bool kb_games;                                  /* the keyboard is asking for a game name */
static void mods_job_done(void);
/* Called the moment a job ends, before the slower work of redrawing lists, so the sound is not held up. */
static void themes_rescan(void);
static void job_sound(void)
{
    if (booting || cancelled || job_kind == J_RATE) return;          /* the start-up check stays quiet */
    bool browsing = job_kind == J_GAMES || job_kind == J_MODLIST || job_kind == J_MODINFO;
    if (browsing && !job_rc) return;                                 /* looking through mods only sounds when something fails */
    sfx_waiting(false);
    sfx_done();
}
static void job_finish(void)
{
    LWP_JoinThread(jthr, NULL); jthr_live = false; job_state = 0;
    job_sound();
    if (booting) { boot_step(); return; }
    if (job_kind == J_LIST) {
        if (job_rc == 0 && g_body) {
            if (job_bg) list_pending = true; else { apply_list(); scr = S_STORE; if (napps == 0) say("The app list has no apps in it yet"); }
            list_offline = false;
        } else if (job_bg || (napps > 0)) { list_offline = true; say("Couldn't reach the list. Showing the saved copy."); if (!job_bg) scr = S_STORE; }
        else show_error(job_rc, J_LIST, 0, S_STORE);
        return;
    }
    if (job_kind == J_SELF) {
        if (!job_rc) { self_done = true; scr = S_SELF; }
        else if (cancelled || !strcmp(job_err, "Stopped")) { start_list(); say("Update stopped"); }
        else show_error(job_rc, -1, 0, S_SELF);
        return;
    }
    if (job_kind == J_RATE) {
        if (job_rc) say("Couldn't send your rating");
        else { stats_remember(rate_app, rate_stars); say("Rating sent"); }
        return;
    }
    if (job_kind == J_THEME) {
        room_on = 0;
        if (cancelled || (job_rc == -404 && !strcmp(job_err, "Stopped"))) { scr = S_THEME; say("Stopped"); return; }
        if (job_rc) { show_error(job_rc, J_THEME, job_idx, S_THEME); return; }
        { char m[90]; snprintf(m, sizeof m, "Installed %s", HBC_THEMES[job_idx].name); say(m); } scr = S_THEME;
        return;
    }
    if (job_kind == J_WTHEME) {
        room_on = 0;
        if (cancelled || (job_rc == -404 && !strcmp(job_err, "Stopped"))) { scr = S_THEME; say("Stopped"); return; }
        if (job_rc) { show_error(job_rc, J_WTHEME, job_idx, S_THEME); return; }
        themes_rescan(); say("Saved to the themes folder"); scr = S_THEME;
        return;
    }
    if (job_kind >= J_GAMES) { mods_job_done(); return; }
    room_on = 0;
    if (job_kind == J_INSTALL && !job_rc) list_remove(&queue, apps[job_idx].id);
    if (job_kind == J_QUEUE) for (int i = 0; i < upd_done; i++) list_remove(&queue, apps[upd_list[i]].id);
    refresh_states(); build_view();
    if (cancelled || (job_rc == -404 && !strcmp(job_err, "Stopped"))) { scr = job_kind == J_INSTALL ? S_APP : S_STORE; say("Stopped"); return; }
    if (job_rc) { show_error(job_rc, job_kind, job_idx, job_kind == J_INSTALL ? S_APP : S_STORE); return; }
    if (job_kind == J_INSTALL) { char m[90]; snprintf(m, sizeof m, "Installed %s", apps[job_idx].name); say(m); scr = S_APP; }
    else { char m[90]; snprintf(m, sizeof m, "%s %d app%s", job_kind == J_QUEUE ? "Installed" : "Updated", upd_done, upd_done == 1 ? "" : "s"); say(m); scr = S_STORE; }
}

/* ------------------------------------------------------------------ widgets */
static bool pill(float x, float y, float w, float h, const char *label, int ic, int style)      /* 0 outlined, 1 solid, 2 on the header */
{
    bool hv = hit(x, y, w, h);
    u32 fill = style == 1 ? (hv ? C_YELLOW : C_NAVY) : style == 2 ? (hv ? C_NAVY : C_BLUE) : (hv ? C_NAVY : C_WHITE);
    u32 tc = style == 1 ? (hv ? C_NAVY : C_WHITE) : (hv ? C_WHITE : C_NAVY);
    if (style == 0) rrect(x, y, w, h, 0, C_NAVY);
    if (style == 0) rrect(x + 2, y + 2, w - 4, h - 4, 0, fill); else rrect(x, y, w, h, 0, fill);
    float cy = y + h / 2;
    if (ic >= 0) { icon_c(ic, x + 18, cy, 18, tc, 0); text(F_BOLD, 15, label, x + 33, cy, tc, "lm"); }
    else text(F_BOLD, 15, label, x + w / 2, cy, tc, "mm");
    return click(x, y, w, h);
}
static float pill_w(const char *label, bool ic) { return tw(F_BOLD, 15, label) + 34 + (ic ? 20 : 0); }
/* A colored band across the whole picture, including the margins outside the drawing area. */
static void band(float y, float h, u32 c) { GRRLIB_Rectangle(-mx - 4, y, W + 2 * mx + 8, h, c, true); }
static void footer(void) { band(424, 60 + my, C_NAVY); }
static void hint(const char *l) { footer(); keyrun(l, CX, 450, 15, C_WHITE, "mm"); }
static void logo(const char *s, float x, float y, int sz)
{
    int d = sz >= 30 ? 2 : 1;               /* solid black extrusion toward the lower right */
    for (int i = 1; i <= d; i++) { text(F_LOGO, sz, s, x + i, y + i, RGB(0, 0, 0), "lm"); text(F_LOGO, sz, s, x + i, y + i - (d > 1 ? 1 : 0), RGB(0, 0, 0), "lm"); text(F_LOGO, sz, s, x + i - (d > 1 ? 1 : 0), y + i, RGB(0, 0, 0), "lm"); }
    text(F_LOGO, sz, s, x, y, RGB(255, 255, 255), "lm");
}
static void topbar(const char *title, bool *back)
{
    band(-my - 4, my + 72, C_BLUE);
    bool hv = hit(LM - 6, 18, 48, 44);
    rrect(LM, 22, 36, 36, 0, hv ? C_NAVY : C_WHITE); icon_c(I_BACK, LM + 18, 40, 20, hv ? C_WHITE : C_NAVY, 0);
    char t[48]; fit(t, sizeof t, F_LOGO, 28, title, CWD - 60);
    logo(t, LM + 50, 40, 28);
    if (back) *back = click(LM - 6, 18, 48, 44);
}
static void spinner(float cx, float cy, u32 col, u32 bg)
{
    const int N = 12; int head = (app_t / 4) % N;
    for (int i = 0; i < N; i++) {
        float a = i * 2.0f * 3.14159265f / N, fade = ((head - i + N) % N) / (float)(N - 1), t = 1.0f - fade * 0.88f;
        circ(cx + sinf(a) * 22.0f, cy - cosf(a) * 22.0f, 2.4f + 1.6f * t, mixc(bg, col, t));
    }
}
/* A dialog box: white with a solid border. */
static void card(float x, float y, float w, float h) { rrect(x, y, w, h, 0, C_NAVY); rrect(x + 3, y + 3, w - 6, h - 6, 0, C_WHITE); }

/* ------------------------------------------------------------------ on-screen keyboard for the search box */
static char kb_buf[40]; static bool kb_shift;
static int  kb_back = S_STORE;
static void kb_open(int back) { if (back == S_STORE) kb_games = false; snprintf(kb_buf, sizeof kb_buf, "%s", query); kb_shift = false; kb_back = back; scr = S_KEYB; }
static void mods_start(int kind);
static void kb_finish(void)
{
    if (kb_games) {
        kb_games = false;
        if (!kb_buf[0]) { scr = S_MGAMES; return; }
        snprintf(g_query, sizeof g_query, "%s", kb_buf); mods_start(J_GAMES); return;
    }
    snprintf(query, sizeof query, "%s", kb_buf); page = 0; if (aisle > A_NEW && aisle < A_CATS) aisle = A_ALL; build_view(); scr = S_STORE; sfx_note(SFX_PAGE); }
static bool kbd_char_ok(char c) { return isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_' || c == '.' || c == '\'' || c == '+'; }
static void tail_fit(char *out, size_t n, int f, int sz, const char *s, float maxw) { snprintf(out, n, "%s", s); while (out[0] && tw(f, sz, out) > maxw) memmove(out, out + 1, strlen(out)); }
static const char *KR[5] = { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm", "-_.'+" };
static void s_keyb(void)
{
    bool bk = false; topbar("Search", &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = kb_back; sfx_note(SFX_BACK); return; }
    for (int i = 0; i < kq_n; i++) {
        u16 c = kq[i]; size_t l = strlen(kb_buf);
        if (c == KS_BackSpace) { if (l) { kb_buf[l - 1] = 0; sfx_note(SFX_BACK); } }
        else if (c == KS_Return || c == KS_KP_Enter) { kb_finish(); return; }
        else if (c >= 32 && c < 127 && kbd_char_ok((char)c) && l < sizeof kb_buf - 2) { kb_buf[l] = (char)c; kb_buf[l + 1] = 0; sfx_note(SFX_KEY); }
    }
    rrect(LM, 148, CWD, 3, 0, C_NAVY);
    char shown[60], t[60]; snprintf(shown, sizeof shown, "%s%s", kb_buf, (app_t / 30) % 2 ? "|" : " ");
    tail_fit(t, sizeof t, F_BOLD, 20, shown, CWD); text(F_BOLD, 20, t, CX, 128, C_NAVY, "mm");
    bool phys_shift = kbd_shift_down();
    float gap = 7, kw = (CWD - 9 * gap) / 10, kh = 34, y0 = 170;
    for (int r = 0; r < 5; r++) {
        float off = (10 - (int)strlen(KR[r])) * (kw + gap) / 2;      /* every row of keys is centered */
        for (int c = 0; KR[r][c]; c++) {
            float x = LM + off + c * (kw + gap), y = y0 + r * 41; bool hv = hit(x, y, kw, kh), lk = kbd_lit_ch(KR[r][c]);
            char ch[2] = { KR[r][c], 0 }; if ((kb_shift || phys_shift) && isalpha((unsigned char)ch[0])) ch[0] = (char)toupper((unsigned char)ch[0]);
            rrect(x, y, kw, kh, 0, hv || lk ? C_NAVY : C_PALE);
            text(F_BOLD, 18, ch, x + kw / 2, y + kh / 2, hv || lk ? C_WHITE : C_NAVY, "mm");
            if (click(x, y, kw, kh) && strlen(kb_buf) < sizeof kb_buf - 2) { size_t l = strlen(kb_buf); kb_buf[l] = ch[0]; kb_buf[l + 1] = 0; sfx_note(SFX_KEY); }
        }
    }
    float y = y0 + 5 * 41 + 4, x = CX - (100 + 8 + 150 + 8 + 112 + 8 + 130) / 2;
    if (pill(x, y, 100, 36, "Shift", I_SHIFT, kb_shift || phys_shift ? 1 : 0)) kb_shift = !kb_shift; x += 108;
    if (pill(x, y, 150, 36, "Space", -1, kbd_lit_sym(' ', 0) ? 1 : 0)) { size_t l = strlen(kb_buf); if (l && l < sizeof kb_buf - 2) { kb_buf[l] = ' '; kb_buf[l + 1] = 0; sfx_note(SFX_KEY); } } x += 158;
    if (pill(x, y, 112, 36, "Delete", I_BKSP, kbd_lit_sym(KS_BackSpace, 0) ? 1 : 0) || (pressed & WPAD_BUTTON_MINUS)) { size_t l = strlen(kb_buf); if (l) kb_buf[l - 1] = 0; sfx_note(SFX_BACK); }
    x += 120;
    if (pill(x, y, 130, 36, "Search", I_SEARCH, 1) || (pressed & WPAD_BUTTON_PLUS)) kb_finish();
    hint(kbd_seen ? "Type on the keyboard   Enter Search   Esc Cancel" : "A Type   - Delete   + Search   B Cancel");
}

static void mods_scan_installed(void);
static bool m_found; static int g_page;

/* ------------------------------------------------------------------ main screen: categories on the left, apps on the right */
static void aisle_label(int a, char *out, size_t n, int *count)
{
    if (a == A_THEMES) { snprintf(out, n, "Themes"); *count = 0; return; }
    if (a == A_ALL) { snprintf(out, n, "All"); *count = napps; }
    else if (a == A_NEW) { snprintf(out, n, "New"); *count = napps < NEW_COUNT ? napps : NEW_COUNT; }
    else if (a == A_UPDATES) { snprintf(out, n, "Updates"); *count = n_upd; }
    else if (a == A_INSTALLED) { snprintf(out, n, "Installed"); *count = n_inst; }
    else if (a == A_FAVS) { snprintf(out, n, "Favorites"); *count = list_count(&favs); }
    else if (a == A_QUEUE) { snprintf(out, n, "Queue"); *count = list_count(&queue); }
    else if (a == A_MODS) { snprintf(out, n, "Mods"); *count = 0; }
    else { snprintf(out, n, "%s", cats[a - A_CATS]); *count = cat_n[a - A_CATS]; }
}

#define LIST_ROWS 7
static int peek = -1;                                   /* the app shown in the side panel: the one pointed at last */

static void draw_row(int k, float y, float w)
{
    int i = view[k]; const App *a = &apps[i];
    bool hv = hit(LM, y, w, 40);
    if (hv) peek = i;
    bool on = i == peek;
    if (on) rrect(LM, y, w, 38, 0, C_NAVY); else rrect(LM, y + 38, w, 2, 0, C_PALE);
    const Img *im = icon_get(i);
    if (im) { float sc = fminf(44.0f / im->w, 30.0f / im->h); if (sc > 1.0f) sc = 1.0f; GRRLIB_DrawImg(floorf(X(LM + 28 - im->w * sc / 2)), floorf(y + 19 - im->h * sc / 2), im->tex, 0, sc, sc, RGBA(255, 255, 255, 255)); }
    else icon_c(cat_icon(a->category), LM + 28, y + 19, 24, on ? C_WHITE : C_DEEP, 0);
    float right = LM + w - 10;
    if (st_[i] == IS_UPDATE) { float tw2 = tw(F_BOLD, 13, "Update") + 14; rrect(right - tw2, y + 10, tw2, 19, 0, C_YELLOW); text(F_BOLD, 13, "Update", right - tw2 / 2, y + 20, C_NAVY, "mm"); right -= tw2 + 8; }
    else if (st_[i] == IS_OK) { text(F_SEMI, 13, "Installed", right, y + 20, on ? C_WHITE : C_GREY, "rm"); right -= tw(F_SEMI, 13, "Installed") + 8; }
    char t[48]; fit(t, sizeof t, F_BOLD, 16, a->name, right - (LM + 56)); text(F_BOLD, 16, t, LM + 56, y + 20, on ? C_WHITE : C_NAVY, "lm");
    if (click(LM, y, w, 40)) { sel = i; scr = S_APP; desc_scroll = 0; sfx_note(SFX_SELECT); }
}

static void side_panel(float x, float w)
{
    if (peek < 0 || peek >= napps) return;
    const App *a = &apps[peek];
    const Img *im = icon_get(peek);
    if (im) { float sc = fminf(w / im->w, 64.0f / im->h); if (sc > 1.4f) sc = 1.4f; GRRLIB_DrawImg(floorf(X(x + (w - im->w * sc) / 2)), floorf(168 - im->h * sc / 2), im->tex, 0, sc, sc, RGBA(255, 255, 255, 255)); }
    else { rrect(x, 134, w, 68, 0, C_PALE); icon_c(cat_icon(a->category), x + w / 2, 168, 40, C_DEEP, 0); }
    char lines[6][80]; float y = 226;
    int n = wrap_lines(lines, 2, F_BOLD, 18, a->name, w);
    for (int i = 0; i < n; i++, y += 22) { char f[60]; fit(f, sizeof f, F_BOLD, 18, lines[i], w); text(F_BOLD, 18, f, x, y, C_NAVY, "lm"); }
    if (a->author[0]) { char f[60]; fit(f, sizeof f, F_SEMI, 13, a->author, w); text(F_SEMI, 13, f, x, y, C_GREY, "lm"); }
    y += 28;
    n = wrap_lines(lines, 4, F_SEMI, 14, a->shortd[0] ? a->shortd : a->longd, w);
    for (int i = 0; i < n; i++, y += 19) { char f[90]; fit(f, sizeof f, F_SEMI, 14, lines[i], w); text(F_SEMI, 14, f, x, y, C_NAVY, "lm"); }
    char sz[24], info[80]; fmt_size(a->size, sz, sizeof sz);
    snprintf(info, sizeof info, "Version %s, %s", a->version[0] ? a->version : "not listed", sz);
    char f[80]; fit(f, sizeof f, F_SEMI, 13, info, w); text(F_SEMI, 13, f, x, 406, C_GREY, "lm");
}

/* The header and the row of tabs, shared by the app lists and the Mods tab. True when a press moved somewhere
   else, so the caller stops drawing. */
static void th_tab_picked(void);
static int m_peek;                /* the row pointed at in the Mods and Themes lists */
static bool store_top(void)
{
    bool mods = aisle == A_MODS, themes = aisle == A_THEMES;
    /* header: name, then the commands */
    band(-my - 4, my + 88, C_BLUE);
    logo("D\xC9PANNEUR", LM - 2, 44, 30);
    float cx = RM + 10;
    { float w = pill_w("Settings", false) - 14; cx -= w; if (pill(cx, 28, w, 34, "Settings", -1, 2)) { scr = S_SETTINGS; sfx_note(SFX_PAGE); return true; } }
    if (!mods && !themes) {
    { float w = pill_w("Refresh", false) - 14; cx -= w + 4; if (pill(cx, 28, w, 34, "Refresh", -1, 2) && job_state == 0) { list_offline = false; job_start(J_LIST, 0, true); say("Checking for new apps"); } }
    { static const char *const SORTS[4] = { "A to Z", "Newest", "Popular", "Top rated" }; const char *l = SORTS[set_sort]; float w = pill_w("Top rated", false) - 14; cx -= w + 4;
      if (pill(cx, 28, w, 34, l, -1, 2) || (pressed & WPAD_BUTTON_2)) { set_sort = (set_sort + 1) % 4; settings_save(); page = 0; build_view(); sfx_note(SFX_TOGGLE); } }
    }
    if (mods) {
        float w = tw(F_BOLD, 15, "Search") + 20; cx -= w;
        if (pill(cx, 28, w, 34, "Search", -1, 2) || (scr != S_MLIST && (pressed & WPAD_BUTTON_1))) { kb_games = true; kb_open(S_MGAMES); kb_buf[0] = 0; sfx_note(SFX_PAGE); return true; }
    } else if (!themes) { char ql[44]; if (query[0]) fit(ql, sizeof ql, F_BOLD, 15, query, 90); else snprintf(ql, sizeof ql, "Search");
      float w = tw(F_BOLD, 15, ql) + 20 + (query[0] ? 26 : 0); cx -= w + 4;
      if (query[0] && click(cx + w - 26, 28, 26, 34)) { query[0] = 0; page = 0; build_view(); sfx_note(SFX_BACK); }
      else if (pill(cx, 28, w, 34, ql, -1, 2) || (pressed & WPAD_BUTTON_1)) { kb_open(S_STORE); sfx_note(SFX_PAGE); return true; }
      if (query[0]) icon_c(I_X, cx + w - 14, 45, 16, C_NAVY, 0); }

    /* categories as a row of tabs; arrows appear when they do not all fit */
    band(84, 36, C_NAVY);
    int na = A_CATS + ncats, was = aisle; if (rail_off >= na) rail_off = na - 1; if (rail_off < 0) rail_off = 0;
    /* Favorites and Queue get a tab only while they have something in them, so the categories keep their room. */
    bool hide[A_CATS] = { 0 }; hide[A_FAVS] = aisle != A_FAVS && !list_count(&favs); hide[A_QUEUE] = aisle != A_QUEUE && !list_count(&queue);
    /* Browsing tabs come first (games lead the categories, then Mods, which has its own screens),
       followed by the tabs about what is on this Wii. */
    static const char *const first_cats[] = { "Games", "Emulators", "Media", "Music", "Utilities" };
    int ord[A_CATS + 14], ni = 0;                                /* tab numbers in screen order */
    ord[ni++] = A_ALL; ord[ni++] = A_NEW;
    for (int k = 0; k < 5; k++) for (int a = A_CATS; a < na; a++) if (!strcasecmp(cats[a - A_CATS], first_cats[k])) ord[ni++] = a;
    for (int a = A_CATS; a < na; a++) { int k = 0; while (k < 5 && strcasecmp(cats[a - A_CATS], first_cats[k])) k++; if (k == 5) ord[ni++] = a; }
    ord[ni++] = A_MODS; ord[ni++] = A_THEMES;
    ord[ni++] = A_UPDATES; ord[ni++] = A_INSTALLED;
    if (!hide[A_FAVS]) ord[ni++] = A_FAVS;
    if (!hide[A_QUEUE]) ord[ni++] = A_QUEUE;
    static const struct { int size, pad; } fits[] = { { 15, 20 }, { 15, 16 }, { 14, 14 } };
    float left = LM - 24, right = RM + 24, width[A_CATS + 14]; int size = 15, pad = 20; bool more = true;
    for (int f = 0; f < 3 && more; f++) {                        /* use the whole row if the words stay readable */
        float words = 0;
        for (int i = 0; i < ni; i++) { char lb[40]; int cnt; aisle_label(ord[i], lb, sizeof lb, &cnt); words += tw(F_BOLD, fits[f].size, lb); }
        if (words + ni * fits[f].pad <= right - left) {
            more = false; size = fits[f].size;
            pad = (int)((right - left - words) / ni); if (pad > 20) pad = 20;   /* share out any spare room */
        }
    }
    int sel = 0;                                                 /* where the picked tab is */
    for (int i = 0; i < ni; i++) {
        char lb[40]; int cnt; aisle_label(ord[i], lb, sizeof lb, &cnt);
        width[i] = tw(F_BOLD, size, lb) + pad; if (ord[i] == aisle) sel = i;
    }

    /* Otherwise the tabs scroll between an arrow at each end, with a gap beside both arrows. */
    float lo = left, hi = right;
    if (more) { lo = left + 30 + 16; hi = right - 30 - 16; }
    static int shown_aisle = -1;
    if (!more) rail_off = 0;
    else {
        if (rail_off > ni - 1) rail_off = ni - 1;
        if (aisle != shown_aisle) {                              /* bring a newly picked tab into view */
            if (sel < rail_off) rail_off = sel;
            for (;;) { float u = 0; for (int i = rail_off; i <= sel; i++) u += width[i]; if (u <= hi - lo || rail_off >= sel) break; rail_off++; }
        }
    }
    shown_aisle = aisle;
    float used = 0; int end = rail_off; bool cut_off = false;
    for (; end < ni; end++) { if (used + width[end] > hi - lo) { cut_off = true; break; } used += width[end]; }
    float tx = floorf(lo + (hi - lo - used) / 2);                /* the tabs are centered */
    if (more) {
        icon_c(I_BACK, left + 15, 102, 18, rail_off > 0 ? C_WHITE : C_GREY, 0);
        if (rail_off > 0 && click(left, 84, 30, 36)) { rail_off--; sfx_note(SFX_SELECT); }
        icon_c(I_BACK, right - 15, 102, 18, cut_off ? C_WHITE : C_GREY, 180);
        if (cut_off && click(right - 30, 84, 30, 36)) { rail_off++; sfx_note(SFX_SELECT); }
    }
    for (int i = rail_off; i < end; i++) {
        int a = ord[i]; float w = width[i];
        char lb[40]; int cnt; aisle_label(a, lb, sizeof lb, &cnt);
        bool on = a == aisle, hv = hit(tx, 84, w, 36);
        if (on) rrect(tx, 90, w, 30, 0, C_WHITE);
        text(F_BOLD, size, lb, tx + w / 2, 103, on ? C_NAVY : hv ? C_YELLOW : C_WHITE, "mm");
        if (a == A_UPDATES && n_upd > 0) rrect(tx + w - 8, 94, 6, 6, 0, C_YELLOW);
        if (click(tx, 84, w, 36)) {
            set_aisle(a);
            if (a == A_MODS) { mods_scan_installed(); m_found = false; g_page = 0; scr = S_MGAMES; }
            else if (a == A_THEMES) { m_peek = 0; th_tab_picked(); scr = S_THEMES; }
            else scr = S_STORE;
        }
        tx += w;
    }
    return aisle != was;
}

static void s_store(void)
{
    if (aisle == A_MODS) { scr = S_MGAMES; return; }
    if (aisle == A_THEMES) { scr = S_THEMES; return; }
    if (store_top()) return;

    /* the list and the panel for the app pointed at */
    float lw = floorf(CWD * 0.62f), sx = LM + lw + 22;
    shelf_cols = 1; if (per_page != LIST_ROWS) { per_page = LIST_ROWS; build_view(); }
    if (nview == 0) {
        const char *l1 = napps == 0 ? "No apps" : aisle == A_UPDATES ? "No updates" : aisle == A_INSTALLED ? "Nothing installed" : aisle == A_FAVS ? "No favorites yet" : aisle == A_QUEUE ? "Nothing queued" : "No matches";
        const char *l2 = napps == 0 ? "The list didn't load." : aisle == A_UPDATES ? "Your apps are up to date." : aisle == A_FAVS ? "You can add one from an app's page." : aisle == A_QUEUE ? "You can add apps from their pages." : "";
        text(F_BOLD, 24, l1, CX, *l2 ? 260 : 276, C_NAVY, "mm"); if (*l2) text(F_SEMI, 15, l2, CX, 292, C_GREY, "mm");
    } else {
        int first = page * per_page; bool shown = false;
        for (int k = first; k < nview && k < first + per_page; k++) if (view[k] == peek) shown = true;
        if (!shown && first < nview) peek = view[first];
        for (int r = 0; r < LIST_ROWS && first + r < nview; r++) draw_row(first + r, 134 + r * 40, lw);
        side_panel(sx, RM - sx);
    }
    if (job_state == 1 && job_bg) text(F_SEMI, 13, "Checking for new apps...", LM, 70, C_NAVY, "lm");
    else if (list_offline) text(F_SEMI, 13, "Offline: saved list", LM, 70, C_NAVY, "lm");

    /* footer: button hints and the page control */
    footer();
    int all = job_state != 0 ? 0 : aisle == A_UPDATES ? n_upd : aisle == A_QUEUE ? list_count(&queue) : 0;
    if (all > 0) {
        char al[40]; snprintf(al, sizeof al, aisle == A_UPDATES ? "Update all (%d)" : "Install all (%d)", all);
        float aw = pill_w(al, false) + 6;
        if (pill(nview > per_page ? LM : floorf(CX - aw / 2), 434, aw, 32, al, -1, 0)) { job_start(aisle == A_UPDATES ? J_UPDATEALL : J_QUEUE, 0, false); scr = S_BUSY; }
    }
    else if (nview > per_page) keyrun("A Open   + - Page   1 Search   2 Sort", LM, 450, 15, C_WHITE, "lm");
    else keyrun("A Open   1 Search   2 Sort", CX, 450, 15, C_WHITE, "mm");
    int pages = nview ? (nview + per_page - 1) / per_page : 1;
    char pg[24]; snprintf(pg, sizeof pg, "%d of %d", page + 1, pages);
    if (pages > 1) {
    { bool en = page > 0, hv = hit(RM - 118, 434, 32, 32); if (en && hv) rrect(RM - 118, 434, 32, 32, 0, C_DEEP); icon_c(I_BACK, RM - 102, 450, 18, en ? C_WHITE : C_GREY, 0); if (click(RM - 118, 434, 32, 32)) go_page(-1); }
    text(F_BOLD, 14, pg, RM - 59, 450, C_WHITE, "mm");
    { bool en = page + 1 < pages, hv = hit(RM - 32, 434, 32, 32); if (en && hv) rrect(RM - 32, 434, 32, 32, 0, C_DEEP); icon_c(I_BACK, RM - 16, 450, 18, en ? C_WHITE : C_GREY, 180); if (click(RM - 32, 434, 32, 32)) go_page(1); }
    }
    if (pressed & WPAD_BUTTON_PLUS) go_page(1);
    if (pressed & WPAD_BUTTON_MINUS) go_page(-1);
}

/* ------------------------------------------------------------------ one app */
static bool qr_open = false;
static const char *state_text(int stt, const App *a, char *buf, size_t n)
{
    char v[24] = "";
    if (stt == IS_OK || stt == IS_UPDATE) inst_card_version(a, v, sizeof v);
    if (stt == IS_NONE) snprintf(buf, n, "Not installed");
    else if (stt == IS_OTHER) snprintf(buf, n, app_drive[0] == 'u' ? "Already on USB drive" : "Already on SD card");
    else if (stt == IS_OK) snprintf(buf, n, v[0] ? "Installed %s" : "Installed", v);
    else if (v[0]) snprintf(buf, n, "Installed %s, update to %s", v, a->version);
    else snprintf(buf, n, "Installed, update to %s", a->version);
    return buf;
}
/* A row of facts spread across the page, each label above its value. */
static void fact_row(float y, int n, const char *const *lab, const char *const *val)
{
    float cw = CWD / (float)n;
    for (int i = 0; i < n; i++) {
        float x = LM + cw * i + cw / 2; char f[48];
        text(F_SEMI, 13, lab[i], x, y, C_GREY, "mm");
        fit(f, sizeof f, F_BOLD, 15, val[i], cw - 10); text(F_BOLD, 15, f, x, y + 18, C_NAVY, "mm");
    }
}
/* One line under the picture: the average rating and download count. Once the app is installed the stars can be pressed. */
static void rating_row(const App *a, float y, bool can_rate)
{
    if (!stats_known()) {                  /* no answer from the counting server: Open Shop apps still have their count */
        if (a->osc) { char d[40]; snprintf(d, sizeof d, "%d download%s", a->downloads, a->downloads == 1 ? "" : "s"); text(F_SEMI, 13, d, CX, y, C_GREY, "mm"); }
        return;
    }
    char t[80], avg[40] = "No ratings yet";
    if (a->votes > 0) { int tenths = (a->stars * 10 + a->votes / 2) / a->votes; snprintf(avg, sizeof avg, "%d.%d of 5 from %d", tenths / 10, tenths % 10, a->votes); }
    snprintf(t, sizeof t, "%s,  %d download%s", avg, a->downloads, a->downloads == 1 ? "" : "s");
    float tl = tw(F_SEMI, 13, t), sw = can_rate ? 5 * 24 + 18 : 0, x = floorf(CX - (sw + tl) / 2);
    if (can_rate) {
        int mine = stats_mine(a->id), over = 0;
        for (int s = 1; s <= 5; s++) if (hit(x + (s - 1) * 24, y - 12, 24, 24)) over = s;
        for (int s = 1; s <= 5; s++) {
            u32 c = over ? (s <= over ? C_DEEP : C_EDGE) : (s <= mine ? C_NAVY : C_EDGE);
            icon_c(I_STAR, x + (s - 1) * 24 + 12, y, 20, c, 0);
            if (click(x + (s - 1) * 24, y - 12, 24, 24)) {
                if (job_state) say("Busy, try again in a moment");
                else { snprintf(rate_app, sizeof rate_app, "%s", a->id); rate_stars = s; job_start(J_RATE, sel, true); sfx_note(SFX_SELECT); }
            }
        }
        x += sw;
    }
    text(F_SEMI, 13, t, x, y, C_GREY, "lm");
}
static void s_app(void)
{
    if (sel < 0 || sel >= napps) { scr = S_STORE; return; }
    const App *a = &apps[sel]; int stt = st_[sel];
    if (qr_open) {                                           /* the source code QR, on top of everything */
        screen_fill(RGBA(5, 22, 48, 170));
        card(CX - 190, 70, 380, 330);
        text(F_LOGO, 22, a->osc ? "App page" : "Source code", CX, 102, C_NAVY, "mm");
        qr_draw(a->source, CX, 214, strlen(a->source) <= 56 ? 4 : 3);
        char u[100]; fit(u, sizeof u, F_SEMI, 12, a->source, 340); text(F_SEMI, 12, u, CX, 330, C_GREY, "mm");
        if (pill(CX - 60, 348, 120, 36, "Close", -1, 1) || (pressed & WPAD_BUTTON_B)) { qr_open = false; sfx_note(SFX_BACK); }
        hint("A Close");
        return;
    }
    bool bk = false; topbar(a->name, &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = S_STORE; sfx_note(SFX_BACK); return; }
    if (stt != IS_NONE) { char sb[80]; state_text(stt, a, sb, sizeof sb); float w = tw(F_BOLD, 13, sb) + 28, x = RM - w;
      if (tw(F_LOGO, 28, a->name) + LM + 50 < x - 8) { rrect(x, 27, w, 26, 0, stt == IS_UPDATE ? C_YELLOW : C_WHITE); text(F_BOLD, 13, sb, x + w / 2, 40, C_NAVY, "mm"); } }
    /* picture, then the facts in a row */
    const Img *im = icon_get(sel);
    if (im) { float sc = fminf(172.0f / im->w, 50.0f / im->h); if (sc > 1.4f) sc = 1.4f; float dw = im->w * sc, dh = im->h * sc; GRRLIB_DrawImg(floorf(X(CX - dw / 2)), floorf(74 + (50 - dh) / 2), im->tex, 0, sc, sc, RGBA(255, 255, 255, 255)); }
    else { rrect(CX - 92, 74, 184, 50, 0, C_PALE); icon_c(cat_icon(a->category), CX, 99, 32, C_DEEP, 0); }
    rating_row(a, 140, stt != IS_NONE);
    { bool fav = list_find(&favs, a->id) >= 0; const char *fl = fav ? "Favorited" : "Favorite";
      if (pill(LM, 84, pill_w("Favorited", false), 32, fl, -1, fav ? 1 : 0)) {
          if (list_toggle(&favs, a->id)) { favs_save(); build_view(); } else say("Favorites are full");
          sfx_note(SFX_TOGGLE); }
      if (stt != IS_OK) { bool q = list_find(&queue, a->id) >= 0; const char *ql = q ? "Queued" : "Add to queue"; float w = pill_w("Add to queue", false);
          if (pill(RM - w, 84, w, 32, ql, -1, q ? 1 : 0) && job_state != 1) {
              if (list_toggle(&queue, a->id)) build_view(); else say("The queue is full");
              sfx_note(SFX_TOGGLE); } } }
    char sz[24]; fmt_size(a->size, sz, sizeof sz);
    const char *lab[5] = { "By", "Version", "Download", "Category", "Updated" };
    const char *val[5] = { a->author[0] ? a->author : "not listed", a->version[0] ? a->version : "not listed", sz, a->category, a->date[0] ? a->date : "not listed" };
    fact_row(164, 5, lab, val);
    rrect(LM, 196, CWD, 2, 0, C_PALE);
    /* description */
    char lines[28][80]; int nl = wrap_lines(lines, 28, F_SEMI, 16, a->longd, CWD - 90); int vis = 5;
    int maxs = nl > vis ? nl - vis : 0; float mid = nl < vis ? (vis - nl) * 11 : 0; if (pressed & WPAD_BUTTON_DOWN) desc_scroll++; if (pressed & WPAD_BUTTON_UP) desc_scroll--;
    if (desc_scroll > maxs) desc_scroll = maxs; if (desc_scroll < 0) desc_scroll = 0;
    for (int i = 0; i < vis && desc_scroll + i < nl; i++) text(F_SEMI, 16, lines[desc_scroll + i], CX, 214 + mid + i * 22, C_NAVY, "mm");
    if (maxs > 0) {
        float bx = RM - 28;
        bool u = desc_scroll > 0, d = desc_scroll < maxs, hu = hit(bx, 198, 28, 24), hd = hit(bx, 282, 28, 24);
        rrect(bx, 198, 28, 24, 0, u ? (hu ? C_YELLOW : C_PALE) : C_WHITE); icon_c(I_BACK, bx + 14, 210, 14, u ? C_NAVY : C_EDGE, 90);
        rrect(bx, 282, 28, 24, 0, d ? (hd ? C_YELLOW : C_PALE) : C_WHITE); icon_c(I_BACK, bx + 14, 294, 14, d ? C_NAVY : C_EDGE, 270);
        if (click(bx, 198, 28, 24) && u) desc_scroll--; if (click(bx, 282, 28, 24) && d) desc_scroll++;
    }
    /* what it needs, as plain text; the memory warning is the only highlighted item */
    { float y = 326; char nd[120] = "";
      if (a->needs[0]) { snprintf(nd, sizeof nd, "Needs: %s", a->needs); char f[120]; fit(f, sizeof f, F_BOLD, 15, nd, CWD); text(F_BOLD, 15, f, CX, y, C_NAVY, "mm"); y += 24; }
      if (a->nand) { const char *w = "Can write to the Wii's internal memory"; float ww = tw(F_BOLD, 14, w) + 20; rrect(CX - ww / 2, y - 11, ww, 24, 0, C_YELLOW); text(F_BOLD, 14, w, CX, y + 1, C_NAVY, "mm"); } }
    /* buttons, centered as one group */
    { float y = 374; char lb[40], rec[24]; bool busy = job_state == 1;
      const char *pl = stt == IS_UPDATE ? (snprintf(lb, sizeof lb, "Update to %s", a->version), lb) : stt == IS_OK ? "Reinstall" : stt == IS_OTHER ? "Install over it" : "Install";
      const char *src = a->osc ? "Page" : "Source";
      bool removable = (stt == IS_OK || stt == IS_UPDATE) && inst_version(a->id, rec, sizeof rec);   /* only what Depanneur installed itself */
      float ow = can_open[sel] ? pill_w("Open", false) + 40 : 0, iw = pill_w(pl, false) + 24;
      float rw = removable ? pill_w("Remove", false) + 24 : 0, qw = a->source[0] ? pill_w(src, false) + 16 : 0;
      float x = floorf(CX - (iw + (ow ? ow + 10 : 0) + (rw ? rw + 10 : 0) + (qw ? qw + 10 : 0)) / 2);
      if (ow) {
          if (pill(x, y, ow, 40, "Open", -1, 1) && !busy) {
              char err[80] = "";
              if (launch_load(app_drive, a->folder, err, sizeof err)) { open_app = true; running = false; } else say(err);
              sfx_note(SFX_SELECT); return; }
          x += ow + 10;
      }
      if (pill(x, y, iw, 40, pl, -1, ow ? 0 : 1) && !busy) { job_start(J_INSTALL, sel, false); scr = S_BUSY; sfx_note(SFX_SELECT); return; }
      x += iw + 10;
      if (rw) { if (pill(x, y, rw, 40, "Remove", -1, 0)) { scr = S_CONFIRM; sfx_note(SFX_SELECT); return; } x += rw + 10; }
      if (qw && pill(x, y, qw, 40, src, -1, 0)) { qr_open = true; sfx_note(SFX_PAGE); } }
    { char h[100] = "A Select   B Back", f[24]; if (room_on != app_drive[0]) { room = drive_free(app_drive); room_on = app_drive[0]; }
      if (maxs > 0) snprintf(h, sizeof h, "A Select   B Back   Up Down Scroll");
      if (room >= 0) { fmt_size(room, f, sizeof f); size_t l = strlen(h); snprintf(h + l, sizeof h - l, "   %s free on %s", f, app_drive[0] == 'u' ? "USB" : "SD"); }
      hint(h); }
}

static void s_confirm(void)
{
    if (sel < 0 || sel >= napps) { scr = S_STORE; return; }
    const App *a = &apps[sel];

    screen_fill(C_WHITE);
    card(CX - 210, 110, 420, 240);
    text(F_LOGO, 24, "Remove this app?", CX, 146, C_NAVY, "mm");
    char f[96]; fit(f, sizeof f, F_BOLD, 16, a->name, 380); text(F_BOLD, 16, f, CX, 184, C_NAVY, "mm");
    char lines[5][80]; int n = wrap_lines(lines, 5, F_SEMI, 14, "Deletes the files Depanneur installed. Saves and settings made by the app are kept.", 370);
    for (int i = 0; i < n; i++) text(F_SEMI, 14, lines[i], CX, 218 + i * 21, C_NAVY, "mm");
    if (pill(CX - 190, 290, 180, 40, "Remove it", -1, 1)) {
        int r = inst_remove(a->id); room_on = 0; refresh_states(); build_view(); scr = S_APP;
        char m[80]; if (r >= 0) snprintf(m, sizeof m, "Removed %s", a->name); else snprintf(m, sizeof m, "Depanneur has no record of installing this"); say(m); sfx_note(SFX_BACK); return;
    }
    if (pill(CX + 10, 290, 180, 40, "Keep it", -1, 0) || (pressed & WPAD_BUTTON_B)) { scr = S_APP; sfx_note(SFX_BACK); }
    hint("A Select   B Keep it");
}

/* ------------------------------------------------------------------ busy and error */
static void s_busy(void)
{
    if (job_kind == J_GAMES || job_kind == J_MODLIST) {
        bool a = clickA; u32 p = pressed; clickA = false; pressed = 0;   /* the tabs wait until the list arrives */
        aisle = A_MODS; store_top();
        clickA = a; pressed = p;
        spinner(CX, 250, C_NAVY, C_WHITE);
        text(F_BOLD, 16, cancelled ? "Stopping..." : job_kind == J_GAMES ? "Finding games" : "Getting mods", CX, 306, C_NAVY, "mm");
        footer();
        if (!cancelled && (pill(CX - 55, 434, 110, 32, "Cancel", -1, 0) || (pressed & WPAD_BUTTON_B))) {
            if (m_want >= 0) { m_want = -1; scr = S_MGAMES; return; }
            cancelled = true; net_cancel = 1; }
        return;
    }
    bool files = job_kind == J_INSTALL || job_kind == J_UPDATEALL || job_kind == J_QUEUE || job_kind == J_SELF || job_kind == J_MODGET || job_kind == J_THEME || job_kind == J_WTHEME;
    float h = files ? 300 : 250, y = 212 - h / 2;
    card(CX - 220, y, 440, h);
    const char *title = job_kind == J_GAMES ? "Finding games" : job_kind == J_MODLIST ? "Getting mods" : job_kind == J_MODINFO ? "Opening the mod" :
                        job_kind == J_WTHEME ? "Making your theme" : job_kind == J_MODGET || job_kind == J_THEME ? "Installing" : job_kind == J_LIST ? "Loading the app list" : job_kind == J_INSTALL || job_kind == J_QUEUE ? "Installing" :
                        job_kind == J_SELF ? "Updating Depanneur" : "Updating your apps";
    text(F_LOGO, 24, title, CX, y + 38, C_NAVY, "mm");
    spinner(CX, y + 102, C_NAVY, C_WHITE);
    char m1[100] = "", m2[80] = ""; float frac = -1;
    if (cancelled) snprintf(m1, sizeof m1, "Stopping...");
    else if (job_kind >= J_GAMES && job_kind <= J_MODINFO) snprintf(m1, sizeof m1, "Asking GameBanana...");
    else if (job_kind == J_LIST) snprintf(m1, sizeof m1, job_phase == 0 ? "Connecting..." : "Getting the app list...");
    else {
        char nm[48]; snprintf(nm, sizeof nm, "%s", job_name);
        if (job_kind == J_UPDATEALL || job_kind == J_QUEUE) snprintf(m2, sizeof m2, "App %d of %d", job_i + 1 > upd_n ? upd_n : job_i + 1, upd_n);
        if (job_phase == 0) snprintf(m1, sizeof m1, "Connecting...");
        else if (job_phase == 1) { snprintf(m1, sizeof m1, "Downloading %s", nm); if (job_total > 0) frac = (float)(job_got / job_total); }
        else if (job_phase == 2) { snprintf(m1, sizeof m1, "Checking %s", nm); if (job_total > 0) frac = (float)(job_got / job_total); }
        else if (job_phase == 4) snprintf(m1, sizeof m1, "Building %s", nm);
        else { snprintf(m1, sizeof m1, "Unpacking %s", nm); if (job_tf > 0) frac = (float)job_df / job_tf; }
    }
    char f[100]; fit(f, sizeof f, F_BOLD, 16, m1, 400); text(F_BOLD, 16, f, CX, y + 156, C_NAVY, "mm");
    if (m2[0]) text(F_SEMI, 13, m2, CX, y + 178, C_GREY, "mm");
    if (frac >= 0) {
        if (frac > 1) frac = 1;
        rrect(CX - 160, y + 196, 320, 12, 0, C_PALE); rrect(CX - 160, y + 196, fmaxf(12, 320 * frac), 12, 0, C_YELLOW);
        char b[60];
        if (job_phase == 3) snprintf(b, sizeof b, "%d of %d files", job_df, job_tf); else snprintf(b, sizeof b, "%.1f of %.1f MB", job_got / 1048576.0, job_total / 1048576.0);
        text(F_SEMI, 12, b, CX, y + 222, C_GREY, "mm");
    } else if (job_phase == 1 && job_got > 0) { char b[40]; snprintf(b, sizeof b, "%.1f MB", job_got / 1048576.0); text(F_SEMI, 12, b, CX, y + 204, C_GREY, "mm"); }
    if (!cancelled && (pill(CX - 55, y + h - 58, 110, 32, "Cancel", -1, 0) || (pressed & WPAD_BUTTON_B))) {
        if (m_want >= 0) { m_want = -1; scr = m_want_kind == J_MODINFO ? S_MLIST : S_MGAMES; return; }
        cancelled = true; net_cancel = 1; }
    hint(job_kind == J_LIST ? "B Cancel" : "B Cancel   Keep your Wii on");
}
static void s_error(void)
{
    int ic = I_WARN; const char *t = "Something went wrong", *m = job_err[0] ? job_err : ""; int rc = err_code;
    switch (rc) {
    case -101: ic = I_WIFI; t = "No internet connection"; m = "Your Wii isn't connected to the internet. Check Wii Settings."; break;
    case -102: ic = I_CLOUD; t = "Couldn't reach the server"; m = "Check your connection and try again."; break;
    case -103: ic = I_HOUR; t = "That took too long"; m = "The server was slow to answer."; break;
    case -104: ic = I_SHIELD; t = "Secure connection failed"; m = "Check the date and time in Wii Settings."; break;
    case -105: ic = I_HOUR; t = "The server is busy"; m = "Wait a minute before trying again."; break;
    case -201: ic = I_CLOUD; t = "Not found"; m = "The file is no longer at that address."; break;
    case -202: ic = I_LOCK; t = "Access refused"; m = "You need an account to download this file."; break;
    case -401: ic = I_FOLDER; t = "Drive problem"; m = job_err[0] ? job_err : "The SD card or USB drive couldn't be read or written. Make sure it is plugged in and not locked."; break;
    case -403: ic = I_FOLDER; t = "Not enough space"; break;
    case -402: ic = I_FOLDER; t = "Too big for this drive"; m = "A drive formatted as FAT32 can't hold a file of 4 GB or more."; break;
    case -404: ic = I_DOWN; t = "Transfer stopped"; m = "The connection dropped before the download finished."; break;
    case -601: ic = I_WARN; t = "Out of memory"; m = "This is too big for the Wii."; break;
    case -701: ic = I_SHIELD; t = "Download didn't match"; break;
    case -702: ic = I_FOLDER; t = "Couldn't unpack it"; break;
    default: break;
    }
    card(CX - 240, 90, 480, 290);
    icon_c(ic, CX, 138, 44, C_NAVY, 0);
    text(F_LOGO, 24, t, CX, 190, C_NAVY, "mm");
    char lines[5][80]; int n = wrap_lines(lines, 5, F_SEMI, 14, m, 420);
    char why[2][80]; int k = rc == -104 && job_err[0] ? wrap_lines(why, 2, F_SEMI, 12, job_err, 440) : 0;   /* several failures share that screen */
    float top = 265 - (n * 21 + (k ? 8 + k * 17 : 0)) / 2.0f;
    for (int i = 0; i < n; i++) text(F_SEMI, 14, lines[i], CX, top + 10 + i * 21, C_NAVY, "mm");
    for (int i = 0; i < k; i++) text(F_SEMI, 12, why[i], CX, top + n * 21 + 16 + i * 17, C_GREY, "mm");
    float y = 326;
    if (err_retry >= 0) {
        if (pill(CX - 190, y, 180, 38, "Try again", -1, 1)) {
            if (err_retry == J_INSTALL && err_arg >= napps) { scr = S_STORE; return; }
            job_start(err_retry, err_arg, false); scr = S_BUSY; sfx_note(SFX_SELECT); return; }
        if (pill(CX + 10, y, 180, 38, "Back", -1, 0) || (pressed & WPAD_BUTTON_B)) { scr = err_back == S_STORE && napps == 0 ? S_STORE : err_back; sfx_note(SFX_BACK); }
    } else if (pill(CX - 90, y, 180, 38, "Back", -1, 0) || (pressed & WPAD_BUTTON_B)) { scr = err_back; sfx_note(SFX_BACK); }
    hint("A Select   B Back");
}
static void s_self(void)
{
    card(CX - 240, 110, 480, 240);
    icon_c(self_done ? I_OK : I_DOWN, CX, 160, 44, C_NAVY, 0);
    char t[60], m[100];
    if (self_done) { snprintf(t, sizeof t, "Updated to %s", newer.version); snprintf(m, sizeof m, "Exit, then open Depanneur again to use the new version."); }
    else { snprintf(t, sizeof t, "Version %s is out", newer.version); snprintf(m, sizeof m, "You have %s.", APP_VERSION); }
    text(F_LOGO, 24, t, CX, 214, C_NAVY, "mm");
    char lines[5][80]; int n = wrap_lines(lines, 5, F_SEMI, 14, m, 420);
    for (int i = 0; i < n; i++) text(F_SEMI, 14, lines[i], CX, 248 + i * 21, C_NAVY, "mm");
    if (self_done) {
        if (pill(CX - 90, 296, 180, 38, "Exit", -1, 1)) running = false;
        hint("A Select");
        return;
    }
    if (pill(CX - 190, 296, 180, 38, "Update", -1, 1)) { job_start(J_SELF, 0, false); scr = S_BUSY; sfx_note(SFX_SELECT); return; }
    if (pill(CX + 10, 296, 180, 38, "Not now", -1, 0) || (pressed & WPAD_BUTTON_B)) { sfx_note(SFX_BACK); if (napps) scr = S_STORE; else start_list(); return; }
    hint("A Select   B Not now");
}
static void s_nosd(void)
{
    card(CX - 240, 110, 480, 240);
    icon_c(I_FOLDER, CX, 193, 44, C_NAVY, 0);
    text(F_LOGO, 24, "No SD card or USB drive", CX, 247, C_NAVY, "mm");
    char lines[5][80]; int n = wrap_lines(lines, 5, F_SEMI, 14, "Insert an SD card or USB drive and restart Depanneur.", 420);
    for (int i = 0; i < n; i++) text(F_SEMI, 14, lines[i], CX, 281 + i * 21, C_NAVY, "mm");
    hint("HOME Exit");
}

/* ------------------------------------------------------------------ settings, screen fit, about */
static int fit_px = 0, fit_py = 0;
static void fit_leave(bool save)
{
    if (save) { set_padx = fit_px; set_pady = fit_py; settings_save(); }
    fit_apply(pad_x(), pad_y()); apply_view(); scr = S_SETTINGS; sfx_note(save ? SFX_TOGGLE : SFX_BACK);
}
static bool step_btn(float cx, float cy, bool plus)
{
    bool hv = hit(cx - 18, cy - 18, 36, 36); rrect(cx - 18, cy - 14, 36, 36, 0, C_SHADE); rrect(cx - 18, cy - 18, 36, 36, 0, hv ? C_YELLOW : C_WHITE);
    text(F_LOGO, 24, plus ? "+" : "-", cx, cy - 1, C_NAVY, "mm"); return click(cx - 18, cy - 18, 36, 36);
}
static void s_fit(void)
{
    bool ch = false;
    if (pressed & WPAD_BUTTON_RIGHT) { if (fit_px < 15) fit_px++; ch = true; }
    if (pressed & WPAD_BUTTON_LEFT) { if (fit_px > 0) fit_px--; ch = true; }
    if (pressed & WPAD_BUTTON_UP) { if (fit_py < 15) fit_py++; ch = true; }
    if (pressed & WPAD_BUTTON_DOWN) { if (fit_py > 0) fit_py--; ch = true; }
    if (pressed & WPAD_BUTTON_B) { fit_leave(false); return; }
    float l = -mx - OFX, r = W + mx - OFX, t = -my, b = 480 + my;       /* the white frame sits on the real edges of the picture */
    GRRLIB_Rectangle(X(l), t, r - l, 6, C_WHITE, true); GRRLIB_Rectangle(X(l), b - 6, r - l, 6, C_WHITE, true);
    GRRLIB_Rectangle(X(l), t, 6, b - t, C_WHITE, true); GRRLIB_Rectangle(X(r) - 6, t, 6, b - t, C_WHITE, true);
    text(F_LOGO, 26, "Adjust screen size", CX, 130, C_NAVY, "mm");
    text(F_SEMI, 15, "Adjust until the whole white frame is visible.", CX, 182, C_NAVY, "mm");
    char v[8];
    text(F_BOLD, 18, "Left and right", CX - 148, 250, C_NAVY, "lm"); snprintf(v, sizeof v, "%d%%", fit_px);
    if (step_btn(CX + 64, 250, false) && fit_px > 0) { fit_px--; ch = true; }
    text(F_LOGO, 22, v, CX + 112, 250, C_NAVY, "mm");
    if (step_btn(CX + 160, 250, true) && fit_px < 15) { fit_px++; ch = true; }
    text(F_BOLD, 18, "Top and bottom", CX - 148, 302, C_NAVY, "lm"); snprintf(v, sizeof v, "%d%%", fit_py);
    if (step_btn(CX + 64, 302, false) && fit_py > 0) { fit_py--; ch = true; }
    text(F_LOGO, 22, v, CX + 112, 302, C_NAVY, "mm");
    if (step_btn(CX + 160, 302, true) && fit_py < 15) { fit_py++; ch = true; }
    if (pill(CX - 168, 354, 160, 38, "Reset", -1, 0)) { fit_px = fit_py = 0; ch = true; }
    if (pill(CX + 8, 354, 160, 38, "Done", -1, 1)) { fit_leave(true); return; }
    if (ch) { fit_apply(fit_px, fit_py); apply_view(); sfx_note(SFX_PAGE); }
    hint("A Select   B Cancel");
}
static void clear_icon_cache(void)
{
    th_pause = true; while (th_busy) usleep(1000);
    DIR *d = opendir(P_ICONS); int n = 0;
    if (d) { struct dirent *e; while ((e = readdir(d))) { size_t l = strlen(e->d_name); if (l > 4 && !strcmp(e->d_name + l - 4, ".png")) { char p[200]; snprintf(p, sizeof p, "%s/%s", P_ICONS, e->d_name); if (remove(p) == 0) n++; } } closedir(d); }
    icons_reset(); build_view(); th_pause = false;
    char m[60]; snprintf(m, sizeof m, "Removed %d saved icons", n); say(m);
}
static void settings_row(float y, const char *label) { rrect(LM, y + 43, CWD, 2, 0, C_PALE); text(F_BOLD, 17, label, LM, y + 21, C_NAVY, "lm"); }
static bool row_btn(float y, const char *label, int style) { float bw = 96; return pill(RM - bw, y + 6, bw, 31, label, -1, style); }
static void s_settings(void)
{
    bool bk = false; topbar("Settings", &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = S_STORE; sfx_note(SFX_BACK); return; }
    float y = 92, step = 44;
    settings_row(y, "Sound effects");
    if (row_btn(y, set_clicks ? "On" : "Off", set_clicks ? 1 : 0)) { set_clicks = !set_clicks; sfx_enable(set_clicks); settings_save(); sfx_note(SFX_TOGGLE); }
    y += step; settings_row(y, "Music");
    if (row_btn(y, set_music ? "On" : "Off", set_music ? 1 : 0)) { set_music = !set_music; if (!set_music) music_stop(); settings_save(); sfx_note(SFX_TOGGLE); }
    y += step; settings_row(y, "Vibration");
    if (row_btn(y, set_rumble ? "On" : "Off", set_rumble ? 1 : 0)) { set_rumble = !set_rumble; settings_save(); sfx_note(SFX_TOGGLE); }
    y += step; settings_row(y, "Install apps to");
    if (row_btn(y, app_drive[0] == 'u' ? "USB" : "SD", 0) && job_state == 0) {
        if (!has_sd || !has_usb) look_for_drives();
        if (has_sd && has_usb) { set_app_drive(app_drive[0] == 'u' ? "sd:/" : "usb:/"); refresh_states(); build_view(); sfx_note(SFX_TOGGLE); }
        else { say(has_sd ? "No USB drive found" : "No SD card found"); sfx_note(SFX_BACK); }
    }
    y += step; settings_row(y, "Screen size");
    if (row_btn(y, "Adjust", 0)) { fit_px = pad_x(); fit_py = pad_y(); scr = S_FIT; sfx_note(SFX_PAGE); }
    y += step; settings_row(y, "Saved icons");
    if (row_btn(y, "Clear", 0)) clear_icon_cache();
    y += step; settings_row(y, "About and credits");
    if (row_btn(y, "Open", 0)) { scr = S_ABOUT; sfx_note(SFX_PAGE); }
    hint("A Select   B Back");
}
static const char *ABOUT_P[] = {
    "Depanneur installs Wii homebrew from its own app list and Open Shop Channel (oscwii.org), and Riivolution mods from GameBanana (gamebanana.com).",
    "Downloads and ratings are counted with a random number made for your Wii, not your name.",
    "The music, Kokuhaku, and the loading sounds are by giggles.",
    "Fonts: Oxanium and Nunito. Icons: Phosphor Icons. Button pictures: Xelu. Hand cursor: drmr, Wii Homebrew Cursors. Typing sounds: Keyboard Soundpack #1 by unicaegames.",
    "Code: libogc and libfat, GRRLIB, FreeType, libpng, libjpeg-turbo, zlib, Tremor and libogg, jansson, libarchive, liblzma, Mbed TLS, QR Code generator by Project Nayuki.",
    "Version " APP_VERSION "." };
static void s_about(void)
{
    bool bk = false; topbar("About", &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = S_STORE; sfx_note(SFX_BACK); return; }
    char lines[6][80]; float y = 0; const int np = (int)(sizeof ABOUT_P / sizeof ABOUT_P[0]);
    for (int i = 0; i < np; i++) y += 20 * wrap_lines(lines, 6, F_SEMI, 14, ABOUT_P[i], CWD - 44) + 10;
    y = 74 + (360 - (y - 10)) / 2 + 10;              /* middle of the room between the title and the button hints */
    for (int i = 0; i < np; i++) {
        int n = wrap_lines(lines, 6, F_SEMI, 14, ABOUT_P[i], CWD - 44);
        for (int k = 0; k < n; k++) { text(F_SEMI, 14, lines[k], CX, y, C_NAVY, "mm"); y += 20; }
        y += 10;
    }
    hint("B Back");
}

#include "mods_ui.h"
#include "themes_ui.h"

/* ------------------------------------------------------------------ HOME menu, keyboard keys, main loop */
static void overlay(void)
{
    screen_fill(RGBA(5, 22, 48, 170));
    if (exit_confirm) {
        card(CX - 190, 150, 380, 180);
        text(F_LOGO, 24, "Exit to the Wii Menu?", CX, 190, C_NAVY, "mm");
        if (pill(CX - 150, 250, 140, 42, "Yes", -1, 1)) running = false;
        if (pill(CX + 10, 250, 140, 42, "No", -1, 0)) exit_confirm = false;
        return;
    }
    card(CX - 190, 130, 380, 200);
    text(F_LOGO, 24, "HOME Menu", CX, 166, C_NAVY, "mm");
    if (pill(CX - 150, 210, 300, 42, "Back to Depanneur", -1, 1)) menu_open = false;
    if (pill(CX - 150, 266, 300, 42, "Exit to Wii Menu", -1, 0)) exit_confirm = true;
}
static int arrow_t[4];
static void kbd_nav(int dir)                          /* 0 up, 1 down, 2 left, 3 right: jump the pointer to the nearest widget that way */
{
    int cur = reg_cur ^ 1, n = reg_n[cur], base = menu_open ? reg_base[cur] : 0;
    float ox = px, oy = py, area = 1e9f;
    for (int i = base; i < n; i++) { Rect *r = &reg[cur][i]; if (px >= r->x && px < r->x + r->w && py >= r->y && py < r->y + r->h && r->w * r->h < area) { area = r->w * r->h; ox = r->x + r->w / 2; oy = r->y + r->h / 2; } }
    int bi = -1; float bs = 1e9f;
    for (int i = base; i < n; i++) {
        Rect *r = &reg[cur][i]; float cx = r->x + r->w / 2, cy = r->y + r->h / 2;
        if (ox >= r->x && ox < r->x + r->w && oy >= r->y && oy < r->y + r->h) continue;
        float along = dir == 0 ? oy - cy : dir == 1 ? cy - oy : dir == 2 ? ox - cx : cx - ox;
        float across = dir < 2 ? fmaxf(0, fmaxf(r->x - ox, ox - (r->x + r->w))) : fmaxf(0, fmaxf(r->y - oy, oy - (r->y + r->h)));
        if (along < 2) continue;
        float sc = along + 2.5f * across; if (sc < bs) { bs = sc; bi = i; }
    }
    if (bi < 0) return;
    Rect *r = &reg[cur][bi]; px = r->x + r->w / 2; py = r->y + r->h / 2; pvalid = true;
    kbd_nav_on = true; nav_ir_x = last_ir_ok ? last_ir_x : -9999; nav_ir_y = last_ir_ok ? last_ir_y : -9999;
    sfx_note(SFX_SELECT);
}
static void kbd_apply(void)                           /* keys that act like Wii Remote buttons */
{
    if (kbd_new) { kbd_new = false; say("Keyboard connected"); }
    bool dpad_screen = ((scr == S_APP && !qr_open) || (scr == S_MOD && !m_qr)) && !menu_open;      /* up and down scroll the description */
    if (dpad_screen) { pressed |= kbd_press; held |= kbd_hold; }
    else for (int i = 0; i < 4; i++) {
        if (kbd_hold & ARROW_BTN[i]) { arrow_t[i]++; if ((kbd_press & ARROW_BTN[i]) || (arrow_t[i] > 18 && (arrow_t[i] - 18) % 5 == 0)) kbd_nav(i); }
        else arrow_t[i] = 0;
    }
    for (int i = 0; i < kq_n; i++) {
        u16 c = kq[i];
        if (c == KS_Escape) pressed |= WPAD_BUTTON_B;
        else if (c == KS_Home) pressed |= WPAD_BUTTON_HOME;
        else if (scr == S_KEYB) continue;
        else if (c == KS_BackSpace) pressed |= WPAD_BUTTON_B;
        else if (c == KS_Return || c == KS_KP_Enter) { pressed |= WPAD_BUTTON_A; clickA = true; }
        else if (c == KS_Prior) pressed |= WPAD_BUTTON_MINUS;
        else if (c == KS_Next) pressed |= WPAD_BUTTON_PLUS;
        else if (c == '/' && !menu_open && scr == S_STORE) { kb_open(S_STORE); sfx_note(SFX_PAGE); kq_n = 0; return; }
    }
}

/* ------------------------------------------------------------------ title screen */
static float ramp(int from, int len) { float t = (app_t - from) / (float)len; return t < 0 ? 0 : t > 1 ? 1 : t; }
static float ease_out_back(float t) { const float c1 = 1.9f, c3 = c1 + 1; float u = t - 1; return 1 + c3 * u * u * u + c1 * u * u; }
#define FA(c, a) (((c) & 0xFFFFFF00u) | (u32)(a))
#define TITLE_KEYS (WPAD_BUTTON_A | WPAD_BUTTON_B | WPAD_BUTTON_1 | WPAD_BUTTON_2 | WPAD_BUTTON_PLUS)

/* The name pops out with a small overshoot once the start-up fade is nearly over. */
static void title_name(float top)
{
    float sc = ease_out_back(ramp(title_t0 + 26, 26));
    if (!T_title || sc <= 0.02f) return;
    float w = T_title->w, h = T_title->h;
    GRRLIB_DrawImg(floorf(X(CX - w * sc / 2)), floorf(top + h / 2 - h * sc / 2), T_title, 0, sc, sc, 0xFFFFFFFF);
}
static bool have_sd;

static void s_title(void)
{
    int al = (int)(255 * ramp(title_t0 + 52, 16));
    band(-my - 4, 480 + 2 * my + 8, C_BLUE);
    title_name(130);
    text(F_BOLD, 18, "Homebrew apps for your Wii!", CX, 250, FA(C_NAVY, al), "mm");
    if (app_t < title_t0 + 52) return;
    if (pill(CX - 80, 310, 160, 44, "Press A", -1, 1) || (pressed & TITLE_KEYS)) {
        sfx_note(SFX_PAGE);
        if (!have_sd) scr = S_NOSD;
        else if (have_newer) scr = S_SELF;
        else if (napps) scr = S_STORE;
        else if (boot_rc) show_error(boot_rc, J_LIST, 0, S_STORE);
        else start_list();
    }
}
static void s_boot(void)
{
    band(-my - 4, 480 + 2 * my + 8, C_BLUE);
    spinner(CX, 182, C_NAVY, C_WHITE);
    text(F_BOLD, 18, job_kind == J_CHECK ? "Checking for updates" : "Checking for new apps", CX, 242, C_WHITE, "mm");
    if (!cancelled && (pill(CX - 55, 292, 110, 32, "Skip", -1, 0) || (pressed & WPAD_BUTTON_B))) { cancelled = true; net_cancel = 1; }
}

int main(int argc, char **argv)
{
    GRRLIB_Init(); GRRLIB_SetBlend(GRRLIB_BLEND_ALPHA);
    bool sd = store_init(argc > 0 && argv ? argv[0] : NULL);
    sfx_init(); sfx_enable(set_clicks);
    kbd_on = KEYBOARD_Init(NULL) == 0;
    WPAD_Init(); SYS_SetPowerCallback(on_power); SYS_SetResetCallback(on_reset); WPAD_SetPowerButtonCallback(on_wpad_power);
    WPAD_SetDataFormat(WPAD_CHAN_ALL, WPAD_FMT_BTNS_ACC_IR); WPAD_SetVRes(WPAD_CHAN_ALL, 640, 480);
    pads_init();
    if (CONF_GetAspectRatio() == CONF_ASPECT_16_9) { W = 854; LM = 43; RM = 811; CX = 427; }
    fit_apply(pad_x(), pad_y()); apply_view();
    FT_Init_FreeType(&ft);
    FT_New_Memory_Face(ft, Oxanium_ExtraBold_ttf, Oxanium_ExtraBold_ttf_size, 0, &faces[F_LOGO]);
    FT_New_Memory_Face(ft, Nunito_Bold_ttf, Nunito_Bold_ttf_size, 0, &faces[F_BOLD]);
    FT_New_Memory_Face(ft, Nunito_SemiBold_ttf, Nunito_SemiBold_ttf_size, 0, &faces[F_SEMI]);
    T_title = ld(title_logo_png);
    if (sd) favs_load();
    T_cursor = ld(cursor_png); if (T_cursor) GRRLIB_SetHandle(T_cursor, 24, 30);   /* turn about the fingertip */
    IC[I_SEARCH] = ld(ph_magnifying_glass_png); IC[I_BACK] = ld(ph_arrow_left_png); IC[I_REFRESH] = ld(ph_arrow_clockwise_png); IC[I_DOWN] = ld(ph_download_simple_png);
    IC[I_OK] = ld(ph_check_circle_png); IC[I_TRASH] = ld(ph_trash_png); IC[I_GEAR] = ld(ph_gear_png); IC[I_INFO] = ld(ph_info_png); IC[I_WARN] = ld(ph_warning_circle_png);
    IC[I_WIFI] = ld(ph_wifi_slash_png); IC[I_CLOUD] = ld(ph_cloud_slash_png); IC[I_HOUR] = ld(ph_hourglass_png); IC[I_SHIELD] = ld(ph_shield_warning_png);
    IC[I_BKSP] = ld(ph_backspace_png); IC[I_SHIFT] = ld(ph_arrow_fat_up_png); IC[I_X] = ld(ph_x_circle_png); IC[I_HOUSE] = ld(ph_house_png);
    IC[I_FOLDER] = ld(ph_folder_open_png); IC[I_GAME] = ld(ph_game_controller_png); IC[I_WRENCH] = ld(ph_wrench_png); IC[I_DESKTOP] = ld(ph_desktop_png);
    IC[I_FILM] = ld(ph_film_strip_png); IC[I_ROCKET] = ld(ph_rocket_png); IC[I_ALL] = ld(ph_squares_four_png); IC[I_STAR] = ld(ph_star_png); IC[I_DISC] = ld(ph_disc_png); IC[I_LOCK] = ld(ph_lock_png);
    WGL[G_A] = ld(wii_a_l_png); WGL[G_B] = ld(wii_b_l_png); WGL[G_PLUS] = ld(wii_plus_l_png); WGL[G_MINUS] = ld(wii_minus_l_png); WGL[G_HOME] = ld(wii_home_l_png); WGL[G_DPAD] = ld(wii_dpad_l_png);
    WGL[G_UP] = ld(wii_up_l_png); WGL[G_DOWN] = ld(wii_down_l_png); WGL[G_LEFT] = ld(wii_left_l_png); WGL[G_RIGHT] = ld(wii_right_l_png);
    have_sd = sd;
    if (sd) boot_start();
    while (running) {
        read_input(); kbd_apply();
        if (ntc > MAXT - 40) tcache_purge();
        if (pressed & WPAD_BUTTON_HOME) { if (menu_open && !exit_confirm) menu_open = false; else { menu_open = true; exit_confirm = false; } }
        screen_fill(C_WHITE);
        bool modal = menu_open; bool saveA = clickA; u32 saveP = pressed;
        if (modal) { clickA = false; pressed = 0; }
        if (job_state == 2) job_finish();
        if (m_want >= 0 && job_state == 0) { int k = m_want; m_want = -1; job_start(k, 0, false); scr = S_BUSY; }
        if (list_pending && scr == S_STORE && job_state == 0) apply_list();
        switch (scr) {
        case S_TITLE: s_title(); break; case S_BOOT: s_boot(); break; case S_STORE: s_store(); break; case S_APP: s_app(); break; case S_BUSY: s_busy(); break; case S_KEYB: s_keyb(); break;
        case S_SETTINGS: s_settings(); break; case S_ABOUT: s_about(); break; case S_FIT: s_fit(); break; case S_ERROR: s_error(); break;
        case S_CONFIRM: s_confirm(); break; case S_NOSD: s_nosd(); break; case S_SELF: s_self(); break;
        case S_MGAMES: s_mgames(); break; case S_MLIST: s_mlist(); break; case S_MOD: s_mod(); break; case S_MINST: s_minst(); break; case S_MCONFIRM: s_mconfirm(); break;
        case S_THEMES: s_themes(); break; case S_THEME: s_theme(); break; case S_TWARN: s_twarn(); break;
        }
        if (modal) { reg_base[reg_cur] = reg_n[reg_cur]; clickA = saveA; pressed = saveP & ~WPAD_BUTTON_HOME; overlay(); if (pressed & WPAD_BUTTON_B) { if (exit_confirm) exit_confirm = false; else menu_open = false; } }
        sfx_waiting(job_state != 0 && job_kind != J_RATE);       /* the loading sound follows the running job; sending a rating is quiet */
        sfx_downloading(job_state == 1 && (job_kind == J_INSTALL || job_kind == J_UPDATEALL || job_kind == J_QUEUE || job_kind == J_SELF || job_kind == J_MODGET || job_kind == J_THEME || job_kind == J_WTHEME));
        if (sfx_kind >= 0 && set_clicks) sfx_play(sfx_kind);
        sfx_kind = -1; sfx_explicit = false;
        if (scr != last_scr) { if (last_scr >= 0) fade_t = 7; last_scr = scr; }
        if (fade_t > 0) { fade_t--; screen_fill((C_WHITE & 0xFFFFFF00) | (u32)(fade_t * fade_t * 255 / 49)); }
        if (toast_t > 0) {
            toast_t--; float w = tw(F_BOLD, 14, toast) + 36, in = toast_t > 140 ? (toast_t - 140) * 4.0f : toast_t < 8 ? (8 - toast_t) * 5.0f : 0;
            rrect(CX - w / 2, 384 + in, w, 32, 0, C_NAVY); text(F_BOLD, 14, toast, CX, 400 + in, C_WHITE, "mm");
        }
        /* a short buzz when the pointer reaches a new button */
        if (hover_key && hover_key != last_hover && set_rumble && last_ir_ok && !kbd_nav_on && !pad_has_pointer) rumble_t = 4;
        last_hover = hover_key;
        for (int c = 0; c < WPAD_MAX_WIIMOTES; c++) WPAD_Rumble(c, rumble_t > 0);
        if (rumble_t > 0) rumble_t--;
        if (app_t < 30) screen_fill(RGBA(0, 0, 0, 255 - app_t * 255 / 30));
        app_t++;
        if (set_music && app_t > 30 && !booting && scr != S_BUSY) music_start();   /* from the title screen on, it plays until the app closes */
        if (T_cursor && !kbd_nav_on) {      /* the hand: the fingertip is the hot spot and the hand turns around it */
            float th = pang * 3.14159265f / 180.0f, cs = cosf(th), sn = sinf(th);
            float tx = floorf(X(px)), ty = floorf(py);
            float cx = tx + 9 * cs - 26 * sn, cy = ty + 9 * sn + 26 * cs;
            GRRLIB_DrawImg(cx - 21, cy - 27, T_cursor, pang, 1, 1, RGBA(0, 30, 60, 80));
            GRRLIB_DrawImg(cx - 24, cy - 30, T_cursor, pang, 1, 1, RGBA(255, 255, 255, 255));
        }
        GRRLIB_Render();
    }
    for (int c = 0; c < WPAD_MAX_WIIMOTES; c++) WPAD_Rumble(c, 0);
    music_stop(); audio_shutdown();
    for (int i = 0; i < 300 && net_up && th_run && stats_pending(); i++) usleep(10000);     /* give an install report a moment to go out */
    net_cancel = 1; th_run = false;
    for (int i = 0; i < 300 && (th_busy || job_state == 1); i++) usleep(10000);     /* up to 3 seconds for background work to stop */
    WPAD_Shutdown();        /* no more remote input may arrive while memory is being freed */
    /* KEYBOARD_Deinit is not called: it waits for the keyboard thread, which sits in a blocking USB read until a key is pressed. */
    GRRLIB_Exit();
    if (open_app) { if (net_up) net_deinit(); launch_run(); }
    SYS_ResetSystem(exit_kind ? SYS_POWEROFF : SYS_RETURNTOMENU, 0, 0);
    return 0;
}
