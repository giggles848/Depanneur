/* The Mods screens: pick a mod from the list, install it. Included once by main.c. */
static char in_name[64][64]; static int in_id[64], in_n;      /* mods on the card */
static int in_page, m_desc_scroll, m_back = S_MLIST;
static bool m_qr;

static void mods_scan_installed(void)
{
    in_n = 0;
    char dir[64]; snprintf(dir, sizeof dir, "%sapps/depanneur/installed", mod_drive());
    DIR *d = opendir(dir); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && in_n < 64) {
        int id; char tail[8] = "";
        if (sscanf(e->d_name, "gbmod-%d.%4s", &id, tail) != 2 || strcasecmp(tail, "txt")) continue;
        char p[400], ln[260]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        FILE *f = fopen(p, "r"); if (!f) continue;
        in_id[in_n] = id; snprintf(in_name[in_n], sizeof in_name[0], "Mod %d", id);
        while (fgets(ln, sizeof ln, f)) if (!strncmp(ln, "name ", 5)) { ln[strcspn(ln, "\r\n")] = 0; snprintf(in_name[in_n], sizeof in_name[0], "%.63s", ln + 5); break; }
        fclose(f); in_n++;
    }
    closedir(d);
}

/* Starts a download, or waits for the one that is still running (the app list at start-up). */
static void mods_start(int kind)
{
    if (job_state == 0) job_start(kind, 0, false); else m_want = kind;
    m_want_kind = kind; scr = S_BUSY;
}
/* Opens the tab: the list is fetched the first time and kept until Refresh. */
static void mods_open_list(void)
{
    mods_scan_installed(); m_page = 0; scr = S_MLIST;
    if (m_stale) mods_start(J_MODLIST);
}
static void mods_open_mod(const GbMod *m, int back)
{
    m_cur = *m; m_back = back; m_desc_scroll = 0; m_qr = false;
    m_have_file = false; m_why[0] = 0; m_about[0] = 0;
    mods_start(J_MODINFO);
}

/* The pictures of the mods on screen. The icon thread downloads them; a slot is reused once it is off screen. */
#define MPIC_N 10
static struct { int id; char url[128]; Img im; u8 *data; size_t len; volatile int st; int used; } mpic[MPIC_N];   /* st: 1 wanted, 5 loading, 2 bytes ready, 3 ready, 4 none */
static int mpic_clock;
/* Downloads one wanted picture; false if there is none. Runs on the icon thread. */
static bool mods_picture_step(void)
{
    for (int i = 0; i < MPIC_N; i++) {
        if (mpic[i].st != 1) continue;
        mpic[i].st = 5;
        u8 *buf = NULL; size_t len = 0; char err[80];
        if (http_get(mpic[i].url, 400 * 1024, &buf, &len, NULL, err, sizeof err) == 0 && buf && len > 100) { mpic[i].data = buf; mpic[i].len = len; mpic[i].st = 2; }
        else { free(buf); mpic[i].st = 4; }
        return true;
    }
    return false;
}
static const Img *mpic_get(const GbMod *m)
{
    int at = -1, old = -1;
    for (int i = 0; i < MPIC_N; i++) {
        if (mpic[i].id == m->id && mpic[i].st) { at = i; break; }
        if (mpic[i].st != 5 && (old < 0 || mpic[i].used < mpic[old].used)) old = i;
    }
    if (at < 0) {
        if (old < 0 || !m->thumb[0]) return NULL;
        at = old;
        if (mpic[at].im.tex) img_free(&mpic[at].im);
        free(mpic[at].data); mpic[at].data = NULL;
        mpic[at].id = m->id; snprintf(mpic[at].url, sizeof mpic[at].url, "%s", m->thumb); mpic[at].st = 1;
    }
    mpic[at].used = ++mpic_clock;
    if (mpic[at].st == 2) { char e[60]; mpic[at].st = img_load(mpic[at].data, mpic[at].len, 220, &mpic[at].im, e, sizeof e) ? 3 : 4; free(mpic[at].data); mpic[at].data = NULL; }
    return mpic[at].st == 3 ? &mpic[at].im : NULL;
}
static void mpic_draw(const Img *im, float cx, float cy, float maxw, float maxh)
{
    float sc = fminf(maxw / im->w, maxh / im->h);
    GRRLIB_DrawImg(floorf(X(cx - im->w * sc / 2)), floorf(cy - im->h * sc / 2), im->tex, 0, sc, sc, RGBA(255, 255, 255, 255));
}

/* The Mods tab lays out like the app tabs: rows on the left, and on the right whatever is pointed at. */
static int m_peek;
/* One row; true when it is picked. */
static bool mrow(int r, float y, int icon, const char *label, const char *right)
{
    float w = floorf(CWD * 0.62f);
    if (hit(LM, y, w, 40)) m_peek = r;
    bool on = r == m_peek;
    if (on) rrect(LM, y, w, 38, 0, C_NAVY); else rrect(LM, y + 38, w, 2, 0, C_PALE);
    icon_c(icon, LM + 28, y + 19, 24, on ? C_WHITE : C_DEEP, 0);
    float rw = 0; char f[80];
    if (right && right[0]) { rw = tw(F_SEMI, 13, right) + 16; text(F_SEMI, 13, right, LM + w - 10, y + 20, on ? C_WHITE : C_GREY, "rm"); }
    fit(f, sizeof f, F_BOLD, 16, label, w - 66 - rw); text(F_BOLD, 16, f, LM + 56, y + 20, on ? C_WHITE : C_NAVY, "lm");
    return click(LM, y, w, 40);
}
static void mside(float top, int icon, const char *title, const char *sub)
{
    float x = LM + floorf(CWD * 0.62f) + 22, w = RM - x, y = top + 92;
    rrect(x, top, w, 68, 0, C_PALE); icon_c(icon, x + w / 2, top + 34, 40, C_DEEP, 0);
    char lines[3][80]; int n = wrap_lines(lines, 3, F_BOLD, 18, title, w);
    for (int i = 0; i < n; i++, y += 22) { char f[60]; fit(f, sizeof f, F_BOLD, 18, lines[i], w); text(F_BOLD, 18, f, x, y, C_NAVY, "lm"); }
    if (sub && sub[0]) { char f[60]; fit(f, sizeof f, F_SEMI, 13, sub, w); text(F_SEMI, 13, f, x, y, C_GREY, "lm"); }
}
/* A heading under the tabs, with a way back. */
static bool msub(const char *title)
{
    char f[80]; fit(f, sizeof f, F_BOLD, 18, title, CWD * 0.5f); text(F_BOLD, 18, f, LM, 144, C_NAVY, "lm");
    float w = pill_w("Back", false);
    return pill(RM - w, 130, w, 28, "Back", -1, 0);
}
static void mempty(const char *l1, const char *l2)
{
    text(F_BOLD, 24, l1, CX, l2 ? 260 : 276, C_NAVY, "mm"); if (l2) text(F_SEMI, 15, l2, CX, 292, C_GREY, "mm");
}
/* Page arrows and the button hints along the bottom. */
static void mfooter(int *pg, int pages, bool more)
{
    footer();
    bool paged = pages > 1 || more;
    keyrun(paged ? "A Open   + - Page   B Back" : "A Open   B Back", paged ? LM : CX, 450, 15, C_WHITE, paged ? "lm" : "mm");
    if (!paged) return;
    char t[24]; snprintf(t, sizeof t, more ? "%d of %d+" : "%d of %d", *pg + 1, pages);
    bool prev = *pg > 0, next = *pg + 1 < pages;
    icon_c(I_BACK, RM - 102, 450, 18, prev ? C_WHITE : C_GREY, 0);
    text(F_BOLD, 14, t, RM - 59, 450, C_WHITE, "mm");
    icon_c(I_BACK, RM - 16, 450, 18, next || more ? C_WHITE : C_GREY, 180);
    if ((click(RM - 118, 434, 32, 32) || (pressed & WPAD_BUTTON_MINUS)) && prev) { (*pg)--; sfx_note(SFX_PAGE); }
    if ((click(RM - 32, 434, 32, 32) || (pressed & WPAD_BUTTON_PLUS)) && next) { (*pg)++; sfx_note(SFX_PAGE); }
}

#define M_ROWS 6
static int m_order[MOD_MAX], m_shown_n;
static int mod_cmp(const void *a, const void *b)
{
    const GbMod *x = &m_list[*(const int *)a], *y = &m_list[*(const int *)b];
    if (set_sort == 1 && x->added != y->added) return x->added < y->added ? 1 : -1;
    if (set_sort == 2 && x->views != y->views) return y->views - x->views;
    if (set_sort == 3 && x->likes != y->likes) return y->likes - x->likes;
    return strcasecmp(x->name, y->name);
}
static void mods_view(void)
{
    m_shown_n = 0;
    for (int i = 0; i < m_n; i++)
        if (!mq[0] || strcasestr(m_list[i].name, mq) || strcasestr(m_list[i].game, mq) || strcasestr(m_list[i].author, mq)) m_order[m_shown_n++] = i;
    qsort(m_order, m_shown_n, sizeof m_order[0], mod_cmp);
}

static void s_mlist(void)
{
    aisle = A_MODS; if (store_top()) return;
    if (pressed & WPAD_BUTTON_B) { set_aisle(A_ALL); scr = S_STORE; sfx_note(SFX_BACK); return; }
    { char l[32]; snprintf(l, sizeof l, "Installed (%d)", in_n); float w = pill_w(l, false);
      if (pill(LM, 130, w, 28, l, -1, 0)) { in_page = 0; m_peek = 0; scr = S_MINST; sfx_note(SFX_SELECT); return; } }
    mods_view();
    int pages = m_shown_n ? (m_shown_n + M_ROWS - 1) / M_ROWS : 1;
    if (m_page >= pages) m_page = pages - 1;
    int shown = m_shown_n - m_page * M_ROWS; if (shown > M_ROWS) shown = M_ROWS;
    if (m_peek >= shown) m_peek = 0;
    float lw = floorf(CWD * 0.62f);
    for (int r = 0; r < shown; r++) {
        const GbMod *m = &m_list[m_order[m_page * M_ROWS + r]]; float y = 170 + r * 40;
        if (hit(LM, y, lw, 40)) m_peek = r;
        bool on = r == m_peek;
        if (on) rrect(LM, y, lw, 38, 0, C_NAVY); else rrect(LM, y + 38, lw, 2, 0, C_PALE);
        const Img *im = mpic_get(m);
        if (im) mpic_draw(im, LM + 36, y + 19, 56, 32); else icon_c(I_WRENCH, LM + 36, y + 19, 22, on ? C_WHITE : C_DEEP, 0);
        char f[80]; fit(f, sizeof f, F_BOLD, 15, m->name, lw - 84); text(F_BOLD, 15, f, LM + 74, y + 12, on ? C_WHITE : C_NAVY, "lm");
        fit(f, sizeof f, F_SEMI, 12, m->game, lw - 84); text(F_SEMI, 12, f, LM + 74, y + 29, on ? C_WHITE : C_GREY, "lm");
        if (click(LM, y, lw, 40)) { sfx_note(SFX_SELECT); mods_open_mod(m, S_MLIST); return; }
    }
    if (shown > 0) {                                         /* the panel for the mod pointed at */
        const GbMod *m = &m_list[m_order[m_page * M_ROWS + m_peek]];
        float px = LM + lw + 22, w = RM - px, y = 290;
        const Img *im = mpic_get(m);
        if (im) mpic_draw(im, px + w / 2, 219, w, 98); else { rrect(px, 170, w, 98, 0, C_PALE); icon_c(I_WRENCH, px + w / 2, 219, 40, C_DEEP, 0); }
        char l[3][80]; int n = wrap_lines(l, 3, F_BOLD, 17, m->name, w);
        for (int k = 0; k < n; k++, y += 21) { char f[80]; fit(f, sizeof f, F_BOLD, 17, l[k], w); text(F_BOLD, 17, f, px, y, C_NAVY, "lm"); }
        char f[80]; fit(f, sizeof f, F_SEMI, 13, m->author, w); text(F_SEMI, 13, f, px, y, C_GREY, "lm");
        fit(f, sizeof f, F_SEMI, 13, m->game, w); text(F_SEMI, 13, f, px, y + 18, C_GREY, "lm");
    } else mempty(mq[0] ? "Nothing matches your search" : "No mods found", NULL);
    mfooter(&m_page, pages, false);
}

static void s_minst(void)
{
    aisle = A_MODS; if (store_top()) return;
    bool back = msub("Installed mods");
    if (back || (pressed & WPAD_BUTTON_B)) { scr = S_MLIST; m_peek = 0; sfx_note(SFX_BACK); return; }
    int rows = M_ROWS, pages = in_n ? (in_n + rows - 1) / rows : 1;
    if (in_page >= pages) in_page = pages - 1;
    int shown = in_n - in_page * rows; if (shown > rows) shown = rows;
    if (m_peek >= shown) m_peek = 0;
    for (int r = 0; r < shown; r++) {
        int i = in_page * rows + r;
        if (mrow(r, 170 + r * 40, I_WRENCH, in_name[i], NULL)) { GbMod m; memset(&m, 0, sizeof m); m.id = in_id[i]; snprintf(m.name, sizeof m.name, "%s", in_name[i]); sfx_note(SFX_SELECT); mods_open_mod(&m, S_MINST); return; }
    }
    if (shown > 0) mside(170, I_WRENCH, in_name[in_page * rows + m_peek], "Installed");
    else mempty("Nothing installed", NULL);
    mfooter(&in_page, pages, false);
}

static void s_mod(void)
{
    char id[40], have[24] = ""; snprintf(id, sizeof id, "gbmod-%d", m_cur.id);
    bool installed = inst_version(id, have, sizeof have);
    char web[80]; gb_url_web(web, sizeof web, m_cur.id);
    if (m_qr) {
        screen_fill(RGBA(5, 22, 48, 170));
        card(CX - 190, 70, 380, 330);
        text(F_LOGO, 22, "Mod page", CX, 102, C_NAVY, "mm");
        qr_draw(web, CX, 214, 4);
        text(F_SEMI, 12, web, CX, 330, C_GREY, "mm");
        if (pill(CX - 60, 348, 120, 36, "Close", -1, 1) || (pressed & WPAD_BUTTON_B)) { m_qr = false; sfx_note(SFX_BACK); }
        hint("A Close");
        return;
    }
    bool bk = false; topbar(m_cur.name, &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = m_back; sfx_note(SFX_BACK); return; }
    bool update = installed && m_have_file && atoll(have) != m_file.file_id;
    char sz[24]; fmt_size(m_have_file ? m_file.size : 0, sz, sizeof sz);
    const char *lab[4] = { "By", "Download", "Version", "On this card" };
    const char *val[4] = { m_cur.author[0] ? m_cur.author : "not listed", sz, m_have_file && m_file.version[0] ? m_file.version : "not listed",
                           update ? "Older copy" : installed ? "Installed" : "Not installed" };
    fact_row(90, 4, lab, val);
    rrect(LM, 124, CWD, 2, 0, C_PALE);
    char lines[24][80]; int nl = wrap_lines(lines, 24, F_SEMI, 14, m_about[0] ? m_about : "No description.", CWD - 90), vis = 9;
    int maxs = nl > vis ? nl - vis : 0;
    if (pressed & WPAD_BUTTON_DOWN) m_desc_scroll++;
    if (pressed & WPAD_BUTTON_UP) m_desc_scroll--;
    if (maxs > 0) {
        float bx = RM - 28;
        rrect(bx, 134, 28, 24, 0, C_PALE); icon_c(I_BACK, bx + 14, 146, 14, C_NAVY, 90);
        rrect(bx, 290, 28, 24, 0, C_PALE); icon_c(I_BACK, bx + 14, 302, 14, C_NAVY, 270);
        if (click(bx, 134, 28, 24)) m_desc_scroll--;
        if (click(bx, 290, 28, 24)) m_desc_scroll++;
    }
    if (m_desc_scroll > maxs) m_desc_scroll = maxs;
    if (m_desc_scroll < 0) m_desc_scroll = 0;
    for (int i = 0; i < vis && m_desc_scroll + i < nl; i++) text(F_SEMI, 14, lines[m_desc_scroll + i], CX, 146 + (nl < vis ? (vis - nl) * 10 : 0) + i * 20, C_NAVY, "mm");
    { char f[120]; const char *n = m_why[0] ? m_why : "Play it with Riivolution or RiftWii.";
      char wl[2][80]; int k = wrap_lines(wl, 2, F_BOLD, 14, n, CWD);
      for (int i = 0; i < k; i++) { fit(f, sizeof f, F_BOLD, 14, wl[i], CWD); text(F_BOLD, 14, f, CX, 338 + i * 18, C_NAVY, "mm"); } }
    float y = 374; bool busy = job_state == 1;
    const char *pl = update ? "Update" : installed ? "Reinstall" : "Install";
    float iw = m_have_file ? pill_w(pl, false) + 24 : 0, rw = installed ? pill_w("Remove", false) + 24 : 0, qw = pill_w("Page", false) + 16;
    float x = floorf(CX - (qw + (iw ? iw + 10 : 0) + (rw ? rw + 10 : 0)) / 2);
    if (iw) {
        if (pill(x, y, iw, 40, pl, -1, 1) && !busy) { job_start(J_MODGET, 0, false); scr = S_BUSY; sfx_note(SFX_SELECT); return; }
        x += iw + 10;
    }
    if (rw) { if (pill(x, y, rw, 40, "Remove", -1, 0) && !busy) { scr = S_MCONFIRM; sfx_note(SFX_SELECT); return; } x += rw + 10; }
    if (pill(x, y, qw, 40, "Page", -1, 0)) { m_qr = true; sfx_note(SFX_PAGE); }
    hint(maxs > 0 ? "A Select   B Back   Up Down Scroll" : "A Select   B Back");
}

static void s_mconfirm(void)
{
    card(CX - 210, 110, 420, 240);
    text(F_LOGO, 24, "Remove this mod?", CX, 146, C_NAVY, "mm");
    char f[96]; fit(f, sizeof f, F_BOLD, 16, m_cur.name, 380); text(F_BOLD, 16, f, CX, 184, C_NAVY, "mm");
    char lines[5][80]; int n = wrap_lines(lines, 5, F_SEMI, 14, "Deletes the files Depanneur added for this mod. Saves made with it are kept.", 370);
    for (int i = 0; i < n; i++) text(F_SEMI, 14, lines[i], CX, 218 + i * 21, C_NAVY, "mm");
    if (pill(CX - 190, 290, 180, 40, "Remove it", -1, 1)) {
        char id[40]; snprintf(id, sizeof id, "gbmod-%d", m_cur.id);
        say(inst_remove(id) >= 0 ? "Removed" : "Depanneur has no record of installing this");
        mods_scan_installed(); scr = S_MOD; sfx_note(SFX_BACK); return;
    }
    if (pill(CX + 10, 290, 180, 40, "Keep it", -1, 0) || (pressed & WPAD_BUTTON_B)) { scr = S_MOD; sfx_note(SFX_BACK); }
    hint("A Select   B Keep it");
}

/* Where each download leads once it has finished. */
static void mods_job_done(void)
{
    int back = job_kind == J_MODLIST ? S_MLIST : job_kind == J_MODINFO ? m_back : S_MOD;
    if ((cancelled && !(job_kind == J_MODGET && job_rc == 0)) || (job_rc == -404 && !strcmp(job_err, "Stopped"))) { scr = back; say("Stopped"); return; }
    if (job_rc) {
        if (job_kind == J_MODINFO) { snprintf(m_why, sizeof m_why, "GameBanana couldn't be reached."); scr = S_MOD; return; }   /* the mod can still be removed */
        show_error(job_rc, job_kind, 0, back); return;
    }
    if (job_kind == J_MODLIST) { m_page = 0; scr = S_MLIST; }
    else if (job_kind == J_MODINFO) scr = S_MOD;
    else { mods_scan_installed(); scr = S_MOD; say("Installed. Start the game with Riivolution or RiftWii."); sfx_note(SFX_TOGGLE); }
}
