/* draws the volume bar on the fake screen: checks it, or with "look DIR" saves each state as a picture */
#define main volume_main
#include "../main.c"
#undef main

extern int fputc(int, FILE *);
extern int printf(const char *, ...);
extern void *memcpy(void *, const void *, unsigned long);
extern void gf_surface_get_info(void *, void *);

#define SCREEN_TOP 0x1a2230u /* a stand-in for the BMW menu background */
#define SCREEN_BOTTOM 0x05070bu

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

static void save_screen(const char *dir) /* the whole screen, the bar where the layer puts it */
{
    char path[512];
    FILE *f;
    int x, y;
    show(18, 0);
    sprintf(path, "%s/screen.ppm", dir);
    if (!(f = fopen(path, "w"))) return;
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            int bx = x - (RIGHT - BW + 1), by = y - (BOTTOM - BH + 1);
            unsigned c = bx >= 0 && bx < BW && by >= 0 && by < BH ? pixel(bx, by) : mix(SCREEN_TOP, SCREEN_BOTTOM, y, H - 1);
            fputc(c >> 16 & 255, f); fputc(c >> 8 & 255, f); fputc(c & 255, f);
        }
    fclose(f);
}

static int segments(unsigned c) /* segments of that colour */
{
    int i, n = 0;
    for (i = 0; i < V_TOP; ++i) n += pixel(SEG_X + i * SEG_PITCH + SEG_W / 2, SEG_Y + SEG_H / 2) == c;
    return n;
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

static int unlit(void) { return segments(SEG_OFF) + segments(SEG_UNKNOWN); }

int main(int argc, char **argv)
{
    int ok = 1, wave, cross, arm = CROSS_HALF - Q;
    W = 1280;
    H = 480;
    if (claim(0, 7, -1) != 0) return 1;
    if (argc > 1) {
        save(argv[1], "volume-0", 0, 0);
        save(argv[1], "volume-18", 18, 0);
        save(argv[1], "volume-62", 62, 0);
        save(argv[1], "volume-18-muted", 18, 1);
        save(argv[1], "volume-unknown", -1, 0);
        save_screen(argv[1]);
        drop();
        return 0;
    }
    show(0, 0); ok &= check(unlit() == V_TOP, "volume 0 lights no segment");
    show(18, 0); ok &= check(unlit() == V_TOP - 18, "volume 18 lights 18 segments");
    wave = !blank(WAVE_X + WAVE_R1, MID); cross = !blank(CROSS_X + arm, MID + arm);
    show(62, 0); ok &= check(unlit() == 0, "volume 62 lights them all");
    show(18, 1); ok &= check(segments(SEG_MUTED) == 18, "muted keeps the level, greyed");
    ok &= check(wave && !cross && blank(WAVE_X + WAVE_R1, MID) && !blank(CROSS_X + arm, MID + arm), "icon shows waves when on, a cross when muted");
    show(-1, 0); ok &= check(segments(SEG_UNKNOWN) == V_TOP, "unknown volume dims every segment");
    drop();
    gf_dev_detach(0);
    return !ok;
}
