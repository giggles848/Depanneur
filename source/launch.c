#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>
#include <gccore.h>
#include <fat.h>
#include <ogc/usbstorage.h>
#include <ogc/machine/processor.h>
#include "launch.h"

/* Fixed places in the second memory area, well away from where programs load. */
#define DOL_AT     ((u8 *)0x90100000)
#define BOOTER_AT  ((u8 *)0x92F00000)
#define ARGS_AT    ((char *)0x92F10000)
#define ARGV_AT    ((struct __argv *)0x92F11000)
#define DOL_MAX    (20 * 1024 * 1024)

extern const u8 booter_start[], booter_end[];

static u8 *dol; static size_t dol_size;
static char args[1024]; static size_t args_len;

bool launch_has(const char *drive, const char *folder)
{
    char p[200]; struct stat st;
    snprintf(p, sizeof p, "%sapps/%s/boot.dol", drive, folder);
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

bool launch_load(const char *drive, const char *folder, char *err, size_t errlen)
{
    char path[200]; snprintf(path, sizeof path, "%sapps/%s/boot.dol", drive, folder);
    free(dol); dol = NULL;
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "This app has no boot.dol"); return false; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 0 && n <= DOL_MAX) dol = memalign(32, (size_t)n);
    bool ok = dol && fread(dol, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    if (!ok || !dol_ok(dol, (size_t)n)) { free(dol); dol = NULL; snprintf(err, errlen, "Open this one from the Homebrew Channel"); return false; }
    dol_size = (size_t)n;

    static char meta[8192]; meta[0] = 0;
    char mp[200]; snprintf(mp, sizeof mp, "%sapps/%s/meta.xml", drive, folder);
    if ((f = fopen(mp, "rb"))) { size_t got = fread(meta, 1, sizeof meta - 1, f); meta[got] = 0; fclose(f); }
    args_len = launch_args(path, meta, args, sizeof args);
    return args_len > 0;
}

void launch_run(void)
{
    if (!dol) return;
    VIDEO_SetBlack(TRUE); VIDEO_Flush(); VIDEO_WaitVSync();
    fatUnmount("sd:"); fatUnmount("usb:");
    __io_usbstorage.shutdown();
    /* a fresh IOS closes anything Depanneur still has open, such as a USB keyboard or a connection */
    IOS_ReloadIOS(IOS_GetVersion());
    SYS_ResetSystem(SYS_SHUTDOWN, 0, 0);
    u32 level; _CPU_ISR_Disable(level); (void)level;

    /* nothing below may use the heap: these copies can write over it */
    memmove(DOL_AT, dol, dol_size);
    memcpy(ARGS_AT, args, args_len);
    memset(ARGV_AT, 0, sizeof *ARGV_AT);
    ARGV_AT->argvMagic = ARGV_MAGIC;
    ARGV_AT->commandLine = ARGS_AT;
    ARGV_AT->length = (int)args_len;
    size_t blen = (size_t)(booter_end - booter_start);
    memcpy(BOOTER_AT, booter_start, blen);
    DCFlushRange(DOL_AT, dol_size);
    DCFlushRange(ARGS_AT, args_len);
    DCFlushRange(ARGV_AT, sizeof *ARGV_AT);
    DCFlushRange(BOOTER_AT, blen);
    ICInvalidateRange(BOOTER_AT, blen);
    ((void (*)(const u8 *, const struct __argv *))BOOTER_AT)(DOL_AT, ARGV_AT);
    for (;;) {}
}
