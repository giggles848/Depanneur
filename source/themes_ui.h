/* The Themes tab: Homebrew Channel themes to download. It lays out like the app tabs, with rows on the left and
   the theme pointed at on the right. */
static int th_page, th_sel;

static void th_tab_picked(void) { th_page = 0; }

/* The pictures are built into the app and opened the first time they are shown. */
static Img th_hbc_pic[N_HBC];
static const Img *th_pic(int i)
{
    char e[60]; Img *slot = &th_hbc_pic[i];
    if (!slot->tex && HBC_THEMES[i].thumb) img_load(HBC_THEMES[i].thumb, *HBC_THEMES[i].thumb_size, 128, slot, e, sizeof e);
    return slot->tex ? slot : NULL;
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

#define TH_ROWS 7
static void s_themes(void)
{
    aisle = A_THEMES; if (store_top()) return;
    if (pressed & WPAD_BUTTON_B) { set_aisle(A_ALL); scr = S_STORE; sfx_note(SFX_BACK); return; }
    int pages = (N_HBC + TH_ROWS - 1) / TH_ROWS;
    if (th_page >= pages) th_page = pages - 1;
    int shown = N_HBC - th_page * TH_ROWS; if (shown > TH_ROWS) shown = TH_ROWS;
    if (m_peek >= shown) m_peek = 0;
    float lw = floorf(CWD * 0.62f);
    for (int r = 0; r < shown; r++) {
        int i = th_page * TH_ROWS + r; float y = 134 + r * 40;
        if (hit(LM, y, lw, 40)) m_peek = r;
        bool on = r == m_peek;
        if (on) rrect(LM, y, lw, 38, 0, C_NAVY); else rrect(LM, y + 38, lw, 2, 0, C_PALE);
        const Img *im = th_pic(i);
        if (im) th_draw(im, LM + 36, y + 19, 56, 30); else icon_c(I_HOUSE, LM + 36, y + 19, 24, on ? C_WHITE : C_DEEP, 0);
        char right[24];
        if (th_installed(i)) snprintf(right, sizeof right, "Installed"); else fmt_size(HBC_THEMES[i].size, right, sizeof right);
        float rw = tw(F_SEMI, 13, right) + 16;
        text(F_SEMI, 13, right, LM + lw - 10, y + 20, on ? C_WHITE : C_GREY, "rm");
        char f[60]; fit(f, sizeof f, F_BOLD, 16, HBC_THEMES[i].name, lw - 84 - rw);
        text(F_BOLD, 16, f, LM + 74, y + 20, on ? C_WHITE : C_NAVY, "lm");
        if (click(LM, y, lw, 40)) { th_sel = i; scr = S_THEME; sfx_note(SFX_SELECT); return; }
    }
    /* the panel for the theme pointed at */
    {
        int i = th_page * TH_ROWS + m_peek;
        float px = LM + lw + 22, w = RM - px, y = 232;
        const Img *im = th_pic(i);
        if (im) th_draw(im, px + w / 2, 176, w, 76); else { rrect(px, 138, w, 76, 0, C_PALE); icon_c(I_HOUSE, px + w / 2, 176, 40, C_DEEP, 0); }
        char l[2][80]; int n = wrap_lines(l, 2, F_BOLD, 18, HBC_THEMES[i].name, w);
        for (int k = 0; k < n; k++, y += 22) text(F_BOLD, 18, l[k], px, y, C_NAVY, "lm");
        char by[60]; fit(by, sizeof by, F_SEMI, 13, HBC_THEMES[i].by, w);
        text(F_SEMI, 13, by, px, y, C_GREY, "lm");
    }
    mfooter(&th_page, pages, false);
}

static void s_theme(void)
{
    bool bk = false; topbar("Themes", &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = S_THEMES; sfx_note(SFX_BACK); return; }
    int i = th_sel;
    char info[80], sz[24]; fmt_size(HBC_THEMES[i].size, sz, sizeof sz); snprintf(info, sizeof info, "Homebrew Channel theme, %s", sz);
    text(F_BOLD, 22, HBC_THEMES[i].name, CX, 94, C_NAVY, "mm");
    text(F_SEMI, 14, info, CX, 119, C_GREY, "mm");
    const Img *im = th_pic(i);
    if (im) th_draw(im, CX, 226, 320, 180); else { rrect(CX - 128, 178, 256, 96, 0, C_PALE); icon_c(I_HOUSE, CX, 226, 48, C_DEEP, 0); }
    text(F_SEMI, 14, HBC_THEMES[i].by, CX, 334, C_NAVY, "mm");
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
