/* checks the menu's restart screen with the screen and the restart faked */
#define main menu_main
#define usleep m_usleep
#define sync m_sync
#define sysmgr_reboot m_reboot
#define KNOB_FILE knob_file
static char knob_file[64];
#include "../menu.c"
#undef main

static int fails, syncs, reboots, synced_first, reboot_fails, searches;

static int ready_in = -1; /* sleeps until the iDrive is ready */
static void get_ready(void);
int m_usleep(unsigned us) { if (ready_in > 0 && --ready_in == 0) get_ready(); return 0; }
void m_sync(void) { ++syncs; }
int m_reboot(void) { synced_first = syncs == 2; ++reboots; return reboot_fails ? -1 : 0; }

extern int open(const char *, int, ...);
int open64(const char *p, int f, ...) { return open(p, f & 0x300 ? 0x601 : f, 0644); }
extern long long lseek(int, long long, int);
extern char *mkdtemp(char *);
extern int rmdir(const char *);
extern unsigned long strlen(const char *);
extern int getpid(void);
long long lseek64(int fd, long long at, int from) { return lseek(fd, at, from); }

#define MEMORY 0x10000u
#define MEMORY_SIZE 0x10000u
int devctl(int fd, int c, void *d, unsigned n, int *r) /* one area of HmiMain's own memory */
{
    unsigned *m = d;
    ++searches;
    m[0] = MEMORY; m[2] = MEMORY_SIZE; m[4] = 0x302;
    *r = 1;
    return 0;
}
static int memory_fd = -1;
static void put(unsigned at, unsigned value) { lseek(memory_fd, at, 0); write(memory_fd, &value, 4); }
int gf_dev_attach(void **d, const char *n, void *i) { return -1; }
void gf_dev_detach(void *d) {}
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
void gf_context_set_fgcolor(void *c, unsigned v) {}
int gf_draw_begin(void *c) { return 0; }
void gf_draw_end(void *c) {}
int gf_draw_flush(void *c) { return 0; }
void gf_draw_rect(void *c, int x1, int y1, int x2, int y2) {}

static void check(int ok, const char *what)
{
    extern int printf(const char *, ...);
    printf("%s   menu: %s\n", ok ? "ok" : "FAIL", what);
    fails += !ok;
}

#define STRAY 0x11000u
#define REAL_CONTROLLER 0x14000u
#define REAL_TURNS 0x18000u
#define REAL_COPY 0x19000u
#define NEW_TURNS 0x1a000u

static char memory[40];

static void forget_memory(void)
{
    if (memory_fd < 0) return;
    close(memory_fd);
    unlink(memory);
    memory[strlen(memory) - 3] = 0;
    rmdir(memory);
}

static void fill_memory(int with_pair) /* a stray copy of the three first words, then the real ones */
{
    forget_memory();
    sprintf(knob.hmi, "/tmp/mtXXXXXX");
    mkdtemp(knob.hmi);
    sprintf(memory, "%s/as", knob.hmi);
    as = open(memory, 0x202, 0600); /* create */
    memory_fd = open(memory, 2);
    put(MEMORY + MEMORY_SIZE - 4, 0);
    put(STRAY, CONTROLLER); put(STRAY + 4, TURNS); put(STRAY + 8, PRESSES);
    put(REAL_CONTROLLER, CONTROLLER); put(REAL_CONTROLLER + C_MODE, 3); put(REAL_CONTROLLER + C_COPY, REAL_COPY);
    put(REAL_CONTROLLER + C_SENDER, REAL_TURNS - S_TURNS);
    put(REAL_TURNS, TURNS);
    if (with_pair) put(REAL_TURNS + PAIR, PRESSES);
    knob.ctl = knob.turns = 0;
}

static void get_ready(void) { put(REAL_CONTROLLER, CONTROLLER); put(REAL_CONTROLLER + C_MODE, 3); }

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

int main(void)
{
    mine = 0;
    W = lay->w;
    H = lay->h;
    sprintf(knob_file, "/tmp/menu-test-knob.%d", getpid());
    fill_memory(1);
    find_knob(1);
    check(knob.ctl == REAL_CONTROLLER && knob.turns == REAL_TURNS, "finds the real knob next to a stray copy");
    {
        int turned, pressed, back;
        take_knob();
        press_knob();
        check(read_knob(&turned, &pressed, &back) == 0 && pressed && !back, "a press is seen");
        knob.ctl = knob.turns = searches = 0;
        find_knob(1);
        check(knob.ctl == REAL_CONTROLLER && !searches, "the next time it knows where the knob is, also while it is held");
        check(take_knob() != 0, "a knob that is held is not taken again");
        give_knob_back();
        check(word(REAL_CONTROLLER + C_MODE, &turned) == 3, "it gets its old power mode back");
    }
    {
        int turned, pressed, back;
        take_knob();
        put(REAL_TURNS, 0);
        check(read_knob(&turned, &pressed, &back) == 0 && !turned && !pressed, "the iDrive connects to its knob again: nothing happens meanwhile");
        put(NEW_TURNS, TURNS); put(NEW_TURNS + PAIR, PRESSES); put(NEW_TURNS + T_POS, 500 << 16);
        put(REAL_CONTROLLER + C_SENDER, NEW_TURNS - S_TURNS);
        check(read_knob(&turned, &pressed, &back) == 0 && !turned && knob.turns == NEW_TURNS, "  then it is somewhere else, and that is no turn");
        put(NEW_TURNS + T_POS, 502 << 16);
        check(read_knob(&turned, &pressed, &back) == 0 && turned == 2, "  and turns are seen there");
        put(REAL_CONTROLLER, 0);
        give_knob_back();
        check(word(REAL_CONTROLLER + C_MODE, &turned) == HELD_MODE, "nothing is written when it is not the knob any more");
    }
    close(as);
    fill_memory(0);
    find_knob(1);
    check(!knob.ctl && searches, "without a real pair it does not take the knob");
    close(as);
    unlink(knob_file);
    fill_memory(1);
    put(REAL_CONTROLLER, 0); put(REAL_CONTROLLER + C_MODE, 2);
    ready_in = 200;
    check(wait_for_knob() == 0 && held && same_text(doing, "WAITING FOR THE IDRIVE"), "the iDrive is still starting: waits for it and says so");
    give_knob_back();
    put(REAL_CONTROLLER + C_MODE, HELD_MODE);
    knob.ctl = 0;
    unlink(knob_file);
    ready_in = 30;
    check(wait_for_knob() == 0, "the fault codes still have the knob: waits until they give it back");
    give_knob_back();
    put(REAL_CONTROLLER + C_MODE, 2);
    check(wait_for_knob() != 0 && !held, "it is never ready: gives up after a while");
    close(as);
    unlink(knob_file);
    forget_memory();
    as = -1;

    f.napps = 1;
    sprintf(f.app[0], "volume");
    build_rows();
    check(same_text(row_text[0], "VOLUME BAR"), "the volume tool is called volume bar");
    f.napps = 2;
    sprintf(f.app[1], "codes");
    build_rows();
    check(same_text(row_text[1], "FAULT CODES") && row_kind[1] == ROW_APP && nrows == 4, "the code reader has its own box");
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
