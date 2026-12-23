/* volume: shows the CIC's volume at the bottom right of the screen */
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
#define BW 272
#define BH 32
#define FMT 0x1420 /* BGRA8888 */
#define BG 0x0b0f17u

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

struct state { int on, src[4], dst[4]; };
static struct layer { void *peek; struct state last; int known, avoid; } L[MAXL];
static void *own, *surf[2], *ctx;
static struct state was;
static int mine = -1, again, raised, nl, W, H, front, home = -1, visible = 1;
static const unsigned char opaque[40] __attribute__((aligned(8))) = {[16] = 0xff};

static void color(unsigned c) { gf_context_set_fgcolor(ctx, 0xff000000u | c); }

static void box(int x, int y, int w, int h)
{
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > BW || y + h > BH) return;
    gf_draw_rect(ctx, x, y, x + w - 1, y + h - 1);
}

static void paint(int v) /* draws on the hidden picture and then shows it */
{
    int b = surf[1] ? !front : 0, i;
    if (gf_context_set_surface(ctx, surf[b]) != 0 || gf_draw_begin(ctx) != 0) return;
    color(0x2a3342); box(0, 0, BW, BH);
    color(BG); box(1, 1, BW - 2, BH - 2);
    color(0x1c69d4); box(0, 0, 3, BH);
    for (i = 0; i < V_TOP; ++i) { /* one segment per step */
        color(v < 0 ? 0x161b25 : i < v ? (muted ? 0x5a6475 : 0xffffff) : 0x2a3342);
        box(13 + i * 4, 10, 3, BH - 20);
    }
    gf_draw_flush(ctx); gf_draw_end(ctx);
    front = b;
}

/* ---------- our layer ---------- */

#define RIGHT (W - 9)
#define BOTTOM (H - 13)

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
    gf_layer_set_surfaces(own, &surf[front], 1);
    gf_layer_set_src_viewport(own, 0, 0, BW - 1, BH - 1);
    gf_layer_set_dst_viewport(own, RIGHT - BW + 1, BOTTOM - BH + 1, RIGHT, BOTTOM);
    gf_layer_set_blending(own, opaque);
    if (visible) gf_layer_enable(own); else gf_layer_disable(own); /* off keeps the layer ours, just not shown */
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
    if (rc != 0) { gf_layer_disable(own); gf_layer_update(own, 0); drop(); return -1; }
    return 0;
}

static void take_down(void) /* off, and back the way we found it */
{
    int rc;
    gf_layer_disable(own);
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

static void watch_layers(void *disp, const char *ownfile, int value, long t)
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
                claim_next(disp, value);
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
    if (mine >= 0 && fails < 20) {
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
    int rc, i, off = 0, tick = 0, value = -1, shown = -1, retry = 0, tries = 0, m, was_m = -2, lv = -1, was_lv = -1, moved = 0, src, was_src = -1;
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
    claim_next(disp, value); /* shows -- until the volume is found */
    save_own(ownfile);

    for (; !stopping; ++tick) {
        t = time(0) - started;
        if (as >= 0 && !vobj && --retry <= 0 && tries < 60) {
            ++tries;
            vobj = find_volume();
            retry = 200; /* not found: again in about 10 s */
        }
        value = vobj ? volume_at(vobj) : -1;
        if (vobj && value < 0) { LOG("%5ld s the volume setting is gone, looking again\n", t); vobj = mobj = 0; was_lv = -1; moved = 0; }
        m = mobj ? mute_at(mobj, &lv) : -1;
        if (m != was_m) { LOG("%5ld s sound state %d\n", t, m); was_m = m; }
        if (m >= 0 && lv != was_lv) {
            if (was_lv >= 0 && !moved) { LOG("%5ld s following the live volume now\n", t); moved = 1; }
            was_lv = lv;
        }
        if (moved && m >= 0 && lv <= V_TOP) value = lv; /* the saved one misses the first press after mute */
        src = source_now();
        if (value != shown || (m == 4) != muted || src != was_src) {
            if (src != was_src) LOG("%5ld s audio source %d\n", t, src);
            muted = m == 4;
            LOG("%5ld s volume %d%s\n", t, value, muted ? " muted" : "");
            shown = value;
            was_src = src;
            if (value >= 0) show(value, tick, t); else redraw(value); /* losing the volume alone is no reason to show the bar */
        }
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
