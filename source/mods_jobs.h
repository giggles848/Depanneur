/* The Mods screens' downloads. They run on the job thread. Included once by main.c. */
#define MOD_MAX 300
#define MOD_PKG CACHE_DIR "/mod.bin"

static int m_game; static char m_gname[64]; static bool m_all;
static GbMod m_list[MOD_MAX]; static int m_n, m_next_page = 1, m_page; static bool m_more;
static GbMod m_cur; static GbFile m_file; static bool m_have_file; static char m_why[100], m_about[760];
static int g_ids[24]; static char g_names[24][64]; static int g_n; static char g_query[40];

static int mod_get(const char *url, size_t max, char **out, size_t *len)
{
    *out = NULL; *len = 0;
    return http_get(url, max, (u8 **)out, len, NULL, job_err, sizeof job_err);
}

/* Fetches answers until at least a screen's worth of new mods has arrived or there are no more. */
static int mods_list_job(void)
{
    int had = m_n;
    for (int tries = 0; tries < 4 && m_n - had < 7 && (m_next_page == 1 || m_more) && !net_cancel; tries++) {
        char url[300], *body; size_t len;
        gb_url_list(url, sizeof url, m_game, m_all, m_next_page);
        int rc = mod_get(url, 1024 * 1024, &body, &len);
        if (rc) return rc;
        int k = gb_parse_list(body, len, m_list, m_n, MOD_MAX, &m_more);
        free(body);
        if (k < 0) { snprintf(job_err, sizeof job_err, "GameBanana's answer could not be read"); return -201; }
        m_n += k; m_next_page++;
    }
    return 0;
}

static int mods_games_job(void)
{
    char url[300], *body; size_t len;
    gb_url_games(url, sizeof url, g_query);
    int rc = mod_get(url, 256 * 1024, &body, &len);
    g_n = 0;
    if (rc == 0) g_n = gb_parse_games(body, len, g_ids, g_names, 24);
    free(body);
    return rc == -201 || rc == -301 ? 0 : rc;          /* no match is answered with an error status */
}

/* Finds the newest file of the mod that holds a Riivolution XML, and the description. */
static int mods_info_job(void)
{
    char url[300], *body; size_t len;
    m_have_file = false; m_why[0] = 0; m_about[0] = 0;
    gb_url_page(url, sizeof url, m_cur.id);
    int rc = mod_get(url, 1024 * 1024, &body, &len);
    if (rc) return rc;
    static GbFile files[GB_FILES_MAX];
    int n = gb_parse_files(body, len, files, GB_FILES_MAX);
    free(body);
    bool unread = false, big = false;
    for (int i = 0; i < n && !m_have_file && !net_cancel; i++) {
        gb_url_names(url, sizeof url, files[i].file_id);
        if (mod_get(url, 1024 * 1024, &body, &len)) { unread = true; continue; }
        if (gb_names_are_pack(body, len)) {
            if (files[i].size > 0x7FFF0000LL) big = true;          /* file positions are 32 bits here */
            else { m_file = files[i]; m_have_file = true; }
        }
        free(body);
    }
    if (!m_have_file) snprintf(m_why, sizeof m_why, "%s",
        big ? "This mod is over 2 GB, which is too big to install from here." :
        unread ? "GameBanana did not answer. Go back and open the mod again." :
        n > 0 ? "This mod is not packed for Riivolution, so it cannot be installed from here." : "This mod has no file that can be installed from here.");
    gb_url_about(url, sizeof url, m_cur.id);
    if (!net_cancel && mod_get(url, 256 * 1024, &body, &len) == 0) { gb_parse_about(body, len, m_about, sizeof m_about); free(body); }
    job_err[0] = 0;
    return 0;
}

static void mod_app(App *a)
{
    memset(a, 0, sizeof *a);
    snprintf(a->id, sizeof a->id, "gbmod-%d", m_cur.id);
    snprintf(a->name, sizeof a->name, "%.39s", m_cur.name);
    snprintf(a->version, sizeof a->version, "%lld", m_file.file_id);
}

static int mods_install_job(void)
{
    char url[120];
    job_phase = 1; job_got = 0; job_total = (double)m_file.size;
    remove(MOD_PKG);
    gb_url_download(url, sizeof url, m_file.file_id);
    int rc = http_save(url, MOD_PKG, dl_prog, job_err, sizeof job_err);
    if (rc) { remove(MOD_PKG); return rc; }
    if (net_cancel) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Stopped"); return -404; }
    job_phase = 2; job_got = 0; job_total = -1;
    char h[65]; int r = md5_file(MOD_PKG, h, &net_cancel, sha_prog);
    if (r == -2) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Stopped"); return -404; }
    if (r) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Cannot read the download from the SD card"); return -401; }
    if (strcmp(h, m_file.md5)) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "The download does not match GameBanana's checksum, so nothing was installed."); return -701; }
    job_phase = 3; job_df = 0; job_tf = 0;
    static App a; mod_app(&a);
    InstTx *tx = inst_begin(&a);
    if (!tx) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Cannot write to the SD card"); return -401; }
    ZipInfo zi; r = modx_extract(MOD_PKG, SD_ROOT, inst_foreign, inst_log, tx, unz_prog, &net_cancel, &zi);
    remove(MOD_PKG);
    if (r) { inst_undo(tx); snprintf(job_err, sizeof job_err, "%s", zi.err); return strcmp(zi.err, "Stopped") ? -702 : -404; }
    if (!inst_commit(tx, &a, job_err, sizeof job_err)) return -401;
    return 0;
}
