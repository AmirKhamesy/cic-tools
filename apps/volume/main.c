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
#define BW 96
#define BH 56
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
#define V_CODE 0x1f12938u /* code size in the header, at +0x84 */
#define V_TEXT_AT 0x99355e4u
#define V_TEXT "AM::handleMostEvent_GET VolumeActual"
#define V_CLASS 0x99372f8u /* first word of the audio object */
#define V_RANGE 0x9fccc88u /* at +0x140 in the audio object */
#define V_SIZE 0x14cu
#define V_BLOCK 0x480u /* the object sits this far into its block */
#define V_MAIN 0x464u /* volume, in the block */
#define V_COPY 0x1e40u /* the same volume again */
#define DCMD_NAME 0x40100803
#define DCMD_MAPINFO 0x40300802 /* 48 bytes each: address, size, flags */
#define MAXMAP 1200

static int as = -1;
static unsigned vobj;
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

static int known_program(const char *proc) /* 1 = BMW's audio program, the version we know */
{
    static const char want[] = V_TEXT;
    static unsigned char nm[520] __attribute__((aligned(8)));
    char path[64], got[sizeof want];
    const char *name;
    int i, rc;
    for (i = 0; proc[i]; ++i) if (i > 40) return 0;
    sprintf(path, "%s/as", proc);
    if ((as = open64(path, 0)) < 0) { LOG("%s: open errno %d\n", proc, *__get_errno_ptr()); return 0; }
    memset(nm, 0, sizeof nm);
    rc = devctl(as, DCMD_NAME, nm, 513, 0);
    name = rc == 0 && nm[8] ? (const char *)nm + 8 : "?";
    if (name[0] != '?' && !ends_with(name, "Second")) { LOG("%s: %s\n", proc, name); close(as); as = -1; return 0; }
    /* header first: in other programs nothing else is read */
    memset(chunk, 0, 136);
    rc = peek(V_HEADER, chunk, 136);
    LOG("%s: %s read %d header %08x code size %08x\n", proc, name, rc, le32(chunk), le32(chunk + 0x84));
    if (rc == 0 && le32(chunk) == 0x464c457fu && le32(chunk + 0x84) == V_CODE && peek(V_TEXT_AT, got, sizeof got) == 0) {
        for (i = 0; i < (int)sizeof want - 1 && got[i] == want[i]; ++i) ; /* the text goes on after this */
        if (i == (int)sizeof want - 1) return 1;
        LOG("text at 0x%x is not ours\n", V_TEXT_AT);
    }
    close(as); as = -1;
    return 0;
}

static int volume_at(unsigned obj) /* -1 = not the audio object (any more) */
{
    static int differ;
    unsigned char b[V_SIZE] __attribute__((aligned(8))), a, c;
    if (peek(obj, b, V_SIZE) != 0 || le32(b) != V_CLASS || le32(b + 0x140) != V_RANGE) return -1;
    if (peek(obj - V_BLOCK + V_MAIN, &a, 1) != 0 || peek(obj - V_BLOCK + V_COPY, &c, 1) != 0) return -1;
    if (a != c && ++differ <= 20) LOG("the two volume copies differ: %d and %d\n", a, c);
    return a;
}

static unsigned find_volume(void) /* searches the audio program's own memory, never devices */
{
    int n = 0, i, rc, areas = 0, hits = 0, bad = 0;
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
                if (*(const unsigned *)(const void *)(chunk + k) != V_CLASS || volume_at(at + o + k) < 0) continue;
                ++hits;
                LOG("audio object at 0x%x\n", at + o + k);
                if (!found) found = at + o + k;
            }
            usleep(2000); /* go easy on the CIC */
        }
    }
    LOG("searched %d areas, %u KB, unreadable %d, found %d\n", areas, total >> 10, bad, hits);
    return found;
}

/* ---------- drawing ---------- */

struct state { int on, src[4], dst[4]; };
static struct layer { void *peek; struct state last; int known, avoid; } L[MAXL];
static void *own, *surf[2], *ctx;
static struct state was;
static int mine = -1, again, raised, nl, W, H, front, home = -1;
static const unsigned char opaque[40] __attribute__((aligned(8))) = {[16] = 0xff};

static void color(unsigned c) { gf_context_set_fgcolor(ctx, 0xff000000u | c); }

static void box(int x, int y, int w, int h)
{
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > BW || y + h > BH) return;
    gf_draw_rect(ctx, x, y, x + w - 1, y + h - 1);
}

#define DW 18 /* digit width */
#define DH 32 /* digit height */
#define T 4 /* line thickness */

static void digit(int d, int x, int y) /* seven segments, like a clock; 10 = dash */
{
    static const unsigned char seg[11] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f, 0x40};
    int m = seg[d], h = DH / 2;
    if (m & 0x01) box(x, y, DW, T);
    if (m & 0x02) box(x + DW - T, y, T, h);
    if (m & 0x04) box(x + DW - T, y + h, T, DH - h);
    if (m & 0x08) box(x, y + DH - T, DW, T);
    if (m & 0x10) box(x, y + h, T, DH - h);
    if (m & 0x20) box(x, y, T, h);
    if (m & 0x40) box(x, y + h - T / 2, DW, T);
}

static void paint(int v) /* draws on the hidden picture and then shows it */
{
    int b = surf[1] ? !front : 0, y = (BH - DH) / 2, x;
    if (gf_context_set_surface(ctx, surf[b]) != 0 || gf_draw_begin(ctx) != 0) return;
    color(0x2a3342); box(0, 0, BW, BH);
    color(BG); box(1, 1, BW - 2, BH - 2);
    color(0x1c69d4); box(0, 0, 3, BH);
    if (v < 0) {
        color(0x5a6475);
        digit(10, BW / 2 - DW - 3, y);
        digit(10, BW / 2 + 3, y);
    } else {
        int n = v >= 100 ? 3 : v >= 10 ? 2 : 1;
        color(0xffffff);
        x = BW / 2 + 2 + (n * (DW + 6) - 6) / 2 - DW;
        do { digit(v % 10, x, y); x -= DW + 6; v /= 10; } while (v);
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
    gf_layer_enable(own);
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
    LOG("layer %d: on, rc=%d\n", n, rc);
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
    LOG("layer %d: off, rc=%d, switched on again %d times\n", mine, rc, again);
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
            } else if (!s.on) {
                rc = place();
                if (++again <= 60 || rc) LOG("%5ld s layer %d: was switched off, on again rc=%d\n", t, i, rc);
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
    int rc, i, off = 0, tick = 0, value = -1, shown = -1, retry = 0, tries = 0;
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

    for (i = 3; i < argc && as < 0; ++i) if (known_program(argv[i])) LOG("audio program %s\n", argv[i]);
    if (as < 0) LOG("audio program not found or another version (%d checked)\n", argc - 3);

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
        if (vobj && value < 0) { LOG("%5ld s the audio object is gone, looking again\n", t); vobj = 0; }
        if (value != shown) {
            LOG("%5ld s volume %d\n", t, value);
            shown = value;
            if (mine >= 0) { paint(shown); place(); }
        }
        if (tick % 2 == 0) watch_layers(disp, ownfile, shown, t);
        if (tick % 6000 == 0) LOG("%5ld s running on layer %d, volume %d, raised %d, on again %d\n", t, mine, shown, raised, again);
        usleep(50000);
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
