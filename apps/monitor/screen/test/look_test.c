/* checks what the screen program draws and what the knob does, on the Mac with the CIC's screen faked: */
/* look_test gauges|settings|graphs FOLDER. The pictures go to FOLDER, LOGS=FILE also draws a real log */
#define main screen_main
#include "../main.c"
#undef main
extern int printf(const char *, ...), snprintf(char *, unsigned long, const char *, ...), fputc(int, FILE *);
extern int rand(void), strcmp(const char *, const char *), mkdir(const char *, int);
extern void srand(unsigned), *memcpy(void *, const void *, unsigned long);
extern char *getenv(const char *);
extern unsigned long strlen(const char *);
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

static void whole_picture(void) { if (screen >= LOGS) { want_all(); draw_parts(); } else draw_all(); }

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

static int painted(unsigned colour)
{
    int x, y, n = 0;
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) n += dots[y][x] == colour;
    return n;
}

static void count(void) { counting = 1; rects = twice = 0; memset(drawn, 0, sizeof drawn); }

static void set(const char *key, int now, int most)
{
    int v = find_value(key);
    if (v < 0) { check(0, key); return; }
    readings[v].state = HERE; readings[v].now = now; readings[v].most = most;
}

/* the end of a pull: 13 psi, hot oil, like the owner's own logs */
static void believable(void)
{
    static const struct { const char *key; int now, most; } car[] = {
        {"boost", 134, 152}, {"boost_tgt", 138, 150}, {"boost_err", 4, 21}, {"wgdc", 46, 71}, {"manifold", 131, 149}, {"ambient", 145, 145},
        {"rpm", 5480, 6620}, {"load", 148, 163}, {"torque", 412, 446}, {"throttle", 100, 100}, {"pedal", 100, 100}, {"coolant", 102, 105}, {"oil", 109, 113},
        {"gearbox", 81, 84}, {"intake", 14, 19}, {"charge", 31, 38}, {"oil_press", 64, 71}, {"rail", 2210, 2894}, {"rail_tgt", 2230, 2900},
        {"afr", 122, 200}, {"stft", -18, 47}, {"ltft", 31, 39}, {"timing1", 85, 310}, {"battery", 141, 146}, {"gear", 4, 5},
    };
    unsigned i;
    for (i = 0; i < VALUES; ++i) { readings[i].state = HERE; readings[i].now = readings[i].most = (values[i].low + values[i].high) / 2; }
    for (i = 0; i < sizeof car / sizeof car[0]; ++i) set(car[i].key, car[i].now, car[i].most);
    for (i = find_value("misfire1"); i <= (unsigned)find_value("misfire6"); ++i) readings[i].now = readings[i].most = 0;
    live = 1; status = "Live"; running_since = ms() - 10000;
}

static void fresh(int l)
{
    read_settings("");
    layout = l;
    screen = GAUGES;
    recording = warm_decided = was_reset = 0;
    said[0] = 0;
    knob_is_ours = 1;
    trouble = 0;
    believable();
}

static void walk(int v)
{
    struct reading *r = &readings[v];
    int range = values[v].high - values[v].low;
    r->now += rand() % (range / 12 + 2) - range / 24;
    if (r->now > values[v].high + range / 20) r->now = values[v].high;
    if (r->now < values[v].low) r->now = values[v].low;
    if (r->now > r->most) r->most = r->now;
}

static void t(int by) { turn(by); clicks += by < 0 ? -by : by; }
static void p(void) { press(); ++clicks; }

static void on_record(int s) { recording = 1; rec_seconds = s; rec_since = 1; }

static void pair_up(void) /* targets, other units, one that is hot and one without a value */
{
    static const char *const with[OWN_PLACES] = {"boost_tgt", "gear", "coolant_tgt", "coolant", "oil_ptgt", "charge", "timing_tgt", "afr_tgt"};
    int i;
    for (i = 0; i < OWN_PLACES; ++i) second[i] = find_value(with[i]);
    set("coolant_tgt", 98, 105); set("coolant", 118, 119); set("charge", 31, 38); set("timing_tgt", 102, 300); set("afr_tgt", 124, 147);
    readings[find_value("oil_ptgt")].state = NOT_IN_CAR;
}

static void check_layouts(void)
{
    static const char *const names[] = {"layout-1", "layout-3-tall", "layout-2x2", "layout-1-and-4", "layout-2-and-3", "layout-2-and-4", "layout-3x2", "layout-4x2", "layout-big-and-4", "layout-6-tall"};
    char name[40];
    int l, i, k;
    for (l = 0; l < 2 * LAYOUTS; ++l) { /* the second time with second values */
        int all = 0, worst = 0, differ = 0, over = 0;
        fresh(l % LAYOUTS);
        if (l >= LAYOUTS) pair_up();
        for (i = 0; i < PLACES; ++i) with_max[i] = l >= LAYOUTS && i % 2 == 0;
        if (l == 6) on_record(151);
        count();
        draw_all();
        snprintf(name, sizeof name, "%s%s", names[l % LAYOUTS], l < LAYOUTS ? "" : "-pairs");
        printf("       %s: %d rectangles for the whole picture\n", name, rects);
        save(name);
        srand(7);
        for (k = 0; k < 200; ++k) {
            for (i = 0; i < layouts[layout].n; ++i) if (k % 3 == 0 || i < 2) { walk(shown[i]); if (second[i] >= 0) walk(second[i]); }
            count();
            update_tiles();
            over += twice;
            all += rects;
            if (rects > worst) worst = rects;
            if (k % 20 == 0) differ += !same_as_whole();
        }
        printf("       an update of all values: %d on average, %d at most\n", all / 200, worst);
        check(!differ, "only the changed parts give the same picture");
        check(!over, "no dot is painted in two colours in one update");
    }
    counting = 0;
}

static char problem[200];
static struct part { const char *what; int x, y, r, b; } in_tile[16];
static int parts_n;

static void part(const char *what, int x, int y, int w, int h)
{
    struct part it = {what, x, y, x + w, y + h};
    if (w > 0 && h > 0) in_tile[parts_n++] = it;
}

/* 0 = nothing in the tile touches anything else in it */
static int crowded(const struct place *p, const struct value *v, const struct value *w, int max, int n, int m, struct parts *q)
{
    const char *name;
    int i, k, bad = 0, digits;
    find_parts(p, v, w, p->bar, max, n, m, q);
    digits = number_width(q->digits, v, n);
    name = q->left + width(q->label, v->name) <= q->name_right ? v->name : v->brief;
    parts_n = 0;
    k = width(q->label, name);
    part("name", q->left, q->name_y, k < q->name_right - q->left ? k : q->name_right - q->left, q->label->cap); /* letters over that are left out */
    if (v->warn_side > 0 || (v->warn_side && n <= longest(v))) part("HIGH", q->tag_right - width(&text, "HIGH") - 16, q->tag_y - 4, width(&text, "HIGH") + 16, text.cap + 8);
    part("number", q->number_right - digits, q->digit_y, digits, q->digits->cap);
    part("unit", q->unit_x, q->unit_y, width(q->label, q->unit), q->label->cap);
    part("bar", q->bar_x, q->bar_y, q->bar_w, q->bar_h);
    if (q->scale_y) part("scale", q->bar_x, q->scale_y, q->bar_w, text.cap);
    if (q->most) part("max", q->left, q->max_y, width(&text, "Max"), text.cap);
    if (q->most) part("most", q->most_x, q->most_y, number_width(q->most, v, n), q->most->cap);
    if (w) {
        k = q->same_scale ? TICK_W : 0;
        part("second", q->second_x, q->second_y, number_width(q->second, w, m), q->second->cap);
        part("its name", q->name_2_x - k, q->name_2_y, k + width(&text, q->name_2), text.cap);
        part("its unit", q->unit_2_x, q->name_2_y, width(&text, q->unit_2), text.cap);
    }
    for (i = 0; i < parts_n; ++i) {
        struct part *a = &in_tile[i], *b;
        if (a->x < p->x || a->y < p->y || a->r > p->x + p->w || a->b > p->y + p->h) if (!bad++) snprintf(problem, sizeof problem, "%s: %s is outside", v->name, a->what);
        for (b = a + 1; b < in_tile + parts_n; ++b) if (a->x < b->r && b->x < a->r && a->y < b->b && b->y < a->b) {
            if (!bad++) snprintf(problem, sizeof problem, "%s, %s: %s on %s by %d x %d", v->name, w ? w->name : "alone", a->what, b->what, (a->r < b->r ? a->r : b->r) - (a->x > b->x ? a->x : b->x), (a->b < b->b ? a->b : b->b) - (a->y > b->y ? a->y : b->y));
        }
    }
    return bad;
}

/* every value with the longest number it can have, then with every other one as its second, in every place of every layout */
static void check_room(void)
{
    int l, i, j, k, max, bad = 0, smaller = 0, nameless = 0;
    struct parts q;
    for (max = 0; max < 2; ++max) for (l = 0; l < LAYOUTS; ++l) for (k = 0; k < layouts[l].n; ++k) for (i = 0; i < VALUES; ++i) {
        const struct place *at = &layouts[l].at[k];
        const struct value *v = &values[i];
        int n = longest(v);
        layout = l;
        for (j = 0; j < PLACES; ++j) { with_max[j] = max; second[j] = -1; }
        if (characters(v, v->least) > n) n = characters(v, v->least);
        if (characters(v, v->most) > n) n = characters(v, v->most);
        if (crowded(at, v, 0, max, n, 0, &q) && ++bad < 20) printf("       %s place %d: %s\n", layouts[l].name, k + 1, problem);
        smaller += q.digits != at->digits;
        second[0] = second[layouts[l].n - 1] = 0; /* so the line under the bars is there */
        for (j = 0; j < VALUES; ++j) {
            if (i == j) continue;
            if (crowded(at, v, &values[j], max, longest(v), longest(&values[j]), &q) && ++bad < 20) printf("       %s place %d: %s\n", layouts[l].name, k + 1, problem);
            nameless += !*q.name_2;
        }
    }
    check(!bad, "every value fits in every place, alone and with any other");
    if (bad) printf("       %d do not\n", bad);
    printf("       smaller digits were needed %d times, %d second values have no name\n", smaller, nameless);
}

static void warm(int coolant, int oil, int gearbox) { set("coolant", coolant, 105); set("oil", oil, 113); set("gearbox", gearbox, 84); }

static void check_warm_up(void)
{
    static char file[SETTINGS_BYTES];
    int i, over = 0;
    fresh(8); warm(20, 17, 15); set("stft", -128, 0); set("afr", 131, 150);
    check(check_warm() == OTHER_DECK && warming && layouts[layout].n == 6, "cold oil: the warm up deck"); draw_all(); save("warm-1");
    for (i = 0; i < 80; ++i) {
        warm(20 + i * 9 / 10, 17 + i * 9 / 10, 15 + i * 7 / 10); set("stft", 20 - i * 3 % 60, 0);
        count(); update_tiles(); over += twice; counting = 0;
        if (check_warm() != SAME_DECK) ++fails;
        if (i == 30) { check(same_as_whole(), "warmer: same as painting it all"); save("warm-2"); }
        if (i == 60) save("warm-3");
    }
    check(!over && same_as_whole(), "  up to the end, no dot in two colours");
    warm(92, 89, 72); update_tiles(); save("warm-4"); check(check_warm() == SAME_DECK && painted(GREEN) > 10000 && !painted(RED_COLD), "nearly warm: green, but not over yet");
    file[write_settings(file)] = 0; check(warming && starts(file, FIRST_LINE "layout Big + 4\nshow boost bar boost_tgt max\n"), "the settings file has the owner's own deck");
    warm(92, 90, 72); check(check_warm() == OTHER_DECK && !warming && !strcmp(said, "Warmed up") && layout == 8 && shown[0] == find_value("boost") && with_max[0], "warm oil: the owner's own deck again");
    draw_all(); save("warmed-up"); warm(92, 60, 72); check(check_warm() == SAME_DECK && !warming, "  and it stays");
    fresh(8); warm(88, 82, 70); check(check_warm() == DECIDED && !warming, "started warm: no warm up deck");
    fresh(8); readings[find_value("oil")].state = NOT_YET; check(check_warm() == SAME_DECK && !warm_decided, "nothing is decided before the oil is known");
    readings[find_value("oil")].state = NOT_IN_CAR; check(check_warm() == DECIDED && !warming, "  and without an oil temperature it stays away");
    fresh(8); warm(20, 17, 15); check_warm(); draw_all(); p(); t(3); p(); t(S_WARM); save("settings"); check(same_as_whole(), "settings: same as painting it all");
    p(); check(warming && layouts[layout].n == 9 && same_as_whole(), "the misfires instead of the trims, at once"); back(); update_tiles(); save("misfires-1"); check(same_as_whole() && check_warm() == SAME_DECK && !painted(AMBER) && painted(GREEN) > 20000, "  no misfires: all green");
    count(); set("misfire2", 1, 1); set("misfire4", 9, 9); set("misfire5", 10, 10); update_tiles(); check(!twice && same_as_whole() && painted(AMBER) > 8000 && painted(RED_COLD) > 4000, "  a few: amber, many: red"); counting = 0;
    set("misfire6", 65535, 65535); update_tiles(); save("misfires-2"); check(same_as_whole(), "  the most there can be");
    readings[find_value("misfire3")].state = NOT_IN_CAR; readings[find_value("misfire1")].state = NOT_YET; update_tiles(); save("misfires-3"); check(same_as_whole(), "  one the car does not have, one that is not there yet");
    file[write_settings(file)] = 0; read_settings(file); check(warm_up == WARM_MISFIRES && check_warm() == OTHER_DECK && layouts[layout].n == 9, "  and next time too");
    warm(92, 90, 72); check(check_warm() == OTHER_DECK && !warming && layout == 8 && shown[0] == find_value("boost"), "  until the oil is warm");
    fresh(8); warm(20, 17, 15); check_warm(); go(SETTINGS, S_WARM); p(); p(); check(!warm_up && !warming && layout == 8 && same_as_whole(), "switched off: gone at once");
    file[write_settings(file)] = 0; read_settings(file); check(!warm_up && check_warm() == SAME_DECK, "  and next time too");
    screen = SETTINGS; focus = S_WARM; p(); back(); check(warm_up == WARM_FUEL && check_warm() == OTHER_DECK, "  on again");
    draw_all(); p(); t(3); p(); t(S_VALUES); p(); check(!warming && screen == PLACE && layout == 8 && same_as_whole(), "picking values is about the owner's own deck"); back(); back(); check(screen == GAUGES && check_warm() == SAME_DECK && !warming, "  which stays then");
}

static void check_gauges(void)
{
    char name[20];
    int i, k, n;
    check_layouts();
    check_room();
    check_warm_up();
    fresh(3); use_ready(1); put_value(3, find_value("coolant")); set("coolant", 118, 119); on_record(42); draw_all(); save("warning");
    check(painted(ORANGE) > 100 && painted(RED_BACK) > 30000, "the target is on the bar of boost, the top is red while recording");
    check(warns(&values[find_value("coolant")], 118, 0) == 1 && painted(WARN) > 1000, "hot coolant is a warning");
    fresh(4); for (i = 0; i < VALUES; ++i) readings[i].state = NOT_YET;
    live = 0; status = "Connecting to the car"; draw_all(); save("connecting"); check(same_as_whole(), "connecting: same as painting it all");
    knob_is_ours = 0; draw_all(); save("loading"); knob_is_ours = 1;
    believable(); update_tiles(); draw_top();
    check(same_as_whole(), "the first values: same as painting it all");
    fresh(6); readings[find_value("oil_press")].state = NOT_IN_CAR; status = "Live, engine off"; set("rpm", 0, 6620); set("boost", 0, 152); draw_all(); save("not-in-this-car");
    fresh(6); plain[1] = plain[4] = 1; draw_all(); save("bars-and-numbers");
    fresh(6); set("boost", 9, 10); set("oil_press", 99, 99); draw_all(); set("boost", 1021, 1021); set("oil_press", 1204, 1204); update_tiles(); save("longer-number");
    check(same_as_whole(), "a number longer than its bar's ends gets smaller digits");
    fresh(0); set("boost", -121, 152); draw_all(); save("below-zero");
    fresh(6); trouble = "No room for another log, copy them to a USB stick"; draw_all(); save("logs-full");
    for (k = n = 0; k < VALUES; k += OWN_PLACES, ++n) { /* all of them, to look at */
        fresh(7);
        for (i = 0; i < PLACES; ++i) shown[i] = (k + i) % VALUES;
        draw_all();
        snprintf(name, sizeof name, "all-values-%02d", n);
        save(name);
    }
    check(!outside, "nothing outside the screen");
}

static int is_seen(int v) { return v >= 0 && values[v].seen; }

static void check_first_settings(void)
{
    int i, k, n = 0, places = 0;
    for (i = 0; i < READY; ++i) {
        for (k = 0; k < PLACES && ready[i].keys[k]; ++k) {
            const char *with = next_word(ready[i].keys[k]);
            n += !is_seen(find_value(ready[i].keys[k])) || (*with && find_value(with) < 0); /* a second one that is not there is left out */
        }
        places += k != layouts[layout_called(ready[i].layout)].n;
    }
    for (i = 0, set_defaults(); i < PLACES; ++i) n += !values[shown[i]].seen;
    for (i = 0; i < VALUES; ++i) n += logged[i] && !values[i].seen;
    check(!n && shown[0] == find_value("boost") && second[0] == find_value("boost_tgt") && layout == layout_called("Big + 4"), "ready made sets and the first start only have values this car has");
    for (k = 1, i = 0; recommended[i]; ++i) k += recommended[i] == ' ';
    check(is_recommended() && all_logged() == k, "every value of the recommended log exists"); printf("       it has %d values\n", k);
    check(!places, "every place of a ready made set has a value");
}

static void check_settings_file(void)
{
    static char file[SETTINGS_BYTES], again[SETTINGS_BYTES];
    int i, k, n;
    fresh(5); put_words(2, "rail rail_tgt"); plain[1] = 1; memset(logged, 1, sizeof logged); logged[3] = logged[9] = 0;
    file[write_settings(file)] = 0; read_settings(file); again[write_settings(again)] = 0;
    check(!strcmp(file, again) && layout == 5 && !logged[3] && plain[1] && second[2] == find_value("rail_tgt") && second[1] < 0, "settings: written and read back");
    printf("       %d bytes\n", (int)strlen(file));
    recommend(logged); file[write_settings(file)] = 0; read_settings(file); check(is_recommended() && strlen(file) < 300, "the recommended log is one line");
    put_value(0, find_value("rail")); check(second[0] == find_value("rail_tgt") && shown[2] == find_value("boost") && second[2] == find_value("boost_tgt"), "a value that changes its place takes its second one along");
    put_value(0, find_value("gear")); check(second[0] < 0, "  a new one comes without");
    read_settings(FIRST_LINE "layout 9 x 9\nshow gone bar\nshow boost bar\nnonsense\nlog gone\nlog boost");
    check(!layout && shown[1] == find_value("boost") && all_logged() == 1, "settings with unknown words still work");
    for (n = i = 0; i < PLACES; ++i) for (k = 0; k < i; ++k) n += shown[i] == shown[k];
    check(!n, "no value is there twice");
    read_settings(OLD_LINE "layout 2 + 2\nshow coolant bar\nshow boost number boost_tgt\nlog all\n");
    check(layout == layout_called("2 + 2") && !with_max[0] && with_max[1] && plain[1] && second[1] == find_value("boost_tgt") && all_logged() == VALUES && warm_up == WARM_FUEL && !in_bar && !in_f, "the settings of 0.9.1 are kept, only boost has its highest value");
    read_settings(FIRST_LINE "layout 2 + 2\nshow coolant bar max\nshow boost bar boost_tgt\nshow rail bar rail_tgt max\n");
    check(with_max[0] && !with_max[1] && with_max[2] && second[2] == find_value("rail_tgt") && second[0] < 0, "with and without the highest value");
}

static void page(const char *lines) /* like the reader writes it */
{
    static char bytes[PAGE_BYTES], at[300], count = '0';
    FILE *f;
    int i;
    id = 'a';
    count = next_digit(count);
    memset(bytes, 0, sizeof bytes);
    snprintf(bytes, sizeof bytes, "%c%c+\nLive\n%s", id, count, lines);
    bytes[PAGE_BYTES - 1] = count;
    snprintf(at, sizeof at, "%s/reader", folder);
    reader = at;
    if (!(f = fopen(path(reader, ".txt"), "wb"))) return;
    for (i = 0; i < PAGE_BYTES; ++i) fputc(bytes[i], f);
    fclose(f);
}

static int has_line(const char *s, const char *line) { for (; *s; ++s) if (*s == '\n' && starts(s + 1, line)) return 1; return 0; }

static int now_of(const char *key) { return readings[find_value(key)].now; }

/* everything the reader and the logs have is in psi and C, whatever the owner picks */
static void check_units(void)
{
    static const char lines[] = "boost 145 0 218\nrail 2900 0 2900\noil_press 15 0 80\nmanifold -103 -103 0\ncoolant 115 0 115\noil 80 0 80\noutside -40 -40 -40\nstft -10 0 0\n";
    static char file[SETTINGS_BYTES];
    int i, n = 0;
    for (i = 0; i < VALUES; ++i) n += as_read[i].decimals > (same(as_read[i].unit, "psi") ? 1 : same(as_read[i].unit, "C") ? 0 : 9);
    check(!n, "every pressure and temperature has the decimals the units count on");
    fresh(4); readers = 1; page(lines); take_page();
    check(now_of("boost") == 145 && now_of("rail") == 2900 && now_of("coolant") == 115 && now_of("stft") == -10, "psi and C are as the car says");
    screen = SETTINGS; go(SETTINGS, 0); p(); t(1); p(); check(in_bar && in_f && changed && same_as_whole(), "bar and F are picked"); save("settings-units");
    check(readings[find_value("boost")].state == NOT_YET && readings[find_value("stft")].state == NOT_YET, "  the old numbers are gone at once");
    page(lines); take_page();
    check(now_of("boost") == 100 && readings[0].most == 150 && now_of("rail") == 200 && now_of("oil_press") == 10 && now_of("manifold") == -71, "14.5 psi is 1.00 bar, 2900 is 200, 15 is 1.0");
    check(now_of("coolant") == 239 && now_of("oil") == 176 && now_of("outside") == -40 && now_of("stft") == -10, "115 C is 239 F, -40 is the same, the trims stay");
    check(warns(&values[find_value("coolant")], 239, 0) && !warns(&values[find_value("coolant")], 236, 0), "it warns at the same temperature");
    check(values[0].low == 0 && values[0].high == 150 && values[0].decimals == 2 && values[1].high == 150 && same(values[0].unit, "bar") && values[find_value("rail")].high == 250 && !values[find_value("rail")].decimals, "the bars end at round numbers");
    for (i = n = 0; i < VALUES; ++i) n += values[i].low >= values[i].high || (as_read[i].low == 0 && !change[i] && values[i].low) || characters(&values[i], values[i].high) > 6;
    check(!n, "  all of them");
    for (i = 0; i < VALUES; ++i) if (readings[i].state != HERE) { readings[i].state = HERE; readings[i].now = readings[i].most = (values[i].low + values[i].high) / 2; }
    back(); save("bar-and-f"); check(same_as_whole(), "gauges in bar and F: same as painting it all");
    layout = 0; draw_all(); save("bar-big"); layout = 8; draw_all(); save("bar-everyday"); check_room();
    file[write_settings(file)] = 0; check(has_line(file, "pressure bar\n") && has_line(file, "temperature F\n"), "the units are in the settings file");
    read_settings(file); check(in_bar && in_f && values[0].decimals == 2, "  and read back");
    page("coolant 15 0 0\noil 15 0 0\ngearbox 15 0 0\nafr 131 0 0\nstft 0 0 0\nltft 0 0 0\n"); take_page(); warm_decided = 0;
    check(check_warm() == OTHER_DECK && warm_values[1].low == 32 && warm_values[1].high == 194, "the warm up deck in F"); draw_all(); save("warm-f");
    page("coolant 90 0 0\noil 89 0 0\ngearbox 70 0 0\nafr 147 0 0\nstft 0 0 0\nltft 0 0 0\n"); take_page(); check(check_warm() == SAME_DECK && tint(0) == GREEN && tint(2) == GREEN, "  its colours are the same");
    page("oil 90 0 0\n"); take_page(); check(check_warm() == OTHER_DECK && !warming, "  and it ends at the same temperature");
    read_settings(""); check(!in_bar && !in_f && values[0].decimals == 1 && values[0].high == 200, "back to psi and C");
    readers = 0;
}

static void check_settings(void)
{
    char name[20];
    int i, n;
    fresh(4); draw_all(); clicks = 0;
    p(); save("options"); check(same_as_whole(), "options: same as painting it all");
    for (i = 0; i < 20; ++i) { walk(shown[i % 5]); update_tiles(); }
    update_tiles(); check(same_as_whole(), "the values above the options go on");
    p(); check(recording && screen == GAUGES && clicks == 2 && same_as_whole() && painted(RED_BACK) > 30000, "record takes two presses, the top line turns red");
    save("record-waits");
    rec_since = 1; rec_seconds = 151; draw_top(); p(); p(); save("record-saved"); check(!recording && !strcmp(said, "Log saved, 2:31") && !painted(RED_BACK) && same_as_whole(), "two more stop it, and it says that the log is saved");
    p(); p(); rec_since = 1; rec_seconds = 2; p(); p(); check(!strcmp(said, "Too short, not saved"), "  or not");
    p(); p(); said[0] = 0; draw_all();
    clicks = 0; p(); t(2); p(); save("layout-picker"); t(-2); check(same_as_whole(), "layouts: same as painting it all");
    p(); check(layout == 2 && screen == GAUGES && changed, "a layout is picked"); printf("       another layout: %d clicks and presses\n", clicks);
    fresh(4); draw_all(); p(); t(2); p(); t(9); save("ready-made"); check(same_as_whole(), "ready made sets: same as painting it all"); p();
    check(layout == layout_called("2 + 3") && shown[0] == find_value("coolant") && second[0] == find_value("coolant_tgt"), "a ready made set");
    for (i = 0; i < READY; ++i) { use_ready(i); snprintf(name, sizeof name, "ready-%d", i + 1); draw_all(); save(name); }
    check_first_settings();

    fresh(4); draw_all(); clicks = 0; p(); t(3); p(); t(S_VALUES); p(); save("place-1"); t(3); save("place-4"); check(same_as_whole(), "places: same as painting it all");
    p(); save("pick-group"); t(2); check(same_as_whole(), "groups: same as painting it all");
    p(); t(1); save("pick-value"); check(same_as_whole(), "values: same as painting it all");
    n = shown[3]; p(); check(shown[3] != n && screen == PLACE, "a value is picked"); printf("       another value in place 4: %d clicks and presses\n", clicks);
    p(); t(-20); p(); save("number-only"); check(plain[3] && same_as_whole(), "a number without its bar");
    p(); clicks = 0; t(2); p(); save("second-group"); check(adding && same_as_whole(), "a second value: same as painting it all");
    p(); save("second-value"); check(same_as_whole() && focus == shown[3] - group_start(values[shown[3]].group) + 1, "the lists open at what comes after the first value");
    t(-1); p(); check(screen == VALUE && second[3] < 0, "  which can not be its own second one"); t(1); p();
    check(screen == PLACE && second[3] == shown[3] + 1 && same_as_whole(), "a second value is picked"); printf("       a second value: %d clicks and presses\n", clicks);
    p(); t(-20); t(2); p(); t(-20); p(); check(second[3] < 0 && screen == PLACE && same_as_whole(), "and gone again");
    p(); t(-20); t(1); p(); save("highest"); check(with_max[3] && same_as_whole(), "the highest value is shown"); p(); check(!with_max[3], "  and hidden");
    t(1); p(); back(); check(screen == GROUP && !adding && group == SECOND && same_as_whole(), "back from there: the lists for the place");
    back(); back(); check(screen == SETTINGS && focus == S_VALUES && same_as_whole(), "back twice: the settings"); back(); check(screen == GAUGES && same_as_whole(), "  once more: the gauges");
    p(); t(3); p(); t(S_VALUES); p(); p(); t(-20); t(PLACE_ROWS + GROUP_CYLINDERS); p(); t(99); readings[group_start(GROUP_CYLINDERS + 1) - 2].state = NOT_IN_CAR; draw_all(); save("pick-long-group");
    check(focus == group_size(GROUP_CYLINDERS) - 1 && top + ROWS == group_size(GROUP_CYLINDERS), "a long group scrolls to its end");
    t(-99); check(!top && same_as_whole(), "and back");
    for (i = 0; i < GROUPS; ++i) { group = lead() + i; screen = VALUE; focus = top = 0; draw_all(); snprintf(name, sizeof name, "group-%d", i + 1); save(name); }

    fresh(4); draw_all(); p(); t(3); p(); t(S_LOGGED); p(); save("logged-recommended"); check(same_as_whole(), "what the recommended log has: same as painting it all"); t(1); p(); save("logged-all"); check(all_logged() == VALUES && same_as_whole(), "everything logged"); p(); check(!all_logged() && same_as_whole(), "nothing logged");
    t(-1); p(); check(is_recommended() && same_as_whole(), "the recommended ones again"); t(1); p(); p(); t(-1);
    t(6); p(); p(); save("logged-group"); check(same_as_whole(), "logged: same as painting it all");
    t(3); p(); save("logged-single"); check(same_as_whole(), "one value off: same as painting it all");
    back(); t(-5); check(same_as_whole(), "back on the left: same");
    back(); check(screen == SETTINGS && focus == S_LOGGED && same_as_whole(), "  and the settings"); t(1); readings[0].most = 999; p(); save("reset"); check(reset_most && was_reset && readings[0].most == readings[0].now && same_as_whole(), "the highest values are reset"); t(-1); check(!was_reset && same_as_whole(), "  which it says until something else is picked"); reset_most = 0;
    back(); p(); check(same_as_whole() && !back() && back(), "back closes the options, then the monitor");
    memset(logged, 0, sizeof logged); screen = GAUGES; p(); p();
    check(screen == LOG_GROUP && !recording, "record asks what to log when nothing is picked");
    check_settings_file();
    check_units();
    check(!outside, "nothing outside the screen");
}

static char at[200]; /* the folder with the logs */

static const char *in(const char *name) { static char to[400]; snprintf(to, sizeof to, "%s/%s", at, name); return to; }

static void write_log(const char *name, const char *text, int rows)
{
    FILE *o = fopen(in(name), "w");
    int i;
    if (!o) return;
    fprintf(o, "%s", text);
    for (i = 0; i < rows; ++i) /* a pull to 15.0 psi at 100.00 s, no fuel from 200 s on */
        fprintf(o, i < 500 ? "%d.%02d,%d.%d,%d.0,14.%d\n" : "%d.%02d,%d.%d,%d.0,\n", i * 4 / 10, i * 40 % 100, i == 250 ? 15 : i % 3, i == 250 ? 0 : 5, i == 250 ? 14 : 0, i % 10);
    fclose(o);
}

static void list_of(const char *const *names, int n)
{
    static char list[4000];
    char *e = list;
    for (; n; --n, ++names) e = add(add(e, in(*names)), "\n");
    add(e, ".\n");
    read_list(list);
}

static void use(int turned, int pressed, int gone_back) { use_graphs(turned, pressed, gone_back); draw_parts(); }
static void slow(int by) { still = 99; use(by, 0, 0); }
static void quick(int by) { still = 1; use(by, 0, 0); }

static void check_list(void)
{
    static const char *const names[] = {"log-2.csv -", "log-0012-2026-12-24_2015.csv -", "log-0003.csv 2026-12-25_0333 25 Dec 03:33, 5 min, 15.1 psi", "notes.csv -", "log-10.csv - 5 min, 15.1 psi", "log-0004-2026-13-25_0333.csv -"};
    list_of(names, 6);
    check(nlogs == 5 && !listing && !strcmp(logs[0].title, "25 Dec 03:33, 5 min, 15.1 psi") && !strcmp(logs[1].title, "Log 12, 24 Dec 20:15"), "logs with a date come first, the newest on top");
    check(!strcmp(logs[2].title, "Log 10: 5 min, 15.1 psi") && !strcmp(logs[4].title, "Log 2"), "then the ones without, the highest number first");
    screen = LOGS; draw_parts(); save("log-list");
    slow(99); check(log_focus == 4 && same_as_whole(), "the list stops at its end");
    check(use_graphs(0, 0, 1) == 1, "back leaves the list");
    read_list("/cic/log-0005.csv 2026-12-25_0333 here\n/cic/log-0006.csv - here\n/stick/log-0005-2026-12-25_0333.csv 2026-12-25_0333 copy\n"
        "/stick/log-0007-2026-12-24_0100.csv 2026-12-24_0100 other\n/stick/log-0008");
    check(nlogs == 3 && listing && logs[1].on_stick && !strcmp(logs[1].title, "other"), "a copy on the stick is listed once, a line that is not finished not yet");
}

static void check_line(void) /* moving it, and the list next to the graph */
{
    int i;
    put_value(6, find_value("afr"));
    log_focus = 2; screen = LOGS;
    use(0, 1, 0);
    check(screen == GRAPH && !log_problem && ncols == 3 && lines[0].high == 150 && lines[0].high_at == 10000 && lines[1].high == 140, "reads the values and when they were highest");
    check(log_last == 39960 && log_last / wide_by < POINTS && log_last / wide_by >= POINTS / 2, "a long log is squeezed to fit");
    check(row_at[line] == 10000 && line_value[0] == 150 && line_value[1] == 140 && line_value[2] == 140, "the line starts at the highest boost, with every value of that moment");
    slow(1); check(row_at[line] > 10000 && row_at[line] <= 10000 + 2 * wide_by, "one turn moves the line to the next reading");
    slow(-1); check(row_at[line] == 10000, "  and back");
    put_line(row_near(point_of(20800), 1)); check(line_value[2] == 149, "a cell that is empty for a moment shows the last value");
    put_line(row_near(point_of(22000), 1)); check(line_value[2] == NOTHING, "  not for long");
    line_to_highest();
    for (i = 0; i < 24; ++i) quick(1);
    check(row_at[line] > 20000, "a quick turn goes much further");
    for (i = 0; i < 40; ++i) quick(2);
    check(point_of(row_at[line]) == point_of(log_last), "  not past the end");
    for (i = 0; i < 90; ++i) quick(-2);
    check(line == 0, "  or the start");
    use(0, 1, 0); check(role == CHOOSING && chosen == 0, "a press goes to the list, zoom first");
    slow(2); use(0, 1, 0);
    check(role == LINE_MOVES && lines[0].col == 2 && lines[1].col < 0 && line == 0, "a value picked there gets the graph, the line stays");
    check(lines[0].low == 140 && lines[0].high_at < 20000, "empty cells are not zero");
    use(0, 1, 0); slow(9); use(0, 1, 0);
    check(lines[0].col == 0 && lines[1].col == 1, "boost target shares the graph of boost");
    use(0, 1, 0); use(0, 0, 1);
    check(role == LINE_MOVES && screen == GRAPH && lines[0].col == 0, "back leaves the list");
}

static void check_line_in_bar(void) /* the log has psi, 15.0 is 1.03 bar */
{
    static const char *const names[] = {"log-2.csv -", "log-0012-2026-12-24_2015.csv -", "log-0003-2026-12-25_0333.csv -", "log-10.csv - 5 min, 15.0 psi", "log-9.csv -"};
    in_bar = in_f = 1;
    use_units();
    list_of(names, 5);
    check(!strcmp(logs[2].title, "Log 10: 5 min, 1.03 bar"), "in bar: the list of logs too");
    log_focus = 2; screen = LOGS;
    use(0, 1, 0);
    check(screen == GRAPH && lines[0].high == 103 && lines[0].high_at == 10000 && line_value[0] == 103 && line_value[1] == 97 && line_value[2] == 140 && !strcmp(cols[0].unit, "bar") && cols[0].decimals == 2 && cols[2].decimals == 1, "  and its graph, the air fuel ratio stays");
    save("graph-bar"); check(same_as_whole(), "  same as painting it all");
    in_bar = in_f = 0;
    use_units();
}

static void check_zoom(void)
{
    static const int turns[] = {1, -3, 9, -2, -20, 4};
    int i, c, k, n, differ = 0;
    line_to_highest();
    use(0, 1, 0); use(0, 1, 0); check(role == MARKING && !zoomed, "zoom starts marking at the line");
    use(0, 0, 1); check(role == LINE_MOVES && !zoomed, "  back stops it");
    use(0, 1, 0); use(0, 1, 0);
    for (i = 0; i < 12; ++i) slow(-1);
    c = row_at[line];
    use(0, 1, 0); check(zoomed && log_first == c && log_last == 10000 && c < 9400, "marking to the left works too, a press zooms in");
    use(0, 0, 1); check(!zoomed && log_last == 39960 && row_at[line] == 10000, "back shows the whole log, the line stays");
    use(0, 1, 0); use(0, 1, 0); use(0, 1, 0);
    check(zoomed && role == LINE_MOVES && log_first == 9000 && log_last == 11000 && row_at[line] == 10000, "three presses show the best pull");
    use(0, 1, 0); use(0, 1, 0); use(0, 1, 0); check(zoomed && log_first == 9520 && log_last == 10480, "a zoomed part can be zoomed again");
    log_last = from + LEAST;
    use(0, 1, 0); check(role == CHOOSING && chosen == 1, "a part that is too short offers no zoom");
    slow(-3); check(chosen == 1, "  and does not go there");
    use(0, 0, 1); use(0, 0, 1);
    line_to_highest(); marked_at = line; zoom_in();
    for (k = 0; k < 6; ++k) {
        role = k % 3 == 1 ? MARKING : k % 3 == 2 ? CHOOSING : LINE_MOVES;
        marked_at = line; chosen = 1;
        whole_picture();
        for (n = 0; n < 6; ++n) { still = n % 2 ? 99 : 1; use(turns[n], 0, 0); }
        differ += !same_as_whole();
    }
    check(!differ, "drawing only what the line moved over gives the same picture");
    role = LINE_MOVES; line_to_highest(); whole_picture();
    check(!outside && painted(BLUE) > 300 && painted(ORANGE) > 300, "both lines are drawn, inside the screen");
    use(0, 0, 1); check(!zoomed && screen == GRAPH && log_first == 0 && log_last == 39960, "back leaves the zoom first");
    use(0, 0, 1); check(screen == LOGS && log_fd < 0, "back goes to the list");
}

static void write_wide(int every) /* a log with every value, each one only now and then */
{
    FILE *o = fopen(in("log-10.csv"), "w");
    char s[14];
    int i, r, range;
    if (!o) return;
    fprintf(o, "Time (s)");
    for (i = 0; i < VALUES; ++i) fprintf(o, values[i].unit[0] ? ",%s (%s)" : ",%s", values[i].name, values[i].unit);
    for (r = 0; r < 3000; ++r) {
        fprintf(o, "\n%d.%02d", r / 2, r % 2 * 50);
        for (i = 0; i < VALUES; ++i) {
            range = values[i].high - values[i].low;
            add_number(s, values[i].low + (r * (i % 7 + 1) % 200) * range / 200, values[i].decimals);
            fprintf(o, ",%s", (r + i) % every && !(r > 1000 && r < 1100) ? "" : s);
        }
    }
    fprintf(o, "\n");
    fclose(o);
}

static void check_wide(void)
{
    char name[20];
    int i, r, bad = 0;
    write_wide(1);
    fresh(3);
    log_focus = 2; screen = LOGS; use(0, 1, 0);
    for (i = r = 0; i < ncols; ++i) r += cols[i].value != i || cols[i].decimals != values[i].decimals;
    check(ncols == VALUES && !r && !log_problem, "a log with every value is read, all names are known");
    for (i = r = 0; i < 5; ++i) r += cols[order[i]].value != shown[i];
    check(!r && lines[0].col == find_value("boost"), "the values on the main view come first in the list");
    save("graph-every-value");
    use(0, 1, 0);
    for (clicks = 0; clicks < 200 && chosen < ncols; ++clicks) quick(1);
    check(chosen == ncols && same_as_whole(), "the list scrolls to its end"); printf("       %d quick clicks through all %d values\n", clicks, ncols);
    save("graph-list-end");
    use(0, 1, 0); check(lines[0].col == order[ncols - 1] && lines[0].seen, "the last one gets the graph");
    for (i = 0; i < VALUES; ++i) if (width(&text, values[i].name) > SIDE_NAME) bad += width(&text, values[i].brief) > SIDE_NAME;
    check(!bad, "every name fits next to its number");
    for (side_top = 0, i = 0; side_top < ncols; side_top += SIDE_ROWS, ++i) { whole_picture(); snprintf(name, sizeof name, "graph-names-%02d", i); save(name); }
    use(0, 0, 1);
    write_wide(20);
    use(0, 1, 0); marked_at = line; zoom_in(); whole_picture(); save("graph-few-values");
    for (i = r = 0; i < ncols; ++i) r += line_value[i] != NOTHING;
    check(r == ncols && painted(BLUE) > 1000, "values that only come every 10 s still make a line, and all are at it");
    use(0, 0, 1); use(0, 0, 1);
}

static void check_bad_logs(void)
{
    int i;
    log_focus = 4; use(0, 1, 0); check(log_problem != 0, "a log of a second says it is too short"); save("graph-too-short");
    use(0, 1, 0); check(screen == LOGS, "a press goes back to the list");
    log_focus = 0; use(0, 1, 0); check(log_problem != 0, "a log that is gone says so");
    use(0, 0, 1);
    write_log("log-10.csv", "Time (s),(,),Boost (psi,-,a (b) c,,,,,,,,,,,,,,,,,,,,,,,\n,,\n-5,1\n9999999999999.99,1,2,3\n1.0\n2.0,--5,1e9,.,\n-,-,-\n\n900.00,4,99999999999,-99999999,5\n3.0,1\n", 0);
    for (i = 0; i < 400; ++i) { if (screen == LOGS) log_focus = 2; use(i % 7 - 3, screen == LOGS || i % 5 == 0, i % 31 == 0); }
    check(!outside, "a broken log does no harm");
}

static void draw_real_log(void) /* LOGS=FILE */
{
    int i;
    if (!getenv("LOGS")) return;
    fresh(3);
    nlogs = 1; log_focus = 0;
    add(logs[0].path, getenv("LOGS")); add(logs[0].title, "24 Dec 20:33, 5 min, 15.1 psi");
    close_log_file();
    screen = LOGS; use(0, 1, 0); save("graph");
    use(0, 1, 0); use(0, 1, 0); for (i = 0; i < 9; ++i) slow(1);
    save("graph-mark");
    use(0, 1, 0); save("graph-zoomed");
    use(0, 1, 0); slow(3); save("graph-choose"); use(0, 1, 0); save("graph-other");
}

static void check_graphs(void)
{
    static const char *const names[] = {"log-2.csv -", "log-0012-2026-12-24_2015.csv -", "log-0003-2026-12-25_0333.csv -", "log-10.csv -", "log-9.csv -"};
    snprintf(at, sizeof at, "%s/logs", folder);
    mkdir(at, 0755);
    stick_logs = "/stick/";
    fresh(3);
    write_log("log-10.csv", "Time (s),Boost (psi),Boost target (psi),Air fuel ratio\n", 1000);
    write_log("log-2.csv", "Time (s),Boost (psi)\n0.10,1.0\n1.00,2.0\n", 0);
    check_list();
    list_of(names, 5);
    check_line();
    check_line_in_bar();
    list_of(names, 5);
    check_zoom();
    check_wide();
    check_bad_logs();
    draw_real_log();
    check(!outside, "nothing outside the screen");
}

int main(int argc, char **argv)
{
    folder = argc > 2 ? argv[2] : ".";
    if (argc > 1 && starts(argv[1], "settings")) check_settings();
    else if (argc > 1 && starts(argv[1], "graphs")) check_graphs();
    else check_gauges();
    return fails != 0;
}
