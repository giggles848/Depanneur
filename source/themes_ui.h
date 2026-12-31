/* The Themes tab: Homebrew Channel themes to download, and behind the Wii button the Wii Menu themes by region. */
static int th_wii, th_reg = -1, th_page, th_sel;           /* th_wii: the Wii tab is picked */
static char th_path[N_WII][96];                             /* where each Wii Menu theme of this region is, "" if not on a drive */
static const char *const TH_REGION[4] = { "USA", "Europe", "Japan", "Korea" };
static const char TH_LETTER[4] = { 'U', 'E', 'J', 'K' };

/* Looks in the themes folder of the SD card and of the app drive for this region's .csm files. */
static void themes_scan(void)
{
    memset(th_path, 0, sizeof th_path);
    char dirs[2][24];          /* "sd:/themes" or "usb:/themes" */ snprintf(dirs[0], sizeof dirs[0], "%sthemes", mod_drive()); snprintf(dirs[1], sizeof dirs[1], "%sthemes", app_drive);
    for (int k = 0; k < 2; k++) {
        if (k && !strcmp(dirs[0], dirs[1])) break;
        DIR *d = opendir(dirs[k]); if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d))) {
            size_t n = strlen(e->d_name);
            if (n < 5 || n > 60 || strcasecmp(e->d_name + n - 4, ".csm")) continue;
            for (int i = 0; i < N_WII; i++) {
                char pre[40], tag[8]; snprintf(pre, sizeof pre, "%s_4.3_", WII_THEMES[i].file); snprintf(tag, sizeof tag, "_%c_", TH_LETTER[th_reg]);
                if (!th_path[i][0] && !strncasecmp(e->d_name, pre, strlen(pre)) && strcasestr(e->d_name, tag)) snprintf(th_path[i], sizeof th_path[0], "%.20s/%.60s", dirs[k], e->d_name);
            }
        }
        closedir(d);
    }
}
static void themes_rescan(void) { if (th_reg >= 0) themes_scan(); }
static void th_tab_picked(void) { th_wii = 0; th_page = 0; }     /* the tab always opens on HBC */
static void themes_region(void)         /* starts on the region of this Wii */
{
    if (th_reg >= 0) return;
    th_reg = 0;
#ifndef HOST_TEST
    int r = CONF_GetRegion();
    th_reg = r == CONF_REGION_EU ? 1 : r == CONF_REGION_JP ? 2 : r == CONF_REGION_KR ? 3 : 0;
#endif
}

static void themes_open_wii(void) { th_wii = 1; th_page = 0; m_peek = 0; themes_scan(); scr = S_THEMES; }

/* Pictures are built into the app and opened the first time they are shown. */
static Img th_hbc_pic[N_HBC], th_wii_pic[N_WII], th_big; static int th_big_of = -1;
static const Img *th_pic(Img *slot, const u8 *data, const unsigned int *size, int maxdim)
{
    char e[60];
    if (!slot->tex && data) img_load(data, *size, maxdim, slot, e, sizeof e);
    return slot->tex ? slot : NULL;
}
static const Img *th_big_pic(int i)
{
    if (th_big_of != i) { if (th_big.tex) img_free(&th_big); th_big_of = i; }
    return th_pic(&th_big, WII_THEMES[i].big, WII_THEMES[i].big_size, 320);
}
static void th_draw(const Img *im, float cx, float cy, float maxw, float maxh)
{
    float sc = fminf(maxw / im->w, maxh / im->h);
    GRRLIB_DrawImg(floorf(X(cx - im->w * sc / 2)), floorf(cy - im->h * sc / 2), im->tex, 0, sc, sc, RGBA(255, 255, 255, 255));
}

static bool th_installed(int i)
{
    char id[40], v[24]; snprintf(id, sizeof id, "theme-%s", HBC_THEMES[i].key);
    return inst_version(id, v, sizeof v);
}

#define TH_ROWS 6
static void s_themes(void)
{
    aisle = A_THEMES; if (store_top()) return;
    themes_region();
    if (pressed & WPAD_BUTTON_B) {                           /* from the Wii themes back to HBC, from HBC back to All */
        if (th_wii) { th_wii = 0; th_page = 0; m_peek = 0; } else set_aisle(A_ALL), scr = S_STORE;
        sfx_note(SFX_BACK); return;
    }
    if (th_wii) {                                            /* the four regions */
        float x = LM;
        for (int r = 0; r < 4; r++) {
            float w = pill_w(TH_REGION[r], false);
            if (pill(x, 130, w, 28, TH_REGION[r], -1, r == th_reg ? 1 : 0) && r != th_reg) { th_reg = r; th_page = 0; m_peek = 0; themes_scan(); sfx_note(SFX_PAGE); }
            x += w + 6;
        }
    } else {                                                 /* HBC, and the way into the Wii themes */
        pill(LM, 130, 66, 28, "HBC", -1, 1);
        if (pill(LM + 72, 130, 66, 28, "Wii", -1, 0)) {
            sfx_note(SFX_PAGE);
            if (set_wiiwarn) themes_open_wii(); else scr = S_TWARN;
            return;
        }
    }
    int total = th_wii ? N_WII : N_HBC, pages = (total + TH_ROWS - 1) / TH_ROWS;
    if (th_page >= pages) th_page = pages - 1;
    int shown = total - th_page * TH_ROWS; if (shown > TH_ROWS) shown = TH_ROWS;
    if (m_peek >= shown) m_peek = 0;
    float lw = floorf(CWD * 0.62f);
    for (int r = 0; r < shown; r++) {
        int i = th_page * TH_ROWS + r; float y = 170 + r * 40;
        if (hit(LM, y, lw, 40)) m_peek = r;
        bool on = r == m_peek;
        if (on) rrect(LM, y, lw, 38, 0, C_NAVY); else rrect(LM, y + 38, lw, 2, 0, C_PALE);
        const Img *im = th_wii ? th_pic(&th_wii_pic[i], WII_THEMES[i].thumb, WII_THEMES[i].thumb_size, 128)
                               : th_pic(&th_hbc_pic[i], HBC_THEMES[i].thumb, HBC_THEMES[i].thumb_size, 128);
        if (im) th_draw(im, LM + 36, y + 19, 56, 30); else icon_c(I_HOUSE, LM + 36, y + 19, 24, on ? C_WHITE : C_DEEP, 0);
        char right[24] = "";
        if (th_wii) snprintf(right, sizeof right, "%s", th_path[i][0] ? "On card" : "");
        else if (th_installed(i)) snprintf(right, sizeof right, "Installed");
        else fmt_size(HBC_THEMES[i].size, right, sizeof right);
        float rw = right[0] ? tw(F_SEMI, 13, right) + 16 : 0;
        if (right[0]) text(F_SEMI, 13, right, LM + lw - 10, y + 20, on ? C_WHITE : C_GREY, "rm");
        char f[60]; fit(f, sizeof f, F_BOLD, 16, th_wii ? WII_THEMES[i].name : HBC_THEMES[i].name, lw - 84 - rw);
        text(F_BOLD, 16, f, LM + 74, y + 20, on ? C_WHITE : C_NAVY, "lm");
        if (click(LM, y, lw, 40)) { th_sel = i; scr = S_THEME; sfx_note(SFX_SELECT); return; }
    }
    /* the panel for the theme pointed at */
    {
        int i = th_page * TH_ROWS + m_peek;
        float px = LM + lw + 22, w = RM - px, y = th_wii ? 298 : 258;
        const Img *im = th_wii ? th_big_pic(i) : th_pic(&th_hbc_pic[i], HBC_THEMES[i].thumb, HBC_THEMES[i].thumb_size, 128);
        if (im) th_draw(im, px + w / 2, th_wii ? 226 : 208, w, th_wii ? 112 : 76); else { rrect(px, 170, w, 76, 0, C_PALE); icon_c(I_HOUSE, px + w / 2, 208, 40, C_DEEP, 0); }
        char l[2][80]; int n = wrap_lines(l, 2, F_BOLD, 18, th_wii ? WII_THEMES[i].name : HBC_THEMES[i].name, w);
        for (int k = 0; k < n; k++, y += 22) text(F_BOLD, 18, l[k], px, y, C_NAVY, "lm");
        char by[60]; fit(by, sizeof by, F_SEMI, 13, th_wii ? WII_THEMES[i].by : HBC_THEMES[i].by, w);
        text(F_SEMI, 13, by, px, y, C_GREY, "lm");
    }
    mfooter(&th_page, pages, false);
}

static void s_theme(void)
{
    bool bk = false; topbar("Themes", &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = S_THEMES; sfx_note(SFX_BACK); return; }
    int i = th_sel;
    const char *name = th_wii ? WII_THEMES[i].name : HBC_THEMES[i].name, *by = th_wii ? WII_THEMES[i].by : HBC_THEMES[i].by;
    char info[80], sz[24];
    if (th_wii) snprintf(info, sizeof info, "Wii Menu theme, %s, 4.3%c", TH_REGION[th_reg], TH_LETTER[th_reg]);
    else { fmt_size(HBC_THEMES[i].size, sz, sizeof sz); snprintf(info, sizeof info, "Homebrew Channel theme, %s", sz); }
    text(F_BOLD, 22, name, CX, 94, C_NAVY, "mm");
    text(F_SEMI, 14, info, CX, 119, C_GREY, "mm");
    const Img *im = th_wii ? th_big_pic(i) : th_pic(&th_hbc_pic[i], HBC_THEMES[i].thumb, HBC_THEMES[i].thumb_size, 128);
    if (im) th_draw(im, CX, 226, 320, 180); else { rrect(CX - 128, 178, 256, 96, 0, C_PALE); icon_c(I_HOUSE, CX, 226, 48, C_DEEP, 0); }
    text(F_SEMI, 14, by, CX, 334, C_NAVY, "mm");
    if (th_wii) {
        if (!th_path[i][0] && th_pack_of(i, th_reg) >= 0) {
            static int looked = -1;                          /* look for the menu file once per visit, not every frame */
            if (looked != app_t / 60) { looked = app_t / 60; th_find_menu(th_reg); }
            if (!th_console_ok(th_reg)) {
                text(F_SEMI, 13, "This theme is only for a Wii on Menu 4.3 in this region.", CX, 372, C_GREY, "mm");
                hint("B Back");
            } else if (th_menu[0]) {
                if (pill(CX - 90, 362, 180, 40, "Download", -1, 1) && job_state == 0) { job_start(J_WTHEME, i * 4 + th_reg, false); scr = S_BUSY; sfx_note(SFX_SELECT); return; }
                hint("A Select   B Back");
            } else {
                text(F_SEMI, 13, "Save your menu file first: hold + while csm-installer loads.", CX, 366, C_GREY, "mm");
                text(F_SEMI, 13, "Then come back here.", CX, 388, C_GREY, "mm");
                hint("B Back");
            }
            return;
        }
        if (th_path[i][0]) {
            text(F_BOLD, 16, "On your card", CX, 366, C_NAVY, "mm");
            char f[100]; fit(f, sizeof f, F_SEMI, 13, th_path[i], CWD); text(F_SEMI, 13, f, CX, 388, C_GREY, "mm");
        } else {
            text(F_BOLD, 16, "Not on your card", CX, 366, C_NAVY, "mm");
            text(F_SEMI, 13, "Put its .csm file in the themes folder on your card.", CX, 388, C_GREY, "mm");
        }
        hint("B Back");
        return;
    }
    text(F_SEMI, 13, "Open it from the Homebrew Channel to apply it.", CX, 358, C_GREY, "mm");
    bool have = th_installed(i), busy = job_state != 0;
    float w = 180, x = have ? CX - w - 6 : CX - w / 2;
    if (pill(x, 374, w, 40, have ? "Download again" : "Download", -1, 1) && !busy) { job_start(J_THEME, i, false); scr = S_BUSY; sfx_note(SFX_SELECT); return; }
    if (have && pill(CX + 6, 374, w, 40, "Remove", -1, 0) && !busy) {
        char id[40]; snprintf(id, sizeof id, "theme-%s", HBC_THEMES[i].key);
        say(inst_remove(id) < 0 ? "Couldn't remove it" : "Removed"); sfx_note(SFX_SELECT);
    }
    hint("A Select   B Back");
}

/* Shown when the Wii tab is picked, until "don't show this again" is chosen. */
static void s_twarn(void)
{
    card(CX - 230, 62, 460, 342);
    text(F_LOGO, 26, "Warning", CX, 100, C_NAVY, "mm");
    static const char *const P[] = { "These themes are made for Wii Menu 4.3. Only use one that matches your region.",
        "Depanneur doesn't apply them. Apply one with csm-installer, which checks that it fits your Wii first.",
        "If you haven't already, set up Priiloader and BootMii and make a NAND backup before you install. Don't turn off your Wii while a theme is installing.",
        "Use these at your own risk." };
    float y = 150; char l[5][80];
    for (int p = 0; p < 4; p++) { int n = wrap_lines(l, 5, F_SEMI, 14, P[p], 410); for (int i = 0; i < n; i++, y += 19) text(F_SEMI, 14, l[i], CX, y, C_NAVY, "mm"); y += 9; }
    if (pill(CX - 205, 350, 120, 40, "Go back", -1, 1) || (pressed & WPAD_BUTTON_B)) { scr = S_THEMES; sfx_note(SFX_BACK); return; }
    if (pill(CX - 73, 350, 278, 40, "I understand, don't show this again", -1, 0)) { set_wiiwarn = 1; settings_save(); themes_open_wii(); sfx_note(SFX_SELECT); return; }
    hint("A Select   B Go back");
}
