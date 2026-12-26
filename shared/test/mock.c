/* the CIC's screen and memory for the tests on the Mac. The screen is a file, so it stays when the program is killed: */
/* program_test.py sees it there and changes what BMW's programs would change */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#define W 1280
#define H 480
#define LAYERS 8

static struct screen {
    int on[LAYERS], view[LAYERS][8];
    unsigned order[LAYERS];
    int bad, updates, hang, full, no_picture;
    unsigned dots[H][W];
} *s;
struct layer { int n, on, dirty, view[8]; };
static int drawing, surfaces, contexts;
static unsigned pen;

static void bad(const char *what) { ++s->bad; fprintf(stderr, "MOCK: %s\n", what); }

const char *in_root(const char *name)
{
    static char path[4][300];
    static int k;
    k = (k + 1) % 4;
    snprintf(path[k], sizeof path[k], "%s%s", getenv("CICTOOLS_ROOT"), name);
    return path[k];
}

static void look(void)
{
    int f;
    if (s) return;
    if ((f = openat(AT_FDCWD, in_root("/screen"), O_RDWR)) < 0) { perror("screen"); exit(9); }
    s = mmap(0, sizeof *s, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
    close(f);
}

/* files: with the CIC's flags, and a memory that can be full */
static int is_memory(int f)
{
    char path[1024];
    return fcntl(f, F_GETPATH, path) == 0 && strlen(path) > 3 && !strcmp(path + strlen(path) - 3, "/as");
}

int mock_open(const char *path, int how, ...)
{
    int f;
    look();
    if (drawing) bad("a file is opened while drawing");
    f = openat(AT_FDCWD, path, (how & 3) | (how & 0x100 ? O_CREAT : 0) | (how & 0x200 ? O_TRUNC : 0) | O_CLOEXEC, 0644);
    if (f < 0 || !(how & 3) || !is_memory(f) || flock(f, LOCK_EX | LOCK_NB) == 0) return f;
    close(f); /* only one program can write to the memory of another one */
    errno = EBUSY;
    return -1;
}

long mock_read(int f, void *to, unsigned n)
{
    if (drawing) bad("a file is read while drawing");
    return read(f, to, n);
}

long mock_write(int f, const void *from, unsigned n)
{
    if (s->full && !is_memory(f)) { errno = ENOSPC; return -1; }
    return write(f, from, n);
}

long long mock_seek(int f, long long at, int way) { return lseek(f, at, way); }

/* time goes FAST times as fast, so the tests do not have to wait. Only usleep takes as long as it should */
static int fast(void) { return getenv("FAST") ? atoi(getenv("FAST")) : 1; }

int mock_clock(int which, struct timespec *t)
{
    long long ns;
    clock_gettime(CLOCK_MONOTONIC, t);
    ns = (t->tv_sec % 1000000 * 1000000000LL + t->tv_nsec) * fast();
    t->tv_sec = ns / 1000000000; t->tv_nsec = ns % 1000000000;
    return 0;
}

unsigned mock_alarm(unsigned seconds)
{
    struct itimerval t = {{0, 0}, {0, 0}};
    long long us = seconds * 1000000LL / (fast() > 5 ? 5 : fast()); /* the Mac is busy with the other tests */
    t.it_value.tv_sec = us / 1000000; t.it_value.tv_usec = us % 1000000;
    setitimer(ITIMER_REAL, &t, 0);
    return 0;
}

int setprio(int who, int to) { return 0; }

/* the processor: the file load has our thousandths of it and those of all programs */
int ClockId(int process, int thread) { return process; }

int ClockTime(int id, const unsigned long long *set, unsigned long long *ns)
{
    static unsigned long long used, idle;
    static long long before;
    struct timespec t;
    int own = 10, all = 200;
    long long now;
    FILE *f = fopen(in_root("/load"), "r");
    if (f) { if (fscanf(f, "%d %d", &own, &all) != 2) own = 10; fclose(f); }
    mock_clock(0, &t);
    now = t.tv_sec * 1000000000LL + t.tv_nsec;
    if (before) { used += (now - before) / 1000 * own; idle += (now - before) / 1000 * (1000 - all); }
    before = now;
    *ns = id ? idle : used;
    return 0;
}

int spawn(const char *path, int n, const int *files, const void *how, char *const *argv, char *const *envp)
{
    pid_t p = fork();
    int i;
    if (p) return p;
    setpgid(0, 0);
    for (i = 0; i < n; ++i) dup2(files[i], i);
    for (i = n; i < 64; ++i) close(i);
    execve(path, argv, envp);
    _exit(127);
}

/* the memory of BMW's programs: one area, and the name is in a file next to it */
#define AREA 0x9630000u
#define AREA_SIZE 0xf0000u
int devctl(int f, int what, void *to, unsigned n, int *got)
{
    unsigned *m = to;
    char path[1024];
    FILE *o;
    if (what == 0x40300802) {
        memset(to, 0, 48);
        m[0] = AREA; m[2] = AREA_SIZE; m[4] = 0x302;
        *got = 1;
        return 0;
    }
    if (what != 0x40100803 || fcntl(f, F_GETPATH, path) != 0) return -1;
    strcpy(path + strlen(path) - 2, "name");
    if (!(o = fopen(path, "r"))) return -1;
    if (!fgets((char *)to + 8, 200, o)) path[0] = 0;
    fclose(o);
    return 0;
}

int gf_dev_attach(void **d, const char *name, void *info) { look(); *d = s; return 0; }
void gf_dev_detach(void *d) { if (surfaces || contexts) bad("something of the picture is left"); }
int gf_display_attach(void **d, void *dev, unsigned n, void *info) { unsigned short size[2] = {W, H}; memcpy((char *)info + 8, size, 4); *d = s; return 0; }
void gf_display_detach(void *d) {}
int gf_display_get_layer_order(void *d, unsigned n, unsigned *o) { memcpy(o, s->order, sizeof s->order); return 0; }

int gf_display_set_layer_order(void *d, unsigned *o, unsigned flags)
{
    int i, seen = 0;
    for (i = 0; i < LAYERS; ++i) seen |= 1 << o[i];
    if (seen != 255) bad("a wrong order");
    memcpy(s->order, o, sizeof s->order);
    return 0;
}

int gf_layer_attach(void **l, void *d, unsigned n, unsigned flags)
{
    struct layer *x;
    if (n >= LAYERS) return 7;
    x = calloc(1, sizeof *x);
    x->n = n;
    *l = x;
    return 0;
}

void gf_layer_detach(void *l) { free(l); }
int gf_layer_query_state(void *l, void *to) { struct layer *x = l; memcpy(to, &s->on[x->n], 4); memcpy((char *)to + 16, s->view[x->n], 32); return 0; }
void gf_layer_enable(void *l) { ((struct layer *)l)->on = 1; }
void gf_layer_disable(void *l) { ((struct layer *)l)->on = 0; }
void gf_layer_set_surfaces(void *l, void **surface, int n) { if (!*surface) bad("no picture to show"); }
void gf_layer_set_blending(void *l, const void *how) {}

static void set_view(struct layer *x, int at, int a, int b, int c, int d)
{
    int v[4] = {a, b, c, d};
    memcpy(x->view + at, v, sizeof v);
    x->dirty = 1;
}
void gf_layer_set_src_viewport(void *l, int a, int b, int c, int d) { set_view(l, 0, a, b, c, d); }
void gf_layer_set_dst_viewport(void *l, int a, int b, int c, int d) { set_view(l, 4, a, b, c, d); }

int gf_layer_update(void *l, unsigned flags)
{
    struct layer *x = l;
    while (s->hang) usleep(1000);
    if (x->n == 6 || x->n == 2) bad("a layer of BMW's was changed");
    s->on[x->n] = x->on;
    if (x->dirty) memcpy(s->view[x->n], x->view, sizeof x->view);
    x->dirty = 0;
    ++s->updates;
    return 0;
}

static int zone;
int gf_dev_select_zone(void *d, int z) { zone = z; return 0; }
int gf_surface_create_layer(void **surface, void **l, int n, int i, int w, int h, unsigned format, void *p, unsigned flags)
{
    if (zone != 1 || w != W || h != H) bad("a picture that does not fit");
    if (s->no_picture) return 2;
    *surface = s->dots;
    ++surfaces;
    return 0;
}
void gf_surface_free(void *surface) { if (zone) bad("left in the big zone"); --surfaces; }
int gf_context_create(void **c) { *c = &pen; ++contexts; return 0; }
void gf_context_free(void *c) { --contexts; }
int gf_context_set_surface(void *c, void *surface) { if (!surface) bad("nothing to draw on"); return 0; }
void gf_context_set_fgcolor(void *c, unsigned v) { pen = v; }
int gf_draw_begin(void *c) { if (drawing++) bad("drawing twice"); return 0; }
int gf_draw_flush(void *c) { return 0; }
void gf_draw_end(void *c) { if (--drawing) bad("not drawing"); }
void gf_draw_rect(void *c, int left, int top, int right, int bottom)
{
    int x, y;
    if (!drawing) bad("not drawing");
    if (left < 0 || top < 0 || right >= W || bottom >= H || right < left || bottom < top) { bad("outside"); return; }
    for (y = top; y <= bottom; ++y) for (x = left; x <= right; ++x) s->dots[y][x] = pen;
}
