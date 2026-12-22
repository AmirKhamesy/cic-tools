/* draws the volume bar on the fake screen: checks it, or with "look DIR" saves each state as a picture */
#define main volume_main
#include "../main.c"
#undef main

extern int fputc(int, FILE *);
extern int printf(const char *, ...);
extern void *memcpy(void *, const void *, unsigned long);
extern void gf_surface_get_info(void *, void *);
extern double pow(double, double);

#define MENU_TOP 0x7d7b7cu /* stand-ins for the BMW menus and for the reverse camera */
#define MENU_BOTTOM 0x4a4849u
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

static int filled(void) /* pixels fully in the fill, along its middle row */
{
    int x, n = 0;
    for (x = WELL_X; x < WELL_X + WELL_W; ++x) n += pixel(x, FILL_Y + FILL_H / 2) == fill_at(FILL_H / 2);
    return n;
}

static int fills(int v, int m) /* the fill is as long as the volume says */
{
    show(v, m);
    return filled() == (v > 0 ? FILL_W * v / V_TOP : 0);
}

static double light(unsigned c) /* relative luminance, as WCAG counts it */
{
    double sum = 0, k[3] = {0.0722, 0.7152, 0.2126};
    int i;
    for (i = 0; i < 3; ++i) {
        double v = (c >> 8 * i & 0xff) / 255.0;
        sum += k[i] * (v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4));
    }
    return sum;
}

static double contrast(unsigned a, unsigned b)
{
    double x = light(a) + 0.05, y = light(b) + 0.05;
    return x > y ? x / y : y / x;
}

static double fill_contrast(int m) /* the weakest row of the fill against the track */
{
    double low = 99;
    int row;
    muted = m;
    for (row = 0; row < FILL_H; ++row) if (contrast(fill_at(row), TRACK) < low) low = contrast(fill_at(row), TRACK);
    return low;
}

static double icon_contrast(unsigned ink) /* against the lightest panel behind the icon */
{
    return contrast(ink, panel_at(ICON_Y));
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
    char what[128];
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
    ok &= check(fills(1, 0) && filled() > 0, "volume 1 shows a sliver");
    ok &= check(fills(18, 0), "volume 18 fills 18 of 62");
    wave = !blank(WAVE_SPOT_X, WAVE_SPOT_Y); cross = !blank(CROSS_X + arm, MID + arm);
    ok &= check(fills(62, 0) && filled() == FILL_W, "volume 62 fills the whole track");
    ok &= check(fills(18, 1) && fill_at(1) == MUTED_TOP, "muted keeps the length, greyed");
    ok &= check(wave && !cross && blank(WAVE_SPOT_X, WAVE_SPOT_Y) && !blank(CROSS_X + arm, MID + arm), "icon shows waves when on, a cross when muted");
    show(-1, 0);
    ok &= check(filled() == 0 && pixel(WELL_X + WELL_W / 2, WELL_Y + WELL_H / 2) == TRACK_UNKNOWN, "unknown volume shows a dim empty track");
    sprintf(what, "fill against the track %.1f, muted %.1f (3 needed)", fill_contrast(0), fill_contrast(1));
    ok &= check(fill_contrast(0) >= 3 && fill_contrast(1) >= 3, what);
    sprintf(what, "icon against the panel %.1f, muted %.1f (4.5 needed)", icon_contrast(INK), icon_contrast(INK_MUTED));
    ok &= check(icon_contrast(INK) >= 4.5 && icon_contrast(INK_MUTED) >= 4.5, what);
    drop();
    gf_dev_detach(0);
    return !ok;
}
