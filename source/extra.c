#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "extra.h"

#define NSMBW "New Super Mario Bros. Wii"
#define NEWER "https://newerteam.com/wii/"
#define BOTH "Play it with Riivolution or RiftWii."

const Extra EXTRAS[] = {
    { "Newer Super Mario Bros. Wii", "Newer Team", NSMBW, NEWER "img/newerLogo.png", NEWER "index.html", "id='introBlurb'", "<b>", "</section>", 0,
      "eugETbRb", "1ehlOokX_lLtIwjlzJQgsklGKMlVcWQhfHtCNjZkgOw", BOTH, 1389000000 },
    { "Newer: Falling Leaf", "Newer Team", NSMBW, NEWER "img/sp_leaf.png", NEWER "specials.html", "id='fallingLeaf'", "<p", "</p>", 0,
      "a2ZXTRgA", "aWQ2JkrUpXiUfpx-gTpjw0WjI5EajitnqkQR8aW6x28", BOTH, 1417564800 },
    { "Newer: Summer Sun", "Newer Team", NSMBW, NEWER "img/sp_summer.png", NEWER "specials.html", "id='summerSun'", "<p", "</p>", 0,
      "S2gxSQJK", "EnzSuFO3d0LtjN9gEv6jzykwGB-yRvDha3w_iWk6mNk", BOTH, 1341446400 },
    { "Newer: Holiday Special", "Newer Team", NSMBW, NEWER "img/sp_holiday.png", NEWER "specials.html", "id='holiday'", "<p", "</p>", 0,
      "T2IGCTDb", "1fW9TSvsBqEuJq5Qjvh-4roAaWZ0Scx5HwPZe_mWqkU", BOTH, 1324771200 },
    { "Another Super Mario Bros. Wii", "Skawo", NSMBW, NEWER "img/sp_another.png", NEWER "specials.html", "id='another'", "<p", "</p>", 0,
      "vnZVFSoB", "d82zukoZ7zgiYICJZKFoNM4te6t6yOxOXn17xTg4qrs", BOTH, 1291161600 },
    { "CTGP Revolution", "Chadsoft", "Mario Kart Wii", "https://chadsoft.co.uk/img/banner-text.png",
      "https://chadsoft.co.uk/", "<div class=\"p\">", "<h1>", "</p>", 1,
      "dWRxWDZB", "bHf5hdk6ZI6eeatdUzCvpipK_aSKws-AJBwRnG-yDL0", "Start it from the Homebrew Channel.", 1300000000 },
};
const int EXTRAS_N = sizeof EXTRAS / sizeof EXTRAS[0];

const Extra *extra_of(const GbMod *m)
{
    int i = m->id - EXTRA_ID;
    return i >= 0 && i < EXTRAS_N ? &EXTRAS[i] : NULL;
}

int extra_list(GbMod *list, int max)
{
    int n = 0;
    for (; n < EXTRAS_N && n < max; n++) {
        GbMod *d = &list[n]; const Extra *e = &EXTRAS[n];
        memset(d, 0, sizeof *d);
        d->id = EXTRA_ID + n; d->added = e->added;
        d->views = d->likes = 1 << 30;                 /* listed first when sorting by popularity or rating */
        snprintf(d->name, sizeof d->name, "%s", e->name);
        snprintf(d->author, sizeof d->author, "%s", e->author);
        snprintf(d->game, sizeof d->game, "%s", e->game);
        snprintf(d->thumb, sizeof d->thumb, "%s", e->picture);
    }
    return n;
}

/* The first number with a dot in the file name, such as 1.30 in Newer_W_1.30.zip. */
void extra_version(const char *s, char *out, size_t n)
{
    out[0] = 0;
    for (; *s; s++) {
        if (!isdigit((unsigned char)*s)) continue;
        size_t k = 0; bool dot = false;
        while (isdigit((unsigned char)s[k]) || (s[k] == '.' && isdigit((unsigned char)s[k + 1]))) { dot |= s[k] == '.'; k++; }
        if (dot && k < n) { memcpy(out, s, k); out[k] = 0; return; }
        s += k - 1;
    }
}
