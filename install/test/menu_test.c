/* checks the menu's restart screen with the screen and the restart faked */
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
long long lseek64(int fd, long long at, int from) { return -1; }
int devctl(int fd, int c, void *d, unsigned n, int *r) { return -1; }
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
