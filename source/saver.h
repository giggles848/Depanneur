/* The screensaver: the name bounces around a black screen and changes color at every bounce. It moves the way
   BounceWii by Greeg0 does (two pixels a frame on each axis, random start, colors in turn); this code was written separately. */
#define SAVER_FADE 2.0f            /* seconds the screensaver takes to fade in over the app */
#define SAVER_W 224                /* size of data/saver_logo.png ... */
#define SAVER_H 35                 /* ... and of the lettering in it, which is what hits the edges */

static bool saver_on;
static float saver_age;            /* seconds since the wait ran out */
static u64 last_input, last_frame;
static GRRLIB_texImg *T_saver;
static float sv_x, sv_y, sv_dx, sv_dy;
static int sv_col;

static const u32 SAVER_COLOURS[] = {
    0x800000FF, 0x008000FF, 0x808000FF, 0x000080FF, 0x800080FF, 0x008080FF, 0x808080FF, 0xFF0000FF,
    0x00FF00FF, 0xFFFF00FF, 0xC0C0C0FF, 0x0000FFFF, 0xFF00FFFF, 0x00FFFFFF, 0xFFFFFFFF,
};
#define SAVER_NCOL ((int)(sizeof SAVER_COLOURS / sizeof SAVER_COLOURS[0]))

static void saver_start(void)
{
    if (!T_saver) T_saver = ld(saver_logo_png);
    srand((unsigned)gettime());
    sv_x = rand() % (int)(W - SAVER_W); sv_y = rand() % (480 - SAVER_H);
    sv_dx = rand() & 1 ? 1 : -1; sv_dy = rand() & 1 ? 1 : -1;
    sv_col = rand() % SAVER_NCOL;
}

/* One frame: moves the logo and draws it. fade runs from 0 to 1 while the screen goes black. */
static void saver_draw(float dt, float fade)
{
    if (fade > 1) fade = 1;
    float step = dt * 60.0f * 2.0f;                         /* two pixels a frame, the same speed at 50 Hz */
    float right = W - SAVER_W, bottom = 480 - SAVER_H;
    sv_x += sv_dx * step * (W / 640.0f); sv_y += sv_dy * step;
    bool bounced = false;
    if (sv_x <= 0) { sv_x = 0; sv_dx = 1; bounced = true; }
    if (sv_x >= right) { sv_x = right; sv_dx = -1; bounced = true; }
    if (sv_y <= 0) { sv_y = 0; sv_dy = 1; bounced = true; }
    if (sv_y >= bottom) { sv_y = bottom; sv_dy = -1; bounced = true; }
    if (bounced) sv_col = (sv_col + 1) % SAVER_NCOL;        /* once, also when it hits a corner */
    GRRLIB_Rectangle(-mx - 4, -my - 4, W + 2 * mx + 8, 480 + 2 * my + 8, RGBA(0, 0, 0, (int)(255 * fade)), true);
    if (T_saver) GRRLIB_DrawImg(X(sv_x), sv_y, T_saver, 0, 1, 1, (SAVER_COLOURS[sv_col] & 0xFFFFFF00u) | (u32)(255 * fade));
}

/* Runs right after the controllers are read. The press or movement that wakes the screen does nothing else.
   can_start is false while something is loading or downloading. */
static void saver_check(bool can_start)
{
    static float ref_x = -9999, ref_y = -9999;
    u64 now_t = gettime();
    if (!saver_on && (!set_saver || !can_start)) { last_input = now_t; return; }
    bool moved = false;
    if (last_ir_ok && fabsf(last_ir_x - ref_x) + fabsf(last_ir_y - ref_y) > 24) {   /* a resting remote jitters a little */
        moved = true; ref_x = last_ir_x; ref_y = last_ir_y;
    }
    bool used = moved || pressed || held || pad_used || kbd_press || kq_n;
    if (!used) {
        if (!saver_on && diff_sec(last_input, now_t) >= (u32)set_saver * 60) { saver_on = true; saver_age = 0; saver_start(); }
        return;
    }
    last_input = now_t;
    if (!saver_on) return;
    saver_on = false;
    pressed = held = 0; clickA = false; kbd_press = 0; kq_n = 0;
}
