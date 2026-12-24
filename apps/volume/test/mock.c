/* fake CIC screen for the Mac tests: layer 2 is the BMW menus, 6 the camera */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#define OBJ 0xb1a0000u
#define MOVED 0xb1a1000u /* where the volume setting goes with LOST */
static int vf = -1, dev_reads, shots; static void *shown_s;
static void setvol(int v) { unsigned char b = v; if (vf < 0) vf = open(getenv("FAKEAS"), O_RDWR); pwrite(vf, &b, 1, OBJ + 0x54); pwrite(vf, &b, 1, 0xb170060); }

struct drv { int on, src[4], dst[4], foreign; } D[8];
struct lay { int n, passive, on, dirty, src[4], dst[4]; };
static int bad, updates, live_surf, live_lay, live_ctx; static time_t t0; static int phase;
int mode2d = 1; static unsigned O[8] = {0, 6, 1, 3, 4, 5, 7, 2}; static const unsigned O0[8] = {0, 6, 1, 3, 4, 5, 7, 2};
static void bytes(unsigned char *p, int v) { memcpy(p, &v, 4); }
static void script(void) {            /* what the real CIC may do meanwhile */
    long t = time(0) - t0;
    if (t >= 2 && phase == 0) { int i; phase = 1; for (i = 0; i < 8; ++i) if (!D[i].foreign) D[i].on = 0; memcpy(O, O0, sizeof O); }   /* screen change */
    if (getenv("LOST") && t >= 3) { /* the volume setting moves, holding 33 */
        static int ls; unsigned char z[4] = {0}, v = 33; unsigned w[3] = {0x83f346c, 0x10017, 0x73726550};
        if (!ls) { ls = 1; if (vf < 0) vf = open(getenv("FAKEAS"), O_RDWR); pwrite(vf, z, 4, OBJ + 0x3c); pwrite(vf, &w[0], 4, MOVED); pwrite(vf, &w[1], 4, MOVED + 8); pwrite(vf, &w[2], 4, MOVED + 0x3c); pwrite(vf, &v, 1, MOVED + 0x54); } }
    if (getenv("LOST") && t >= 5 && !D[7].on) { static int lc; if (!lc++) { ++bad; fprintf(stderr, "MOCK: not shown again after the move\n"); } }
    if (getenv("ONCE")) { static int done; if (!done && t >= atoi(getenv("ONCE"))) { done = 1; setvol(30); } }   /* one change at that second */
    else if (!getenv("MUTE") && !getenv("STILL") && !getenv("LOST")) { static int vs; static const struct { int t, v; } V[] = {{3, 23}, {4, 45}, {5, 60}, {6, 9}, {9, 0}}; if (vs < 5 && t >= V[vs].t) setvol(V[vs++].v); }
    if (getenv("MUTE")) { /* mute at that second, then VOL +: only the live volume moves, to 1 */
        static int ms; unsigned char b; long at = atoi(getenv("MUTE")); if (vf < 0) vf = open(getenv("FAKEAS"), O_RDWR);
        if (ms == 0 && t >= at) { ms = 1; b = 4; pwrite(vf, &b, 1, 0xb17004c); }
        if (ms == 1 && t >= at + 1) { ms = 2; b = 60; pwrite(vf, &b, 1, 0xb17004c); b = 1; pwrite(vf, &b, 1, 0xb170060); } }
    if (getenv("TAKE") && t >= atoi(getenv("TAKE")) && phase == 1) { phase = 2; D[7].foreign = 1; D[7].on = 1; D[7].dst[0] = D[7].dst[1] = 0; D[7].dst[2] = 1279; D[7].dst[3] = 479; }
}
int gf_dev_attach(void **d, const char *n, void *i) { int k; t0 = time(0); for (k = 0; k < 8; ++k) { D[k].src[2] = D[k].dst[2] = 1279; D[k].src[3] = D[k].dst[3] = 479; } D[2].on = D[2].foreign = 1; D[6].foreign = 1; *d = D; mode2d = getenv("NO2D") ? 0 : 1; return 0; }
void gf_dev_detach(void *d) { fprintf(stderr, "MOCK: device reads %d bad=%d updates=%d left: surfaces %d layers %d contexts %d | on:", dev_reads, bad, updates, live_surf, live_lay, live_ctx); for (int i = 0; i < 8; ++i) fprintf(stderr, "%d", D[i].on); fprintf(stderr, " order:"); for (int i = 0; i < 8; ++i) fprintf(stderr, "%u", O[i]); fprintf(stderr, " dst of 7: %d,%d,%d,%d\n", D[7].dst[0], D[7].dst[1], D[7].dst[2], D[7].dst[3]); }
int gf_display_attach(void **d, void *v, unsigned i, void *s) { unsigned short wh[2] = {1280, 480}; memcpy((char *)s + 8, wh, 4); *d = D; return 0; }
void gf_display_detach(void *d) {}
int gf_display_get_layer_order(void *d, unsigned n, unsigned *o) { if (n != 8) ++bad; memcpy(o, O, n * 4); return 0; }
int gf_display_set_layer_order(void *d, unsigned *o, unsigned f) { int seen = 0; if (getenv("NOORDER")) return 22; for (int i = 0; i < 8; ++i) seen |= 1 << o[i]; if (seen != 255) ++bad; memcpy(O, o, sizeof O); return 0; }
int gf_layer_attach(void **l, void *d, unsigned i, unsigned f) { if (i > 7) return 7; if (!(f & 1)) ++bad; struct lay *x = calloc(1, sizeof *x); x->n = i; *l = x; ++live_lay; return 0; }
void gf_layer_detach(void *l) { --live_lay; free(l); }
int gf_layer_query_state(void *l, void *b) { struct lay *x = l; script(); bytes(b, D[x->n].on); for (int i = 0; i < 4; ++i) { bytes((unsigned char *)b + 16 + 4 * i, D[x->n].src[i]); bytes((unsigned char *)b + 32 + 4 * i, D[x->n].dst[i]); } return 0; }
void gf_layer_enable(void *l) { ((struct lay *)l)->on = 1; }
void gf_layer_disable(void *l) { ((struct lay *)l)->on = 0; }
void gf_layer_set_surfaces(void *l, void **s, int n) { if (!*s) ++bad; shown_s = *s; }
void gf_layer_set_src_viewport(void *l, int a, int b, int c, int d) { int v[4] = {a, b, c, d}; memcpy(((struct lay *)l)->src, v, 16); ((struct lay *)l)->dirty = 1; }
void gf_layer_set_dst_viewport(void *l, int a, int b, int c, int d) { int v[4] = {a, b, c, d}; memcpy(((struct lay *)l)->dst, v, 16); ((struct lay *)l)->dirty = 1; }
void gf_layer_set_blending(void *l, const void *a) { if (((const unsigned char *)a)[16] != 0xff) ++bad; }
static int keyed; /* the driver refuses the key with NOKEY */
void gf_layer_set_chroma(void *l, const void *k) { const unsigned *c = k; if (c[0] > 1 || c[1]) ++bad; keyed = c[0]; }
int access(const char *p, int m) { struct stat s; if (strstr(p, "volume.modern")) { const char *at = getenv("MODERN"); return at && time(0) - t0 >= atoi(at) && !(getenv("BACK") && time(0) - t0 >= atoi(getenv("BACK"))) ? 0 : -1; } return stat(p, &s); }
struct surf { unsigned char *p; int w, h; };
int gf_layer_update(void *l, unsigned f) { struct lay *x = l; ++updates; if (keyed && getenv("NOKEY")) return 22; if (x->on && shown_s) { struct surf *q = shown_s; unsigned w = x->src[2] + 1; if (w > (unsigned)q->w || (int)w != x->dst[2] - x->dst[0] + 1 || x->dst[2] > 1279 || x->dst[0] < 0) ++bad; if (getenv("SHOTS")) { char t[200]; sprintf(t, "%s/s%03d.ppm", getenv("SHOTS"), shots++); FILE *o = fopen(t, "w"); fprintf(o, "P6 %d %d 255\n", 300, q->h + 8); for (int j = 0; j < q->h + 8; ++j) for (int i = 0; i < 300; ++i) { int k = i - (295 - (int)w); unsigned v = 0x30343c; if (j >= 4 && j < q->h + 4 && k >= 0 && k < (int)w) memcpy(&v, q->p + 4 * ((j - 4) * q->w + k), 4); fputc(v >> 16, o); fputc(v >> 8, o); fputc(v, o); } fclose(o); } } if (D[x->n].foreign) { ++bad; fprintf(stderr, "MOCK: touched foreign layer %d\n", x->n); } D[x->n].on = x->on; if (x->dirty) { memcpy(D[x->n].src, x->src, 16); memcpy(D[x->n].dst, x->dst, 16); } return 0; }
int gf_surface_create_layer(void **s, void **l, int n, int i, int w, int h, unsigned f, void *p, unsigned fl) { struct lay *x = *l; if (x->n == 0) return 5; struct surf *q = calloc(1, sizeof *q); q->w = w; q->h = h; q->p = calloc(w * h, 4); *s = q; ++live_surf; return 0; }
void gf_surface_get_info(void *s, void *i) { struct surf *q = s; unsigned char *b = i; bytes(b + 4, q->w); bytes(b + 8, q->h); bytes(b + 12, 0x1420); bytes(b + 16, q->w * 4); memcpy(b + 20, &q->p, sizeof q->p); }
void gf_surface_free(void *s) { struct surf *q = s; if (getenv("DUMP") && q->p) { FILE *f = fopen(getenv("DUMP"), "w"); fprintf(f, "P3 %d %d 255\n", q->w, q->h); for (int i = 0; i < q->w * q->h; ++i) { unsigned v; memcpy(&v, q->p + 4 * i, 4); fprintf(f, "%d %d %d\n", v >> 16 & 255, v >> 8 & 255, v & 255); } fclose(f); } free(q->p); free(q); --live_surf; }
struct ctx { struct surf *s; unsigned c; };
int gf_context_create(void **c) { *c = calloc(1, sizeof(struct ctx)); ++live_ctx; return 0; }
void gf_context_free(void *c) { free(c); --live_ctx; }
int gf_context_set_surface(void *c, void *s) { if (!mode2d) return 9; ((struct ctx *)c)->s = s; return 0; }
void gf_context_set_fgcolor(void *c, unsigned v) { ((struct ctx *)c)->c = v; }
int gf_draw_begin(void *c) { return 0; } void gf_draw_end(void *c) {} int gf_draw_flush(void *c) { return 0; }
void gf_draw_rect(void *c, int a, int b, int x, int y) { struct ctx *q = c; if (a < 0 || b < 0 || x >= q->s->w || y >= q->s->h) { ++bad; return; } for (int j = b; j <= y; ++j) for (int i = a; i <= x; ++i) memcpy(q->s->p + 4 * (j * q->s->w + i), &q->c, 4); }

int open64(const char *p, int f, ...) { return open(p, f); }
long long lseek64(int fd, long long o, int w) { if (o >= 0x50000000) ++dev_reads; return lseek(fd, o, w); }
int *__get_errno_ptr(void) { static int e; return &e; }
int devctl(int fd, int c, void *p, unsigned n, int *got) { if (c == 0x40100803) { strcpy((char *)p + 8, getenv("PNAME") ? getenv("PNAME") : "usr/HBproject/CicHighEceUsaRoot"); return 0; }
    static const unsigned A[][3] = {{0x8040000, 0x2000000, 0x502}, {0x9f53000, 0x1e0000, 0x80302}, {0xb000000, 0x300000, 0x80382}, {0x7f00000, 0x80000, 0x81382}, {0x50000000, 0x100000, 0x10301}, {0x51000000, 0x100000, 0x90302}};
    unsigned char *b = p; if (c != 0x40300802) ++bad; memset(p, 0, 6 * 48);
    for (int i = 0; i < 8; ++i) if (D[i].on && !D[i].foreign) { ++bad; fprintf(stderr, "MOCK: layer %d on while the volume is unknown\n", i); }
    for (int i = 0; i < 6; ++i) { memcpy(b + 48 * i, &A[i][0], 4); memcpy(b + 48 * i + 8, &A[i][1], 4); memcpy(b + 48 * i + 16, &A[i][2], 4); }
    *got = 6; return 0; }
