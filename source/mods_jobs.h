/* The Mods screens' downloads. They run on the job thread. Included once by main.c. */
#define MOD_MAX 300
#define MOD_PKG P_MOD_PKG

static GbMod m_list[MOD_MAX]; static int m_n, m_page; static bool m_stale = true;   /* m_stale: ask GameBanana again */
static GbMod m_cur; static GbFile m_file; static bool m_have_file; static char m_why[100], m_about[760];
static char mq[40];                                     /* what the Mods tab is searching for */

static int mod_get(const char *url, size_t max, char **out, size_t *len)
{
    *out = NULL; *len = 0;
    return http_get(url, max, (u8 **)out, len, NULL, job_err, sizeof job_err);
}

/* Fetches the whole list. It arrives 15 mods at a time. */
static int mods_list_job(void)
{
    bool more = true; m_n = extra_list(m_list, MOD_MAX);
    for (int page = 1; page <= 30 && more && m_n < MOD_MAX && !net_cancel; page++) {
        char url[300], *body; size_t len;
        gb_url_list(url, sizeof url, page);
        int rc = mod_get(url, 1024 * 1024, &body, &len);
        if (rc) return rc;
        int k = gb_parse_list(body, len, m_list, m_n, MOD_MAX, &more);
        free(body);
        if (k < 0) { snprintf(job_err, sizeof job_err, "GameBanana's answer couldn't be read"); return -201; }
        m_n += k;
    }
    if (!net_cancel) m_stale = false;
    return 0;
}

/* A mod that is not on GameBanana: its file is asked about at MEGA, its description read from its makers' page. */
static int extra_info_job(const Extra *e)
{
    static MegaFile mf;
    int rc = mega_info(e->handle, e->key, &mf, job_err, sizeof job_err);
    if (rc) snprintf(m_why, sizeof m_why, "%.99s", job_err);
    else if (mf.size > 0x7FFF0000LL) snprintf(m_why, sizeof m_why, "This mod is over 2 GB, which is too big to install from here.");
    else {
        memset(&m_file, 0, sizeof m_file); m_have_file = true;
        m_file.size = m_file.file_id = mf.size;                 /* a new upload has another size */
        extra_version(mf.name, m_file.version, sizeof m_file.version);
    }
    char *body; size_t len;
    if (!net_cancel && mod_get(e->page, 256 * 1024, &body, &len) == 0) {
        char *p = strstr(body, e->after), *a = p ? strstr(p + strlen(e->after), e->from) : NULL, *b = a ? strstr(a, e->until) : NULL;
        if (b) { *b = 0; gb_html_text(a, m_about, sizeof m_about); }
        free(body);
    }
    job_err[0] = 0;
    return 0;
}

/* Finds the newest file of the mod that holds a Riivolution XML, and the description. */
static int mods_info_job(void)
{
    char url[300], *body; size_t len;
    m_have_file = false; m_why[0] = 0; m_about[0] = 0;
    if (extra_of(&m_cur)) return extra_info_job(extra_of(&m_cur));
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
        unread ? "GameBanana didn't answer. Go back and open the mod again." :
        n > 0 ? "This mod isn't packed for Riivolution, so it can't be installed from here." : "This mod has no file that can be installed from here.");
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
    const Extra *e = extra_of(&m_cur);
    int rc; bool whole = true;
    if (e) {
        static MegaFile mf;
        rc = mega_info(e->handle, e->key, &mf, job_err, sizeof job_err);    /* MEGA's download addresses do not last */
        MegaDec *dec = rc ? NULL : mega_dec_new(e->key);
        if (dec) {
            HttpReq q; memset(&q, 0, sizeof q); q.method = "GET"; q.url = mf.url; q.save_path = MOD_PKG; q.prog = dl_prog;
            q.err = job_err; q.errlen = sizeof job_err; q.filter = mega_dec_feed; q.filter_ctx = dec;
            rc = http_do(&q);
            whole = mega_dec_end(dec);
        } else if (!rc) { snprintf(job_err, sizeof job_err, "Out of memory"); rc = -601; }
    } else {
        gb_url_download(url, sizeof url, m_file.file_id);
        rc = http_save(url, MOD_PKG, dl_prog, job_err, sizeof job_err);
    }
    if (rc) { remove(MOD_PKG); return rc; }
    if (net_cancel) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Stopped"); return -404; }
    int r;
    if (e && !whole) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "The download doesn't match the maker's file, so nothing was installed."); return -701; }
    if (!e) {
    job_phase = 2; job_got = 0; job_total = -1;
    char h[65]; r = md5_file(MOD_PKG, h, &net_cancel, sha_prog);
    if (r == -2) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Stopped"); return -404; }
    if (r) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Can't read the download from the drive"); return -401; }
    if (strcmp(h, m_file.md5)) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "The download doesn't match GameBanana's checksum, so nothing was installed."); return -701; }
    }
    job_phase = 3; job_df = 0; job_tf = 0;
    static App a; mod_app(&a);
    InstTx *tx = inst_begin(&a);
    if (!tx) { remove(MOD_PKG); snprintf(job_err, sizeof job_err, "Can't write to the drive"); return -401; }
    ZipInfo zi; modx_sd = e != NULL; r = modx_extract(MOD_PKG, mod_drive(), inst_foreign, inst_log, tx, unz_prog, &net_cancel, &zi);
    remove(MOD_PKG);
    if (r) { inst_undo(tx); snprintf(job_err, sizeof job_err, "%s", zi.err); return strcmp(zi.err, "Stopped") ? -702 : -404; }
    if (!inst_commit(tx, &a, job_err, sizeof job_err)) return -401;
    return 0;
}
