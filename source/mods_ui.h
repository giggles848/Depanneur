/* The Mods screens: pick a game, pick a mod, install it. Included once by main.c. */
static char in_name[64][64]; static int in_id[64], in_n;      /* mods on the card */
static int g_page, in_page, m_desc_scroll, m_back = S_MLIST;
static bool m_qr, m_found;                                     /* m_found: the game rows are search results */

static void mods_scan_installed(void)
{
    in_n = 0;
    DIR *d = opendir(INST_DIR); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && in_n < 64) {
        int id; char tail[8] = "";
        if (sscanf(e->d_name, "gbmod-%d.%4s", &id, tail) != 2 || strcasecmp(tail, "txt")) continue;
        char p[400], ln[260]; snprintf(p, sizeof p, "%s/%s", INST_DIR, e->d_name);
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
static void mods_open_game(int id, const char *name)
{
    m_game = id; snprintf(m_gname, sizeof m_gname, "%s", name);
    m_all = false; m_n = 0; m_next_page = 1; m_page = 0; m_more = false;
    mods_start(J_MODLIST);
}
static void mods_open_mod(const GbMod *m, int back)
{
    m_cur = *m; m_back = back; m_desc_scroll = 0; m_qr = false;
    m_have_file = false; m_why[0] = 0; m_about[0] = 0;
    mods_start(J_MODINFO);
}

/* One row of a list; true when it is picked. */
static bool mrow(int r, const char *label, const char *right)
{
    float y = 92 + r * 44;
    bool hv = hit(LM, y, CWD, 42);
    if (hv) rrect(LM, y, CWD, 40, 0, C_NAVY); else rrect(LM, y + 40, CWD, 2, 0, C_PALE);
    float rw = 0; char f[80];
    if (right && right[0]) { fit(f, sizeof f, F_SEMI, 13, right, 170); rw = tw(F_SEMI, 13, f) + 16; text(F_SEMI, 13, f, RM - 10, y + 21, hv ? C_WHITE : C_GREY, "rm"); }
    fit(f, sizeof f, F_BOLD, 16, label, CWD - 24 - rw); text(F_BOLD, 16, f, LM + 12, y + 21, hv ? C_WHITE : C_NAVY, "lm");
    return click(LM, y, CWD, 42);
}
/* Page arrows and the button hints along the bottom. */
static void mfooter(int *pg, int pages, bool more)
{
    footer();
    keyrun("A Open   + - Page   B Back", LM, 450, 15, C_WHITE, "lm");
    char t[24]; snprintf(t, sizeof t, more ? "%d of %d+" : "%d of %d", *pg + 1, pages);
    bool prev = *pg > 0, next = *pg + 1 < pages;
    icon_c(I_BACK, RM - 102, 450, 18, prev ? C_WHITE : C_GREY, 0);
    text(F_BOLD, 14, t, RM - 59, 450, C_WHITE, "mm");
    icon_c(I_BACK, RM - 16, 450, 18, next || more ? C_WHITE : C_GREY, 180);
    if ((click(RM - 118, 434, 32, 32) || (pressed & WPAD_BUTTON_MINUS)) && prev) { (*pg)--; sfx_note(SFX_PAGE); }
    if ((click(RM - 32, 434, 32, 32) || (pressed & WPAD_BUTTON_PLUS)) && next) { (*pg)++; sfx_note(SFX_PAGE); }
}

#define M_ROWS 7
static void s_mgames(void)
{
    bool bk = false; topbar(m_found ? "Games found" : "Mods", &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { if (m_found) { m_found = false; g_page = 0; } else scr = S_STORE; sfx_note(SFX_BACK); return; }
    int extra = m_found ? 0 : 2, total = m_found ? g_n : GB_NGAMES + extra;
    int pages = total ? (total + M_ROWS - 1) / M_ROWS : 1;
    if (g_page >= pages) g_page = pages - 1;
    for (int r = 0; r < M_ROWS && g_page * M_ROWS + r < total; r++) {
        int i = g_page * M_ROWS + r;
        if (m_found) { if (mrow(r, g_names[i], NULL)) { sfx_note(SFX_SELECT); mods_open_game(g_ids[i], g_names[i]); return; } }
        else if (i == 0) { char c[24]; snprintf(c, sizeof c, "%d", in_n); if (mrow(r, "Installed mods", c)) { sfx_note(SFX_SELECT); in_page = 0; scr = S_MINST; return; } }
        else if (i == 1) { if (mrow(r, "Find another game", "Search")) { sfx_note(SFX_PAGE); kb_games = true; kb_open(S_MGAMES); kb_buf[0] = 0; return; } }
        else if (mrow(r, GB_GAMES[i - extra].name, NULL)) { sfx_note(SFX_SELECT); mods_open_game(GB_GAMES[i - extra].id, GB_GAMES[i - extra].name); return; }
    }
    if (m_found && !total) { text(F_BOLD, 24, "No game by that name", LM, 130, C_NAVY, "lm"); text(F_SEMI, 15, "Press B and try a shorter name.", LM, 164, C_GREY, "lm"); }
    mfooter(&g_page, pages, false);
}

static void s_mlist(void)
{
    bool bk = false; topbar(m_gname, &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = S_MGAMES; sfx_note(SFX_BACK); return; }
    /* what the list holds: GameBanana's search for Riivolution packs, or every mod of the game */
    { const char *l = m_all ? "Showing all mods" : "Showing Riivolution mods";
      text(F_SEMI, 14, l, LM, 82, C_GREY, "lm");
      const char *b = m_all ? "Riivolution only" : "Show all"; float w = pill_w(b, false);
      if (pill(RM - w, 68, w, 28, b, -1, 0) || (pressed & WPAD_BUTTON_1)) { m_all = !m_all; m_n = 0; m_next_page = 1; m_page = 0; m_more = false; sfx_note(SFX_TOGGLE); mods_start(J_MODLIST); return; } }
    int rows = 6, pages = m_n ? (m_n + rows - 1) / rows : 1;
    if (m_page >= pages) m_page = pages - 1;
    for (int r = 0; r < rows && m_page * rows + r < m_n; r++) {
        const GbMod *m = &m_list[m_page * rows + r];
        float y = 102 + r * 44; bool hv = hit(LM, y, CWD, 42);
        if (hv) rrect(LM, y, CWD, 40, 0, C_NAVY); else rrect(LM, y + 40, CWD, 2, 0, C_PALE);
        char f[96], by[48]; fit(by, sizeof by, F_SEMI, 13, m->author, 150);
        text(F_SEMI, 13, by, RM - 10, y + 21, hv ? C_WHITE : C_GREY, "rm");
        fit(f, sizeof f, F_BOLD, 16, m->name, CWD - 40 - tw(F_SEMI, 13, by)); text(F_BOLD, 16, f, LM + 12, y + 21, hv ? C_WHITE : C_NAVY, "lm");
        if (click(LM, y, CWD, 42)) { sfx_note(SFX_SELECT); mods_open_mod(m, S_MLIST); return; }
    }
    if (!m_n) { text(F_BOLD, 24, "No mods found", LM, 160, C_NAVY, "lm"); text(F_SEMI, 15, m_all ? "GameBanana has none for this game yet." : "Try Show all.", LM, 194, C_GREY, "lm"); }
    bool was_last = m_page == pages - 1;
    mfooter(&m_page, pages, m_more);
    /* the next answer is fetched when + is pressed on the last page */
    if (was_last && m_more && m_n < MOD_MAX && job_state == 0 && ((pressed & WPAD_BUTTON_PLUS) || click(RM - 32, 434, 32, 32))) {
        m_page = m_n % rows ? pages - 1 : pages; sfx_note(SFX_PAGE); mods_start(J_MODLIST);
    }
}

static void s_minst(void)
{
    bool bk = false; topbar("Installed mods", &bk);
    if (bk || (pressed & WPAD_BUTTON_B)) { scr = S_MGAMES; sfx_note(SFX_BACK); return; }
    int pages = in_n ? (in_n + M_ROWS - 1) / M_ROWS : 1;
    if (in_page >= pages) in_page = pages - 1;
    for (int r = 0; r < M_ROWS && in_page * M_ROWS + r < in_n; r++) {
        int i = in_page * M_ROWS + r;
        if (mrow(r, in_name[i], NULL)) { GbMod m; memset(&m, 0, sizeof m); m.id = in_id[i]; snprintf(m.name, sizeof m.name, "%s", in_name[i]); sfx_note(SFX_SELECT); mods_open_mod(&m, S_MINST); return; }
    }
    if (!in_n) { text(F_BOLD, 24, "Nothing installed", LM, 130, C_NAVY, "lm"); text(F_SEMI, 15, "Mods you install show up here.", LM, 164, C_GREY, "lm"); }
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
    float lw = 196; rrect(LM + lw + 6, 86, 2, 286, 0, C_PALE);
    char sz[24]; fmt_size(m_have_file ? m_file.size : 0, sz, sizeof sz);
    const char *lab[4] = { "By", "Download", "Version", "On this card" };
    const char *val[4] = { m_cur.author[0] ? m_cur.author : "not listed", sz, m_have_file && m_file.version[0] ? m_file.version : "not listed",
                           update ? "Older copy" : installed ? "Installed" : "Not installed" };
    for (int r = 0; r < 4; r++) { float y = 100 + r * 44; char f[40]; text(F_SEMI, 13, lab[r], LM, y, C_GREY, "lm"); fit(f, sizeof f, F_BOLD, 15, val[r], lw - 16); text(F_BOLD, 15, f, LM, y + 18, C_NAVY, "lm"); }
    float rx = LM + 224, rw = CWD - 224;
    char lines[24][80]; int nl = wrap_lines(lines, 24, F_SEMI, 14, m_about[0] ? m_about : "No description.", rw - 40), vis = 11;
    int maxs = nl > vis ? nl - vis : 0;
    if (pressed & WPAD_BUTTON_DOWN) m_desc_scroll++;
    if (pressed & WPAD_BUTTON_UP) m_desc_scroll--;
    if (maxs > 0) {
        float bx = RM - 28;
        rrect(bx, 86, 28, 24, 0, C_PALE); icon_c(I_BACK, bx + 14, 98, 14, C_NAVY, 90);
        rrect(bx, 290, 28, 24, 0, C_PALE); icon_c(I_BACK, bx + 14, 302, 14, C_NAVY, 270);
        if (click(bx, 86, 28, 24)) m_desc_scroll--;
        if (click(bx, 290, 28, 24)) m_desc_scroll++;
    }
    if (m_desc_scroll > maxs) m_desc_scroll = maxs;
    if (m_desc_scroll < 0) m_desc_scroll = 0;
    for (int i = 0; i < vis && m_desc_scroll + i < nl; i++) text(F_SEMI, 14, lines[m_desc_scroll + i], rx, 100 + i * 20, C_NAVY, "lm");
    { char f[120]; const char *n = m_why[0] ? m_why : "Play it with Riivolution or RiftWii.";
      char wl[2][80]; int k = wrap_lines(wl, 2, F_BOLD, 14, n, CWD);
      for (int i = 0; i < k; i++) { fit(f, sizeof f, F_BOLD, 14, wl[i], CWD); text(F_BOLD, 14, f, LM, 338 + i * 18, C_NAVY, "lm"); } }
    float y = 374, x = LM; bool busy = job_state == 1;
    if (m_have_file) {
        const char *pl = update ? "Update" : installed ? "Reinstall" : "Install"; float w = pill_w(pl, false) + 24;
        if (pill(x, y, w, 40, pl, -1, 1) && !busy) { job_start(J_MODGET, 0, false); scr = S_BUSY; sfx_note(SFX_SELECT); return; }
        x += w + 10;
    }
    if (installed) { float w = pill_w("Remove", false) + 24; if (pill(x, y, w, 40, "Remove", -1, 0) && !busy) { scr = S_MCONFIRM; sfx_note(SFX_SELECT); return; } }
    { float w = pill_w("Page", false) + 16; if (pill(RM - w, y, w, 40, "Page", -1, 0)) { m_qr = true; sfx_note(SFX_PAGE); } }
    hint("A Select   B Back   Up Down Scroll");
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
    int back = job_kind == J_GAMES ? S_MGAMES : job_kind == J_MODLIST ? (m_n ? S_MLIST : S_MGAMES) : job_kind == J_MODINFO ? m_back : S_MOD;
    if ((cancelled && !(job_kind == J_MODGET && job_rc == 0)) || (job_rc == -404 && !strcmp(job_err, "Stopped"))) { scr = back; say("Stopped"); return; }
    if (job_rc) {
        if (job_kind == J_MODINFO) { snprintf(m_why, sizeof m_why, "GameBanana could not be reached."); scr = S_MOD; return; }   /* the mod can still be removed */
        show_error(job_rc, job_kind, 0, back); return;
    }
    if (job_kind == J_GAMES) { m_found = true; g_page = 0; scr = S_MGAMES; }
    else if (job_kind == J_MODLIST) scr = S_MLIST;
    else if (job_kind == J_MODINFO) scr = S_MOD;
    else { mods_scan_installed(); scr = S_MOD; say("Installed. Start the game with Riivolution or RiftWii."); sfx_note(SFX_TOGGLE); }
}
