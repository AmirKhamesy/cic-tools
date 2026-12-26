/* a layer of our own in front of the iDrive's. The program that includes this has LOG and le32 (knob.h) */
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
#define FMT 0x1420 /* BGRA8888 */

static const int our_layers[] = {5, 4, 3, 1, 7}; /* the first one that is free */
#define OUR_LAYERS ((int)(sizeof our_layers / sizeof our_layers[0]))
static const unsigned char opaque[40] __attribute__((aligned(8))) = {[16] = 0xff};

static void *dev, *disp, *ctx, *layer[MAXL], *own, *surf[2];
static int SW, SH; /* the screen */
static int nl, mine = -1, home = -1; /* our layer, and its place in the order before */
static int was_src[4], was_dst[4];

static int attach_screen(void) /* 0 = it is the one we know */
{
    unsigned char dinfo[512] __attribute__((aligned(8))), sinfo[512] __attribute__((aligned(8)));
    int rc;
    memset(dinfo, 0, sizeof dinfo);
    memset(sinfo, 0, sizeof sinfo);
    if ((rc = gf_dev_attach(&dev, 0, dinfo)) != 0) { dev = 0; LOG("graphics rc=%d\n", rc); return -1; }
    if ((rc = gf_display_attach(&disp, dev, 0, sinfo)) != 0) { disp = 0; LOG("display rc=%d\n", rc); return -1; }
    SW = sinfo[8] | sinfo[9] << 8;
    SH = sinfo[10] | sinfo[11] << 8;
    for (nl = 0; nl < MAXL && gf_layer_attach(&layer[nl], disp, (unsigned)nl, 1) == 0; ++nl) ;
    LOG("display %dx%d, %d layers\n", SW, SH, nl);
    return 0;
}

static void detach_screen(void)
{
    while (nl > 0) gf_layer_detach(layer[--nl]);
    if (disp) gf_display_detach(disp);
    if (dev) gf_dev_detach(dev);
    disp = dev = 0;
}

static int layer_on(int n, int *src, int *dst)
{
    unsigned char b[512] __attribute__((aligned(8)));
    int i;
    memset(b, 0, sizeof b);
    if (gf_layer_query_state(layer[n], b) != 0) return -1;
    for (i = 0; i < 4; ++i) { src[i] = (int)le32(b + 16 + 4 * i); dst[i] = (int)le32(b + 32 + 4 * i); }
    return le32(b) != 0;
}

static void drop(void)
{
    if (ctx) gf_context_free(ctx);
    if (surf[1]) gf_surface_free(surf[1]);
    if (surf[0]) gf_surface_free(surf[0]);
    if (own) gf_layer_detach(own);
    ctx = surf[0] = surf[1] = own = 0;
    mine = home = -1;
}

static int get_order(unsigned *o)
{
    int i, seen = 0;
    if (gf_display_get_layer_order(disp, (unsigned)nl, o) != 0) return -1;
    for (i = 0; i < nl; ++i) { if (o[i] >= (unsigned)nl) return -1; seen |= 1 << o[i]; }
    return seen == (1 << nl) - 1 ? 0 : -1;
}

static int move_to(int n, int where) /* 1 = moved, 0 = already there */
{
    unsigned o[MAXL], w[MAXL + 1];
    int i, k = 0;
    if (n < 0 || get_order(o) != 0) return -1;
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

static int take_layer(int n) /* 0 = it was free and is ours now, not shown yet */
{
    int on, rc;
    if (n >= nl || n == CAPTURE) return -1;
    if ((on = layer_on(n, was_src, was_dst)) != 0) { LOG("layer %d: %s\n", n, on > 0 ? "in use" : "state unreadable"); return -1; }
    if ((rc = gf_layer_attach(&own, disp, (unsigned)n, 1)) != 0) { own = 0; LOG("layer %d: attach rc=%d\n", n, rc); return -1; }
    mine = n;
    return 0;
}

static int show_layer(int w, int h) /* in the middle of the screen, in front of everything. 0 = it shows */
{
    int x = (SW - w) / 2, y = (SH - h) / 2, rc, moved;
    gf_layer_set_src_viewport(own, 0, 0, w - 1, h - 1);
    gf_layer_set_dst_viewport(own, x, y, x + w - 1, y + h - 1);
    gf_layer_set_blending(own, opaque);
    gf_layer_enable(own);
    rc = gf_layer_update(own, 0);
    moved = move_to(mine, nl - 1);
    LOG("layer %d: shown %dx%d, rc=%d, to the front %d\n", mine, w, h, rc, moved);
    return rc;
}

static void put_layer_back(void) /* off, and as it was before */
{
    int rc, moved = 0;
    gf_layer_disable(own);
    gf_layer_set_src_viewport(own, was_src[0], was_src[1], was_src[2], was_src[3]);
    gf_layer_set_dst_viewport(own, was_dst[0], was_dst[1], was_dst[2], was_dst[3]);
    rc = gf_layer_update(own, 0);
    if (home >= 0) moved = move_to(mine, home);
    LOG("layer %d: off rc=%d, back in place %d\n", mine, rc, moved);
}

static void hide_screen(void)
{
    if (mine < 0) return;
    put_layer_back();
    drop();
}
