/* volume: shows the CIC's volume on the screen, as a small panel or as a wide modern bar */
/* usage: volume LOG OWNFILE /proc/<pid>...  or  volume --off LOG OWNFILE */
typedef struct FILE FILE;
extern FILE *fopen(const char *, const char *);
extern int fprintf(FILE *, const char *, ...);
extern int fflush(FILE *);
extern int fclose(FILE *);
extern char *fgets(char *, int, FILE *);
extern int sprintf(char *, const char *, ...);
extern void *memset(void *, int, unsigned long);
extern int unlink(const char *);
extern int access(const char *, int);
extern long time(long *);
extern int usleep(unsigned);
extern void (*signal(int, void (*)(int)))(int);
extern int open64(const char *, int, ...);
extern int close(int);
extern int read(int, void *, unsigned);
extern long long lseek64(int, long long, int);
extern int devctl(int, int, void *, unsigned, int *);
extern int *__get_errno_ptr(void);

extern int gf_dev_attach(void **, const char *, void *);
extern void gf_dev_detach(void *);
extern int gf_display_attach(void **, void *, unsigned, void *);
extern void gf_display_detach(void *);
extern int gf_display_get_layer_order(void *, unsigned, unsigned *);
extern int gf_display_set_layer_order(void *, unsigned *, unsigned);
extern int gf_layer_attach(void **, void *, unsigned, unsigned);
extern void gf_layer_detach(void *);
extern int gf_layer_query_state(void *, void *);
extern void gf_layer_enable(void *);
extern void gf_layer_disable(void *);
extern void gf_layer_set_surfaces(void *, void **, int);
extern void gf_layer_set_src_viewport(void *, int, int, int, int);
extern void gf_layer_set_dst_viewport(void *, int, int, int, int);
extern void gf_layer_set_blending(void *, const void *);
extern void gf_layer_set_chroma(void *, const void *);
extern int gf_layer_update(void *, unsigned);
extern int gf_surface_create_layer(void **, void **, int, int, int, int, unsigned, void *, unsigned);
extern void gf_surface_free(void *);
extern int gf_context_create(void **);
extern void gf_context_free(void *);
extern int gf_context_set_surface(void *, void *);
extern void gf_context_set_fgcolor(void *, unsigned);
extern int gf_draw_begin(void *);
extern void gf_draw_end(void *);
extern int gf_draw_flush(void *);
extern void gf_draw_rect(void *, int, int, int, int);

#define MAXL 8
#define CAPTURE 6 /* camera, video and CarPlay: never touched */
#define FMT 0x1420 /* BGRA8888 */

static FILE *lg;
static int loglines;
#define LOG(...) do { if (lg && loglines < 1500) { ++loglines; fprintf(lg, __VA_ARGS__); fflush(lg); } } while (0)

static volatile int stopping;
static void on_signal(int s) { (void)s; stopping = 1; }
static unsigned le32(const unsigned char *p) { return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }

/* ---------- reading the volume ---------- */

#define V_HEADER 0x8040000u
#define V_CODE 0x466444u /* code size in the header, at +0x84 */
#define V_DATA 0x84a7444u /* where the data starts, in the header at +0x9c */
#define V_CLASS 0x83f346cu /* first word of the saved setting that holds the volume */
#define V_ID 0x10017u /* at +0x08 */
#define V_TAG 0x73726550u /* "Pers" at +0x3c */
#define V_VOL 0x54u /* volume, 2 bytes */
#define V_TOP 62 /* highest volume, found on the bench */
#define M_CLASS 0x842fb80u /* first word of the saved setting that says if the sound is on */
#define M_STATE 0x4cu /* 4 = muted */
#define M_VOL 0x60u /* live volume, only right once it has moved */
#define DCMD_NAME 0x40100803
#define DCMD_MAPINFO 0x40300802 /* 48 bytes each: address, size, flags */
#define MAXMAP 1200

static int as = -1;
static unsigned vobj, mobj;
static int muted;
static unsigned char chunk[32768 + 8] __attribute__((aligned(8)));
static unsigned char maps[MAXMAP * 48] __attribute__((aligned(8)));

static int peek(unsigned at, void *to, unsigned n)
{
    if (lseek64(as, (long long)at, 0) != (long long)at) return -1;
    return read(as, to, n) == (int)n ? 0 : -1;
}

static int ends_with(const char *s, const char *e)
{
    int a = 0, b = 0;
    while (s[a]) ++a;
    while (e[b]) ++b;
    if (b > a) return 0;
    for (a -= b; *e; ++e, ++a) if (s[a] != *e) return 0;
    return 1;
}

static int known_program(const char *proc) /* 1 = BMW's main program, the version we know */
{
    static unsigned char nm[520] __attribute__((aligned(8)));
    char path[64];
    const char *name;
    int i, rc;
    for (i = 0; proc[i]; ++i) if (i > 40) return 0;
    sprintf(path, "%s/as", proc);
    if ((as = open64(path, 0)) < 0) { LOG("%s: open errno %d\n", proc, *__get_errno_ptr()); return 0; }
    memset(nm, 0, sizeof nm);
    rc = devctl(as, DCMD_NAME, nm, 513, 0);
    name = rc == 0 && nm[8] ? (const char *)nm + 8 : "?";
    if (name[0] != '?' && !ends_with(name, "Root")) { LOG("%s: %s\n", proc, name); close(as); as = -1; return 0; }
    /* header first: in other programs nothing else is read */
    memset(chunk, 0, 0xa0);
    rc = peek(V_HEADER, chunk, 0xa0);
    LOG("%s: %s read %d header %08x code size %08x data %08x\n", proc, name, rc, le32(chunk), le32(chunk + 0x84), le32(chunk + 0x9c));
    if (rc == 0 && le32(chunk) == 0x464c457fu && le32(chunk + 0x84) == V_CODE && le32(chunk + 0x9c) == V_DATA) return 1;
    close(as); as = -1;
    return 0;
}

static int volume_at(unsigned obj) /* -1 = not the volume setting (any more) */
{
    unsigned char b[V_VOL + 2] __attribute__((aligned(8)));
    int v;
    if (peek(obj, b, sizeof b) != 0 || le32(b) != V_CLASS || le32(b + 8) != V_ID || le32(b + 0x3c) != V_TAG) return -1;
    v = b[V_VOL] | b[V_VOL + 1] << 8;
    return v > V_TOP ? -1 : v;
}

static int mute_at(unsigned obj, int *vol) /* the state byte, or -1 = not that setting (any more) */
{
    unsigned char b[M_VOL + 4] __attribute__((aligned(8)));
    if (peek(obj, b, sizeof b) != 0 || le32(b) != M_CLASS || le32(b + 8) != V_ID) return -1;
    *vol = b[M_VOL];
    return b[M_STATE];
}

static unsigned find_volume(void) /* searches the main program's own memory, never devices */
{
    int n = 0, i, rc, areas = 0, bad = 0, mv;
    unsigned found = 0, total = 0;
    rc = devctl(as, DCMD_MAPINFO, maps, sizeof maps, &n);
    if (rc != 0 || n <= 0) { LOG("memory list rc=%d n=%d\n", rc, n); return 0; }
    if (n > MAXMAP) n = MAXMAP;
    for (i = 0; i < n && !stopping; ++i) {
        const unsigned char *m = maps + i * 48;
        unsigned at = le32(m), size = le32(m + 8), flags = le32(m + 16), o;
        if (le32(m + 4) || le32(m + 12) || size > 0x8000000u || (at & 3)) continue;
        /* private, not a device, read + write, not a stack */
        if ((flags & 3) != 2 || (flags & 0x10000) || (flags & 0x300) != 0x300 || (flags & 0x1000)) continue;
        if (total + size > 0x6000000u) continue;
        ++areas; total += size;
        for (o = 0; o < size && !stopping; o += 32768) {
            unsigned want = size - o > 32768 ? 32768 : size - o, k;
            if (peek(at + o, chunk, want) != 0) { if (++bad > 2000) break; continue; }
            for (k = 0; k + 4 <= want; k += 4) {
                unsigned w = *(const unsigned *)(const void *)(chunk + k);
                if (w == M_CLASS && mute_at(at + o + k, &mv) >= 0) {
                    LOG("sound setting at 0x%x: %d volume %d\n", at + o + k, mute_at(at + o + k, &mv), mv);
                    if (!mobj) mobj = at + o + k;
                }
                if (w != V_CLASS || found || volume_at(at + o + k) < 0) continue;
                found = at + o + k;
                LOG("volume setting at 0x%x: %d\n", found, volume_at(found));
            }
            usleep(2000); /* go easy on the CIC */
        }
    }
    LOG("searched %d areas, %u KB, unreadable %d\n", areas, total >> 10, bad);
    return found;
}

/* ---------- drawing ---------- */

static int modern, W, H; /* which bar, and the screen size */

#define PAD 14 /* panel edge to the icon and the track */
#define ICON_W 26
#define ICON_H 22
#define ICON_X (modern ? 18 : PAD)
#define ICON_Y ((BH - ICON_H) / 2)
#define WELL_W 246 /* sunken track */
#define WELL_H 14
#define WELL_X (ICON_X + ICON_W + 12)
#define WELL_Y ((BH - WELL_H) / 2)
#define INSET 2 /* well edge to the fill */
#define FILL_W (WELL_W - 2 * INSET)
#define FILL_H (WELL_H - 2 * INSET)
#define FILL_X (WELL_X + INSET)
#define FILL_Y (WELL_Y + INSET)
#define BW (modern ? W * 4 / 5 : WELL_X + WELL_W + PAD)
#define BH (modern ? 32 : 44)

#define PANEL_TOP 0x505256u /* CIC menu row: silver grey down to charcoal */
#define PANEL_BOTTOM 0x26282bu
#define PANEL_ALPHA 0xffu /* see-through panel: only once the layer blends by the picture's alpha */
#define FRAME 0x0d0e10u
#define BEVEL 0x8c8e93u /* light inner edge along the top */
#define TRACK 0x141518u
#define LIP 0x6c6e73u /* light edge under the well, so it looks sunken */
#define FILL_EDGE 0xffc985u /* CIC amber, lighter on the top edge like its selection outline */
#define FILL_TOP 0xf39b3fu
#define FILL_BOTTOM 0xd8731fu
#define MUTED_EDGE 0xb9bbbfu
#define MUTED_TOP 0x9d9fa3u
#define MUTED_BOTTOM 0x7e8084u
#define INK 0xffffffu
#define INK_MUTED 0xc6c8ccu

#define LINE_X (ICON_X + ICON_W + 14) /* the modern bar's track */
#define LINE_W (BW - LINE_X - 24)
#define LINE_H 6
#define LINE_Y ((BH - LINE_H) / 2)
#define PILL 0x1c1c1eu
#define RIM 0x48484au
#define LINE 0x48484au
#define LINE_FILL 0xffffffu
#define LINE_MUTED 0xa1a1a6u
#define CLEAR 0u /* the screen shows through this colour */

/* shapes in eighths of a pixel, sampled 4 x 4 per pixel for smooth edges */
#define SS 4
#define Q (2 * SS)
#define SAMPLES (SS * SS)
#define MID (ICON_H * Q / 2)
#define BODY_L (1 * Q)
#define CONE_L (6 * Q)
#define CONE_R (13 * Q)
#define BODY_HALF (7 * Q / 2)
#define CONE_HALF (9 * Q)
#define WAVE_X (10 * Q)
#define WAVE_R1 (15 * Q / 2)
#define WAVE_R2 (12 * Q)
#define WAVE_HALF Q /* half the stroke */
#define CROSS_X (41 * Q / 2)
#define CROSS_HALF (9 * Q / 2)
#define CROSS_THICK (7 * Q / 4) /* stroke across the diagonal */

struct state { int on, src[4], dst[4]; };
static struct layer { void *peek; struct state last; int known, avoid; } L[MAXL];
static void *own, *surf[2], *ctx;
static struct state was;
static int mine = -1, again, raised, nl, front, home = -1, visible = 1;
static const unsigned char opaque[40] __attribute__((aligned(8))) = {[16] = 0xff};
static const unsigned solid[4], see_through[4] = {1, CLEAR};

static void color(unsigned c) { gf_context_set_fgcolor(ctx, 0xff000000u | c); }
static void panel_color(unsigned c) { gf_context_set_fgcolor(ctx, PANEL_ALPHA << 24 | c); }

static void box(int x, int y, int w, int h)
{
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > BW || y + h > BH) return;
    gf_draw_rect(ctx, x, y, x + w - 1, y + h - 1);
}

static int dist(int a, int b) { return a < b ? b - a : a - b; }

static unsigned mix(unsigned from, unsigned to, int k, int n) /* k of n parts of the way */
{
    unsigned c = 0;
    int s;
    if (k == 0 || k == n) return k ? to : from;
    for (s = 0; s < 24; s += 8) {
        int a = from >> s & 0xff, b = to >> s & 0xff;
        c |= (unsigned)(a + (b - a) * k / n) << s;
    }
    return c;
}

static unsigned panel_at(int y) { return modern ? PILL : mix(PANEL_TOP, PANEL_BOTTOM, y, BH - 1); }

static unsigned fill_at(int row) /* colour of the fill on that row, the top row lighter */
{
    if (row == 0) return muted ? MUTED_EDGE : FILL_EDGE;
    return muted ? mix(MUTED_TOP, MUTED_BOTTOM, row - 1, FILL_H - 2) : mix(FILL_TOP, FILL_BOTTOM, row - 1, FILL_H - 2);
}

static int in_speaker(int x, int y)
{
    int dy = dist(y, MID);
    if (x >= BODY_L && x < CONE_L) return dy <= BODY_HALF;
    if (x < CONE_L || x > CONE_R) return 0;
    return dy * (CONE_R - CONE_L) <= BODY_HALF * (CONE_R - CONE_L) + (CONE_HALF - BODY_HALF) * (x - CONE_L);
}

static int in_ring(int d2, int r) { return d2 >= (r - WAVE_HALF) * (r - WAVE_HALF) && d2 <= (r + WAVE_HALF) * (r + WAVE_HALF); }

static int in_waves(int x, int y)
{
    int dx = x - WAVE_X, dy = y - MID, d2 = dx * dx + dy * dy;
    if (dx <= 0 || dist(dy, 0) * 4 > dx * 5) return 0; /* within about 50 degrees */
    return in_ring(d2, WAVE_R1) || in_ring(d2, WAVE_R2);
}

static int in_cross(int x, int y)
{
    int dx = dist(x, CROSS_X), dy = dist(y, MID);
    return dx <= CROSS_HALF && dy <= CROSS_HALF && dist(dx, dy) <= CROSS_THICK;
}

static unsigned icon_at(int x, int y) /* speaker, with waves or with a cross */
{
    int i, j, n = 0;
    for (j = 0; j < SS; ++j)
        for (i = 0; i < SS; ++i) {
            int sx = (x - ICON_X) * Q + 2 * i + 1, sy = (y - ICON_Y) * Q + 2 * j + 1;
            n += in_speaker(sx, sy) || (muted ? in_cross(sx, sy) : in_waves(sx, sy));
        }
    return mix(panel_at(y), muted ? INK_MUTED : INK, n, SAMPLES);
}

static void draw_runs(int left, int top, int w, int h, unsigned (*at)(int, int)) /* one rectangle per run of one colour */
{
    int x, y;
    for (y = top; y < top + h; ++y) {
        int start = left;
        unsigned c = at(left, y);
        for (x = left + 1; x <= left + w; ++x) {
            unsigned next = x < left + w ? at(x, y) : ~0u;
            if (next == c) continue;
            if (c == CLEAR) gf_context_set_fgcolor(ctx, CLEAR); else color(c);
            box(start, y, x - start, 1);
            start = x;
            c = next;
        }
    }
}

static void draw_panel(void)
{
    int y;
    for (y = 0; y < BH; ++y) { panel_color(panel_at(y)); box(0, y, BW, 1); }
    color(FRAME); box(0, 0, BW, 1); box(0, BH - 1, BW, 1); box(0, 0, 1, BH); box(BW - 1, 0, 1, BH);
    color(BEVEL); box(1, 1, BW - 2, 1);
}

static void draw_track(int v) /* the fill ends smoothly between two pixels */
{
    int end = FILL_W * Q * v / V_TOP, full = end / Q, part = end % Q, y;
    color(LIP); box(WELL_X, WELL_Y + WELL_H, WELL_W, 1);
    color(TRACK); box(WELL_X, WELL_Y, WELL_W, WELL_H);
    for (y = 0; y < FILL_H; ++y) {
        color(fill_at(y)); box(FILL_X, FILL_Y + y, full, 1);
        if (part) { color(mix(TRACK, fill_at(y), part, Q)); box(FILL_X + full, FILL_Y + y, 1, 1); }
    }
}

static int in_pill(int x, int y, int len, int h) /* samples of the pixel inside a rounded bar, len in eighths */
{
    int r = h * Q / 2, i, j, n = 0;
    if (x < 0 || y < 0 || y >= h || x * Q >= len) return 0;
    if (x * Q >= r && (x + 1) * Q <= len - r) return SAMPLES;
    for (j = 0; j < SS; ++j)
        for (i = 0; i < SS; ++i) {
            int sx = x * Q + 2 * i + 1, dy = y * Q + 2 * j + 1 - r, dx = sx < r ? r - sx : sx > len - r ? sx - len + r : 0;
            n += dx * dx + dy * dy <= r * r;
        }
    return n;
}

static int line_end; /* length of the modern fill, in eighths */

static unsigned modern_at(int x, int y)
{
    int lx = x - LINE_X, ly = y - LINE_Y;
    unsigned c;
    if (in_pill(x, y, BW * Q, BH) * 2 < SAMPLES) return CLEAR;
    c = mix(RIM, PILL, in_pill(x - 1, y - 1, (BW - 2) * Q, BH - 2), SAMPLES);
    if (x >= ICON_X && x < ICON_X + ICON_W && y >= ICON_Y && y < ICON_Y + ICON_H) return icon_at(x, y);
    if (lx < 0 || ly < 0 || ly >= LINE_H) return c;
    c = mix(c, LINE, in_pill(lx, ly, LINE_W * Q, LINE_H), SAMPLES);
    return mix(c, muted ? LINE_MUTED : LINE_FILL, in_pill(lx, ly, line_end, LINE_H), SAMPLES);
}

static void paint(int v) /* draws on the hidden picture and then shows it */
{
    int b = surf[1] ? !front : 0;
    if (gf_context_set_surface(ctx, surf[b]) != 0 || gf_draw_begin(ctx) != 0) return;
    if (modern) {
        line_end = v ? (LINE_H + (LINE_W - LINE_H) * v / V_TOP) * Q : 0;
        draw_runs(0, 0, BW, BH, modern_at);
    } else {
        draw_panel();
        draw_runs(ICON_X, ICON_Y, ICON_W, ICON_H, icon_at);
        draw_track(v);
    }
    gf_draw_flush(ctx); gf_draw_end(ctx);
    front = b;
}

/* ---------- our layer ---------- */

#define MARGIN_RIGHT 24 /* screen edge to the panel */
#define MARGIN_BOTTOM 20
#define RIGHT (modern ? (W + BW) / 2 - 1 : W - 1 - MARGIN_RIGHT)
#define BOTTOM (H - 1 - MARGIN_BOTTOM)

static int look(int n, struct state *s) /* what the driver has now: +0 on, +16 source, +32 place on screen */
{
    unsigned char b[512] __attribute__((aligned(8)));
    int i, rc;
    memset(b, 0, sizeof b);
    if ((rc = gf_layer_query_state(L[n].peek, b)) != 0) return rc;
    s->on = le32(b) != 0;
    for (i = 0; i < 4; ++i) { s->src[i] = (int)le32(b + 16 + 4 * i); s->dst[i] = (int)le32(b + 32 + 4 * i); }
    return 0;
}

static int is_ours(const struct state *s)
{
    return s->dst[0] == RIGHT - BW + 1 && s->dst[1] == BOTTOM - BH + 1 && s->dst[2] == RIGHT && s->dst[3] == BOTTOM;
}

static int same(const struct state *a, const struct state *b)
{
    int i;
    if (a->on != b->on) return 0;
    for (i = 0; i < 4; ++i) if (a->src[i] != b->src[i] || a->dst[i] != b->dst[i]) return 0;
    return 1;
}

static int place(void)
{
    static int no_key;
    int rc;
    gf_layer_set_surfaces(own, &surf[front], 1);
    gf_layer_set_src_viewport(own, 0, 0, BW - 1, BH - 1);
    gf_layer_set_dst_viewport(own, RIGHT - BW + 1, BOTTOM - BH + 1, RIGHT, BOTTOM);
    gf_layer_set_blending(own, opaque);
    gf_layer_set_chroma(own, modern && !no_key ? see_through : solid);
    if (visible) gf_layer_enable(own); else gf_layer_disable(own); /* off keeps the layer ours, just not shown */
    rc = gf_layer_update(own, 0);
    if (rc == 0 || !modern || no_key) return rc;
    LOG("clear corners rc=%d, going on without\n", rc);
    no_key = 1;
    return place();
}

static int switch_off(void) /* keeps the layer, shows nothing */
{
    gf_layer_disable(own);
    return gf_layer_update(own, 0);
}

static void drop(void) /* free our things; the layer itself is off or somebody else's by now */
{
    if (ctx) gf_context_free(ctx);
    if (surf[1]) gf_surface_free(surf[1]);
    if (surf[0]) gf_surface_free(surf[0]);
    if (own) gf_layer_detach(own);
    ctx = surf[0] = surf[1] = own = 0;
    mine = -1;
}

static void save_own(const char *file) /* which layer is ours, for --off after a crash */
{
    FILE *f = fopen(file, "w");
    if (!f) return;
    fprintf(f, "%d\n", mine < 0 ? 9 : mine);
    fclose(f);
}

static int claim(void *disp, int n, int value)
{
    int rc, i;
    was = L[n].last;
    if ((rc = gf_layer_attach(&own, disp, (unsigned)n, 1)) != 0) { own = 0; LOG("layer %d: attach rc=%d\n", n, rc); return -1; }
    for (i = 0; i < 2; ++i) {
        rc = gf_surface_create_layer(&surf[i], &own, 1, 0, BW, BH, FMT, 0, 1);
        LOG("layer %d: picture %d rc=%d\n", n, i, rc);
        if (rc != 0) surf[i] = 0;
    }
    if (!surf[0]) { drop(); return -1; }
    rc = gf_context_create(&ctx);
    if (rc != 0) ctx = 0;
    if (rc != 0 || (rc = gf_context_set_surface(ctx, surf[0])) != 0) { LOG("layer %d: drawing rc=%d\n", n, rc); drop(); return -1; }
    mine = n;
    paint(value);
    rc = place();
    LOG("layer %d: placed %s, rc=%d\n", n, visible ? "shown" : "hidden", rc);
    if (rc != 0) { switch_off(); drop(); return -1; }
    return 0;
}

static void take_down(void) /* off, and back the way we found it */
{
    int rc;
    gf_layer_disable(own);
    gf_layer_set_chroma(own, solid);
    gf_layer_set_src_viewport(own, was.src[0], was.src[1], was.src[2], was.src[3]);
    gf_layer_set_dst_viewport(own, was.dst[0], was.dst[1], was.dst[2], was.dst[3]);
    rc = gf_layer_update(own, 0);
    LOG("layer %d: off, rc=%d, put back %d times\n", mine, rc, again);
    drop();
}

/* ---------- layer order, back to front ---------- */

static int get_order(void *disp, unsigned *o) /* 0 = every layer listed once */
{
    int i, seen = 0;
    if (gf_display_get_layer_order(disp, (unsigned)nl, o) != 0) return -1;
    for (i = 0; i < nl; ++i) { if (o[i] >= (unsigned)nl) return -1; seen |= 1 << o[i]; }
    return seen == (1 << nl) - 1 ? 0 : -1;
}

static int move_to(void *disp, int n, int where) /* 1 = moved, 0 = already there, -1 = failed */
{
    unsigned o[MAXL], w[MAXL + 1];
    int i, k = 0, rc;
    if (get_order(disp, o) != 0) return -1;
    if (o[where] == (unsigned)n) return 0;
    for (i = 0; i < nl; ++i) if (o[i] == (unsigned)n && home < 0) home = i;
    for (i = 0; i < nl; ++i) {
        if (k == where) w[k++] = (unsigned)n;
        if (o[i] != (unsigned)n) w[k++] = o[i];
    }
    if (k == where) w[k++] = (unsigned)n;
    if (k != nl) return -1;
    rc = gf_display_set_layer_order(disp, w, 0);
    if (rc != 0) { LOG("set order rc=%d\n", rc); return -1; }
    return 1;
}

static void log_order(void *disp, const char *what)
{
    unsigned o[MAXL];
    char t[64];
    int i, k = 0;
    if (get_order(disp, o) != 0) { LOG("%s: order unreadable\n", what); return; }
    for (i = 0; i < nl; ++i) k += sprintf(t + k, " %d", (int)o[i]);
    LOG("%s:%s\n", what, t);
}

static void claim_next(void *disp, int value) /* first free layer that works, moved to the front */
{
    static const int pick[] = {7, 5, 4, 3, 1};
    unsigned i;
    for (i = 0; i < sizeof pick / sizeof pick[0]; ++i) {
        int n = pick[i];
        if (n >= nl || n == CAPTURE || !L[n].known || L[n].last.on || L[n].avoid) continue;
        L[n].avoid = 1;
        if (claim(disp, n, value) != 0) continue;
        home = -1;
        LOG("layer %d: to the front, result %d\n", n, move_to(disp, n, nl - 1));
        log_order(disp, "order now");
        return;
    }
    LOG("no free layer left\n");
}

#define MENU_UP "/tmp/cictools-menu.facts" /* there while the cic-tools menu is on screen */

static int menu_up(void) { return access(MENU_UP, 0) == 0; } /* the bar stays behind the menu */

static void watch_layers(void *disp, const char *ownfile, int value, long t) /* value -1 = unknown, keep ours off */
{
    static int fails;
    int i, rc;
    for (i = 0; i < nl; ++i) {
        struct state s;
        if (!L[i].known || look(i, &s) != 0) continue;
        if (i == mine) {
            if (s.on && !is_ours(&s)) {
                LOG("%5ld s layer %d: somebody else uses it now, letting go\n", t, i);
                drop();
                L[i].last = s;
                if (value >= 0) claim_next(disp, value);
                save_own(ownfile);
            } else if (s.on != visible) {
                rc = place();
                if (++again <= 60 || rc) LOG("%5ld s layer %d: was switched %s, put back rc=%d\n", t, i, s.on ? "on" : "off", rc);
            }
            continue;
        }
        if (!same(&s, &L[i].last))
            LOG("%5ld s layer %d: %s source %d,%d,%d,%d screen %d,%d,%d,%d\n", t, i, s.on ? "on" : "off",
                s.src[0], s.src[1], s.src[2], s.src[3], s.dst[0], s.dst[1], s.dst[2], s.dst[3]);
        L[i].last = s;
    }
    if (mine >= 0 && fails < 20 && !menu_up()) {
        rc = move_to(disp, mine, nl - 1);
        if (rc < 0) { ++fails; LOG("%5ld s order failed\n", t); }
        if (rc > 0 && ++raised <= 60) LOG("%5ld s moved to the front again\n", t);
    }
}

/* ---------- showing and hiding ---------- */

#define TICK_MS 50
#define SHOW_MS 3000 /* the bar hides this long after the last change */

static int hide_at = SHOW_MS / TICK_MS; /* the bar is up when the app starts */

static int source_now(void) /* the audio source, -1 = unknown: wire it once srcfind has found where it is kept */
{
    return -1;
}

static void redraw(int v)
{
    if (mine >= 0) { paint(v); place(); }
}

static void show(int v, int tick, long t)
{
    hide_at = tick + SHOW_MS / TICK_MS;
    if (!visible) LOG("%5ld s bar shown\n", t);
    visible = 1;
    redraw(v);
}

static void hide_when_due(int tick, long t)
{
    if (!visible || tick < hide_at) return;
    visible = 0;
    LOG("%5ld s bar hidden\n", t);
    if (mine >= 0) place();
}

/* ---------- the two bars ---------- */

#define MODERN "/tmp/volume.modern" /* there while the modern bar is picked */

static int want_modern(void) { return access(MODERN, 0) == 0; }

static void switch_bar(void *disp, const char *ownfile, int value, int tick, long t) /* same layer, and shows the new one */
{
    int n = mine;
    LOG("%5ld s %s bar\n", t, modern ? "small" : "modern");
    if (n >= 0) take_down();
    modern = !modern;
    if (n < 0) return;
    visible = 1;
    if (claim(disp, n, value) != 0) claim_next(disp, value);
    save_own(ownfile);
    show(value, tick, t);
}

/* ---------- main ---------- */

static void clean_up(void *disp, const char *ownfile) /* after a crash: switch our layer off if our picture is still on it */
{
    char s[16];
    FILE *f = fopen(ownfile, "r");
    struct state st;
    int n, rc;
    s[0] = '9';
    if (f) { if (!fgets(s, sizeof s, f)) s[0] = '9'; fclose(f); }
    n = s[0] - '0';
    if (n >= 0 && n < MAXL && n != CAPTURE && gf_layer_attach(&L[n].peek, disp, (unsigned)n, 1) == 0) {
        if (look(n, &st) == 0 && is_ours(&st)) {
            gf_layer_disable(L[n].peek);
            gf_layer_set_chroma(L[n].peek, solid);
            rc = gf_layer_update(L[n].peek, 0);
            LOG("layer %d: cleaned up rc=%d\n", n, rc);
        }
        gf_layer_detach(L[n].peek);
    }
    unlink(ownfile);
}

int main(int argc, char **argv)
{
    void *dev = 0, *disp = 0;
    unsigned char dinfo[512] __attribute__((aligned(8))), sinfo[512] __attribute__((aligned(8)));
    const char *ownfile;
    int rc, i, off = 0, tick = 0, value, shown = -1, retry = 0, tries = 0, m, was_m = -2, lv = -1, was_lv = -1, moved = 0, src, was_src = -1;
    long started = time(0), t;

    if (argc > 1 && argv[1][0] == '-') { off = 1; ++argv; --argc; }
    if (argc < 3) return 2;
    lg = fopen(argv[1], off ? "a" : "w");
    ownfile = argv[2];
    signal(15, on_signal);
    signal(2, on_signal);
    signal(1, (void (*)(int))1); /* ignore hangup: the stick may go away */
    LOG("volume v1 %s\n", off ? "clean up" : "started");

    memset(dinfo, 0, sizeof dinfo);
    memset(sinfo, 0, sizeof sinfo);
    if ((rc = gf_dev_attach(&dev, 0, dinfo)) != 0) { dev = 0; LOG("gf_dev_attach rc=%d\n", rc); goto end; }
    if ((rc = gf_display_attach(&disp, dev, 0, sinfo)) != 0) { disp = 0; LOG("gf_display_attach rc=%d\n", rc); goto end; }
    W = sinfo[8] | sinfo[9] << 8;
    H = sinfo[10] | sinfo[11] << 8;
    modern = want_modern();
    LOG("display %dx%d\n", W, H);
    if (W < 800 || H < 400 || W > 2048 || H > 1024) { LOG("unexpected screen size\n"); goto end; }
    if (off) { clean_up(disp, ownfile); goto end; }

    for (i = 3; i < argc && as < 0; ++i) if (known_program(argv[i])) LOG("main program %s\n", argv[i]);
    if (as < 0) LOG("main program not found or another version (%d checked)\n", argc - 3);

    for (nl = 0; nl < MAXL && gf_layer_attach(&L[nl].peek, disp, (unsigned)nl, 1) == 0; ++nl) ;
    LOG("layers %d\n", nl);
    log_order(disp, "order at the start");
    for (i = 0; i < nl; ++i) {
        if ((rc = look(i, &L[i].last)) != 0) { LOG("layer %d: state rc=%d, left alone\n", i, rc); continue; }
        L[i].known = 1;
        LOG("layer %d: %s\n", i, L[i].last.on ? "IN USE" : "free");
    }
    save_own(ownfile); /* a layer is claimed once the volume is known */

    for (; !stopping; ++tick) {
        t = time(0) - started;
        if (as >= 0 && !vobj && --retry <= 0 && tries < 60) {
            ++tries;
            vobj = find_volume();
            retry = 200; /* not found: again in about 10 s */
        }
        value = vobj ? volume_at(vobj) : -1;
        if (vobj && value < 0) {
            LOG("%5ld s the volume setting is gone, looking again\n", t);
            vobj = mobj = 0; was_lv = -1; moved = 0; retry = 0;
            visible = 0;
            if (mine >= 0) LOG("%5ld s layer %d: off until found, rc=%d\n", t, mine, place());
            shown = -1;
        }
        m = mobj ? mute_at(mobj, &lv) : -1;
        if (m != was_m) { LOG("%5ld s sound state %d\n", t, m); was_m = m; }
        if (m >= 0 && lv != was_lv) {
            if (was_lv >= 0 && !moved) { LOG("%5ld s following the live volume now\n", t); moved = 1; }
            was_lv = lv;
        }
        if (moved && m >= 0 && lv <= V_TOP) value = lv; /* the saved one misses the first press after mute */
        src = source_now();
        if (value >= 0 && (value != shown || (m == 4) != muted || src != was_src)) {
            int first = shown < 0;
            if (src != was_src) LOG("%5ld s audio source %d\n", t, src);
            muted = m == 4;
            LOG("%5ld s volume %d%s\n", t, value, muted ? " muted" : "");
            shown = value;
            was_src = src;
            show(value, tick, t);
            if (mine < 0 && first) { claim_next(disp, shown); save_own(ownfile); }
        }
        if (tick % 4 == 0 && want_modern() != modern && (shown >= 0 || mine < 0)) switch_bar(disp, ownfile, shown, tick, t);
        hide_when_due(tick, t);
        if (tick % 2 == 0) watch_layers(disp, ownfile, shown, t);
        if (tick % 6000 == 0) LOG("%5ld s running on layer %d, volume %d, raised %d, put back %d\n", t, mine, shown, raised, again);
        usleep(TICK_MS * 1000);
    }

    if (mine >= 0) {
        int m = mine;
        take_down();
        if (home >= 0) LOG("layer %d: back in place, result %d\n", m, move_to(disp, m, home));
        log_order(disp, "order at the end");
    }
    for (i = 0; i < nl; ++i) gf_layer_detach(L[i].peek);
    unlink(ownfile);
end:
    if (as >= 0) close(as);
    if (disp) gf_display_detach(disp);
    if (dev) gf_dev_detach(dev);
    loglines = 0;
    LOG("done\n");
    if (lg) fclose(lg);
    return 0;
}
