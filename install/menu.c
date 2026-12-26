/* the cic-tools menu shown while the stick is in */
/* usage: menu FILES LOG /proc/<pid>...  reads FILES.facts, asks with FILES.do and FILES.go, the answer is FILES.done */
typedef struct FILE FILE;
extern FILE *fopen(const char *, const char *);
extern int fprintf(FILE *, const char *, ...);
extern int fflush(FILE *);
extern int fclose(FILE *);
extern char *fgets(char *, int, FILE *);
extern int unlink(const char *);
extern int access(const char *, int);
extern long time(long *);
extern void (*signal(int, void (*)(int)))(int);
extern void sync(void);
extern int sysmgr_reboot(void);

static FILE *lg;
static int loglines;
#define LOG(...) do { if (lg && loglines < 2000) { ++loglines; fprintf(lg, __VA_ARGS__); fflush(lg); } } while (0)

static volatile int stopping;
static void on_signal(int s) { (void)s; stopping = 1; }

static int starts_with(const char *s, const char *p)
{
    while (*p) if (*s++ != *p++) return 0;
    return 1;
}

#include "../shared/knob.h"
#include "../shared/layer.h"

/* what menu.sh found, and talking to it */

#define MAXAPPS 4
#define LINE 128

static const char *files;
static char path_buf[160];
static struct facts {
    char stick[24], installed[24], coding[12], software[12], usb[48], log[96];
    int half, held, napps, boot; /* boot: 0 did not start, 1 started, 2 starts next time, 3 only loaded */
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

static int W, H, clip_top, clip_bottom; /* panel size; only rows in the clip band are drawn */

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
    if (x < 0) { w += x; x = 0; }
    if (y < clip_top) { h -= clip_top - y; y = clip_top; }
    if (x + w > W) w = W - x;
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

/* the screens */

enum { STARTING, MAIN, WORKING, RESULT, RESTARTING, FAILED };
enum { ROW_APP, ROW_INSTALL, ROW_UNINSTALL, ROW_CLOSE, ROW_RESTART, ROW_BACK };
#define MAXROWS (MAXAPPS + 3)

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
        sprintf(row_text[nrows], "%s", same_text(name, "VOLUME") ? "VOLUME BAR" : same_text(name, "CODES") ? "FAULT CODES" : name);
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
    h = gap - 6;
    for (i = 0; i < nrows; ++i) {
        int y = top + i * gap;
        if (i == focus) {
            color(FOCUS_EDGE); box(lay->left - 12, y, wide + 24, h);
            color(AMBER); box(lay->left - 10, y + 2, wide + 20, h - 4);
            color(FOCUS_FILL); box(lay->left - 8, y + 4, wide + 16, h - 8);
        }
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
    sprintf(t, "%s%s", working_on == ROW_INSTALL ? "INSTALLING" : "UNINSTALLING", d[dots & 3]);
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

/* our picture in front of the iDrive */

static int front; /* which of the two shows */

/* draws rows top to bottom - 1, on the hidden picture when there are two (with one, only the band changes on screen) */
static void paint(int top, int bottom)
{
    int b = surf[1] ? !front : 0;
    if (mine < 0) return;
    if (surf[1]) { top = 0; bottom = H; }
    clip_top = top < 0 ? 0 : top; clip_bottom = bottom > H ? H : bottom;
    if (gf_context_set_surface(ctx, surf[b]) != 0 || gf_draw_begin(ctx) != 0) return;
    background();
    if (screen == STARTING) draw_starting();
    else if (screen == MAIN) draw_main();
    else if (screen == WORKING) draw_working();
    else if (screen == RESULT) draw_result();
    else if (screen == RESTARTING) title("RESTARTING", INK, 0);
    else draw_failed();
    gf_draw_flush(ctx); gf_draw_end(ctx);
    front = b;
    gf_layer_set_surfaces(own, &surf[front], 1);
    gf_layer_update(own, 0);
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

static int show_screen(void) /* a free layer in front of everything: the whole screen, or a panel in its middle */
{
    const struct look *looks[3];
    int rc, i, k, nlooks = 0;
    if (SW >= full.w && SH >= full.h) looks[nlooks++] = &full;
    looks[nlooks++] = &panel;
    looks[nlooks++] = &small;
    for (i = 0; i < OUR_LAYERS; ++i) {
        if (take_layer(our_layers[i]) != 0) continue;
        for (k = 0; k < nlooks; ++k) {
            if (make_pictures(mine, looks[k]) == 0) break;
            if (surf[0]) { gf_surface_free(surf[0]); surf[0] = 0; }
        }
        if (k == nlooks) { drop(); continue; }
        if ((rc = gf_context_create(&ctx)) != 0) { ctx = 0; LOG("layer %d: drawing rc=%d\n", mine, rc); drop(); continue; }
        lay = looks[k];
        W = lay->w; H = lay->h;
        paint(0, H);
        if (show_layer(W, H) == 0) return 0;
        gf_layer_disable(own); gf_layer_update(own, 0);
        drop();
    }
    LOG("no layer could show the menu\n");
    return -1;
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
#define KNOB_WAIT_S 45 /* the iDrive can still be starting */
#define SEARCH_S 15 /* so often in all of its memory, otherwise only where it should be */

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
    want(0, H);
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
    if (ask(kind == ROW_INSTALL ? "install" : "uninstall") != 0) { LOG("could not ask menu.sh\n"); return 1; }
    screen = WORKING;
    return 0;
}

/* a busy iDrive takes a while, and so do the monitor and the fault codes to make way */
static int wait_for_knob(void)
{
    int i;
    for (i = 0; i < KNOB_WAIT_S * 10 && !stopping; ++i) {
        if (i == 20) step("WAITING FOR THE IDRIVE", 20);
        if (i > 20) show_progress(20 + 80 * i / (KNOB_WAIT_S * 10));
        if (!knob_is_there()) knob.ctl = 0;
        if (!knob.ctl && i % 10 == 0) find_knob(i % (SEARCH_S * 10) == 0);
        if (knob.ctl && take_knob() == 0) return 0;
        usleep(100000);
    }
    return -1;
}

/* the menu itself, once the knob is ours */
static void run_menu(void)
{
    int tick, turned, pressed, back, log_seen = 0, raised = 0;
    long started = time(0), last_input = started;
    screen = MAIN;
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
            if (rc >= 0) {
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
        } else {
            if (knob < 0 || now - last_input > IDLE_S) return;
            if (turned && nrows) { move_focus(turned); want(BODY_TOP, H); }
            if (back || (pressed && !nrows)) back_to_main();
            else if (pressed && pick()) return;
        }
        if (screen != WORKING && tick % 64 == 0 && access(stick_apps, 0) != 0) { LOG("stick gone\n"); return; }
        if (tick % 32 == 0 && move_to(mine, nl - 1) > 0 && ++raised <= 20) LOG("%ld s moved to the front again\n", now - started);
        repaint();
        usleep(TICK_MS * 1000);
    }
}

int main(int argc, char **argv)
{
    int i, rc;

    if (argc < 3) return 2;
    files = argv[1];
    lg = fopen(argv[2], "w");
    signal(15, on_signal);
    signal(2, on_signal);
    signal(1, (void (*)(int))1); /* the stick may go away */
    LOG("menu v2 started\n");

    /* the screen first, so there is always something to see */
    if (attach_screen() != 0) goto end;
    if (SW < small.w || SH < small.h || SW > 2048 || SH > 1024) { LOG("unexpected screen size\n"); goto end; }
    rc = read_facts();
    if (show_screen() != 0) goto end;
    if (rc != 0) { fail("STICK FILES ARE INCOMPLETE"); goto close; }
    for (i = 0; i < f.napps; ++i) picked[i] = 1;
    build_rows();

    step("CONNECTING", 10);
    for (i = 3; i < argc && as < 0 && !stopping; ++i) if (open_hmi(argv[i])) LOG("HmiMain is %s\n", argv[i]);
    if (as < 0 || wait_for_knob() != 0) { fail("THE IDRIVE IS STILL BUSY, TRY AGAIN IN A MOMENT"); goto close; }
    run_menu();

close:
    hide_screen();
    wait_for_let_go();
    give_knob_back();
end:
    give_knob_back();
    detach_screen();
    if (as >= 0) close(as);
    LOG("done\n");
    if (lg) fclose(lg);
    return 0;
}
