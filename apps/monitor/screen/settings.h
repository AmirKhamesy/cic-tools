/* everything behind a press: options, settings, layout, values, what is logged. Turn moves, press picks, BACK goes one step back */

enum { GAUGES, OPTIONS, SETTINGS, LAYOUT, PLACE, GROUP, VALUE, LOG_GROUP, LOG_VALUE, LOGS, GRAPH };
static int screen, focus, group, top, place; /* group = the row on the left, focus = what the knob is on, place = the tile to change */
static int adding; /* the lists pick the second value of the place */
static int changed; /* the settings file has to be written */
static int reset_most, open_logs; /* for the main loop */
static int was_reset; /* the settings say so */
static int knob_is_ours; /* before that a press still goes to the iDrive's page under our picture */

#define OPTIONS_Y 396 /* they cover the lower part of the tiles */
#define OPTIONS_BACK 0x26282du

enum { O_RECORD, O_LOGS, O_LAYOUT, O_SETTINGS, OPTION_COUNT };
static const char *const option_names[] = {"Record", "Saved logs", "Layout", "Settings"};

enum { S_PRESSURE, S_TEMPERATURE, S_WARM, S_VALUES, S_LOGGED, S_RESET, SETTING_COUNT };
#define CHOICES 3
static const struct { const char *name, *choices[CHOICES]; int *choice; } settings[SETTING_COUNT] = {
    {"Pressure", {"psi", "bar"}, &in_bar},
    {"Temperature", {"\xb0""C", "\xb0""F"}, &in_f},
    {"Warm up", {"Off", "Fuel", "Misfires"}, &warm_up},
    {"Values on the screen", {0}, 0},
    {"Values in the log", {0}, 0},
    {"Highest values", {0}, 0},
};

/* the values place by place, a second word is the second value and max shows the highest. The rest of the 8 places stays as it was */
static const struct ready { const char *name, *layout, *keys[PLACES]; } ready[] = {
    {"Everyday", "Big + 4", {"boost boost_tgt max", "coolant", "oil_press", "intake", "stft ltft"}},
    {"Full pull", "2 + 2", {"boost boost_tgt max", "afr afr_tgt", "timing1", "rail rail_tgt"}},
    {"Fuel", "2 + 3", {"rail rail_tgt", "afr afr_tgt", "stft", "ltft", "load"}},
    {"Heat", "2 + 3", {"coolant coolant_tgt", "oil", "gearbox", "intake outside", "oil_press"}},
    {"Timing", "6 tall", {"timing1", "timing2", "timing3", "timing4", "timing5", "timing6"}},
    {"Boost check", "1 + 4", {"boost boost_tgt max", "wgdc", "throttle pedal", "load load_tgt", "rpm"}},
};
#define READY ((int)(sizeof ready / sizeof ready[0]))

/* what is logged until something else is picked: what MHD and BimmerLink log too */
static const char recommended[] = "rpm boost boost_tgt pedal throttle gear timing1 timing2 timing3 timing4 timing5 timing6 afr rail rail_tgt "
    "load load_tgt wgdc stft ltft intake coolant oil oil_press gearbox";

static int layout_called(const char *name)
{
    int i = LAYOUTS - 1;
    while (i > 0 && !same(layouts[i].name, name)) --i;
    return i;
}

/* the value goes to this place, what was there takes its old one. The second value and the max stay with their first */
static void put_value(int at, int v)
{
    int i, with = -1, max = 0;
    if (v < 0 || shown[at] == v) return;
    for (i = 0; i < PLACES; ++i) if (shown[i] == v) {
        with = second[i]; max = with_max[i];
        shown[i] = shown[at]; second[i] = second[at]; with_max[i] = with_max[at];
    }
    shown[at] = v;
    second[at] = with;
    with_max[at] = max;
}

/* what comes after the value: a second one, max, both or nothing */
static void put_extras(int at, const char *words)
{
    second[at] = find_value(words);
    with_max[at] = same(second[at] < 0 ? words : next_word(words), "max");
}

static void put_words(int at, const char *keys)
{
    put_value(at, find_value(keys));
    put_extras(at, next_word(keys));
}

static void use_ready(int n)
{
    int i;
    layout = layout_called(ready[n].layout);
    for (i = 0; i < PLACES && ready[n].keys[i]; ++i) put_words(i, ready[n].keys[i]);
    memset(plain, 0, sizeof plain);
}

static void recommend(unsigned char *to)
{
    const char *s;
    int v;
    memset(to, 0, VALUES);
    for (s = recommended; *s; s = next_word(s)) if ((v = find_value(s)) >= 0) to[v] = 1;
}

static int is_recommended(void)
{
    unsigned char these[VALUES];
    int i;
    recommend(these);
    for (i = 0; i < VALUES && these[i] == logged[i]; ++i) ;
    return i == VALUES;
}

static void set_defaults(void)
{
    static const char *const rest[OWN_PLACES] = {0, 0, 0, 0, 0, "rpm", "oil", "timing1"}; /* the places the first set does not have */
    int i;
    for (i = 0; i < PLACES; ++i) { shown[i] = i; second[i] = -1; with_max[i] = 0; }
    warming = in_bar = in_f = 0;
    warm_up = WARM_FUEL;
    use_units();
    use_ready(0);
    for (i = 0; i < OWN_PLACES; ++i) if (rest[i]) put_words(i, rest[i]);
    recommend(logged);
}

/* the values are sorted by group */
static int group_start(int g) { int i = 0; while (i < VALUES && values[i].group < g) ++i; return i; }
static int group_size(int g) { return group_start(g + 1) - group_start(g); }
static int logged_from(int first, int n) { int i, on = 0; for (i = 0; i < n; ++i) on += logged[first + i]; return on; }
static int group_logged(int g) { return logged_from(group_start(g), group_size(g)); }
static int all_logged(void) { return logged_from(0, VALUES); }

/* the options, a row over the bottom of the tiles */
static void draw_option(int i)
{
    int w = (W - 2 * EDGE) / OPTION_COUNT, x = EDGE + i * w, y = OPTIONS_Y + EDGE, h = H - EDGE - y, on = i == focus;
    unsigned under = on ? FOCUS_FILL : OPTIONS_BACK;
    fill(under, x, y, w, h);
    if (on) frame(FOCUS, x, y, w, h, 4);
    text_mid(&head, x + w / 2, y + (h - head.cap) / 2, on ? INK : DIM, under, i == O_RECORD && recording ? "Stop" : option_names[i]);
}

static void draw_options(void)
{
    int i;
    fill(OPTIONS_BACK, 0, OPTIONS_Y, W, H - OPTIONS_Y);
    for (i = 0; i < OPTION_COUNT; ++i) draw_option(i);
}

/* the settings: what there is to choose from stands next to each other, a press takes the next one. The others open a list */
#define SETTINGS_Y 62
#define SETTING_H 60
#define SETTING_STEP 68
#define CHOICE_W 130
#define CHOICE_H 40
#define CHOICES_BACK 0x0d0e10u

static int choices_of(int i) { int n = 0; while (n < CHOICES && settings[i].choices[n]) ++n; return n; }

static void draw_setting(int i)
{
    int x = EDGE, y = SETTINGS_Y + i * SETTING_STEP, w = W - 2 * EDGE, right = x + w - 24, on = i == focus, n = choices_of(i), k;
    int middle = y + (SETTING_H - text.cap) / 2, up = y + (SETTING_H - CHOICE_H) / 2;
    unsigned under = on ? FOCUS_FILL : TILE;
    char s[20] = "";
    fill(under, x, y, w, SETTING_H);
    if (on) frame(FOCUS, x, y, w, SETTING_H, 4);
    text_at(&head, x + 24, y + (SETTING_H - head.cap) / 2, INK, under, settings[i].name, W);
    if (n) fill(CHOICES_BACK, right - n * CHOICE_W, up, n * CHOICE_W, CHOICE_H);
    for (k = 0; k < n; ++k) {
        int left = right - (n - k) * CHOICE_W, picked = settings[i].choice && k == *settings[i].choice;
        if (picked) fill(BLUE, left + 3, up + 3, CHOICE_W - 6, CHOICE_H - 6);
        text_mid(&text, left + CHOICE_W / 2, middle, picked ? INK : DIM, picked ? BLUE : CHOICES_BACK, settings[i].choices[k]);
    }
    if (n) return;
    if (i == S_LOGGED) add_number(s, all_logged(), 0);
    else add(s, i == S_VALUES ? "Change" : was_reset ? "Done" : "Reset");
    text_to(&text, right, middle, BLUE, under, s);
}

/* the layouts as small pictures, and ready made sets under them */
#define PIC_W 200
#define PIC_H 74
#define CELLS_Y 54
#define PER_ROW 5
#define READY_Y 362
#define INSIDE_Y 438 /* what is in the set the knob is on */

static void draw_picture(const struct layout *l, int left, int y, int on)
{
    int k;
    for (k = 0; k < l->n; ++k) {
        const struct place *p = &l->at[k];
        int x = left + p->x * PIC_W / W, right = left + (p->x + p->w) * PIC_W / W;
        int t = y + (p->y - 32) * PIC_H / 444, b = y + (p->y + p->h - 32) * PIC_H / 444;
        fill(on ? 0x5d6068u : 0x34373du, x, t, right - x, b - t);
        if (p->bar == ACROSS) fill(BLUE, x + 4, b - 8, (right - x - 8) * 3 / 5, 4);
        if (p->bar == UPRIGHT) fill(BLUE, x + 5, t + (b - t) * 2 / 5, 8, (b - t) * 3 / 5 - 5);
    }
}

static void draw_cell(int i)
{
    int picks_set = i >= LAYOUTS, on = i == focus, step = (W - EDGE) / (picks_set ? READY : PER_ROW), w = step - EDGE;
    int x = EDGE + (picks_set ? i - LAYOUTS : i % PER_ROW) * step, y = picks_set ? READY_Y : CELLS_Y + i / PER_ROW * 132, h = picks_set ? 54 : 124, middle = x + w / 2;
    unsigned under = on ? FOCUS_FILL : picks_set ? TILE : BACK;
    fill(under, x, y, w, h);
    if (on) frame(FOCUS, x, y, w, h, 4);
    if (picks_set) { text_mid(&text, middle, y + 16, INK, under, ready[i - LAYOUTS].name); return; }
    draw_picture(&layouts[i], x + (w - PIC_W) / 2, y + 10, on);
    text_mid(&text, middle, y + 92, on || i == layout ? INK : DIM, under, layouts[i].name);
    if (i == layout) fill(BLUE, middle - width(&text, layouts[i].name) / 2 - 20, y + 98, 10, 10); /* in use */
}

static void draw_inside(void)
{
    const char *const *k = ready[focus >= LAYOUTS ? focus - LAYOUTS : 0].keys;
    char s[PLACES * 50], *e = s;
    int i;
    fill(BACK, 0, INSIDE_Y - text.above, W, H - INSIDE_Y + text.above);
    if (focus < LAYOUTS) return;
    for (*s = 0, i = 0; i < PLACES && k[i]; ++i) {
        int w = find_value(next_word(k[i]));
        e = add(add(e, i ? ", " : ""), values[find_value(k[i])].name);
        if (w >= 0) e = add(add(e, " with "), second_name(&values[find_value(k[i])], &values[w], &text, W));
    }
    text_at(&text, EDGE + 12, INSIDE_Y, DIM, BACK, s, W - EDGE);
}

static void draw_title(const char *s, const char *right)
{
    fill(BACK, 0, 0, W, 54);
    text_at(&head, EDGE + 12, 12, INK, BACK, s, W);
    if (right) text_to(&text, W - EDGE - 12, 19, DIM, BACK, right);
}

/* two lists side by side: groups, and what is in the group */
#define LIST_Y 62
#define ROW 37
#define ROWS 11
#define LEFT_W 420
#define RIGHT_X (EDGE + LEFT_W + EDGE)
#define RIGHT_W (W - RIGHT_X - EDGE)

static int picks_log(void) { return screen == LOG_GROUP || screen == LOG_VALUE; }
static int on_the_right(void) { return screen == VALUE || screen == LOG_VALUE; }
enum { SHOW_AS, SHOW_MAX, SECOND, PLACE_ROWS };
static int lead(void) { return picks_log() ? 2 : adding ? 1 : PLACE_ROWS; } /* rows on the left before the groups */
static int here_group(void) { return group - lead(); } /* under 0 = one of those rows */
static int right_rows(void) { return here_group() < 0 ? 0 : group_size(here_group()) + picks_log(); }

static void draw_tick(int x, int y, int n, int all) /* empty, some or all */
{
    frame(n ? BLUE : OFF, x, y, 24, 24, 3);
    if (n == all) fill(BLUE, x + 6, y + 6, 12, 12);
    else if (n) fill(BLUE, x + 6, y + 10, 12, 4);
}

static void draw_row(int x, int y, int w, unsigned under, int on) /* the ground of a row */
{
    fill(under, x, y, w, ROW - 4);
    fill(BACK, x, y + ROW - 4, w, 4);
    if (on) frame(FOCUS, x, y, w, ROW - 4, 3);
}

static void draw_scrollbar(int n)
{
    int h = ROWS * ROW - 4;
    fill(n > ROWS ? TRACK : BACK, W - 6, LIST_Y, 4, h);
    if (n > ROWS) fill(DIM, W - 6, LIST_Y + top * h / n, 4, ROWS * h / n);
}

#define IN_ROW 6 /* from the top of a row to its letters */
#define IN_TICK 5

static void draw_left(int row)
{
    int y = LIST_Y + row * ROW, on = row == group, has_knob = on && !on_the_right(), g = row - lead(), n, all, can, right = EDGE + LEFT_W - 16;
    unsigned under = has_knob ? FOCUS_FILL : on ? 0x2a2c31u : TILE;
    char s[30];
    draw_row(EDGE, y, LEFT_W, under, has_knob);
    if (picks_log()) {
        n = g >= 0 ? group_logged(g) : row ? all_logged() : is_recommended();
        all = g >= 0 ? group_size(g) : row ? VALUES : 1;
        draw_tick(EDGE + 14, y + IN_TICK, n, all);
        text_at(&text, EDGE + 54, y + IN_ROW, INK, under, g >= 0 ? groups[g] : row ? "Everything" : "Recommended", W);
        if (g < 0 && !row) return;
        add_number(add(add_number(s, n, 0), " of "), all, 0);
        text_to(&text, right, y + IN_ROW, DIM, under, s);
        return;
    }
    text_at(&text, EDGE + 18, y + IN_ROW, INK, under, g >= 0 ? groups[g] : adding ? "None" : row == SECOND ? "Second value" : row ? "Highest value" : "Show as", W);
    if (g >= 0 || adding) return;
    can = place_of(place)->bar != NO_BAR;
    if (row == SECOND) text_to(&text, right, y + IN_ROW, BLUE, under, second[place] < 0 ? "None" : second_name(&values[shown[place]], &values[second[place]], &text, 230));
    else if (row) text_to(&text, right, y + IN_ROW, BLUE, under, with_max[place] ? "Shown" : "Hidden");
    else text_to(&text, right, y + IN_ROW, can ? BLUE : OFF, under, can && !plain[place] ? "Bar and number" : "Number");
}

static void draw_right(int row)
{
    int y = LIST_Y + (row - top) * ROW, has_knob = on_the_right() && row == focus, g = here_group(), v = group_start(g) + row - picks_log(), first;
    unsigned under = has_knob ? FOCUS_FILL : TILE;
    if (row < top || row >= top + ROWS) return;
    if (row >= right_rows()) { fill(BACK, RIGHT_X, y, RIGHT_W, ROW); return; }
    draw_row(RIGHT_X, y, RIGHT_W, under, has_knob);
    if (picks_log()) {
        if (!row) draw_tick(RIGHT_X + 14, y + IN_TICK, group_logged(g), group_size(g));
        else draw_tick(RIGHT_X + 14, y + IN_TICK, logged[v], 1);
        if (!row) { text_at(&text, RIGHT_X + 54, y + IN_ROW, INK, under, "The whole group", W); return; }
    } else if (v == (adding ? second[place] : shown[place])) fill(BLUE, RIGHT_X + 20, y + IN_TICK + 6, 12, 12); /* the one that is picked */
    first = adding && !picks_log() && v == shown[place]; /* it can not be its own second one */
    text_at(&text, RIGHT_X + 54, y + IN_ROW, first ? OFF : INK, under, values[v].name, W);
    text_at(&text, RIGHT_X + 420, y + IN_ROW, first ? OFF : DIM, under, unit_of(&values[v]), W);
    if (readings[v].state == NOT_IN_CAR) text_to(&text, RIGHT_X + RIGHT_W - 16, y + IN_ROW, OFF, under, "Not in this car");
}

/* next to Recommended and Everything: what that log has in it */
static void draw_names(void)
{
    const char *s = recommended;
    char line[40];
    int n = 0, i;
    for (i = 0; i < ROWS; ++i) draw_right(i);
    for (*line = 0; *s; s = next_word(s)) ++n;
    if (group) { text_at(&text, RIGHT_X + 18, LIST_Y + IN_ROW, INK, BACK, "Time and every value there is", W); return; }
    add(add_number(add(line, "Time and these "), n, 0), " values:");
    text_at(&text, RIGHT_X + 18, LIST_Y + IN_ROW, INK, BACK, line, W);
    for (s = recommended, i = 0; i < n; ++i, s = next_word(s))
        text_at(&text, RIGHT_X + 18 + i / (ROWS - 2) * (RIGHT_W / 3), LIST_Y + IN_ROW + (i % (ROWS - 2) + 1) * ROW + 8, DIM, BACK, values[find_value(s)].name, W);
}

static void draw_right_all(void)
{
    int i;
    if (picks_log() && here_group() < 0) draw_names();
    else for (i = top; i < top + ROWS; ++i) draw_right(i);
    draw_scrollbar(right_rows());
}

static void draw_lists(void)
{
    char s[60];
    int i;
    fill(BACK, 0, 0, W, H);
    if (adding) add(add(s, "Second value with "), values[shown[place]].name);
    else add(add(add_number(add(s, "Place "), place + 1, 0), ": "), values[shown[place]].name);
    draw_title(picks_log() ? "What is logged" : s, 0);
    for (i = 0; i < lead() + GROUPS; ++i) draw_left(i);
    draw_right_all();
}

static void focus_tile(int i, unsigned c)
{
    const struct place *p = place_of(i);
    frame(c, p->x - 5, p->y - 5, p->w + 10, p->h + 10, 5);
}

static void draw_top(void)
{
    if (screen == PLACE) draw_status("Pick a place", 0);
    else if (screen == GAUGES && !knob_is_ours) draw_status("Loading", 0);
    else draw_status(warming && same(status, "Live") ? "Warming up" : status, screen == GAUGES ? "Press for options" : 0);
}

static int shows_tiles(void) { return screen <= OPTIONS || screen == PLACE; }
static int top_is_red(void) { return recording && screen <= OPTIONS; } /* the frame around a place touches that line */

static void draw_tiles(void)
{
    int i;
    if (screen == OPTIONS) clip_bottom = OPTIONS_Y;
    for (i = 0; i < layouts[layout].n; ++i) draw_tile(i);
    clip_bottom = H;
}

static void update_tiles(void)
{
    int i;
    if (screen == OPTIONS) clip_bottom = OPTIONS_Y;
    for (i = 0; i < layouts[layout].n; ++i) update_tile(i);
    clip_bottom = H;
}

static void draw_all(void) /* all but the logs and their graphs, graphs.h has them */
{
    int i;
    if (screen == LAYOUT) {
        fill(BACK, 0, 0, W, H);
        draw_title("Layout", 0);
        text_at(&text, EDGE + 12, READY_Y - 32, DIM, BACK, "Ready made", W);
        for (i = 0; i < LAYOUTS + READY; ++i) draw_cell(i);
        draw_inside();
    } else if (screen == SETTINGS) {
        fill(BACK, 0, 0, W, H);
        draw_title("Settings", 0);
        for (i = 0; i < SETTING_COUNT; ++i) draw_setting(i);
    } else if (shows_tiles()) {
        fill(BACK, 0, 0, W, H);
        draw_top();
        draw_tiles();
        if (screen == OPTIONS) draw_options();
        if (screen == PLACE) focus_tile(place, FOCUS);
    } else if (screen < LOGS) draw_lists();
}

/* the knob */

static int moved(int at, int by, int n) { at += by; return at < 0 ? 0 : at >= n ? n - 1 : at; } /* stops at the ends */

static void go(int to, int at) { screen = to; focus = at; draw_all(); }

static void see_focus(void) { if (focus < top) top = focus; if (focus >= top + ROWS) top = focus - ROWS + 1; }

static void turn(int by)
{
    int was = focus, was_top = top;
    if (screen == OPTIONS) { focus = moved(focus, by, OPTION_COUNT); draw_option(was); draw_option(focus); }
    else if (screen == SETTINGS) { focus = moved(focus, by, SETTING_COUNT); was_reset = 0; draw_setting(was); draw_setting(focus); }
    else if (screen == LAYOUT) { focus = moved(focus, by, LAYOUTS + READY); draw_cell(was); draw_cell(focus); draw_inside(); }
    else if (screen == PLACE) {
        was = place;
        place = moved(place, by, layouts[layout].n);
        focus_tile(was, BACK); draw_top(); focus_tile(place, FOCUS);
    } else if (screen == GROUP || screen == LOG_GROUP) {
        was = group;
        group = moved(group, by, lead() + GROUPS);
        top = 0;
        if (group != was) { draw_left(was); draw_left(group); draw_right_all(); }
    } else if (on_the_right()) {
        focus = moved(focus, by, right_rows());
        see_focus();
        if (top != was_top) draw_right_all(); else { draw_right(was); draw_right(focus); }
    }
}

#define SHORTEST 3 /* s, the reader throws away anything less */

static void log_all(int first, int n) { memset(logged + first, logged_from(first, n) < n, n); }

static void start_recording(void)
{
    if (!recording && !all_logged()) { group = top = 0; go(LOG_GROUP, 0); return; } /* pick something first */
    said[0] = 0;
    if (recording && rec_seconds >= SHORTEST) add_clock(add(said, "Log saved, "), rec_seconds);
    else if (recording) add(said, rec_since ? "Too short, not saved" : "No data, not saved");
    said_at = ms();
    recording = !recording;
    rec_seconds = 0;
    rec_since = 0;
    rec_asked = ms();
    trouble = 0;
    go(GAUGES, 0);
}

static void pick_option(void)
{
    if (focus == O_RECORD) start_recording();
    else if (focus == O_LOGS) open_logs = 1;
    else if (focus == O_LAYOUT) { leave_warming(); go(LAYOUT, layout); }
    else { was_reset = 0; go(SETTINGS, 0); }
}

static void pick_setting(void)
{
    int i, *choice = settings[focus].choice;
    if (focus == S_VALUES) { leave_warming(); place = 0; go(PLACE, 0); return; }
    if (focus == S_LOGGED) { group = top = 0; go(LOG_GROUP, 0); return; }
    if (focus == S_RESET) {
        reset_most = was_reset = 1;
        for (i = 0; i < VALUES; ++i) readings[i].most = readings[i].now;
    } else if (choice) {
        *choice = *choice + 1 < choices_of(focus) ? *choice + 1 : 0;
        changed = 1;
        if (focus == S_WARM) warm_decided = 0;
        else {
            use_units();
            for (i = 0; i < VALUES; ++i) if (readings[i].state == HERE) readings[i].state = NOT_YET; /* the next page has them in the new unit */
        }
        renew_warming();
    }
    draw_setting(focus);
}

/* where the lists open: on the value of now, for a new second one on what comes after the first, mostly its target */
static int likely(void)
{
    int v = shown[place];
    if (!adding) return v;
    if (second[place] >= 0) return second[place];
    return v + 1 < VALUES && values[v + 1].group == values[v].group ? v + 1 : v;
}

static void press(void)
{
    int g = here_group(), v;
    if (screen == GAUGES) { screen = OPTIONS; focus = O_RECORD; draw_top(); draw_options(); }
    else if (screen == OPTIONS) pick_option();
    else if (screen == SETTINGS) pick_setting();
    else if (screen == LAYOUT) {
        if (focus < LAYOUTS) layout = focus; else use_ready(focus - LAYOUTS);
        changed = 1;
        go(GAUGES, 0);
    } else if (screen == PLACE) { adding = 0; group = lead() + values[shown[place]].group; top = 0; go(GROUP, 0); }
    else if (screen == GROUP && g < 0 && adding) { second[place] = -1; changed = 1; go(PLACE, 0); }
    else if (screen == GROUP && g < 0 && group == SECOND) { adding = 1; group = lead() + values[likely()].group; top = 0; go(GROUP, 0); }
    else if (screen == GROUP && g < 0) {
        if (group == SHOW_MAX) with_max[place] = !with_max[place];
        else if (place_of(place)->bar == NO_BAR) return;
        else plain[place] = !plain[place];
        changed = 1;
        draw_left(group);
    } else if (screen == GROUP) {
        screen = VALUE;
        focus = values[likely()].group == g ? likely() - group_start(g) : 0;
        see_focus();
        draw_left(group);
        draw_right_all();
    } else if (screen == VALUE) {
        v = group_start(g) + focus;
        if (adding && v == shown[place]) return;
        if (adding) second[place] = v; else put_value(place, v);
        changed = 1;
        go(PLACE, 0);
    } else if (screen == LOG_GROUP && g < 0) {
        if (group) log_all(0, VALUES); else recommend(logged);
        changed = 1;
        draw_lists();
    } else if (screen == LOG_GROUP) { screen = LOG_VALUE; focus = top = 0; draw_left(group); draw_right_all(); }
    else if (screen == LOG_VALUE) {
        if (focus) logged[group_start(g) + focus - 1] ^= 1; else log_all(group_start(g), group_size(g));
        changed = 1;
        draw_left(0); draw_left(1); draw_left(group);
        if (focus) { draw_right(0); draw_right(focus); } else draw_right_all();
    }
}

/* 1 = the monitor closes */
static int back(void)
{
    if (screen == GAUGES) return 1;
    if (screen == GROUP && adding) { adding = 0; group = SECOND; top = 0; go(GROUP, 0); }
    else if (screen == GROUP) go(PLACE, 0);
    else if (on_the_right()) { screen = screen == VALUE ? GROUP : LOG_GROUP; top = 0; draw_left(group); draw_right_all(); }
    else if (screen == PLACE) go(SETTINGS, S_VALUES);
    else if (screen == LOG_GROUP) go(SETTINGS, S_LOGGED);
    else go(GAUGES, 0);
    return 0;
}

/* the settings file: a word and its values on each line. Lines and values nobody knows are skipped */
#define SETTINGS_BYTES 4096
#define FIRST_LINE "monitor 3\n"
#define OLD_LINE "monitor 2\n" /* 0.9.1, every place had its highest value */

static int write_settings(char *to)
{
    char *e;
    int i;
    if (warming) { swap_decks(); i = write_settings(to); swap_decks(); return i; }
    e = add(add(add(to, FIRST_LINE "layout "), layouts[layout].name), "\n");
    if (in_bar) e = add(e, "pressure bar\n");
    if (in_f) e = add(e, "temperature F\n");
    if (warm_up != WARM_FUEL) e = add(e, warm_up ? "warm up misfires\n" : "no warm up\n");
    for (i = 0; i < OWN_PLACES; ++i) {
        e = add(add(add(e, "show "), values[shown[i]].key), plain[i] ? " number" : " bar");
        if (second[i] >= 0) e = add(add(e, " "), values[second[i]].key);
        if (with_max[i]) e = add(e, " max");
        e = add(e, "\n");
    }
    if (is_recommended()) e = add(e, "log recommended\n");
    else if (all_logged() == VALUES) e = add(e, "log all\n");
    else for (i = 0; i < VALUES; ++i) if (logged[i]) e = add(add(add(e, "log "), values[i].key), "\n");
    return (int)(e - to);
}

static void read_settings(const char *s)
{
    char line[80];
    const char *how;
    int n, i, places = 0, old = starts(s, OLD_LINE);
    set_defaults();
    if (!old && !starts(s, FIRST_LINE)) return;
    memset(logged, 0, sizeof logged);
    while (*s) {
        for (n = 0; *s && *s != '\n'; ++s) if (n < (int)sizeof line - 1) line[n++] = *s;
        line[n] = 0;
        if (*s) ++s;
        if (starts(line, "layout ")) layout = layout_called(line + 7);
        else if (same(line, "pressure bar")) in_bar = 1;
        else if (same(line, "temperature F")) in_f = 1;
        else if (same(line, "no warm up")) warm_up = WARM_OFF;
        else if (same(line, "warm up misfires")) warm_up = WARM_MISFIRES;
        else if (same(line, "log all")) memset(logged, 1, sizeof logged);
        else if (same(line, "log recommended")) recommend(logged);
        else if (starts(line, "log ")) { if ((i = find_value(line + 4)) >= 0) logged[i] = 1; }
        else if (starts(line, "show ") && places < OWN_PLACES) {
            how = next_word(line + 5);
            put_value(places, find_value(line + 5)); /* a value that is gone keeps the place, with what it had by default */
            put_extras(places, next_word(how));
            if (old) with_max[places] = same(values[shown[places]].key, "boost");
            plain[places++] = starts(how, "number");
        }
    }
    use_units();
}
