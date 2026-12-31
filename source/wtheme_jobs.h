/* Making a Wii Menu theme on the Wii: download the theme's pack, then build the .csm from it and this Wii's own
   menu file (see themebuild.h). Only the themes listed here have a pack. */
#include "themebuild.h"
#define TH_PACK_URL "https://raw.githubusercontent.com/giggles848/Depanneur/main/repo/themes/%c/%s.dtp"
static const struct { const char *file; char letter; u32 size; } TH_PACKS[] = { { "dark_wii_blue", 'U', 1232395 } };
/* Name of the Wii Menu 4.3 file on each region's Wii, in the order USA, Europe, Japan, Korea. */
static const char *const TH_MENU[4] = { "00000097-v513.app", "0000009a-v514.app", "00000094-v512.app", "0000009d-v518.app" };
static char th_menu[64];                                     /* where the menu file is, "" if it isn't on a drive */

/* A theme made for another menu version or region can stop a Wii from starting, so the Download button is only
   offered when the Wii itself has the exact menu the theme was made from. This also rules out the Wii U's Wii mode
   and the Wii mini, which report other version numbers. */
static int th_console_ok(int reg)
{
#ifndef HOST_TEST
    static const u16 VER[4] = { 513, 514, 512, 518 };
    static u8 view[4096] ATTRIBUTE_ALIGN(32); u32 size = 0;
    if (ES_GetTMDViewSize(0x0000000100000002ULL, &size) < 0 || !size || size > sizeof view) return 0;
    if (ES_GetTMDView(0x0000000100000002ULL, (tmd_view *)view, size) < 0) return 0;
    return ((tmd_view *)view)->title_version == VER[reg];
#else
    (void)reg; return 1;
#endif
}
static int th_pack_of(int i, int reg)
{
    for (unsigned k = 0; k < sizeof TH_PACKS / sizeof TH_PACKS[0]; k++)
        if (TH_PACKS[k].letter == "UEJK"[reg] && !strcmp(TH_PACKS[k].file, WII_THEMES[i].file)) return (int)k;
    return -1;
}
/* The menu file: where csm-installer saves it (themes/original_backup), or the themes or top folder, on the SD card
   or the app drive. Every stock Wii of one region has the same file; theme_build checks it is the right one. */
static void th_find_menu(int reg)
{
    const char *drives[2] = { mod_drive(), app_drive };
    th_menu[0] = 0;
    for (int k = 0; k < 2 && !th_menu[0]; k++)
        for (int f = 0; f < 3 && !th_menu[0]; f++) {
            static const char *const DIRS[3] = { "themes/original_backup/", "themes/", "" };
            char p[64]; snprintf(p, sizeof p, "%.8s%s%s", drives[k], DIRS[f], TH_MENU[reg]);
            FILE *h = fopen(p, "rb"); if (h) { fclose(h); snprintf(th_menu, sizeof th_menu, "%s", p); }
        }
}
static u8 *th_read(const char *path, size_t max, size_t *len)
{
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    u8 *b = n > 0 && (size_t)n <= max ? malloc(n) : NULL;
    if (b && fread(b, 1, n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f); if (b) *len = n;
    return b;
}
static int wtheme_job(int i, int reg)
{
    char url[160], dir[24], path[96], part[104];
    u8 *pack = NULL, *menu = NULL, *csm = NULL; size_t plen = 0, mlen = 0, clen = 0; int rc;
    snprintf(url, sizeof url, TH_PACK_URL, "UEJK"[reg], WII_THEMES[i].file);
    job_phase = 1; job_got = 0; job_total = -1;
    rc = http_get(url, 6 * 1024 * 1024, &pack, &plen, dl_prog, job_err, sizeof job_err);
    if (rc) goto done;
    job_phase = 4; job_got = 0; job_total = -1;
    menu = th_read(th_menu, 16 * 1024 * 1024, &mlen);
    if (!menu) { snprintf(job_err, sizeof job_err, "Can't read the menu file"); rc = -401; goto done; }
    csm = theme_build(menu, mlen, pack, plen, &clen, job_err, sizeof job_err);
    free(menu); menu = NULL;
    if (!csm) { rc = -703; goto done; }
    if (net_cancel) { snprintf(job_err, sizeof job_err, "Stopped"); rc = -404; goto done; }
    snprintf(dir, sizeof dir, "%sthemes", mod_drive()); mkdir(dir, 0777);
    snprintf(path, sizeof path, "%s/%s_4.3_%c_%.4s_nospin.csm", dir, WII_THEMES[i].file, "UEJK"[reg], strrchr(TH_MENU[reg], '-') + 1);
    snprintf(part, sizeof part, "%s.part", path);
    {
        char want[65], got[65]; sha256_mem(csm, clen, want);
        FILE *f = fopen(part, "wb");
        int ok = f && fwrite(csm, 1, clen, f) == clen;
        if (f && fclose(f)) ok = 0;
        /* read it back, so a card that stored it wrong can't leave a damaged theme behind */
        if (ok) ok = !sha256_file(part, got, &net_cancel, sha_prog) && !strcmp(want, got);
        if (ok) { remove(path); ok = !rename(part, path); }
        if (!ok) { remove(part); snprintf(job_err, sizeof job_err, "Couldn't write the theme. Check the free space on the card."); rc = -401; }
    }
done:
    free(pack); free(menu); free(csm);
    return rc;
}
