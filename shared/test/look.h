/* the CIC's screen faked for pictures on the Mac. The test that includes this after main.c has whole_picture */
extern int printf(const char *, ...), snprintf(char *, unsigned long, const char *, ...), fputc(int, FILE *);
extern int rand(void), strcmp(const char *, const char *), mkdir(const char *, int);
extern void srand(unsigned), *memcpy(void *, const void *, unsigned long);
extern char *getenv(const char *);
extern unsigned long strlen(const char *);
extern char *strstr(const char *, const char *);
extern int strncmp(const char *, const char *, unsigned long), getpid(void);
extern long long lseek(int, long long, int);

static unsigned pen, dots[H][W];
static unsigned char drawn[H][W];
static int rects, outside, counting, twice, fails, clicks;
static const char *folder;

int gf_dev_attach(void **d, const char *n, void *i) { return -1; }
void gf_dev_detach(void *d) {}
int gf_dev_select_zone(void *d, int z) { return 0; }
int gf_display_attach(void **d, void *v, unsigned n, void *i) { return -1; }
void gf_display_detach(void *d) {}
int gf_display_get_layer_order(void *d, unsigned n, unsigned *o) { return -1; }
int gf_display_set_layer_order(void *d, unsigned *o, unsigned f) { return -1; }
int gf_layer_attach(void **l, void *d, unsigned n, unsigned f) { return -1; }
void gf_layer_detach(void *l) {}
int gf_layer_query_state(void *l, void *s) { return -1; }
void gf_layer_enable(void *l) {}
void gf_layer_disable(void *l) {}
void gf_layer_set_surfaces(void *l, void **s, int n) {}
void gf_layer_set_src_viewport(void *l, int a, int b, int c, int d) {}
void gf_layer_set_dst_viewport(void *l, int a, int b, int c, int d) {}
void gf_layer_set_blending(void *l, const void *b) {}
int gf_layer_update(void *l, unsigned f) { return 0; }
int gf_surface_create_layer(void **s, void **l, int n, int f, int w, int h, unsigned m, void *p, unsigned u) { return -1; }
void gf_surface_free(void *s) {}
int gf_context_create(void **c) { return -1; }
void gf_context_free(void *c) {}
int gf_context_set_surface(void *c, void *s) { return 0; }
int gf_draw_begin(void *c) { return 0; }
void gf_draw_end(void *c) {}
int gf_draw_flush(void *c) { return 0; }
int setprio(int p, int to) { return 0; }
int devctl(int fd, int c, void *d, unsigned n, int *r) { return -1; }
int open64(const char *p, int f, ...) { return open(p, f); }
long long lseek64(int fd, long long at, int way) { return lseek(fd, at, way); }
int spawn(const char *p, int n, const int *f, const void *h, char *const *a, char *const *e) { return 0; }
void gf_context_set_fgcolor(void *c, unsigned v) { pen = v & 0xffffff; }
void gf_draw_rect(void *c, int x1, int y1, int x2, int y2)
{
    int x, y;
    ++rects;
    if (x1 < 0 || y1 < 0 || x2 >= W || y2 >= H || x2 < x1 || y2 < y1) { ++outside; return; }
    for (y = y1; y <= y2; ++y) for (x = x1; x <= x2; ++x) {
        if (counting) { if (drawn[y][x] && dots[y][x] != pen) ++twice; drawn[y][x] = 1; }
        dots[y][x] = pen;
    }
}

static void check(int ok, const char *what) { fails += !ok; printf("%s   %s\n", ok ? "ok" : "FAIL", what); }

static void save(const char *name)
{
    char p[300];
    FILE *f;
    int x, y;
    snprintf(p, sizeof p, "%s/%s.ppm", folder, name);
    if (!(f = fopen(p, "wb"))) return;
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) { fputc(dots[y][x] >> 16, f); fputc(dots[y][x] >> 8 & 255, f); fputc(dots[y][x] & 255, f); }
    fclose(f);
}

static void whole_picture(void);

static int same_as_whole(void) /* the parts painted so far give the same picture as painting it all */
{
    static unsigned was[H][W];
    int x, y, n = 0;
    memcpy(was, dots, sizeof was);
    whole_picture();
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) n += was[y][x] != dots[y][x];
    if (n) printf("       %d dots differ\n", n);
    return !n;
}

__attribute__((unused)) static int painted(unsigned colour)
{
    int x, y, n = 0;
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) n += dots[y][x] == colour;
    return n;
}

__attribute__((unused)) static void count(void) { counting = 1; rects = twice = 0; memset(drawn, 0, sizeof drawn); }
#define O_ADD 0x209 /* write only, append, create, as the Mac has them */
