/* Drawing, text and input plumbing for Depanneur. Included once by main.c. */
enum { F_LOGO, F_BOLD, F_SEMI };
static FT_Library ft;
static FT_Face faces[3];
static int cur_face = -1, cur_size = -1;

static void set_face(int f, int sz)
{
    if (f != cur_face || sz != cur_size) { FT_Set_Pixel_Sizes(faces[f], 0, sz); cur_face = f; cur_size = sz; }
}

/* Loading and rendering a glyph through FreeType is slow on the Wii (tens of microseconds or more each),
   so every glyph is loaded once per font and size and then kept. Text is built from these saved copies. */
typedef struct { unsigned char *bm; short w, h, left, top, adv; } Glyph;
#define GSZ 40
static Glyph gcache[3][GSZ][128];
static bool gdone[3][GSZ][128];

static const Glyph *get_glyph(int f, int sz, unsigned char ch)
{
    static Glyph tmp;                                  /* for anything outside the cache */
    bool cacheable = sz < GSZ && ch < 128;
    if (cacheable && gdone[f][sz][ch]) return &gcache[f][sz][ch];
    Glyph *g = cacheable ? &gcache[f][sz][ch] : &tmp;
    memset(g, 0, sizeof *g);
    set_face(f, sz);
    if (f == F_LOGO) { FT_Matrix sh = { 0x10000, 0x3000, 0, 0x10000 }; FT_Set_Transform(faces[f], &sh, NULL); }   /* the logo face is slanted */
    FT_Error fe = FT_Load_Char(faces[f], ch, FT_LOAD_RENDER);
    if (f == F_LOGO) FT_Set_Transform(faces[f], NULL, NULL);
    if (!fe) {
        FT_GlyphSlot sl = faces[f]->glyph;
        g->adv = sl->advance.x >> 6; g->w = sl->bitmap.width; g->h = sl->bitmap.rows;
        g->left = sl->bitmap_left; g->top = sl->bitmap_top;
        if (g->w && g->h) {
            g->bm = malloc((size_t)g->w * g->h);
            if (g->bm) for (int r = 0; r < g->h; r++) memcpy(g->bm + r * g->w, sl->bitmap.buffer + r * sl->bitmap.pitch, g->w);
        }
    }
    if (cacheable) gdone[f][sz][ch] = true;
    return g;
}

/* Text widths are remembered too, by (font, size, text). */
typedef struct { unsigned long long key; short w; } WEnt;
static WEnt wcache[2048];

static float tw(int f, int sz, const char *s)
{
    unsigned long long k = 1469598103934665603ULL ^ (unsigned)(f * 131 + sz);
    for (const char *p = s; *p; p++) { k ^= (unsigned char)*p; k *= 1099511628211ULL; }
    if (!k) k = 1;
    WEnt *e = &wcache[(k >> 7) & 2047];
    if (e->key == k) return e->w;
    int w = 0;
    for (const char *p = s; *p; p++) w += get_glyph(f, sz, (unsigned char)*p)->adv;
    e->key = k; e->w = (short)w;
    return w;
}

static void fit(char *out, size_t cap, int f, int sz, const char *s, float maxw)
{
    snprintf(out, cap, "%s", s);
    if (tw(f, sz, out) <= maxw) return;
    size_t n = strlen(out);
    while (n > 1) {
        n--;
        char t[96]; snprintf(t, sizeof t, "%.*s...", (int)n, s);
        if (tw(f, sz, t) <= maxw) { snprintf(out, cap, "%s", t); return; }
    }
}

typedef struct { u32 hash; u8 f, sz; char *s; GRRLIB_texImg *tex; int w, h, asc;  int over; } TEnt;
#define MAXT 420
static TEnt tcache[MAXT];
static int ntc = 0;

static u32 hash_str(const char *s, int f, int sz)
{
    u32 h = 2166136261u ^ (f * 131 + sz);
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

static void tcache_purge(void)
{
    for (int i = 0; i < ntc; i++) { GRRLIB_FreeTexture(tcache[i].tex); free(tcache[i].s); }
    ntc = 0;
}

static TEnt *tget(int f, int sz, const char *s)
{
    u32 h = hash_str(s, f, sz);
    for (int i = 0; i < ntc; i++)
        if (tcache[i].hash == h && tcache[i].f == f && tcache[i].sz == sz && !strcmp(tcache[i].s, s)) return &tcache[i];
    if (ntc >= MAXT) return NULL;

    set_face(f, sz);
    FT_Face face = faces[f];
    int asc = (face->size->metrics.ascender + 63) >> 6;
    int desc = (-face->size->metrics.descender + 63) >> 6;
    int width = (int)tw(f, sz, s) + 10;
    int over = 0;                              /* accents on capitals can stand taller than the font says */
    for (const char *p = s; *p; p++) { const Glyph *g = get_glyph(f, sz, (unsigned char)*p); if (g->top - asc > over) over = g->top - asc; }
    int bw = (width + 3) & ~3, bh = ((over + asc + desc + 2) + 3) & ~3;
    GRRLIB_texImg *t = GRRLIB_CreateEmptyTexture(bw, bh);
    if (!t) return NULL;
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) GRRLIB_SetPixelTotexImg(x, y, t, 0xFFFFFF00);
    int pen = 3;
    for (const char *p = s; *p; p++) {
        const Glyph *g = get_glyph(f, sz, (unsigned char)*p);
        int gx = pen + g->left, gy = over + asc - g->top;
        for (int r = 0; r < g->h; r++)
            for (int c = 0; c < g->w; c++) {
                int px = gx + c, py = gy + r;
                if (px < 0 || py < 0 || px >= bw || py >= bh) continue;
                unsigned a = g->bm[r * g->w + c];
                if (a) GRRLIB_SetPixelTotexImg(px, py, t, 0xFFFFFF00 | a);
            }
        pen += g->adv;
    }
    GRRLIB_FlushTex(t);
    TEnt *e = &tcache[ntc++];
    e->hash = h; e->f = f; e->sz = sz; e->s = strdup(s); e->tex = t; e->w = pen; e->h = asc + desc; e->asc = asc; e->over = over;
    return e;
}

/* ------------------------------------------------------------------ drawing helpers */

static inline float X(float x) { return x + OFX; }
static void rect(float x, float y, float w, float h, u32 c) { GRRLIB_Rectangle(X(x), y, w, h, c, true); }

/* Round shapes come from small disc textures made once per radius. Each edge texel holds how much of the pixel the
   circle covers, which gives smooth edges without screen anti-aliasing. Texture sides are multiples of 4, as GX needs. */
#define MAXR 32
static GRRLIB_texImg *discs[MAXR + 1];
static GRRLIB_texImg *disc(int r)
{
    if (discs[r]) return discs[r];
    int s = (2 * r + 3) & ~3;
    GRRLIB_texImg *t = GRRLIB_CreateEmptyTexture(s, s);
    if (!t) return NULL;
    for (int y = 0; y < s; y++)
        for (int x = 0; x < s; x++) {
            int in = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) {
                    float dx = x + (i + 0.5f) / 4 - r, dy = y + (j + 0.5f) / 4 - r;
                    if (dx * dx + dy * dy <= (float)r * r) in++;
                }
            GRRLIB_SetPixelTotexImg(x, y, t, 0xFFFFFF00 | (u32)(in * 255 / 16));
        }
    GRRLIB_FlushTex(t);
    return discs[r] = t;
}

static void circ(float cx, float cy, float r, u32 c)
{
    int ir = (int)(r + 0.5f); if (ir < 1) ir = 1; if (ir > MAXR) ir = MAXR;
    GRRLIB_texImg *t = disc(ir);
    if (t) GRRLIB_DrawPart(floorf(X(cx) - ir + 0.5f), floorf(cy - ir + 0.5f), 0, 0, 2 * ir, 2 * ir, t, 0, 1, 1, c);
}

/* A rounded box: four quarter discs and three rectangles that do not overlap, so see-through colors stay even. */
static void rrect(float x, float y, float w, float h, float r, u32 c)
{
    float x0 = floorf(X(x) + 0.5f), x1 = floorf(X(x + w) + 0.5f), y0 = floorf(y + 0.5f), y1 = floorf(y + h + 0.5f);
    float bw = x1 - x0, bh = y1 - y0;
    int ir = (int)(r + 0.5f);
    if (ir > bh / 2) ir = (int)(bh / 2);
    if (ir > bw / 2) ir = (int)(bw / 2);
    if (ir > MAXR) ir = MAXR;
    GRRLIB_texImg *t = ir > 0 ? disc(ir) : NULL;
    if (!t) { GRRLIB_Rectangle(x0, y0, bw, bh, c, true); return; }
    GRRLIB_DrawPart(x0,      y0,      0,  0,  ir, ir, t, 0, 1, 1, c);
    GRRLIB_DrawPart(x1 - ir, y0,      ir, 0,  ir, ir, t, 0, 1, 1, c);
    GRRLIB_DrawPart(x0,      y1 - ir, 0,  ir, ir, ir, t, 0, 1, 1, c);
    GRRLIB_DrawPart(x1 - ir, y1 - ir, ir, ir, ir, ir, t, 0, 1, 1, c);
    if (bw > 2 * ir) { GRRLIB_Rectangle(x0 + ir, y0, bw - 2 * ir, ir, c, true); GRRLIB_Rectangle(x0 + ir, y1 - ir, bw - 2 * ir, ir, c, true); }
    if (bh > 2 * ir) GRRLIB_Rectangle(x0, y0 + ir, bw, bh - 2 * ir, c, true);
}

static void text(int f, int sz, const char *s, float x, float y, u32 col, const char *anchor)
{
    if (!s[0]) return;
    TEnt *e = tget(f, sz, s);
    if (!e) return;
    float dx = x, dy = y;
    if (anchor[0] == 'm') dx -= e->w / 2.0f; else if (anchor[0] == 'r') dx -= e->w;
    if (anchor[1] == 'm') dy -= e->h / 2.0f; else if (anchor[1] == 's') dy -= e->asc;
    GRRLIB_DrawImg(floorf(X(dx) - 1), floorf(dy) - e->over, e->tex, 0, 1, 1, col);
}

/* ------------------------------------------------------------------ input */
static float px = 320, py = 240;           /* pointer, content space */
static bool pad_has_pointer; static float pad_ir_x, pad_ir_y;
static float pang = 0;                     /* hand tilt in degrees: follows how far the Wii Remote is rolled */
static bool pvalid = false;
static u32 pressed = 0, held = 0;
static bool clickA = false;

/* Every widget that tests the pointer is remembered for one frame, so the arrow keys can jump the pointer to the next widget. */
typedef struct { float x, y, w, h; } Rect;
static Rect reg[2][160]; static int reg_n[2], reg_base[2], reg_cur;
static u32 hover_key;
static bool kbd_nav_on; static float nav_ir_x, nav_ir_y, last_ir_x, last_ir_y; static bool last_ir_ok;
static bool hit(float x, float y, float w, float h)
{
    Rect *r = reg[reg_cur]; int n = reg_n[reg_cur];
    if (w < 700 || h < 300) { if (!(n && r[n - 1].x == x && r[n - 1].y == y && r[n - 1].w == w && r[n - 1].h == h) && n < 160) { r[n].x = x; r[n].y = y; r[n].w = w; r[n].h = h; reg_n[reg_cur] = n + 1; } }
    bool in = pvalid && px >= x && px < x + w && py >= y && py < y + h;
    if (in && (w < 700 || h < 300)) hover_key = ((u32)(int)x * 73856093u) ^ ((u32)(int)y * 19349663u) ^ ((u32)(int)w * 83492791u);
    return in;
}

/* 0 to 1 for each widget: moves quickly toward 1 while pointed at and back to 0 after, slowing as it arrives. */
static int sfx_kind = -1;                  /* sound chosen this frame; played once at the end of the frame */
static bool sfx_explicit = false;
static void sfx_note(int kind) { sfx_kind = kind; sfx_explicit = true; }
static bool click(float x, float y, float w, float h)
{
    if (!(clickA && hit(x, y, w, h))) return false;
    if (!sfx_explicit) sfx_kind = SFX_SELECT;
    return true;
}

/* USB keyboard (libwiikeyboard). Arrow keys act like the D-pad and typed characters go to the text screen; Esc, Page Up/Down, Space and / are handled in kbd_apply. */
static bool kbd_on, kbd_seen, kbd_new; static u16 kq[24];
/* Keys that are down (or were just tapped) are remembered so the on-screen keyboard can light the same key. */
typedef struct { u8 code; u16 sym; int t; bool down; } LitKey;
static LitKey lit_keys[8]; static u16 kbd_mods; static bool shift_l, shift_r;   /* shift keys are HID codes 225 and 229 */
static void lit_age(void) { for (int i = 0; i < 8; i++) if (lit_keys[i].sym && !lit_keys[i].down && --lit_keys[i].t <= 0) lit_keys[i].sym = 0; }
static void lit_event(const keyboard_event *e, bool dn)
{
    int free_i = -1;
    for (int i = 0; i < 8; i++) {
        if (lit_keys[i].sym && lit_keys[i].code == e->keycode) { if (dn) { lit_keys[i].sym = e->symbol; lit_keys[i].t = 8; lit_keys[i].down = true; } else { lit_keys[i].down = false; if (lit_keys[i].t < 6) lit_keys[i].t = 6; } return; }
        if (!lit_keys[i].sym && free_i < 0) free_i = i;
    }
    if (dn && free_i >= 0 && e->symbol) { lit_keys[free_i].code = e->keycode; lit_keys[free_i].sym = e->symbol; lit_keys[free_i].t = 8; lit_keys[free_i].down = true; }
}
static bool kbd_lit_sym(u16 a, u16 b) { for (int i = 0; i < 8; i++) if (lit_keys[i].sym && (lit_keys[i].sym == a || (b && lit_keys[i].sym == b))) return true; return false; }
static bool kbd_lit_ch(char c)
{
    for (int i = 0; i < 8; i++) { u16 y = lit_keys[i].sym; if (!y || y > 126) continue; if (tolower((int)y) == tolower((int)(unsigned char)c)) return true; }
    return false;
}
static bool kbd_shift_down(void) { return shift_l || shift_r || (kbd_mods & (MOD_SHIFT_L | MOD_SHIFT_R | MOD_SHIFTLOCK | MOD_CAPSLOCK)) || kbd_lit_sym(KS_Shift_L, KS_Shift_R); }
 static int kq_n; static u32 kbd_press, kbd_hold; static u8 arrow_code[4];
static const u32 ARROW_BTN[4] = { WPAD_BUTTON_UP, WPAD_BUTTON_DOWN, WPAD_BUTTON_LEFT, WPAD_BUTTON_RIGHT };
static const u16 ARROW_SYM[4] = { KS_Up, KS_Down, KS_Left, KS_Right };
static void kbd_poll(void)
{
    kbd_press = 0; kq_n = 0;
    lit_age();
    if (!kbd_on) return;
    keyboard_event ke;
    for (int n = 0; n < 32 && KEYBOARD_GetEvent(&ke); n++) {
        if (ke.type == KEYBOARD_CONNECTED) { kbd_seen = true; kbd_new = true; continue; }
        if (ke.type == KEYBOARD_DISCONNECTED) { kbd_hold = 0; kbd_mods = 0; shift_l = shift_r = false; memset(lit_keys, 0, sizeof lit_keys); continue; }
        bool dn = ke.type == KEYBOARD_PRESSED;
        kbd_mods = ke.modifiers; lit_event(&ke, dn);
        if (ke.keycode == 225) shift_l = dn; else if (ke.keycode == 229) shift_r = dn;
        for (int i = 0; i < 4; i++) {
            if (dn && ke.symbol == ARROW_SYM[i]) { arrow_code[i] = ke.keycode; kbd_hold |= ARROW_BTN[i]; kbd_press |= ARROW_BTN[i]; }
            else if (!dn && (kbd_hold & ARROW_BTN[i]) && ke.keycode == arrow_code[i]) kbd_hold &= ~ARROW_BTN[i];
        }
        if (!dn || !ke.symbol || (ke.modifiers & (MOD_CONTROL_L | MOD_CONTROL_R)) || kq_n >= (int)(sizeof kq / sizeof kq[0])) continue;
        kq[kq_n++] = ke.symbol;
    }
}

static bool pad_used;              /* a controller with sticks did something this frame */
static void read_input(void)
{
    reg_cur ^= 1; reg_n[reg_cur] = 0; reg_base[reg_cur] = 0;
    hover_key = 0;
    Pads pad;
    pads_read(&pad);
    pressed = pad.down;
    held = pad.held;
    pad_used = pad.used;
    kbd_poll();
    clickA = (pressed & WPAD_BUTTON_A) != 0;
    ir_t ir;
    memset(&ir, 0, sizeof ir);
    for (int c = 0; c < WPAD_MAX_WIIMOTES && !ir.valid; c++) WPAD_IR(c, &ir);     /* any remote can point */
    last_ir_ok = ir.valid; if (ir.valid) { last_ir_x = ir.x; last_ir_y = ir.y; }
    /* A controller with sticks takes the pointer over until a pointing Wii Remote is moved again. */
    if (pad.used) {
        if (!pad_has_pointer) { pad_ir_x = ir.valid ? ir.x : -9999; pad_ir_y = ir.valid ? ir.y : -9999; }
        pad_has_pointer = true;
        if (pad.x || pad.y) kbd_nav_on = false;
    }
    if (pad_has_pointer && ir.valid && fabsf(ir.x - pad_ir_x) + fabsf(ir.y - pad_ir_y) > 24) pad_has_pointer = false;
    if (ir.valid && !pad_has_pointer) {
        float l = -mx, r = W + mx, t = -my, b = 480 + my;
        if (kbd_nav_on && fabsf(ir.x - nav_ir_x) + fabsf(ir.y - nav_ir_y) > 24) kbd_nav_on = false;   /* the Wii Remote moved, so it takes the pointer back */
        if (!kbd_nav_on) {
        px = l + ir.x / 640.0f * (r - l) - OFX;
        py = t + ir.y / 480.0f * (b - t);
        }
        float a = ir.angle; if (a > 180) a -= 360; if (a < -180) a += 360;          /* the angle is jittery, so ease toward it */
        float d = a - pang; if (d > 180) d -= 360; if (d < -180) d += 360;
        pang += d * 0.3f; if (pang > 90) pang = 90; if (pang < -90) pang = -90;
        pvalid = true;
    } else {
        pang *= 0.8f;
        /* no pointer: D-pad drives a virtual one */
        if (held & (WPAD_BUTTON_LEFT | WPAD_BUTTON_RIGHT | WPAD_BUTTON_UP | WPAD_BUTTON_DOWN)) kbd_nav_on = false;
        if (held & WPAD_BUTTON_LEFT)  px -= 6;
        if (held & WPAD_BUTTON_RIGHT) px += 6;
        if (held & WPAD_BUTTON_UP)    py -= 6;
        if (held & WPAD_BUTTON_DOWN)  py += 6;
        px += pad.x * fabsf(pad.x) * 10;          /* squared, so small tilts give fine control */
        py += pad.y * fabsf(pad.y) * 10;
        px = px < 0 ? 0 : px > W ? W : px;
        py = py < 0 ? 0 : py > 480 ? 480 : py;
        pvalid = true;
    }
}
