/* checks the menu with the screen and the restart faked. With PICTURES=FOLDER LOGS=STICK it also saves how the logs look */
#define main menu_main
#define usleep m_usleep
#define sync m_sync
#define sysmgr_reboot m_reboot
#include "../menu.c"
#undef main

static int fails, syncs, reboots, synced_first, reboot_fails;

int m_usleep(unsigned us) { return 0; }
void m_sync(void) { ++syncs; }
int m_reboot(void) { synced_first = syncs == 2; ++reboots; return reboot_fails ? -1 : 0; }

int open64(const char *p, int f, ...) { return -1; }
extern long long lseek(int, long long, int);
extern int mkstemp(char *);
long long lseek64(int fd, long long at, int from) { return lseek(fd, at, from); }

#define MEMORY 0x10000u
#define MEMORY_SIZE 0x10000u
int devctl(int fd, int c, void *d, unsigned n, int *r) /* one area of HmiMain's own memory */
{
    unsigned *m = d;
    m[0] = MEMORY; m[2] = MEMORY_SIZE; m[4] = 0x302;
    *r = 1;
    return 0;
}
static void put(unsigned at, unsigned value) { poke(at, &value, 4); }
static int zone, made_in, refuse = 1, freed, video_on;
static void *last_freed;
int gf_dev_select_zone(void *d, int z) { zone = z; return 0; }
int gf_dev_attach(void **d, const char *n, void *i) { return -1; }
void gf_dev_detach(void *d) {}
int gf_display_attach(void **d, void *v, unsigned n, void *i) { return -1; }
void gf_display_detach(void *d) {}
int gf_display_get_layer_order(void *d, unsigned n, unsigned *o) { return -1; }
int gf_display_set_layer_order(void *d, unsigned *o, unsigned f) { return -1; }
int gf_layer_attach(void **l, void *d, unsigned n, unsigned f) { return -1; }
void gf_layer_detach(void *l) {}
int gf_layer_query_state(void *l, void *s) { *(int *)s = video_on; return 0; }
void gf_layer_enable(void *l) {}
void gf_layer_disable(void *l) {}
void gf_layer_set_surfaces(void *l, void **s, int n) {}
void gf_layer_set_src_viewport(void *l, int a, int b, int c, int d) {}
void gf_layer_set_dst_viewport(void *l, int a, int b, int c, int d) {}
void gf_layer_set_blending(void *l, const void *b) {}
int gf_layer_update(void *l, unsigned f) { return 0; }
int gf_surface_create_layer(void **s, void **l, int n, int f, int w, int h, unsigned m, void *p, unsigned u) { made_in = zone; if (refuse) return 2; *s = (void *)9; return 0; }
void gf_surface_free(void *s) { ++freed; last_freed = s; }
int gf_context_create(void **c) { return -1; }
void gf_context_free(void *c) {}
int gf_context_set_surface(void *c, void *s) { return 0; }
static unsigned pen, dots_on[480][1280];
static int outside;
void gf_context_set_fgcolor(void *c, unsigned v) { pen = v; }
int gf_draw_begin(void *c) { return 0; }
void gf_draw_end(void *c) {}
int gf_draw_flush(void *c) { return 0; }
void gf_draw_rect(void *c, int x1, int y1, int x2, int y2)
{
    int x, y;
    if (x1 < 0 || y1 < 0 || x2 >= W || y2 >= H || x2 < x1 || y2 < y1) { ++outside; return; }
    for (y = y1; y <= y2; ++y) for (x = x1; x <= x2; ++x) dots_on[y][x] = pen & 0xffffff;
}

static void check(int ok, const char *what)
{
    extern int printf(const char *, ...);
    printf("%s   menu: %s\n", ok ? "ok" : "FAIL", what);
    fails += !ok;
}

#define STRAY 0x11000u
#define REAL_CONTROLLER 0x14000u
#define REAL_TURNS 0x18000u

static void fill_memory(int with_pair) /* a stray copy of the three first words, then the real ones */
{
    char name[] = "/tmp/menu-test.XXXXXX";
    as = mkstemp(name);
    unlink(name);
    put(MEMORY + MEMORY_SIZE - 4, 0);
    put(STRAY, CONTROLLER); put(STRAY + 4, TURNS); put(STRAY + 8, PRESSES);
    put(REAL_CONTROLLER, CONTROLLER); put(REAL_CONTROLLER + C_MODE, 3);
    put(REAL_TURNS, TURNS);
    if (with_pair) put(REAL_TURNS + PAIR, PRESSES);
    ctl = turns = presses = 0;
}

static void press_knob(void)
{
    unsigned real = REAL_TURNS + PAIR;
    put(real + P_FIELD, FIELD_KNOB); put(real + P_BITS, 1); put(real + P_STATE, 1); put(real + P_COUNT, 1);
}

static void show_result(int kind, int rc)
{
    working_on = kind;
    result = rc;
    build_result_rows();
    screen = RESULT;
}

static int painted(unsigned colour)
{
    int x, y, n = 0;
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) n += dots_on[y][x] == colour;
    return n;
}

static void save_picture(const char *folder, const char *name)
{
    char p[200];
    FILE *o;
    int x, y;
    sprintf(p, "%s/%s-%d.ppm", folder, name, W);
    if (!(o = fopen(p, "w"))) return;
    fprintf(o, "P3 %d %d 255\n", W, H);
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) fprintf(o, "%u %u %u\n", dots_on[y][x] >> 16, dots_on[y][x] >> 8 & 255, dots_on[y][x] & 255);
    fclose(o);
}

extern char *getenv(const char *), *mkdtemp(char *);
extern int mkdir(const char *, int), rmdir(const char *);

static void write_file(const char *folder, const char *name, const char *text, int rows)
{
    char p[200];
    FILE *o;
    int i;
    sprintf(p, "%s/%s", folder, name);
    if (!(o = fopen(p, "w"))) return;
    fprintf(o, "%s", text);
    for (i = 0; i < rows; ++i) /* a pull to 15.0 psi at 100.00 s, no fuel from 200 s on */
        fprintf(o, i < 500 ? "%d.%02d,%d.%d,%d.0,14.%d\n" : "%d.%02d,%d.%d,%d.0,\n", i * 4 / 10, i * 40 % 100, i == 250 ? 15 : i % 3, i == 250 ? 0 : 5, i == 250 ? 14 : 0, i % 10);
    fclose(o);
}

static void check_logs(void)
{
    static const struct look *const looks[] = {&wide, &panel, &small};
    char folder[] = "/tmp/menu-logs.XXXXXX", at[80], base[80], old[100];
    const char *was_files = files;
    int i, rows, c;

    mkdtemp(folder);
    sprintf(at, "%s/MONITOR-LOGS", folder);
    sprintf(base, "%s/menu", folder);
    mkdir(at, 0755);
    files = base;
    sprintf(f.usb, "%s", folder);
    write_file(folder, "menu.logs", "log-2.csv\nlog-0012-2026-12-24_2015.csv\nnotes.csv\nlog-0003-2026-12-25_0333-a.csv\nlog-10.csv\nlog-0004-2026-13-25_0333.csv\n", 0);
    read_list();
    check(nlogs == 5 && same_text(logs[0].title, "25 DEC 03:33  LOG 3") && same_text(logs[1].title, "24 DEC 20:15  LOG 12"), "logs with a date come first, the newest on top");
    check(same_text(logs[2].title, "LOG 10") && same_text(logs[4].title, "LOG 2"), "then the ones without, the highest number first");
    turn_list(99);
    check(log_focus == nlogs, "after the last log comes back");
    screen = LIST;
    look_at_logs(0, 1, 0);
    check(screen == MAIN, "back leaves the list");

    write_file(at, "log-10.csv", "Time (s),Boost (psi),Boost target (psi),Air fuel ratio\n", 1000);
    write_file(at, "log-2.csv", "Time (s),Boost (psi)\n0.10,1.0\n1.00,2.0\n", 0);
    log_focus = 2; screen = LIST;
    look_at_logs(0, 1, 0);
    check(screen == GRAPH && !log_problem && ncols == 3 && cols[0].high == 150 && cols[0].high_at == 10000 && cols[1].high == 140, "reads the values and when they were highest");
    check(same_text(cols[2].name, "Air fuel ratio") && !cols[2].unit[0] && cols[2].low == 140 && cols[2].high_at < 20000, "empty cells are not zero");
    check(log_last == 39960 && log_last / wide_by < POINTS && log_last / wide_by >= POINTS / 2, "a long log is squeezed to fit");
    check(row_at[line] == 10000 && row_value[0][line] == 150 && row_value[1][line] == 140, "the line starts at the highest boost, with every value of that moment");
    lay = &wide; W = lay->w; H = lay->h;
    paint(0, H);
    still = 99; look_at_logs(1, 0, 0);
    check(row_at[line] > 10000 && row_at[line] <= 10000 + 2 * wide_by, "one turn moves the line to the next reading");
    still = 99; look_at_logs(-1, 0, 0);
    check(row_at[line] == 10000, "  and back");
    for (i = 0; i < 24; ++i) { still = 1; look_at_logs(1, 0, 0); }
    check(row_at[line] > 20000 && row_value[2][line] == NOTHING, "a quick turn goes much further, an empty cell stays empty");
    for (i = 0; i < 40; ++i) { still = 1; look_at_logs(2, 0, 0); }
    check(point_of(row_at[line]) == point_of(log_last), "  not past the end");
    for (i = 0; i < 90; ++i) { still = 1; look_at_logs(-2, 0, 0); }
    check(line == 0, "  or the start");
    look_at_logs(0, 1, 0);
    check(role == CHOOSING && chosen == 0, "a press goes to the list, zoom first");
    look_at_logs(9, 0, 0); look_at_logs(0, 1, 0);
    check(role == LINE_MOVES && col == 2 && line == 0, "a value picked there gets the graph, the line stays");
    look_at_logs(0, 1, 0); look_at_logs(2, 0, 0); look_at_logs(0, 1, 0);
    check(col == 0, "boost target shares the graph of boost");
    look_at_logs(0, 1, 0); look_at_logs(0, 0, 1);
    check(role == LINE_MOVES && screen == GRAPH && col == 0, "back leaves the list");
    line_to_highest();
    look_at_logs(0, 1, 0); look_at_logs(0, 1, 0);
    check(role == MARKING && !zoomed, "zoom starts marking at the line");
    look_at_logs(0, 0, 1);
    check(role == LINE_MOVES && !zoomed, "  back stops it");
    look_at_logs(0, 1, 0); look_at_logs(0, 1, 0);
    for (i = 0; i < 12; ++i) { still = 99; look_at_logs(-1, 0, 0); }
    c = row_at[line];
    look_at_logs(0, 1, 0);
    check(zoomed && log_first == c && log_last == 10000 && c < 9400, "marking to the left works too, a press zooms in");
    look_at_logs(0, 0, 1);
    check(!zoomed && log_last == 39960 && row_at[line] == 10000, "back shows the whole log, the line stays");
    look_at_logs(0, 1, 0); look_at_logs(0, 1, 0); look_at_logs(0, 1, 0);
    check(zoomed && role == LINE_MOVES && log_first == 9000 && log_last == 11000 && row_at[line] == 10000, "three presses show the best pull");
    look_at_logs(0, 1, 0); look_at_logs(0, 1, 0); look_at_logs(0, 1, 0);
    check(zoomed && log_first == 9520 && log_last == 10480, "a zoomed part can be zoomed again");
    log_last = from + LEAST;
    look_at_logs(0, 1, 0);
    check(role == CHOOSING && chosen == 1, "a part that is too short offers no zoom");
    look_at_logs(-3, 0, 0);
    check(chosen == 1, "  and does not go there");
    look_at_logs(0, 0, 1); look_at_logs(0, 0, 1);
    line_to_highest(); marked_at = line; zoom_in();
    for (i = 0; i < 3; ++i) {
        static unsigned moved[480][1280];
        int x, y, k, differ = 0;
        lay = looks[i]; W = lay->w; H = lay->h;
        for (k = 0; k < 6; ++k) {
            static const int turns_made[] = {1, -3, 9, -2, -20, 4};
            int n;
            role = k % 3 == 1 ? MARKING : k % 3 == 2 ? CHOOSING : LINE_MOVES;
            marked_at = line; chosen = 1; col = k > 2 ? 2 : 0;
            paint(0, H);
            for (n = 0; n < 6; ++n) { still = n % 2 ? 99 : 1; look_at_logs(turns_made[n], 0, 0); }
            for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) moved[y][x] = dots_on[y][x];
            paint(0, H);
            for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) differ += moved[y][x] != dots_on[y][x];
        }
        check(!differ, "drawing only what the line moved over gives the same picture");
        role = LINE_MOVES; line_to_highest();
        for (c = 0; c < 3; ++c) { col = c; paint(0, H); }
        col = 0; paint(0, H);
        check(!outside && painted(BLUE) > 300 && painted(ORANGE) > 300, "both lines are drawn, inside the panel");
        screen = LIST; paint(0, H); screen = GRAPH;
        check(!outside && painted(AMBER) > 100, "the list shows what is picked");
    }
    look_at_logs(0, 0, 1);
    check(!zoomed && screen == GRAPH && log_first == 0 && log_last == 39960, "back leaves the zoom first");
    look_at_logs(0, 0, 1);
    check(screen == LIST, "back goes to the list");
    log_focus = 4;
    look_at_logs(0, 1, 0);
    paint(0, H);
    check(log_problem != 0, "a log of a second says it is too short");
    look_at_logs(0, 1, 0);
    log_focus = 0;
    look_at_logs(1, 0, 0); log_focus = 0; look_at_logs(0, 1, 0);
    paint(0, H);
    check(log_problem != 0, "a log that is gone says so");

    /* junk must not break it */
    write_file(at, "log-10.csv", "Time (s),(,),Boost (psi,-,a (b) c,,,,,,,,,,,,,,,,,,,,,,,\n,,\n-5,1\n9999999999999.99,1,2,3\n1.0\n2.0,--5,1e9,.,\n-,-,-\n\n900.00,4,99999999999,-99999999,5\n3.0,1\n", 0);
    log_focus = 2;
    for (screen = LIST, rows = 0; rows < 400; ++rows) { look_at_logs(rows % 7 - 3, screen == LIST || rows % 5 == 0, rows % 31 == 0); if (screen == MAIN) { screen = LIST; log_focus = 2; } paint(0, H); }
    check(!outside, "a broken log does no harm");
    screen = LIST; lay = &small; W = lay->w; H = lay->h; SW = 1280; SH = 480; nl = 8; surf[0] = (void *)1;
    big_screen();
    check(lay == &small && surf[0] == (void *)1 && zone == OUR_ZONE, "no room for the whole screen: the logs stay in the panel");
    refuse = 0;
    big_screen();
    check(lay == &wide && W == 1280 && surf[0] == (void *)9 && made_in == BIG_ZONE && zone == OUR_ZONE, "the logs get the whole screen, from the big zone");
    look_at_logs(0, 0, 1);
    check(screen == MAIN && lay == &small && W == 640 && surf[0] == (void *)1 && freed == 1 && last_freed == (void *)9, "back gives it up again");
    screen = LIST; big_screen(); drop();
    check(freed == 3 && !surf[0] && !panel_surf[0], "closing frees both");
    mine = 0; refuse = 1;
    video_came();
    check(!video_came(), "no video, nothing to do");
    video_on = 1;
    check(video_came() && !video_came(), "the camera or a video coming on is seen once");
    video_on = 0;
    f.only_logs = 1; screen = LIST;
    check(look_at_logs(0, 0, 1) == 1, "opened from the iDrive, back closes the menu");
    f.only_logs = 0;

    if (getenv("PICTURES") && getenv("LOGS")) {
        sprintf(f.usb, "%s", getenv("LOGS"));
        for (i = 0; i < 3; ++i) {
            lay = looks[i]; W = lay->w; H = lay->h;
            write_file(folder, "menu.logs", "log-2.csv\nlog-1.csv\nlog-0012-2026-12-25_0333.csv\nlog-0010-2026-12-25_0329.csv\nlog-0009-2026-12-25_0324.csv\nlog-0008-2026-12-24_2033.csv\nlog-0007-2026-12-24_2030.csv\nlog-0006-2026-12-24_2026.csv\n", 0);
            read_list(); screen = LIST; turn_list(1); paint(0, H); save_picture(getenv("PICTURES"), "list"); turn_list(-1);
            open_log(); screen = GRAPH;
            paint(0, H); save_picture(getenv("PICTURES"), "line");
            for (c = 0; c < 9; ++c) { still = 99; look_at_logs(-1, 0, 0); } save_picture(getenv("PICTURES"), "moved");
            line_to_highest(); look_at_logs(0, 1, 0); look_at_logs(4, 0, 0); paint(0, H); save_picture(getenv("PICTURES"), "choose");
            look_at_logs(0, 1, 0); paint(0, H); save_picture(getenv("PICTURES"), "coolant");
            col = find_column("Boost"); line_to_highest(); role = MARKING; marked_at = line; paint(0, H); for (c = 0; c < 6; ++c) { still = 1; look_at_logs(2, 0, 0); } save_picture(getenv("PICTURES"), "mark");
            zoom_in(); paint(0, H); save_picture(getenv("PICTURES"), "zoom");
            turn_list(6); open_log(); paint(0, H); save_picture(getenv("PICTURES"), "all");
            if (!i) { lay = &full; W = lay->w; H = lay->h; }
            col = 0;
            sprintf(f.stick, "0.8.3"); sprintf(f.installed, "0.8.2"); sprintf(f.coding, "on"); sprintf(f.software, "known"); sprintf(f.app[0], "monitor"); sprintf(f.app[1], "volume"); f.napps = 2; f.logs = 1; f.boot = 1; picked[0] = picked[1] = 1;
            build_rows(); screen = MAIN; paint(0, H); save_picture(getenv("PICTURES"), "main");
        }
    }
    sprintf(old, "%s/log-10.csv", at); unlink(old); sprintf(old, "%s/log-2.csv", at); unlink(old);
    sprintf(old, "%s.logs", base); unlink(old);
    rmdir(at); rmdir(folder);
    files = was_files;
    lay = &full; W = lay->w; H = lay->h;
    memset(&f, 0, sizeof f);
    screen = MAIN;
}

int main(void)
{
    mine = 0;
    W = lay->w;
    H = lay->h;
    fill_memory(1);
    find_knob();
    check(ctl == REAL_CONTROLLER && turns == REAL_TURNS && presses == REAL_TURNS + PAIR, "finds the real knob next to a stray copy");
    {
        int turned, pressed, back;
        take_knob();
        press_knob();
        check(read_knob(&turned, &pressed, &back) == 0 && pressed && !back, "a press is seen");
        give_knob_back();
    }
    close(as);
    fill_memory(0);
    find_knob();
    check(!ctl, "without a real pair it does not take the knob");
    close(as);
    as = -1;

    check_logs();
    f.napps = 1;
    sprintf(f.app[0], "volume");
    build_rows();
    check(same_text(row_text[0], "VOLUME BAR"), "the volume tool is called volume bar");
    show_result(ROW_INSTALL, 0);
    check(nrows == 2 && row_kind[focus] == ROW_RESTART && row_kind[1] == ROW_BACK, "a finished install offers restart and back");
    move_focus(1);
    check(pick() == 0 && screen == MAIN && !reboots, "back goes to the menu without a restart");
    show_result(ROW_INSTALL, 1);
    check(nrows == 0, "a failed install offers no restart");
    show_result(ROW_UNINSTALL, 0);
    check(nrows == 0, "uninstall offers no restart");

    show_result(ROW_INSTALL, 0);
    reboot_fails = 1;
    check(pick() == 1 && reboots == 1 && synced_first, "restart saves everything first");
    check(screen == FAILED && same_text(problem, "COULD NOT RESTART"), "a restart that fails says so");
    return fails != 0;
}
