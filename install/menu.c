/* the cic-tools menu shown while the stick is in */
/* usage: menu FILES LOG /proc/<pid>...  reads FILES.facts, asks with FILES.do and FILES.go, the answer is FILES.done */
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
extern int write(int, const void *, unsigned);
extern long long lseek64(int, long long, int);
extern int devctl(int, int, void *, unsigned, int *);
extern void sync(void);
extern int sysmgr_reboot(void);

extern int gf_dev_attach(void **, const char *, void *);
extern int gf_dev_select_zone(void *, int);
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

static FILE *lg;
static int loglines;
#define LOG(...) do { if (lg && loglines < 2000) { ++loglines; fprintf(lg, __VA_ARGS__); fflush(lg); } } while (0)

static volatile int stopping;
static void on_signal(int s) { (void)s; stopping = 1; }
static unsigned le32(const unsigned char *p) { return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }

static int ends_with(const char *s, const char *e)
{
    int a = 0, b = 0;
    while (s[a]) ++a;
    while (e[b]) ++b;
    if (b > a) return 0;
    for (a -= b; *e; ++e, ++a) if (s[a] != *e) return 0;
    return 1;
}

static int starts_with(const char *s, const char *p)
{
    while (*p) if (*s++ != *p++) return 0;
    return 1;
}

/* the knob, read from BMW's HmiMain */

#define H_HEADER 0x8040000u
#define H_CODE 0x1139924u /* code size in the header, at +0x84 */
#define H_DATA 0x917a924u /* where the data starts, at +0x9c */
#define CONTROLLER 0x0917eb60u /* first word of the knob's controller (CMainMenuCCSController) */
#define TURNS 0x0920c874u /* first word of what the knob last sent: turns (CccsRotaryEncoder) */
#define PRESSES 0x0920c830u /* and presses (CccsPushButton) */
#define C_MODE 0xb4u /* the controller's power mode: it only acts on the knob in modes 3 to 5 */
#define C_COPY 0x44u /* points to the controller's own copy of the knob position, at +0x22 */
#define COPY_POS 0x22u
#define T_POS 0x84u /* count byte, then the position at +0x86 */
#define PAIR 0x94u /* from the turns to the presses, side by side in memory */
#define P_COUNT 0x84u
#define P_STATE 0x88u /* 1 pressed, 0 let go */
#define P_FIELD 0x90u /* 0x1e the knob, 0 the keys around it */
#define P_BITS 0x94u
#define FIELD_KNOB 0x1eu
#define KEY_BACK 2u
#define HELD_MODE 0u /* a mode in which the controller leaves the knob alone */
#define DCMD_NAME 0x40100803
#define DCMD_MAPINFO 0x40300802 /* 48 bytes each: address, size, flags */
#define MAXMAP 1500

static int as = -1;
static unsigned ctl, turns, presses, copy_at, mode, last_pos, last_count;
static int held;
static const unsigned held_mode = HELD_MODE;
static unsigned char chunk[32768] __attribute__((aligned(8)));
static unsigned char maps[MAXMAP * 48] __attribute__((aligned(8)));

static int peek(unsigned at, void *to, unsigned n)
{
    if (lseek64(as, (long long)at, 0) != (long long)at) return -1;
    return read(as, to, n) == (int)n ? 0 : -1;
}

static int poke(unsigned at, const void *from, unsigned n)
{
    if (lseek64(as, (long long)at, 0) != (long long)at) return -1;
    return write(as, from, n) == (int)n ? 0 : -1;
}

static unsigned word(unsigned at, int *ok)
{
    unsigned char b[4] __attribute__((aligned(4)));
    if (peek(at, b, 4) != 0) { *ok = 0; return 0; }
    return le32(b);
}

static int open_hmi(const char *proc) /* 1 = BMW's HmiMain, the version we know, opened for writing */
{
    static unsigned char nm[520] __attribute__((aligned(8)));
    char path[64];
    int i, rc;
    for (i = 0; proc[i]; ++i) if (i > 40) return 0;
    sprintf(path, "%s/as", proc);
    if ((as = open64(path, 2)) < 0) return 0;
    memset(nm, 0, sizeof nm);
    rc = devctl(as, DCMD_NAME, nm, 513, 0);
    if (rc != 0 || !nm[8] || !ends_with((const char *)nm + 8, "HmiMain")) { close(as); as = -1; return 0; }
    memset(chunk, 0, 0xa0);
    rc = peek(H_HEADER, chunk, 0xa0);
    LOG("%s: %s code size %08x data %08x\n", proc, nm + 8, le32(chunk + 0x84), le32(chunk + 0x9c));
    if (rc == 0 && le32(chunk) == 0x464c457fu && le32(chunk + 0x84) == H_CODE && le32(chunk + 0x9c) == H_DATA) return 1;
    close(as); as = -1;
    return 0;
}

#define MAXFOUND 6

static void show_progress(int pct);

/* finds the controller and turns that agree on the knob position */
static void find_knob(void)
{
    unsigned found[3][MAXFOUND], total = 0, all = 0;
    int nfound[3] = {0, 0, 0}, n = 0, i, a, b, ok, pass;
    if (devctl(as, DCMD_MAPINFO, maps, sizeof maps, &n) != 0 || n <= 0) { LOG("memory list failed\n"); return; }
    if (n > MAXMAP) n = MAXMAP;
    for (pass = 0; pass < 2; ++pass)
    for (i = 0, total = 0; i < n && !stopping; ++i) {
        const unsigned char *m = maps + i * 48;
        unsigned at = le32(m), size = le32(m + 8), flags = le32(m + 16), o;
        if (le32(m + 4) || le32(m + 12) || size > 0x8000000u || (at & 3)) continue;
        /* private, not a device, read + write, not a stack */
        if ((flags & 3) != 2 || (flags & 0x10000) || (flags & 0x300) != 0x300 || (flags & 0x1000)) continue;
        if (total + size > 0x8000000u) continue;
        total += size;
        if (pass == 0) { all = total; continue; } /* the first pass only adds up the sizes, for the progress bar */
        for (o = 0; o < size && !stopping; o += sizeof chunk) {
            unsigned want = size - o > sizeof chunk ? sizeof chunk : size - o, k;
            if ((o & 0x7ffff) == 0) show_progress(10 + (int)(85 * ((total - size + o) >> 10) / ((all >> 10) + 1)));
            if (peek(at + o, chunk, want) != 0) continue;
            for (k = 0; k + 4 <= want; k += 4) {
                unsigned w = *(const unsigned *)(const void *)(chunk + k);
                int kind = w == CONTROLLER ? 0 : w == TURNS ? 1 : w == PRESSES ? 2 : -1;
                if (kind >= 0 && nfound[kind] < MAXFOUND) found[kind][nfound[kind]++] = at + o + k;
            }
            usleep(1000); /* go easy on the CIC */
        }
    }
    LOG("searched %u KB: %d controllers, %d turns, %d presses\n", total >> 10, nfound[0], nfound[1], nfound[2]);
    /* stray copies of these first words exist, only the real turns and presses are a pair */
    for (b = n = 0; b < nfound[1]; ++b)
        for (a = 0; a < nfound[2]; ++a)
            if (found[2][a] == found[1][b] + PAIR) { found[1][n++] = found[1][b]; break; }
    nfound[1] = n;
    for (a = 0; a < nfound[0]; ++a)
        for (b = 0; b < nfound[1]; ++b) {
            unsigned c = found[0][a], t = found[1][b], md, copy, pos;
            ok = 1;
            md = word(c + C_MODE, &ok);
            copy = word(c + C_COPY, &ok) + COPY_POS;
            pos = word(t + T_POS, &ok) >> 16;
            LOG("controller 0x%x mode %u, turns 0x%x position %u\n", c, md, t, pos);
            if (!ok || md < 3 || md > 5 || (copy & 1) || (word(copy - 2, &ok) >> 16) != pos || !ok) continue;
            ctl = c; turns = t; copy_at = copy; presses = t + PAIR;
            LOG("knob: controller 0x%x, turns 0x%x, presses 0x%x\n", ctl, turns, presses);
            return;
        }
    /* no copy that matches: the knob still works, it may only jump once the menu closes */
    for (a = 0; a < nfound[0] && nfound[1]; ++a) {
        unsigned md;
        ok = 1;
        md = word(found[0][a] + C_MODE, &ok);
        if (!ok || md < 3 || md > 5) continue;
        ctl = found[0][a]; turns = found[1][0]; presses = turns + PAIR; copy_at = 0;
        LOG("knob: controller 0x%x, turns 0x%x, presses 0x%x, its position copy not found\n", ctl, turns, presses);
        return;
    }
}

static int take_knob(void)
{
    int ok = 1;
    mode = word(ctl + C_MODE, &ok);
    if (!ok || mode < 3 || mode > 5) { LOG("knob: power mode %u, not taken\n", mode); return -1; }
    last_pos = word(turns + T_POS, &ok) >> 16;
    last_count = word(presses + P_COUNT, &ok) & 0xff;
    if (!ok || poke(ctl + C_MODE, &held_mode, 4) != 0) { LOG("knob: could not take it\n"); return -1; }
    held = 1;
    LOG("knob: taken from power mode %u at position %u\n", mode, last_pos);
    return 0;
}

/* so HmiMain never sees half a press */
static void wait_for_let_go(void)
{
    int i, ok = 1;
    for (i = 0; i < 50 && held; ++i) {
        if (word(presses + P_STATE, &ok) == 0 || !ok) return;
        usleep(30000);
    }
}

static void give_knob_back(void)
{
    int ok = 1;
    unsigned now;
    unsigned short pos;
    if (!held) return;
    held = 0;
    now = word(ctl + C_MODE, &ok);
    if (!ok || now != HELD_MODE) { LOG("knob: HmiMain set power mode %u itself, left as it is\n", now); return; }
    pos = (unsigned short)(word(turns + T_POS, &ok) >> 16);
    if (ok && copy_at) poke(copy_at, &pos, 2);
    LOG("knob: given back, power mode %u, rc=%d\n", mode, poke(ctl + C_MODE, &mode, 4));
}

/* turns since the last call, and whether the knob or BACK was pressed; -1 = the knob is no longer ours */
static int read_knob(int *turned, int *pressed, int *back)
{
    int ok = 1;
    unsigned w, count, now;
    *turned = *pressed = *back = 0;
    now = word(ctl + C_MODE, &ok);
    if (!ok) return -1;
    if (now != HELD_MODE) {
        if (now < 3 || now > 5) { LOG("knob: HmiMain went to power mode %u\n", now); held = 0; return -1; }
        mode = now; /* HmiMain changed modes while awake: keep holding */
        poke(ctl + C_MODE, &held_mode, 4);
    }
    w = word(turns + T_POS, &ok) >> 16;
    *turned = (short)(unsigned short)(w - last_pos);
    last_pos = w;
    count = word(presses + P_COUNT, &ok) & 0xff;
    if (count != last_count) {
        unsigned state = word(presses + P_STATE, &ok), field = word(presses + P_FIELD, &ok), bits = word(presses + P_BITS, &ok);
        int steps = (int)((count - last_count) & 0xff);
        last_count = count;
        /* acts when pressed down, or on a let go when the press itself was missed */
        if (state == 1 || steps >= 2) {
            if (field == FIELD_KNOB && (bits & 1)) *pressed = 1;
            if (field == 0 && (bits & KEY_BACK)) *back = 1;
        }
    }
    return ok ? 0 : -1;
}

/* what menu.sh found, and talking to it */

#define MAXAPPS 4
#define LINE 128

static const char *files;
static char path_buf[160];
static struct facts {
    char stick[24], installed[24], coding[12], software[12], usb[48], log[96];
    int half, held, napps, logs, only_logs, boot; /* boot: 0 did not start, 1 started, 2 starts next time, 3 only loaded */
    char app[MAXAPPS][24];
} f;
static int picked[MAXAPPS];
static char stick_apps[64];

static const char *file(const char *name)
{
    sprintf(path_buf, "%s.%s", files, name);
    return path_buf;
}

static void copy_word(char *to, int size, const char *from) /* up to the end of the line */
{
    int i;
    for (i = 0; i < size - 1 && from[i] && from[i] != '\n' && from[i] != '\r'; ++i) to[i] = from[i];
    to[i] = 0;
}

static int read_facts(void)
{
    char line[LINE];
    FILE *in = fopen(file("facts"), "r");
    if (!in) return -1;
    memset(&f, 0, sizeof f);
    while (fgets(line, sizeof line, in)) {
        if (starts_with(line, "stick ")) copy_word(f.stick, sizeof f.stick, line + 6);
        else if (starts_with(line, "installed ")) copy_word(f.installed, sizeof f.installed, line + 10);
        else if (starts_with(line, "coding ")) copy_word(f.coding, sizeof f.coding, line + 7);
        else if (starts_with(line, "software ")) copy_word(f.software, sizeof f.software, line + 9);
        else if (starts_with(line, "usb ")) copy_word(f.usb, sizeof f.usb, line + 4);
        else if (starts_with(line, "log ")) copy_word(f.log, sizeof f.log, line + 4);
        else if (starts_with(line, "logs")) f.logs = 1;
        else if (starts_with(line, "only logs")) f.only_logs = 1;
        else if (starts_with(line, "half")) f.half = 1;
        else if (starts_with(line, "held")) f.held = 1;
        else if (starts_with(line, "boot started")) f.boot = 1;
        else if (starts_with(line, "boot pending")) f.boot = 2;
        else if (starts_with(line, "boot loaded")) f.boot = 3;
        else if (starts_with(line, "app ") && f.napps < MAXAPPS) {
            char *a = f.app[f.napps];
            int i;
            copy_word(a, sizeof f.app[0], line + 4);
            for (i = 0; a[i] && a[i] != ' '; ++i) ;
            a[i] = 0;
            ++f.napps;
        }
    }
    fclose(in);
    sprintf(stick_apps, "%s/APPS", f.usb);
    LOG("facts: stick %s, installed %s%s%s, coding %s, software %s, %d apps\n", f.stick, f.installed[0] ? f.installed : "none",
        f.half ? ", half" : "", f.held ? ", held" : "", f.coding, f.software, f.napps);
    return 0;
}

static int same_text(const char *a, const char *b)
{
    while (*a && *a == *b) ++a, ++b;
    return *a == *b;
}

static int ask(const char *what) /* the request first, then go: menu.sh only reads it once go is there */
{
    FILE *out;
    int i;
    unlink(file("done"));
    if (!(out = fopen(file("do"), "w"))) return -1;
    fprintf(out, "%s", what);
    if (same_text(what, "install")) for (i = 0; i < f.napps; ++i) if (picked[i]) fprintf(out, " %s", f.app[i]);
    fprintf(out, "\n");
    fclose(out);
    if (!(out = fopen(file("go"), "w"))) return -1;
    fclose(out);
    LOG("asked: %s\n", what);
    return 0;
}

static int answer(void) /* the exit code of the install or uninstall, -1 while it runs */
{
    char line[16];
    int rc = -1;
    FILE *in = fopen(file("done"), "r");
    if (!in) return -1;
    if (fgets(line, sizeof line, in)) rc = line[0] == '0' ? 0 : 1;
    fclose(in);
    return rc;
}

/* the lines install or uninstall wrote to the stick's log since the request */
#define SHOWN 9
static char tail[SHOWN][LINE];
static int ntail, log_from;

static int log_lines(void)
{
    char line[LINE];
    int n = 0;
    FILE *in = f.log[0] ? fopen(f.log, "r") : 0;
    if (!in) return 0;
    ntail = 0;
    while (fgets(line, sizeof line, in)) {
        int i;
        if (n++ < log_from) continue;
        if (ntail == SHOWN) { for (i = 1; i < SHOWN; ++i) copy_word(tail[i - 1], LINE, tail[i]); --ntail; }
        copy_word(tail[ntail++], LINE, line);
    }
    fclose(in);
    return n;
}

/* drawing */

#define FMT 0x1420 /* BGRA8888 */
#define BG_TOP 0x2b2d31u /* CIC menu: charcoal, a little lighter at the top */
#define BG_BOTTOM 0x0f1012u
#define RULE 0x45474cu
#define INK 0xffffffu
#define DIM 0xa4a6abu /* labels */
#define OFF 0x6f7176u /* rows that cannot be picked */
#define AMBER 0xf39b3fu /* CIC selection orange, also for warnings */
#define FOCUS_FILL 0x3d3f44u
#define FOCUS_EDGE 0xffc985u
#define BAD 0xff7a66u

static const unsigned char font[128][7] = {
    ['!'] = {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04},
    ['"'] = {0x0a, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00},
    ['#'] = {0x0a, 0x0a, 0x1f, 0x0a, 0x1f, 0x0a, 0x0a},
    ['%'] = {0x19, 0x1a, 0x02, 0x04, 0x08, 0x0b, 0x13},
    ['\''] = {0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00},
    ['('] = {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02},
    [')'] = {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08},
    ['*'] = {0x00, 0x04, 0x15, 0x0e, 0x15, 0x04, 0x00},
    ['+'] = {0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00},
    [','] = {0x00, 0x00, 0x00, 0x00, 0x0c, 0x04, 0x08},
    ['-'] = {0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00},
    ['.'] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x0c, 0x0c},
    ['/'] = {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10},
    ['0'] = {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e},
    ['1'] = {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e},
    ['2'] = {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f},
    ['3'] = {0x1e, 0x01, 0x01, 0x0e, 0x01, 0x01, 0x1e},
    ['4'] = {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02},
    ['5'] = {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e},
    ['6'] = {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e},
    ['7'] = {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    ['8'] = {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e},
    ['9'] = {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c},
    [':'] = {0x00, 0x0c, 0x0c, 0x00, 0x0c, 0x0c, 0x00},
    ['<'] = {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02},
    ['='] = {0x00, 0x00, 0x1f, 0x00, 0x1f, 0x00, 0x00},
    ['>'] = {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08},
    ['?'] = {0x0e, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04},
    ['A'] = {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11},
    ['B'] = {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e},
    ['C'] = {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e},
    ['D'] = {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e},
    ['E'] = {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f},
    ['F'] = {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10},
    ['G'] = {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f},
    ['H'] = {0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11},
    ['I'] = {0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e},
    ['J'] = {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c},
    ['K'] = {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},
    ['L'] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f},
    ['M'] = {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11},
    ['N'] = {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11},
    ['O'] = {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e},
    ['P'] = {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10},
    ['Q'] = {0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d},
    ['R'] = {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11},
    ['S'] = {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e},
    ['T'] = {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
    ['U'] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e},
    ['V'] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04},
    ['W'] = {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a},
    ['X'] = {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11},
    ['Y'] = {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04},
    ['Z'] = {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f},
    ['['] = {0x0e, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0e},
    [']'] = {0x0e, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0e},
    ['_'] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f},
};

static void *ctx;
static int W, H, SW, SH, clip_left, clip_top, clip_right, clip_bottom; /* panel and screen size; only the clip part is drawn */

/* where things go: the whole screen, or a smaller panel when the CIC has no room for a bigger picture */
struct look {
    int w, h, big, body, small, left, title_y, rule1, status_y, status_step, value_x, rule2, rows_top, row_step, foot_y, log_step, tick;
};
static const struct look full = {1280, 480, 4, 3, 2, 56, 30, 84, 104, 38, 330, 218, 232, 50, 446, 26, 26};
static const struct look panel = {880, 330, 3, 2, 2, 32, 18, 52, 66, 24, 200, 140, 150, 36, 304, 22, 18};
static const struct look small = {640, 300, 3, 2, 2, 24, 14, 44, 56, 22, 160, 126, 134, 34, 274, 20, 14};
static const struct look *lay = &full;

static void color(unsigned c) { gf_context_set_fgcolor(ctx, 0xff000000u | c); }

static void box(int x, int y, int w, int h)
{
    if (x < clip_left) { w -= clip_left - x; x = clip_left; }
    if (y < clip_top) { h -= clip_top - y; y = clip_top; }
    if (x + w > clip_right) w = clip_right - x;
    if (y + h > clip_bottom) h = clip_bottom - y;
    if (w <= 0 || h <= 0) return;
    gf_draw_rect(ctx, x, y, x + w - 1, y + h - 1);
}

static unsigned mix(unsigned from, unsigned to, int k, int n)
{
    unsigned c = 0;
    int s;
    for (s = 0; s < 24; s += 8) {
        int a = from >> s & 0xff, b = to >> s & 0xff;
        c |= (unsigned)(a + (b - a) * k / n) << s;
    }
    return c;
}

static int glyph_of(int ch)
{
    if (ch >= 'a' && ch <= 'z') ch -= 32; /* capitals only */
    return ch > 0 && ch < 128 ? ch : '?';
}

static int text_width(const char *s, int scale) { int n = 0; while (s[n]) ++n; return n ? (n * 6 - 1) * scale : 0; }

/* one rectangle per run of lit dots in a row; stops at max_w pixels */
static int text(int x, int y, int scale, unsigned c, const char *s, int max_w)
{
    int x0 = x;
    color(c);
    for (; *s && x - x0 + 5 * scale <= max_w; ++s, x += 6 * scale) {
        const unsigned char *g = font[glyph_of(*s)];
        int row;
        for (row = 0; row < 7; ++row) {
            int bit = 4;
            while (bit >= 0) {
                int start;
                if (!(g[row] >> bit & 1)) { --bit; continue; }
                for (start = bit; bit >= 0 && (g[row] >> bit & 1); --bit) ;
                box(x + (4 - start) * scale, y + row * scale, (start - bit) * scale, scale);
            }
        }
    }
    return x - x0;
}

static void background(void)
{
    int y;
    for (y = clip_top & ~3; y < clip_bottom; y += 4) { color(mix(BG_TOP, BG_BOTTOM, y, H)); box(0, y, W, 4); }
    if (W == SW) return;
    color(RULE); box(0, 0, W, 2); box(0, H - 2, W, 2); box(0, 0, 2, H); box(W - 2, 0, 2, H); /* a panel gets a frame */
}

static int line_h(int scale) { return 7 * scale; }

static void title(const char *t, unsigned c, const char *right)
{
    text(lay->left, lay->title_y, lay->big, c, t, W - 2 * lay->left);
    if (right) text(W - lay->left - text_width(right, lay->small), lay->title_y + line_h(lay->big) - line_h(lay->small), lay->small, DIM, right, W);
    color(RULE); box(lay->left, lay->rule1, W - 2 * lay->left, 2);
}

static void footer(const char *t) { text(lay->left, lay->foot_y, lay->small, DIM, t, W - 2 * lay->left); }

static void focus_frame(int y, int h, int wide)
{
    if (h < line_h(lay->body) + 10) { /* tight rows get a thin frame */
        color(AMBER); box(lay->left - 10, y, wide + 20, h);
        color(FOCUS_FILL); box(lay->left - 8, y + 2, wide + 16, h - 4);
        return;
    }
    color(FOCUS_EDGE); box(lay->left - 12, y, wide + 24, h);
    color(AMBER); box(lay->left - 10, y + 2, wide + 20, h - 4);
    color(FOCUS_FILL); box(lay->left - 8, y + 4, wide + 16, h - 8);
}

/* for the logs: more room for the graphs */
static const struct look wide = {1280, 480, 3, 3, 2, 28, 16, 46, 66, 38, 330, 218, 232, 44, 452, 26, 26};

#include "logs.h"

/* the screens */

enum { STARTING, MAIN, WORKING, RESULT, RESTARTING, FAILED, LIST, GRAPH };
enum { ROW_APP, ROW_INSTALL, ROW_UNINSTALL, ROW_CLOSE, ROW_RESTART, ROW_BACK, ROW_LOGS };
#define MAXROWS (MAXAPPS + 4)

static int screen = STARTING, focus, nrows, row_kind[MAXROWS], row_app[MAXROWS], row_on[MAXROWS], result, working_on, dots;
static int progress, closes_in;
static const char *doing = "STARTING", *problem, *hint = "NOTHING WAS CHANGED.";
static char row_text[MAXROWS][48];

static int can_install(void)
{
    int i, any = 0;
    for (i = 0; i < f.napps; ++i) any |= picked[i];
    return any && same_text(f.coding, "on") && same_text(f.software, "known");
}

static void upper(char *to, const char *from)
{
    for (; *from; ++from) *to++ = (char)glyph_of(*from);
    *to = 0;
}

static void build_rows(void)
{
    int i;
    nrows = 0;
    for (i = 0; i < f.napps; ++i) {
        char name[24];
        upper(name, f.app[i]);
        sprintf(row_text[nrows], "%s", same_text(name, "VOLUME") ? "VOLUME BAR" : name);
        row_kind[nrows] = ROW_APP; row_app[nrows] = i; row_on[nrows] = 1; ++nrows;
    }
    if (!f.installed[0]) sprintf(row_text[nrows], "INSTALL %s", f.stick);
    else if (same_text(f.installed, f.stick) && !f.half && !f.held) sprintf(row_text[nrows], "INSTALL %s AGAIN", f.stick);
    else sprintf(row_text[nrows], "UPDATE TO %s", f.stick);
    row_kind[nrows] = ROW_INSTALL; row_on[nrows] = can_install(); ++nrows;
    if (f.installed[0] || f.half) {
        sprintf(row_text[nrows], "UNINSTALL");
        row_kind[nrows] = ROW_UNINSTALL; row_on[nrows] = 1; ++nrows;
    }
    if (f.logs) {
        sprintf(row_text[nrows], "VIEW LOGS");
        row_kind[nrows] = ROW_LOGS; row_on[nrows] = 1; ++nrows;
    }
    sprintf(row_text[nrows], "CLOSE");
    row_kind[nrows] = ROW_CLOSE; row_on[nrows] = 1; ++nrows;
    if (focus >= nrows || !row_on[focus]) for (focus = 0; !row_on[focus]; ++focus) ;
}

/* a finished install or update offers a restart, anything else shows its log */
static void build_result_rows(void)
{
    nrows = focus = 0;
    if (result != 0 || working_on != ROW_INSTALL) return;
    sprintf(row_text[0], "RESTART IDRIVE");
    row_kind[0] = ROW_RESTART;
    sprintf(row_text[1], "BACK");
    row_kind[1] = ROW_BACK;
    row_on[0] = row_on[1] = 1;
    nrows = 2;
}

static void status_row(int i, const char *label, const char *value, unsigned c)
{
    int y = lay->status_y + i * lay->status_step;
    text(lay->left, y, lay->body, DIM, label, lay->value_x - lay->left - 12);
    text(lay->value_x, y, lay->body, c, value, W - lay->left - lay->value_x);
}

static void tick_box(int x, int y, int on) /* a frame, filled orange when picked */
{
    int t = lay->tick, m = t / 4;
    color(INK); box(x, y, t, 2); box(x, y + t - 2, t, 2); box(x, y, 2, t); box(x + t - 2, y, 2, t);
    if (on) { color(AMBER); box(x + m, y + m, t - 2 * m, t - 2 * m); }
}

static void draw_rows(int top, int bottom)
{
    int i, gap, h, wide = W - 2 * lay->left, th = line_h(lay->body);
    gap = (bottom - top) / (nrows ? nrows : 1);
    if (gap > lay->row_step) gap = lay->row_step;
    h = gap < th + 14 ? gap : gap - 6; /* no space between rows when they are tight */
    for (i = 0; i < nrows; ++i) {
        int y = top + i * gap;
        if (i == focus) focus_frame(y, h, wide);
        if (row_kind[i] == ROW_APP) {
            tick_box(lay->left, y + (h - lay->tick) / 2, picked[row_app[i]]);
            text(lay->left + lay->tick + 16, y + (h - th) / 2, lay->body, INK, row_text[i], wide - lay->tick - 16);
        } else text(lay->left, y + (h - th) / 2, lay->body, row_on[i] ? INK : OFF, row_text[i], wide);
    }
}

static void draw_main(void)
{
    char s[64], right[40];
    sprintf(right, "ON THE STICK %s", f.stick);
    title("CIC TOOLS", INK, right);
    if (same_text(f.coding, "on")) status_row(0, "CODING", "REMOTE_HMI ON", INK);
    else if (same_text(f.coding, "off")) status_row(0, "CODING", "NEEDED: REMOTE_HMI IS OFF", AMBER);
    else status_row(0, "CODING", "COULD NOT CHECK", AMBER);
    if (same_text(f.software, "known")) status_row(1, "SOFTWARE", "SUPPORTED", INK);
    else if (same_text(f.software, "other")) status_row(1, "SOFTWARE", "NOT SUPPORTED", AMBER);
    else status_row(1, "SOFTWARE", "COULD NOT CHECK", AMBER);
    if (f.half) status_row(2, "ON THE CIC", "HALF INSTALLED: INSTALL OR UNINSTALL", AMBER);
    else if (f.held) { sprintf(s, "%s, HELD OFF AFTER A CRASH", f.installed); status_row(2, "ON THE CIC", s, AMBER); }
    else if (f.installed[0] && f.boot == 1) { sprintf(s, "%s, STARTED AT BOOT", f.installed); status_row(2, "ON THE CIC", s, INK); }
    else if (f.installed[0] && f.boot == 2) { sprintf(s, "%s, RESTART TO START IT", f.installed); status_row(2, "ON THE CIC", s, INK); }
    else if (f.installed[0] && f.boot == 3) { sprintf(s, "%s, LOADED BUT DID NOT START", f.installed); status_row(2, "ON THE CIC", s, AMBER); }
    else if (f.installed[0]) { sprintf(s, "%s, NOT STARTED AT BOOT", f.installed); status_row(2, "ON THE CIC", s, AMBER); }
    else status_row(2, "ON THE CIC", "NOT INSTALLED", INK);
    color(RULE); box(lay->left, lay->rule2, W - 2 * lay->left, 2);
    text(lay->left, lay->rule2 + 10, lay->small, DIM, "SELECT WHAT TO INSTALL", W - 2 * lay->left);
    draw_rows(lay->rule2 + 20 + line_h(lay->small), H - 12);
}

static void draw_starting(void)
{
    int wide = W - 2 * lay->left, y = lay->status_y + 2 * lay->status_step, h = line_h(lay->body);
    title("CIC TOOLS", INK, f.stick[0] ? f.stick : 0);
    text(lay->left, lay->status_y, lay->body, INK, doing, wide);
    color(RULE); box(lay->left, y, wide, h);
    color(AMBER); box(lay->left, y, wide * progress / 100, h);
}

static void draw_failed(void)
{
    char s[40];
    title("CIC TOOLS", INK, 0);
    text(lay->left, lay->status_y, lay->body, AMBER, problem, W - 2 * lay->left);
    text(lay->left, lay->status_y + 2 * lay->status_step, lay->small, DIM, hint, W - 2 * lay->left);
    sprintf(s, "CLOSES IN %d S", closes_in);
    footer(s);
}

static void draw_log(void)
{
    int i;
    for (i = 0; i < ntail; ++i) text(lay->left, lay->status_y + i * lay->log_step, lay->small, DIM, tail[i], W - 2 * lay->left);
}

static void draw_working(void)
{
    static const char *const d[] = {"", ".", "..", "..."};
    char t[24];
    sprintf(t, "%s%s", working_on == ROW_LOGS ? "GETTING THE LOGS" : working_on == ROW_INSTALL ? "INSTALLING" : "UNINSTALLING", d[dots & 3]);
    title(t, INK, 0);
    draw_log();
}

static void draw_result(void)
{
    const char *t = result == 0 ? (working_on == ROW_INSTALL ? "INSTALLED" : "UNINSTALLED") : "NOT DONE";
    int i;
    for (i = 0; i < ntail && result == 0; ++i) if (starts_with(tail[i], "UPDATED")) t = "UPDATED";
    title(t, result == 0 ? INK : BAD, 0);
    if (nrows) {
        text(lay->left, lay->status_y, lay->body, INK, "RESTART FOR THE CHANGES TO TAKE EFFECT", W - 2 * lay->left);
        draw_rows(lay->rows_top, lay->foot_y);
        return;
    }
    draw_log();
    footer("PRESS THE IDRIVE TO GO BACK");
}

/* our layer */

#define MAXL 8
#define CAPTURE 6 /* camera, video and CarPlay: never touched */

static void *gfx, *layer[MAXL], *own, *surf[2], *panel_surf[2]; /* the panel waits there while the logs have the whole screen */
static int nl, mine = -1, front, home = -1;
static int was_src[4], was_dst[4];
static const unsigned char opaque[40] __attribute__((aligned(8))) = {[16] = 0xff};

static int layer_on(int n, int *src, int *dst)
{
    unsigned char b[512] __attribute__((aligned(8)));
    int i;
    memset(b, 0, sizeof b);
    if (gf_layer_query_state(layer[n], b) != 0) return -1;
    for (i = 0; i < 4; ++i) { src[i] = (int)le32(b + 16 + 4 * i); dst[i] = (int)le32(b + 32 + 4 * i); }
    return le32(b) != 0;
}

static int start_painting(void) /* on the hidden picture when there are two, else right on the one that shows */
{
    int b = surf[1] ? !front : 0;
    if (mine < 0 || gf_context_set_surface(ctx, surf[b]) != 0 || gf_draw_begin(ctx) != 0) return 0;
    front = b;
    return 1;
}

static void draw_part(int left, int top, int right, int bottom) /* up to right and bottom */
{
    if (surf[1]) { left = top = 0; right = W; bottom = H; }
    clip_left = left < 0 ? 0 : left; clip_right = right > W ? W : right;
    clip_top = top < 0 ? 0 : top; clip_bottom = bottom > H ? H : bottom;
    background();
    if (screen == STARTING) draw_starting();
    else if (screen == MAIN) draw_main();
    else if (screen == WORKING) draw_working();
    else if (screen == RESULT) draw_result();
    else if (screen == RESTARTING) title("RESTARTING", INK, 0);
    else if (screen == LIST) draw_list();
    else if (screen == GRAPH) draw_graph();
    else draw_failed();
}

static void show_painting(void)
{
    gf_draw_flush(ctx); gf_draw_end(ctx);
    gf_layer_set_surfaces(own, &surf[front], 1);
    gf_layer_update(own, 0);
}

static void paint(int top, int bottom) { if (start_painting()) { draw_part(0, top, W, bottom); show_painting(); } }

static void drop(void)
{
    if (ctx) gf_context_free(ctx);
    if (surf[1]) gf_surface_free(surf[1]);
    if (surf[0]) gf_surface_free(surf[0]);
    if (panel_surf[1]) gf_surface_free(panel_surf[1]);
    if (panel_surf[0]) gf_surface_free(panel_surf[0]);
    if (own) gf_layer_detach(own);
    ctx = surf[0] = surf[1] = panel_surf[0] = panel_surf[1] = own = 0;
    mine = -1;
}

static int get_order(void *disp, unsigned *o)
{
    int i, seen = 0;
    if (gf_display_get_layer_order(disp, (unsigned)nl, o) != 0) return -1;
    for (i = 0; i < nl; ++i) { if (o[i] >= (unsigned)nl) return -1; seen |= 1 << o[i]; }
    return seen == (1 << nl) - 1 ? 0 : -1;
}

static int move_to(void *disp, int n, int where)
{
    unsigned o[MAXL], w[MAXL + 1];
    int i, k = 0;
    if (n < 0 || get_order(disp, o) != 0) return -1;
    if (o[where] == (unsigned)n) return 0;
    for (i = 0; i < nl; ++i) if (o[i] == (unsigned)n && home < 0) home = i;
    for (i = 0; i < nl; ++i) {
        if (k == where) w[k++] = (unsigned)n;
        if (o[i] != (unsigned)n) w[k++] = o[i];
    }
    if (k == where) w[k++] = (unsigned)n;
    if (k != nl) return -1;
    return gf_display_set_layer_order(disp, w, 0) == 0 ? 1 : -1;
}

/* pictures for one layer in the size of a look, 0 = at least one */
static int make_pictures(int n, const struct look *l)
{
    int k, rc;
    for (k = 0; k < 2; ++k) {
        rc = gf_surface_create_layer(&surf[k], &own, 1, 0, l->w, l->h, FMT, 0, 1);
        LOG("layer %d: %dx%d picture %d rc=%d\n", n, l->w, l->h, k, rc);
        if (rc != 0) { surf[k] = 0; break; }
    }
    return surf[0] ? 0 : -1;
}

static int show_screen(void *disp) /* a free layer in front of everything: the whole screen, or a panel in its middle */
{
    static const int pick[] = {5, 4, 3, 1, 7};
    const struct look *looks[3];
    unsigned i;
    int rc, k, x, y, nlooks = 0;
    if (SW >= full.w && SH >= full.h) looks[nlooks++] = &full;
    looks[nlooks++] = &panel;
    looks[nlooks++] = &small;
    for (i = 0; i < sizeof pick / sizeof pick[0]; ++i) {
        int n = pick[i], src[4], dst[4], on;
        if (n >= nl || n == CAPTURE) continue;
        if ((on = layer_on(n, src, dst)) != 0) { LOG("layer %d: %s\n", n, on > 0 ? "in use" : "state unreadable"); continue; }
        if ((rc = gf_layer_attach(&own, disp, (unsigned)n, 1)) != 0) { own = 0; LOG("layer %d: attach rc=%d\n", n, rc); continue; }
        for (k = 0; k < nlooks; ++k) {
            if (make_pictures(n, looks[k]) == 0) break;
            if (surf[0]) { gf_surface_free(surf[0]); surf[0] = 0; }
        }
        if (k == nlooks) { drop(); continue; }
        if ((rc = gf_context_create(&ctx)) != 0) { ctx = 0; LOG("layer %d: drawing rc=%d\n", n, rc); drop(); continue; }
        lay = looks[k];
        W = lay->w; H = lay->h;
        x = (SW - W) / 2; y = (SH - H) / 2;
        for (k = 0; k < 4; ++k) { was_src[k] = src[k]; was_dst[k] = dst[k]; }
        mine = n;
        paint(0, H);
        gf_layer_set_src_viewport(own, 0, 0, W - 1, H - 1);
        gf_layer_set_dst_viewport(own, x, y, x + W - 1, y + H - 1);
        gf_layer_set_blending(own, opaque);
        gf_layer_enable(own);
        rc = gf_layer_update(own, 0);
        LOG("layer %d: shown %dx%d, %d pictures, rc=%d, to the front %d\n", n, W, H, surf[1] ? 2 : 1, rc, move_to(disp, n, nl - 1));
        if (rc == 0) return 0;
        gf_layer_disable(own); gf_layer_update(own, 0);
        drop();
    }
    LOG("no layer could show the menu\n");
    return -1;
}

static void place(const struct look *l) /* on the screen with the next painting */
{
    int x = (SW - l->w) / 2, y = (SH - l->h) / 2;
    lay = l;
    W = l->w; H = l->h;
    gf_layer_set_src_viewport(own, 0, 0, W - 1, H - 1);
    gf_layer_set_dst_viewport(own, x, y, x + W - 1, y + H - 1);
}

/* the graphics memory has zones. Ours has 3 MB, too little for the whole screen. BMW's layermanager gives programs two whole */
/* screens from zone 1, which has 34 MB. We take one while the logs are open, without it they stay in the panel */
#define OUR_ZONE 0
#define BIG_ZONE 1

static const struct look *panel_look;

static void big_screen(void)
{
    void *big = 0;
    int rc;
    if (mine < 0 || W >= wide.w || SW != wide.w || SH != wide.h) return;
    if ((rc = gf_dev_select_zone(gfx, BIG_ZONE)) == 0) rc = gf_surface_create_layer(&big, &own, 1, 0, wide.w, wide.h, FMT, 0, 1);
    gf_dev_select_zone(gfx, OUR_ZONE);
    LOG("logs: whole screen rc=%d\n", rc);
    if (rc != 0 || !big) return;
    panel_surf[0] = surf[0]; panel_surf[1] = surf[1];
    panel_look = lay;
    surf[0] = big; surf[1] = 0;
    place(&wide);
}

static void small_screen(void)
{
    void *big = surf[0];
    surf[0] = panel_surf[0]; surf[1] = panel_surf[1];
    panel_surf[0] = panel_surf[1] = 0;
    front = 0;
    place(panel_look);
    paint(0, H);
    usleep(50000); /* the big one is off the screen by now */
    gf_surface_free(big);
    LOG("logs: back to %dx%d\n", W, H);
}

/* the reversing camera, video and CarPlay have a layer of their own under ours. When it comes on the logs make way */
static int video_came(void)
{
    static int was = 1;
    int src[4], dst[4], now = nl > CAPTURE ? layer_on(CAPTURE, src, dst) > 0 : 0, came = now && !was;
    was = now;
    return came;
}

static void hide_screen(void *disp)
{
    int n = mine, rc;
    if (mine < 0) return;
    gf_layer_disable(own);
    gf_layer_set_src_viewport(own, was_src[0], was_src[1], was_src[2], was_src[3]);
    gf_layer_set_dst_viewport(own, was_dst[0], was_dst[1], was_dst[2], was_dst[3]);
    rc = gf_layer_update(own, 0);
    drop();
    LOG("layer %d: off rc=%d, back in place %d\n", n, rc, home >= 0 ? move_to(disp, n, home) : 0);
}

#define BODY_TOP (lay->rule1 + 2)
#define BODY_BOTTOM (lay->foot_y - 4)
#define FAILED_S 15 /* a problem stays on screen this long */

static int dirty_top, dirty_bottom; /* the band to paint next, none when top >= bottom */

static void want(int top, int bottom)
{
    if (dirty_top >= dirty_bottom) { dirty_top = top; dirty_bottom = bottom; return; }
    if (top < dirty_top) dirty_top = top;
    if (bottom > dirty_bottom) dirty_bottom = bottom;
}

static void repaint(void)
{
    if (dirty_top < dirty_bottom) paint(dirty_top, dirty_bottom);
    dirty_top = dirty_bottom = 0;
}

static void show_progress(int pct) /* while starting: moves the bar */
{
    if (pct == progress) return;
    progress = pct;
    want(lay->status_y, lay->status_y + 3 * lay->status_step);
    repaint();
}

static void step(const char *what, int pct)
{
    doing = what;
    LOG("%s\n", what);
    progress = -1;
    show_progress(pct);
}

static void fail(const char *why) /* says what went wrong, then closes by itself */
{
    LOG("failed: %s\n", why);
    problem = why;
    screen = FAILED;
    want(0, H);
    for (closes_in = FAILED_S; closes_in > 0 && !stopping && mine >= 0; --closes_in) {
        want(lay->foot_y - 2, lay->foot_y + line_h(lay->small) + 2); /* only the count changes */
        repaint();
        usleep(1000000);
    }
}

#define TICK_MS 30
#define IDLE_S 120 /* nothing turned or pressed for this long: the menu closes */

static void move_focus(int by)
{
    int k = focus;
    while (by > 0 && k < nrows - 1) { ++k; if (row_on[k]) { focus = k; --by; } }
    while (by < 0 && k > 0) { --k; if (row_on[k]) { focus = k; ++by; } }
}

static void back_to_main(void)
{
    screen = MAIN;
    focus = 0;
    build_rows();
    if (panel_surf[0]) small_screen(); else want(0, H);
}

/* only comes back when the restart failed */
static void restart(void)
{
    LOG("restarting\n");
    screen = RESTARTING;
    want(0, H);
    repaint();
    sync();
    usleep(1000000);
    sync();
    if (sysmgr_reboot() == 0) usleep(10000000);
    hint = "TURN THE IDRIVE OFF AND ON INSTEAD.";
    fail("COULD NOT RESTART");
}

/* 1 = close the menu */
static int pick(void)
{
    int kind = row_kind[focus];
    if (kind == ROW_APP) { picked[row_app[focus]] ^= 1; build_rows(); return 0; }
    if (kind == ROW_CLOSE) return 1;
    if (kind == ROW_BACK) { back_to_main(); return 0; }
    if (kind == ROW_RESTART) { restart(); return 1; }
    working_on = kind;
    log_from = log_lines();
    ntail = 0;
    if (ask(kind == ROW_LOGS ? "logs" : kind == ROW_INSTALL ? "install" : "uninstall") != 0) { LOG("could not ask menu.sh\n"); return 1; }
    screen = WORKING;
    return 0;
}

#define LOGS_IDLE_S 600 /* time to look at a graph */

/* only what the line moved over is drawn again, and the numbers in the list */
static void slide_line(int turned)
{
    int was = line_x(line), now, left, right;
    move_line(turned);
    now = line_x(line);
    if (surf[1]) { want(0, H); return; }
    left = now < was ? now : was; right = now < was ? was : now;
    if (!start_painting()) return;
    if (role == MARKING) draw_part(0, SAYS_TOP, side.x - 12, SAYS_BOTTOM);
    if (role == MARKING || right - left < 3 * DOT) draw_part(left - DOT, plot.y - DOT, right + DOT + 2, plot.y + plot.h + 7);
    else {
        draw_part(was - DOT, plot.y - DOT, was + DOT + 2, plot.y + plot.h + 7);
        draw_part(now - DOT, plot.y - DOT, now + DOT + 2, plot.y + plot.h + 7);
    }
    draw_part(side.x + 14 + 4 * 6 * side.scale, side.y, W, side.y + side.h);
    draw_part(side.x + 14 + 8 * 6 * side.scale, side.y + 2 * side.h, W, side.y + (ncols + 2) * side.h);
    show_painting();
}

/* 1 = close the menu */
static int look_at_logs(int turned, int pressed, int back)
{
    if (screen == LIST) {
        if (back || (pressed && log_focus == nlogs)) { if (f.only_logs) return 1; back_to_main(); return 0; }
        if (!pressed) { turn_list(turned); want(BODY_TOP, H); return 0; }
        open_log();
        screen = GRAPH;
    } else if (log_problem) {
        if (pressed || back) screen = LIST;
    } else if (role == CHOOSING) {
        if (back) role = LINE_MOVES;
        else if (pressed) pick_chosen();
        else { choose(turned); if (!surf[1]) { if (start_painting()) { draw_part(side.x - 6, side.y, W, H); show_painting(); } return 0; } }
    } else if (back) {
        if (role == MARKING) role = LINE_MOVES; else if (zoomed) whole_log(); else screen = LIST;
    } else if (pressed) {
        if (role == MARKING) zoom_in(); else { role = CHOOSING; chosen = !can_zoom(); }
    } else { slide_line(turned); return 0; }
    want(0, H);
    return 0;
}

/* the menu itself, once the knob is ours */
static void run_menu(void *disp)
{
    int tick, turned, pressed, back, log_seen = 0, raised = 0;
    long started = time(0), last_input = started;
    screen = MAIN;
    if (f.only_logs) { working_on = ROW_LOGS; ntail = 0; if (ask("logs") == 0) screen = WORKING; }
    want(0, H);
    for (tick = 0; !stopping; ++tick) {
        long now = time(0);
        int knob = held ? read_knob(&turned, &pressed, &back) : -1;
        if (knob == 0 && (turned || pressed || back)) last_input = now;
        if (screen == MAIN) {
            if (knob < 0 || back || now - last_input > IDLE_S) { LOG("%ld s closed: %s\n", now - started, knob < 0 ? "knob gone" : back ? "back" : "idle"); return; }
            if (turned) { move_focus(turned); want(lay->rule2 + 2, H); }
            if (pressed) {
                if (pick()) { LOG("%ld s closed\n", now - started); return; }
                if (screen == WORKING) want(0, H); else want(lay->rule2 + 2, H);
            }
        } else if (screen == WORKING) {
            int rc = answer();
            if (tick % 16 == 0) {
                int n = log_lines();
                ++dots;
                want(0, BODY_TOP);
                if (n != log_seen) want(BODY_TOP, BODY_BOTTOM);
                log_seen = n;
            }
            if (rc >= 0 && working_on == ROW_LOGS) {
                unlink(file("done"));
                read_list();
                LOG("%ld s logs: %d\n", now - started, nlogs);
                screen = LIST;
                big_screen();
                last_input = now;
                want(0, H);
            } else if (rc >= 0) {
                result = rc;
                unlink(file("done"));
                log_lines();
                read_facts();
                build_result_rows();
                screen = RESULT;
                last_input = now;
                want(0, H);
                LOG("%ld s %s: %s\n", now - started, working_on == ROW_INSTALL ? "install" : "uninstall", rc == 0 ? "done" : "not done");
            }
        } else if (screen == LIST || screen == GRAPH) {
            ++still;
            if (tick % 8 == 0 && video_came()) { LOG("%ld s closed: video\n", now - started); return; }
            if (knob < 0 || now - last_input > LOGS_IDLE_S) { LOG("%ld s closed: %s\n", now - started, knob < 0 ? "knob gone" : "idle"); return; }
            if ((turned || pressed || back) && look_at_logs(turned, pressed, back)) { LOG("%ld s closed: logs\n", now - started); return; }
        } else {
            if (knob < 0 || now - last_input > IDLE_S) return;
            if (turned && nrows) { move_focus(turned); want(BODY_TOP, H); }
            if (back || (pressed && !nrows)) back_to_main();
            else if (pressed && pick()) return;
        }
        if (screen != WORKING && tick % 64 == 0 && access(stick_apps, 0) != 0) { LOG("stick gone\n"); return; }
        if (tick % 32 == 0 && move_to(disp, mine, nl - 1) > 0 && ++raised <= 20) LOG("%ld s moved to the front again\n", now - started);
        repaint();
        usleep(TICK_MS * 1000);
    }
}

int main(int argc, char **argv)
{
    void *disp = 0;
    unsigned char dinfo[512] __attribute__((aligned(8))), sinfo[512] __attribute__((aligned(8)));
    int i, rc;

    if (argc < 3) return 2;
    files = argv[1];
    lg = fopen(argv[2], "w");
    signal(15, on_signal);
    signal(2, on_signal);
    signal(1, (void (*)(int))1); /* the stick may go away */
    LOG("menu v2 started\n");

    /* the screen first, so there is always something to see */
    memset(dinfo, 0, sizeof dinfo);
    memset(sinfo, 0, sizeof sinfo);
    if ((rc = gf_dev_attach(&gfx, 0, dinfo)) != 0) { gfx = 0; LOG("graphics rc=%d\n", rc); goto end; }
    if ((rc = gf_display_attach(&disp, gfx, 0, sinfo)) != 0) { disp = 0; LOG("display rc=%d\n", rc); goto end; }
    SW = sinfo[8] | sinfo[9] << 8;
    SH = sinfo[10] | sinfo[11] << 8;
    LOG("display %dx%d\n", SW, SH);
    if (SW < small.w || SH < small.h || SW > 2048 || SH > 1024) { LOG("unexpected screen size\n"); goto end; }
    for (nl = 0; nl < MAXL && gf_layer_attach(&layer[nl], disp, (unsigned)nl, 1) == 0; ++nl) ;
    LOG("layers %d\n", nl);
    rc = read_facts();
    if (show_screen(disp) != 0) goto end;
    if (rc != 0) { fail("STICK FILES ARE INCOMPLETE"); goto close; }
    for (i = 0; i < f.napps; ++i) picked[i] = 1;
    build_rows();

    step("CONNECTING", 10);
    for (i = 3; i < argc && as < 0 && !stopping; ++i) if (open_hmi(argv[i])) LOG("HmiMain is %s\n", argv[i]);
    if (as < 0) { fail("COULD NOT CONNECT TO THE IDRIVE"); goto close; }
    step("CONNECTING", 60);
    find_knob();
    if (!ctl) { fail("COULD NOT CONNECT TO THE IDRIVE"); goto close; }
    step("READY", 100);
    if (take_knob() != 0) { fail("THE IDRIVE IS BUSY, TRY AGAIN"); goto close; }
    run_menu(disp);

close:
    hide_screen(disp);
    wait_for_let_go();
    give_knob_back();
end:
    give_knob_back();
    for (i = 0; i < nl; ++i) gf_layer_detach(layer[i]);
    if (as >= 0) close(as);
    if (disp) gf_display_detach(disp);
    if (gfx) gf_dev_detach(gfx);
    LOG("done\n");
    if (lg) fclose(lg);
    return 0;
}
