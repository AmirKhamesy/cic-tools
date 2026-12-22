/* draws the volume bar on the fake screen: checks it, or with "look DIR" saves each state as a picture */
#define main volume_main
#include "../main.c"
#undef main

extern int fputc(int, FILE *);
extern int printf(const char *, ...);
extern void *memcpy(void *, const void *, unsigned long);
extern void gf_surface_get_info(void *, void *);

#define MENU_TOP 0x1a2230u /* stand-ins for the BMW menus and for the reverse camera */
#define MENU_BOTTOM 0x05070bu
#define CAMERA_TOP 0xa9b2b8u
#define CAMERA_BOTTOM 0x5f5b55u
#define WAVE_SPOT_X (WAVE_X + 11 * Q / 2) /* on the inner wave, clear of the cross */
#define WAVE_SPOT_Y (MID - 5 * Q)

static unsigned pixel(int x, int y)
{
    unsigned char info[64];
    const unsigned *p;
    gf_surface_get_info(surf[front], info);
    memcpy(&p, info + 20, sizeof p);
    return p[y * BW + x] & 0xffffff;
}

static void show(int v, int m) { muted = m; paint(v); }

static void save(const char *dir, const char *name, int v, int m)
{
    char path[512];
    FILE *f;
    int x, y;
    show(v, m);
    sprintf(path, "%s/%s.ppm", dir, name);
    if (!(f = fopen(path, "w"))) return;
    fprintf(f, "P6 %d %d 255\n", BW, BH);
    for (y = 0; y < BH; ++y)
        for (x = 0; x < BW; ++x) { unsigned c = pixel(x, y); fputc(c >> 16 & 255, f); fputc(c >> 8 & 255, f); fputc(c & 255, f); }
    fclose(f);
}

static void save_screen(const char *dir, const char *name, unsigned top, unsigned bottom) /* the bar where the layer puts it */
{
    char path[512];
    FILE *f;
    int x, y;
    show(18, 0);
    sprintf(path, "%s/%s.ppm", dir, name);
    if (!(f = fopen(path, "w"))) return;
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            int bx = x - (RIGHT - BW + 1), by = y - (BOTTOM - BH + 1);
            unsigned c = bx >= 0 && bx < BW && by >= 0 && by < BH ? pixel(bx, by) : mix(top, bottom, y, H - 1);
            fputc(c >> 16 & 255, f); fputc(c >> 8 & 255, f); fputc(c & 255, f);
        }
    fclose(f);
}

static int filled(void) /* pixels fully in the fill, along the middle of the bar */
{
    int x, n = 0;
    for (x = BAR_X; x < BAR_X + BAR_W; ++x) n += pixel(x, BAR_Y + BAR_H / 2) == fill_at(BAR_H / 2);
    return n;
}

static int fills(int v, int m) /* the fill is as long as the volume says */
{
    int want = v > 0 ? fill_end(v) / Q : 0, got;
    show(v, m);
    got = filled();
    return got <= want && got >= want - 2;
}

static int blank(int qx, int qy) /* bare panel at that spot of the icon */
{
    int y = ICON_Y + qy / Q;
    return pixel(ICON_X + qx / Q, y) == panel_at(y);
}

static int check(int good, const char *what)
{
    printf("%s %s\n", good ? "ok  " : "FAIL", what);
    return good;
}

int main(int argc, char **argv)
{
    int ok = 1, wave, cross, arm = CROSS_HALF - Q;
    W = 1280;
    H = 480;
    if (claim(0, 7, -1) != 0) return 1;
    if (argc > 1) {
        save(argv[1], "volume-0", 0, 0);
        save(argv[1], "volume-1", 1, 0);
        save(argv[1], "volume-18", 18, 0);
        save(argv[1], "volume-62", 62, 0);
        save(argv[1], "volume-18-muted", 18, 1);
        save(argv[1], "volume-unknown", -1, 0);
        save_screen(argv[1], "screen", MENU_TOP, MENU_BOTTOM);
        save_screen(argv[1], "screen-camera", CAMERA_TOP, CAMERA_BOTTOM);
        drop();
        return 0;
    }
    ok &= check(fills(0, 0) && filled() == 0, "volume 0 fills nothing");
    ok &= check(fills(1, 0) && filled() > 0, "volume 1 shows a dot");
    ok &= check(fills(18, 0), "volume 18 fills 18 of 62");
    wave = !blank(WAVE_SPOT_X, WAVE_SPOT_Y); cross = !blank(CROSS_X + arm, MID + arm);
    ok &= check(fills(62, 0) && filled() >= BAR_W - 2, "volume 62 fills the whole bar");
    ok &= check(fills(18, 1) && fill_at(0) == MUTED_TOP, "muted keeps the length, greyed");
    ok &= check(wave && !cross && blank(WAVE_SPOT_X, WAVE_SPOT_Y) && !blank(CROSS_X + arm, MID + arm), "icon shows waves when on, a cross when muted");
    show(-1, 0);
    ok &= check(filled() == 0 && pixel(BAR_X + BAR_W / 2, BAR_Y + BAR_H / 2) == TRACK_UNKNOWN, "unknown volume shows a dim empty bar");
    drop();
    gf_dev_detach(0);
    return !ok;
}
