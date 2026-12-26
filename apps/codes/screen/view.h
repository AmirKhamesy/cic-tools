/* what is on the screen. START: check all or choose. CAR: a row for each module, first with how far it is, then with what was found. */
/* A press opens the faults of a MODULE, another one the DETAILS of a fault. ASK comes before anything is cleared */
#define EDGE 10
#define RED 0xd63a3au
#define GREEN 0x62c17cu
#define GREY 0x5d6169u
#define LINE 32 /* from line to line */
#define HEAD_LINE 40

enum { START, CHOOSE, CAR, ASK, MODULE, DETAILS, SCREENS };
enum { ALL_MODULES, SOME_MODULES };
enum { CHECK_THEM, EVERY_ONE, FIRST_BOX };
enum { SAVE, CLEAR_ALL, NEW_CHECK, FIRST_ROW };
enum { CANCEL, SAVE_FIRST, CLEAR_NOW };
#define CLEAR_THIS -1 /* the button of a module, above its faults */

static int screen, at[SCREENS]; /* what the knob is on, for each screen. -1 on CAR = nothing yet */
static int top[SCREENS]; /* the first row that shows */
static int open_tile, list_top, scroll; /* the last two in dots */
static int ask_for, asked_from; /* a module or -1 for all, and the screen to go back to */
static int touched; /* the owner has turned or pressed */
static int order[MOST_TILES], nrows; /* the module of each row, those with errors come first once all are read */
static int drawn_rows, drawn_checking, drawn_save, drawn_steps, drawn_wait; /* what was there when all of it was painted */

static int has_result(void) { return ntiles && mode_now != FIND; }

/* a text in lines between words, y is the top of its first capital. Returns the height it takes */
static int lines(const struct font *f, int x, int y, int w, int step, unsigned c, unsigned under, const char *s, int paint)
{
    int from = y;
    while (*s) {
        const char *end = s, *cut = 0;
        int wide = 0;
        for (; *end; ++end) {
            wide += glyph_of(f, (unsigned char)*end)->wide;
            if (wide > w && *end != ' ') break;
            if (*end == ' ') cut = end;
        }
        if (!*end) cut = end;
        if (!cut || cut == s) cut = end > s ? end : s + 1;
        if (paint) {
            int at = x;
            const char *k;
            for (k = s; k < cut; ++k) at += letter(f, at, y, c, under, 0, (unsigned char)*k);
        }
        y += step;
        for (s = cut; *s == ' '; ++s) ;
    }
    return y - from;
}

static void chip(int right, int y, char state) /* the state of a fault */
{
    unsigned c = state == 'A' ? RED : GREY;
    fill(c, right - 164, y, 164, 38);
    text_mid(&text, right - 82, y + 8, INK, c, state_name(state));
}

/* marks, all drawn from rectangles around their middle */
#define SPIN 125 /* ms for each step of the loading mark */

static void check_mark(int x, int y, unsigned c, unsigned under)
{
    int i;
    for (i = -11; i <= 13; ++i) {
        int middle = y + (i < -3 ? i + 11 : 5 - i);
        fill(mix(under, c, 1, 2), x + i, middle - 3, 1, 7);
        fill(c, x + i, middle - 2, 1, 5);
    }
}

static void error_mark(int x, int y, unsigned c, unsigned under)
{
    int i, w;
    for (i = -15; i <= 15; ++i) {
        for (w = 15; w * w + i * i > 15 * 15 + 8; --w) ;
        fill(mix(under, c, 1, 2), x - w - 1, y + i, 2 * w + 3, 1);
        fill(c, x - w, y + i, 2 * w + 1, 1);
    }
    fill(INK, x - 2, y - 9, 4, 11);
    fill(INK, x - 2, y + 5, 4, 4);
}

static void loading_mark(int x, int y, unsigned under)
{
    static const signed char spots[8][2] = {{0, -13}, {9, -9}, {13, 0}, {9, 9}, {0, 13}, {-9, 9}, {-13, 0}, {-9, -9}};
    int i, now = (int)(ms() / SPIN % 8);
    for (i = 0; i < 8; ++i) fill(mix(under, BLUE, 8 - (now - i + 8) % 8, 8), x + spots[i][0] - 3, y + spots[i][1] - 3, 6, 6);
}

static void check_box(int x, int y, int ticked)
{
    if (!ticked) { frame(DIM, x - 16, y - 16, 32, 32, 3); return; }
    fill(BLUE, x - 16, y - 16, 32, 32);
    check_mark(x - 1, y, INK, BLUE);
}

static void button(int x, int y, int w, int h, const char *s, int on, int live)
{
    unsigned under = on ? FOCUS_FILL : TILE;
    fill(under, x, y, w, h);
    if (on) frame(live ? FOCUS : OFF, x, y, w, h, 4);
    text_mid(&text, x + w / 2, y + (h - text.cap) / 2, live ? INK : OFF, under, s);
}

/* over what was there, without a flicker */
static void text_over(const struct font *f, int x, int y, unsigned c, const char *s, int right)
{
    for (; *s && x < right; ++s) x += letter(f, x, y, c, BACK, 1, (unsigned char)*s);
    if (x < right) fill(BACK, x, y - f->above, right - x, f->h);
}

#define CREEP 600 /* ms, the bar goes on a little while one module takes its time */
#define SLIDE 1600 /* ms from left to right while there is nothing to count */

static void draw_bar(int x, int y, int w, int h)
{
    int a = 0, b;
    long t = ms();
    if (now_of) {
        long in = t - module_since;
        b = (int)((now_at * 1000L + 900 * in / (in + CREEP)) * w / (now_of * 1000L));
    } else {
        a = (int)(t % SLIDE) * w / SLIDE;
        b = a + w / 6 > w ? w : a + w / 6;
    }
    fill(TRACK, x, y, a, h);
    fill(BLUE, x + a, y, b - a, h);
    fill(TRACK, x + b, y, w - b, h);
}

static void draw_scrollbar(int y, int h, int at, int shown, int all)
{
    if (all <= shown) return;
    fill(TRACK, W - 5, y, 4, h);
    fill(DIM, W - 5, y + h * at / all, 4, h * shown / all);
}

/* saving, the same button on two screens */
enum { NO_USB, CAN_SAVE, IS_SAVING, IS_SAVED };
static int save_state(void) { return saving ? IS_SAVING : saved ? IS_SAVED : usb ? CAN_SAVE : NO_USB; }

static const char *save_word(void)
{
    static const char *const words[] = {"USB not plugged in", "Save to USB", "Saving to USB", "Saved to USB"};
    return words[save_state()];
}

/* the top: a title, a line below it, then the bar or the buttons */
#define HEAD_H 108
#define TITLE_Y 18
#define LINE_Y 64
#define BAR_Y 94
#define BUTTON_H 64
#define BUTTON_Y 18
#define CLEAR_W 190
#define SAVE_W 260
#define NEW_W 180
#define SAVE_X (CLEAR_X - 8 - SAVE_W)
#define CLEAR_X (NEW_X - 8 - CLEAR_W)
#define NEW_X (W - EDGE - NEW_W)

static void title(const char *s, int right) /* smaller when it is long */
{
    int big = EDGE + 6 + width(&head, s) <= right;
    if (!big) fill(BACK, 0, 0, right, LINE_Y - text.above);
    text_over(big ? &head : &text, EDGE + 6, big ? TITLE_Y : TITLE_Y + 4, INK, s, right);
}

static int any_to_clear(void) { int i, n = 0; for (i = 0; i < ntiles; ++i) n += can_clear(&tiles[i]); return n; }

static void draw_car_button(int i)
{
    int on = at[CAR] == i;
    if (i == SAVE) button(SAVE_X, BUTTON_Y, SAVE_W, BUTTON_H, save_word(), on, save_state() == CAN_SAVE);
    if (i == CLEAR_ALL) button(CLEAR_X, BUTTON_Y, CLEAR_W, BUTTON_H, "Clear codes", on, any_to_clear() > 0);
    if (i == NEW_CHECK) button(NEW_X, BUTTON_Y, NEW_W, BUTTON_H, "New check", on, 1);
}

static char *add_module(char *to, const struct tile *t) { return add(add(add(to, shorter(t)), " "), name_of(t)); }

static void draw_progress(void)
{
    char s[120], count[40];
    int right = W - EDGE - 6;
    *count = 0;
    if (now_of) add_number(add(add_number(count, now_at < now_of ? now_at + 1 : now_of, 0), " of "), now_of, 0);
    right -= width(&head, count);
    if (now_tile >= 0) add_module(add(s, mode_now == CLEAR && !tiles[now_tile].outcome ? "Clearing " : "Checking "), &tiles[now_tile]);
    else add(s, !ntiles ? "Connecting to the car" : *stage ? stage : status);
    title(s, right);
    text_over(&head, right, TITLE_Y, DIM, count, W);
    *s = 0;
    if (mode_now == CLEAR) add(s, "Keep the ignition on");
    else if (ntiles) {
        char *e = add(add_count(s, ntiles, "module", "modules"), mode_now == READ_SOME ? " to check" : " found");
        if (count_faults()) add(add_count(add(e, ", "), count_faults(), "error", "errors"), " so far");
    }
    text_over(&text, EDGE + 6, LINE_Y, DIM, s, W);
}

static const char *why_not(void)
{
    switch (refusal) {
    case 'E': return "Turn the engine off, leave the ignition on";
    case 'M': return "The car has to stand still";
    case 'V': return "The battery is too weak, charge it first";
    case 'B': return "The codes could not be saved on the iDrive first";
    default: return *status ? status : "Could not make sure the engine is off";
    }
}

static const char *found_line(void) /* what is worth a word besides the result */
{
    static char s[80];
    char *e = s;
    int counts = starts(status, "No faults") || (status[0] >= '0' && status[0] <= '9');
    *s = 0;
    if (*status && (mode_now == CLEAR || !counts) && !same(status, result())) return status;
    if (*when_text()) e = add(e, when_text());
    if (count_state(SILENT)) add(add_number(add(e, *s ? ", " : ""), count_state(SILENT), 0), " without an answer");
    return s;
}

static void draw_found(void)
{
    title(refusal ? "Nothing was cleared" : result(), SAVE_X - EDGE);
    text_over(&text, EDGE + 6, LINE_Y, *trouble || refusal ? WARN : DIM, *trouble ? trouble : refusal ? why_not() : found_line(), SAVE_X - EDGE);
}

/* rows, for the modules and for the list to choose from */
#define ROWS 6
#define ROW_STEP 62
#define ROW_H 56
#define ROW_W (W - 2 * EDGE - 4)
#define ROW_Y(i) (HEAD_H + ((i) - top[screen]) * ROW_STEP)
#define MARK_X (EDGE + 40)
#define NAME_X (EDGE + 84)
#define FULL_X (EDGE + 246)
#define ROW_RIGHT (EDGE + ROW_W - 22)

static int row_shows(int i) { return i >= top[screen] && i < top[screen] + ROWS; }

static unsigned draw_line(int i, int on, const struct tile *t, int quiet) /* returns the colour under it */
{
    unsigned under = on ? FOCUS_FILL : TILE;
    int y = ROW_Y(i), text_y = y + (ROW_H - head.cap) / 2;
    fill(under, EDGE, y, ROW_W, ROW_H);
    if (on) frame(FOCUS, EDGE, y, ROW_W, ROW_H, 4);
    if (!t) text_at(&head, NAME_X, text_y, INK, under, "All modules", W);
    else {
        text_at(&head, NAME_X, text_y, quiet ? DIM : INK, under, shorter(t), FULL_X);
        text_at(&head, FULL_X, text_y, quiet ? OFF : DIM, under, name_of(t), W);
    }
    return under;
}

static const char *found_word(const struct tile *t, unsigned *c) /* right in the row of a module */
{
    static char s[60];
    char *e = s;
    *s = 0;
    *c = OFF;
    if (t->state == WAITING) return s;
    if (t->state != ANSWERED) return t->state == SILENT ? "No answer" : "Cannot be read";
    *c = t->faults ? WARN : t->messages ? DIM : GREEN;
    if (t->faults) e = add_count(e, t->faults, "error", "errors");
    else if (t->messages) e = add_count(e, t->messages, "message", "messages");
    if (!t->asked || !t->outcome) return has_codes(t) ? s : "No errors";
    switch (t->outcome) {
    case CLEARED: if (!has_codes(t)) return "Cleared"; add(e, " still there"); break;
    case NOT_KNOWN: *c = DIM; return "Cleared, not checked again";
    case NOT_THERE: add(e, ", no answer"); break;
    case NOT_ALLOWED: add(e, ", refused"); break;
    case KEPT: add(e, ", kept"); break;
    default: add(e, ", not cleared");
    }
    return s;
}

static void draw_mark(int i) /* of the row */
{
    const struct tile *t = &tiles[order[i]];
    int y = ROW_Y(i) + ROW_H / 2;
    unsigned under = at[CAR] == FIRST_ROW + i ? FOCUS_FILL : TILE;
    if (checking && order[i] == now_tile) loading_mark(MARK_X, y, under);
    else if (t->state == WAITING) fill(OFF, MARK_X - 3, y - 3, 6, 6);
    else if (t->state != ANSWERED || t->outcome == NOT_KNOWN) fill(OFF, MARK_X - 9, y - 2, 18, 4);
    else if (t->faults) error_mark(MARK_X, y, t->active ? RED : GREY, under);
    else check_mark(MARK_X, y, GREEN, under);
}

static void draw_row(int i)
{
    struct tile *t = &tiles[order[i]];
    int now = checking && order[i] == now_tile;
    unsigned c, under;
    const char *s = found_word(t, &c);
    t->dirty = 0;
    if (!row_shows(i)) return;
    under = draw_line(i, at[CAR] == FIRST_ROW + i, t, !now && t->state != ANSWERED);
    draw_mark(i);
    if (now) { c = BLUE; s = *stage ? stage : "Checking"; }
    text_to(&head, ROW_RIGHT, ROW_Y(i) + (ROW_H - head.cap) / 2, c, under, s);
}

static void draw_rows(void)
{
    int i;
    fill(BACK, 0, HEAD_H, W, H - HEAD_H);
    for (i = 0; i < nrows; ++i) draw_row(i);
    draw_scrollbar(HEAD_H, ROWS * ROW_STEP - 6, top[CAR], ROWS, nrows);
}

static int show(int i) /* 1 = the rows have moved */
{
    int was = top[screen];
    if (i < 0) return 0;
    if (i < was) top[screen] = i;
    if (i >= was + ROWS) top[screen] = i - ROWS + 1;
    return top[screen] != was;
}

static int row_of(int tile) { int i; for (i = 0; i < nrows; ++i) if (order[i] == tile) return i; return -1; }

static void draw_moving(void) /* what moves while something is going on */
{
    int i = row_of(now_tile);
    if (!checking) return;
    draw_bar(EDGE, BAR_Y, W - 2 * EDGE, 8);
    if (screen == CAR && i >= 0 && row_shows(i)) draw_mark(i);
}

/* before the first module: what has been done to get to the car, and what is being done */
static int shows_steps(void) { return checking && (screen == CHOOSE || (screen == CAR && !ntiles)); }

static void draw_step(int i)
{
    int n = nsteps > ROWS ? nsteps - ROWS : 0, y = HEAD_H + 12 + (i - n) * ROW_STEP + ROW_H / 2;
    if (i < n) return;
    fill(BACK, 0, y - ROW_H / 2, W, ROW_H);
    if (i < nsteps - 1) check_mark(MARK_X, y, GREEN, BACK); else loading_mark(MARK_X, y, BACK);
    text_at(&head, NAME_X, y - head.cap / 2, i < nsteps - 1 ? DIM : INK, BACK, steps[i], W);
}

static void draw_steps(void)
{
    int i;
    drawn_steps = nsteps;
    fill(BACK, 0, 0, W, H);
    draw_progress();
    draw_moving();
    for (i = 0; i < nsteps; ++i) draw_step(i);
}

static void update_steps(int fresh)
{
    if (fresh && (nsteps < drawn_steps || nsteps > ROWS)) { draw_steps(); return; }
    if (fresh) draw_progress();
    draw_moving();
    for (; drawn_steps < nsteps; ++drawn_steps) if (drawn_steps) draw_step(drawn_steps - 1);
    if (nsteps) draw_step(nsteps - 1);
}

static void draw_car(void)
{
    int i;
    if (shows_steps()) { draw_steps(); return; }
    fill(BACK, 0, 0, W, HEAD_H);
    if (checking) { draw_progress(); draw_moving(); }
    else { draw_found(); for (i = SAVE; i <= NEW_CHECK; ++i) draw_car_button(i); }
    draw_rows();
}

/* the first page */
#define START_W 560
#define START_H 96
#define START_X ((W - START_W) / 2)

static void draw_start_button(int i)
{
    int y = 190 + i * (START_H + 16), on = at[START] == i;
    unsigned under = on ? FOCUS_FILL : TILE;
    fill(under, START_X, y, START_W, START_H);
    if (on) frame(FOCUS, START_X, y, START_W, START_H, 4);
    text_mid(&head, W / 2, y + (START_H - head.cap) / 2, INK, under, i == ALL_MODULES ? "Check all modules" : "Choose modules");
}

static void draw_start(void)
{
    fill(BACK, 0, 0, W, H);
    text_mid(&head, W / 2, 70, INK, BACK, "Fault codes");
    if (!has_result()) text_mid(&text, W / 2, 124, WARN, BACK, status); /* why the last check found nothing */
    draw_start_button(ALL_MODULES);
    draw_start_button(SOME_MODULES);
}

/* while the iDrive has no time for us, mostly in its first minute */
#define WAIT_SHOWS 700 /* ms, a shorter wait is not worth a page */
static int is_waiting(void) { return without && !checking && ms() - without > WAIT_SHOWS; }

static void draw_wait_mark(void) { loading_mark(W / 2, 170, BACK); }

static void draw_wait(void)
{
    fill(BACK, 0, 0, W, H);
    draw_wait_mark();
    text_mid(&head, W / 2, 230, INK, BACK, "One moment");
    text_mid(&text, W / 2, 286, DIM, BACK, "The iDrive is still busy");
}

/* the list to choose from */
#define CHECK_W 280

static int count_chosen(void) { int i, n = 0; for (i = 0; i < ncar; ++i) n += chosen[i]; return n; }

static void draw_choose_head(void)
{
    char s[60];
    int n = count_chosen();
    if (n) add_count(add(s, "Check "), n, "module", "modules"); else add(s, "Check");
    button(W - EDGE - CHECK_W, BUTTON_Y, CHECK_W, BUTTON_H, s, at[CHOOSE] == CHECK_THEM, n > 0);
}

static void draw_box(int i) /* 0 is for all of them */
{
    struct tile t;
    if (!row_shows(i)) return;
    memset(&t, 0, sizeof t);
    if (i) t.address = car[i - 1];
    draw_line(i, at[CHOOSE] == EVERY_ONE + i, i ? &t : 0, 0);
    check_box(MARK_X, ROW_Y(i) + ROW_H / 2, i ? chosen[i - 1] : count_chosen() == ncar);
}

static void draw_boxes(void)
{
    int i;
    for (i = 0; i <= ncar; ++i) draw_box(i);
    draw_scrollbar(HEAD_H, ROWS * ROW_STEP - 6, top[CHOOSE], ROWS, ncar + 1);
}

static void draw_choose(void)
{
    if (checking) { draw_steps(); return; }
    fill(BACK, 0, 0, W, H);
    title("Choose modules", W - EDGE - CHECK_W - EDGE);
    draw_choose_head();
    draw_boxes();
}

/* the one question before a clear */
#define ASK_Y 366
#define ASK_H 84
#define ASK_W 400

static void draw_ask_button(int i)
{
    int live = i == SAVE_FIRST ? save_state() == CAN_SAVE : 1;
    button((W - 3 * ASK_W - 2 * EDGE) / 2 + i * (ASK_W + EDGE), ASK_Y, ASK_W, ASK_H, i == CANCEL ? "Cancel" : i == CLEAR_NOW ? "Clear codes" : save_word(), at[ASK] == i, live);
}

static void draw_ask(void)
{
    char s[120];
    int i = find_tile(AIRBAG), y = 140;
    fill(BACK, 0, 0, W, H);
    if (ask_for >= 0) add(add_module(add(s, "Clear the codes of "), &tiles[ask_for]), "?");
    else add(add_count(add(s, "Clear the codes of "), any_to_clear(), "module", "modules"), "?");
    text_mid(&head, W / 2, 62, INK, BACK, s);
    text_mid(&text, W / 2, y, INK, BACK, "Turn the engine off and leave the ignition on.");
    text_mid(&text, W / 2, y + 48, DIM, BACK, "The codes are saved on the iDrive first.");
    text_mid(&text, W / 2, y + 96, DIM, BACK, "A code comes back when its fault is still there.");
    if (ask_for < 0 && i >= 0 && has_codes(&tiles[i])) text_mid(&text, W / 2, y + 144, DIM, BACK, "Airbag codes are kept, a workshop has to look at them.");
    if (*trouble) { fill(BACK, 0, ASK_Y - 48, W, 40); text_mid(&text, W / 2, ASK_Y - 40, WARN, BACK, trouble); }
    for (i = CANCEL; i <= CLEAR_NOW; ++i) draw_ask_button(i);
}

/* a module and its faults, the messages from others come last */
#define LIST_Y HEAD_H
#define LIST_H (H - LIST_Y - 6)
#define ROW_TEXT (ROW_W - 220)
#define LABEL_H 46
#define ROW_GAP 6

static int in_list(const struct fault *f) { return f->tile == open_tile && (f->group != ENERGY || shows_notes()); }
static int is_message(const struct fault *f) { return f->group == MESSAGE; }

static int fault_at(int n) /* the n-th of the module, -1 = there are not as many */
{
    int i;
    for (i = 0; i < nfaults; ++i) if (in_list(&faults[i]) && n-- == 0) return i;
    return -1;
}

static const char *text_of(const struct fault *f)
{
    return *f->part[TEXT] ? f->part[TEXT] : "Unknown code";
}

static char *codes_of(const struct fault *f)
{
    static char s[120];
    char *e = add(s, f->code);
    if (*f->part[P_CODES] && text_length(f->part[P_CODES]) < 100) add(add(e, " / "), f->part[P_CODES]);
    return s;
}

static int labelled(int n) { int i = fault_at(n); return i >= 0 && is_message(&faults[i]) && (!n || !is_message(&faults[fault_at(n - 1)])); }

static int row_height(int n) /* without its label */
{
    return 16 + lines(&text, 0, 0, ROW_TEXT, LINE, 0, 0, text_of(&faults[fault_at(n)]), 0) + LINE + 6;
}

static int row_top(int n) /* from the top of the list, under its label */
{
    int i, y = 0;
    for (i = 0; i < n; ++i) y += row_height(i) + ROW_GAP + labelled(i) * LABEL_H;
    return y + labelled(n) * LABEL_H;
}

static int rows_in_list(void) { int n = 0; while (fault_at(n) >= 0) ++n; return n; }

static void draw_fault(int n)
{
    const struct fault *f = &faults[fault_at(n)];
    int y = LIST_Y - list_top + row_top(n), h = row_height(n), on = n == at[MODULE], x = EDGE + 18, got;
    unsigned under = on ? FOCUS_FILL : TILE;
    if (labelled(n) && y > LIST_Y) text_at(&text, x, y - LABEL_H + 14, BLUE, BACK, "Communication messages", W);
    if (y >= H || y + h <= LIST_Y) return;
    fill(under, EDGE, y, ROW_W, h);
    if (on) frame(FOCUS, EDGE, y, ROW_W, h, 4);
    got = lines(&text, x, y + 16, ROW_TEXT, LINE, is_message(f) ? DIM : INK, under, text_of(f), 1);
    text_at(&text, x, y + 16 + got, is_message(f) ? OFF : DIM, under, codes_of(f), W);
    chip(EDGE + ROW_W - 16, y + (h - 38) / 2, f->state);
}

static int shows_clear(void) { return !checking && can_clear(&tiles[open_tile]); }

static void draw_clear_button(void)
{
    if (shows_clear()) button(W - EDGE - CLEAR_W, BUTTON_Y, CLEAR_W, BUTTON_H, "Clear codes", at[MODULE] == CLEAR_THIS, 1);
    else if (tiles[open_tile].address == AIRBAG && has_codes(&tiles[open_tile])) text_to(&text, W - EDGE - 6, TITLE_Y + 4, DIM, BACK, "Not cleared here, a workshop has to look at it");
}

static void draw_module(void)
{
    const struct tile *t = &tiles[open_tile];
    int n = rows_in_list(), i, x, all;
    unsigned c;
    const char *s = found_word(t, &c);
    fill(BACK, 0, 0, W, H);
    x = text_at(&head, EDGE + 6, TITLE_Y, INK, BACK, shorter(t), W);
    text_at(&head, x + 18, TITLE_Y, DIM, BACK, name_of(t), W);
    x = text_at(&text, EDGE + 6, LINE_Y, OFF, BACK, full_name(t), W);
    draw_clear_button();
    if (!n) {
        text_mid(&head, W / 2, 230, c, BACK, t->state == WAITING ? "Not checked yet" : s);
        if (t->state == SILENT) text_mid(&text, W / 2, 286, DIM, BACK, "It can be asleep, without power or not fitted");
        return;
    }
    text_at(&text, x + 24, LINE_Y, c, BACK, s, W - EDGE - CLEAR_W - EDGE);
    clip(0, LIST_Y, W, H);
    for (i = 0; i < n; ++i) draw_fault(i);
    all = row_top(n - 1) + row_height(n - 1);
    draw_scrollbar(LIST_Y, LIST_H, list_top, LIST_H, all);
    clip(0, 0, W, H);
}

static int show_fault(void) /* 1 = the list has moved */
{
    int was = list_top, n = at[MODULE], y, h, above;
    if (n <= 0) { list_top = 0; return was != 0; }
    y = row_top(n); h = row_height(n); above = labelled(n) * LABEL_H;
    if (y - above < list_top) list_top = y - above;
    if (y + h > list_top + LIST_H) list_top = y + h - LIST_H;
    return list_top != was;
}

/* all about one fault. It is as high as it needs to be, turning moves it */
#define PAGE_Y 62
#define PAGE_H (H - PAGE_Y - 6)
#define PAGE_W (W - 2 * EDGE - 6)
#define CARD_W ((PAGE_W - EDGE) / 2)
#define CARD_PAD 18
#define SCROLL_STEP 60

static int card(int x, int y, int w, const char *name, const char *items, int least, int paint) /* the parts between semicolons */
{
    int h = CARD_PAD + LINE + 6, room = w - 2 * CARD_PAD - 22, n;
    char item[REPORT_LINE];
    const char *s;
    if (paint) {
        fill(TILE, x, y, w, least);
        text_at(&text, x + CARD_PAD, y + CARD_PAD, BLUE, TILE, name, W);
    }
    for (s = items; *s; ) {
        for (n = 0; *s && *s != ';'; ++s) if (n < REPORT_LINE - 1) item[n++] = *s;
        item[n] = 0;
        if (*s) ++s;
        if (paint) fill(DIM, x + CARD_PAD, y + h + 8, 7, 7);
        h += lines(&text, x + CARD_PAD + 22, y + h, room, LINE, INK, TILE, item, paint) + 6;
    }
    return h + 8;
}

static int page(const struct fault *f, int y, int paint) /* returns its height */
{
    int from = y, x = EDGE + 6, w = PAGE_W - 12, a, b;
    const char *reasons = f->part[REASONS], *checks = f->part[CHECKS];
    y += lines(&head, x, y, w, HEAD_LINE, INK, BACK, text_of(f), paint) + 6;
    y += lines(&text, x, y, w, LINE, DIM, BACK, codes_of(f), paint) + 6;
    y += lines(&text, x, y, w, LINE, INK, BACK, f->part[MEANING], paint) + 10;
    if (*reasons || *checks) {
        int wide = *reasons && *checks ? CARD_W : PAGE_W;
        a = *reasons ? card(EDGE, y, wide, "Could be", reasons, 0, 0) : 0;
        b = *checks ? card(EDGE, y, wide, "What to do", checks, 0, 0) : 0;
        if (b > a) a = b;
        if (paint && *reasons) card(EDGE, y, wide, "Could be", reasons, a, 1);
        if (paint && *checks) card(*reasons ? EDGE + CARD_W + EDGE : EDGE, y, wide, "What to do", checks, a, 1);
        y += a + EDGE;
    }
    if (*f->part[DRIVING]) {
        a = card(EDGE, y, PAGE_W, "Driving", f->part[DRIVING], 0, 0);
        if (paint) card(EDGE, y, PAGE_W, "Driving", f->part[DRIVING], a, 1);
        y += a + EDGE;
    }
    if (f->other_software) y += lines(&text, x, y + 6, w, LINE, OFF, BACK, "This text is for another software version and may not fit", paint) + 6;
    return y - from;
}

static void draw_page(void) /* without its top */
{
    const struct fault *f = &faults[fault_at(at[MODULE])];
    int all = page(f, 0, 0);
    clip(0, PAGE_Y, W, H);
    fill(BACK, 0, PAGE_Y, W, H - PAGE_Y);
    page(f, PAGE_Y + 10 - scroll, 1);
    draw_scrollbar(PAGE_Y, PAGE_H, scroll, PAGE_H, all);
    clip(0, 0, W, H);
}

static void draw_details(void)
{
    const struct tile *t = &tiles[open_tile];
    int x;
    fill(BACK, 0, 0, W, PAGE_Y);
    x = text_at(&text, EDGE + 6, 22, DIM, BACK, shorter(t), W);
    text_at(&text, x + 14, 22, OFF, BACK, name_of(t), W);
    chip(W - EDGE - 6, 14, faults[fault_at(at[MODULE])].state);
    draw_page();
}

static void add_rows(void) { for (; nrows < ntiles; ++nrows) order[nrows] = nrows; }

static void draw_all(void)
{
    static void (*const draw[SCREENS])(void) = {draw_start, draw_choose, draw_car, draw_ask, draw_module, draw_details};
    add_rows();
    drawn_rows = nrows;
    drawn_checking = checking;
    drawn_save = save_state();
    drawn_wait = is_waiting();
    if (drawn_wait) draw_wait(); else draw[screen]();
}

static int follow(void) /* keeps the module that is on in sight, with the next one below it. 1 = the rows have moved */
{
    int i = row_of(now_tile);
    return show(i >= 0 && i + 1 < nrows ? i + 1 : i);
}

/* after news, only what has changed */
static void update(int fresh)
{
    int i, moved;
    add_rows();
    moved = fresh && checking && screen == CAR && !touched && follow();
    if (drawn_checking != checking || drawn_wait != is_waiting() || (screen == CAR && drawn_rows != nrows)) { draw_all(); return; }
    if (drawn_wait) { draw_wait_mark(); return; }
    if (shows_steps()) { update_steps(fresh); return; }
    if (screen == ASK && fresh) draw_all();
    if (screen == MODULE && tiles[open_tile].dirty) { tiles[open_tile].dirty = 0; draw_module(); }
    if (screen != CAR) return;
    if (fresh) {
        if (checking) draw_progress(); else draw_found();
        if (!checking && drawn_save != save_state()) { drawn_save = save_state(); draw_car_button(SAVE); }
        if (moved) draw_rows();
        else for (i = 0; i < nrows; ++i) if (tiles[order[i]].dirty) draw_row(i);
    }
    draw_moving();
}

static int rank(const struct tile *t) { return t->faults ? !t->active : t->outcome ? 2 : t->messages ? 3 : t->state != ANSWERED ? 4 : 5; }

static void sort_rows(void) /* errors first, otherwise as they were read */
{
    int k, i;
    nrows = 0;
    for (k = 0; k <= 5; ++k) for (i = 0; i < ntiles; ++i) if (rank(&tiles[i]) == k) order[nrows++] = i;
}

/* something has ended: on to what it found, the knob on the worst module or on a button when all is well */
static void show_result(void)
{
    int on = touched && screen == CAR && at[CAR] >= FIRST_ROW ? order[at[CAR] - FIRST_ROW] : -1;
    touched = 0;
    sort_rows();
    if (mode_now == FIND) { screen = ncar ? CHOOSE : START; at[CHOOSE] = EVERY_ONE; top[CHOOSE] = 0; return; }
    if (!ntiles) { screen = START; at[START] = ALL_MODULES; return; }
    top[CAR] = 0;
    at[CAR] = on >= 0 ? FIRST_ROW + row_of(on) : count_faults() ? FIRST_ROW : usb ? SAVE : NEW_CHECK;
    if (screen == DETAILS || screen == MODULE) { screen = MODULE; at[MODULE] = list_top = 0; return; }
    screen = CAR;
    show(at[CAR] - FIRST_ROW);
}

static void show_job(void) /* something has begun */
{
    screen = mode_now == FIND ? CHOOSE : CAR;
    at[CAR] = -1;
    top[screen] = touched = saved = 0;
    if (mode_now != CLEAR) nrows = 0;
}

/* turning goes over what can not be pressed */
static int usable(int i)
{
    if (screen == CAR) return i >= FIRST_ROW ? i < FIRST_ROW + nrows : !checking && (i == SAVE ? save_state() == CAN_SAVE : i != CLEAR_ALL || any_to_clear());
    if (screen == CHOOSE) return !checking && (i >= EVERY_ONE ? i < FIRST_BOX + ncar : count_chosen() > 0);
    if (screen == ASK) return i <= CLEAR_NOW && (i != SAVE_FIRST || save_state() == CAN_SAVE);
    if (screen == MODULE) return i == CLEAR_THIS ? shows_clear() : i < rows_in_list();
    return i <= SOME_MODULES;
}

static void move(int by)
{
    int i = at[screen], first = screen == MODULE ? CLEAR_THIS : 0, step = by < 0 ? -1 : 1;
    for (by *= step; by > 0; --by) {
        int to = i + step;
        while (to >= first && to < FIRST_ROW + MOST_TILES && !usable(to)) to += step;
        if (to < first || to >= FIRST_ROW + MOST_TILES) break;
        i = to;
    }
    at[screen] = i;
}

static void draw_spot(int i) /* one thing the knob can be on */
{
    if (screen == CAR && i >= FIRST_ROW) draw_row(i - FIRST_ROW);
    else if (screen == CAR && i >= 0) { if (!checking) draw_car_button(i); }
    else if (screen == CHOOSE) { if (i >= EVERY_ONE) draw_box(i - EVERY_ONE); else draw_choose_head(); }
    else if (screen == ASK) draw_ask_button(i);
    else if (screen == START) draw_start_button(i);
}

static void turn(int by)
{
    int was = at[screen];
    if (screen == DETAILS) {
        int all = page(&faults[fault_at(at[MODULE])], 0, 0) + 10;
        was = scroll;
        scroll += by * SCROLL_STEP;
        if (scroll > all - PAGE_H) scroll = all - PAGE_H;
        if (scroll < 0) scroll = 0;
        if (scroll != was) draw_page();
        return;
    }
    if (screen == CAR && was < 0) { at[CAR] = FIRST_ROW - 1 + top[CAR]; if (by < 0) by = 1; }
    move(by);
    if (at[screen] == was) return;
    if (screen == MODULE) {
        if (show_fault()) { draw_module(); return; }
        clip(0, LIST_Y, W, H);
        if (was >= 0) draw_fault(was);
        if (at[MODULE] >= 0) draw_fault(at[MODULE]);
        clip(0, 0, W, H);
        if (was < 0 || at[MODULE] < 0) draw_clear_button();
        return;
    }
    if ((screen == CAR && show(at[CAR] - FIRST_ROW)) || (screen == CHOOSE && show(at[CHOOSE] - EVERY_ONE))) {
        if (screen == CAR) draw_rows(); else draw_boxes();
        return;
    }
    draw_spot(was);
    draw_spot(at[screen]);
}

/* these use files, so not while painting. 1 = it was one of them */
static int press_button(void)
{
    int i = at[screen];
    if (checking) return 0;
    if ((screen == CAR && i == SAVE) || (screen == ASK && i == SAVE_FIRST)) { if (save_state() == CAN_SAVE) start_saving(); return 1; }
    if (screen == START && i == SOME_MODULES) {
        memset(chosen, 0, sizeof chosen);
        if (!ncar) { start_finding(); show_job(); return 1; }
        screen = CHOOSE;
        at[CHOOSE] = EVERY_ONE;
        top[CHOOSE] = 0;
        return 1;
    }
    if (screen == START || (screen == CHOOSE && i == CHECK_THEM && count_chosen())) start_reading(screen == CHOOSE);
    else if (screen == ASK && i == CLEAR_NOW) start_clearing(ask_for);
    else return 0;
    show_job();
    return 1;
}

static void ask(int tile)
{
    ask_for = tile;
    asked_from = screen;
    screen = ASK;
    at[ASK] = CANCEL;
}

static void press(void)
{
    int i = at[screen];
    if (screen == CAR && i >= FIRST_ROW) {
        open_tile = order[i - FIRST_ROW];
        at[MODULE] = list_top = 0;
        screen = MODULE;
    } else if (screen == CAR && !checking && i == CLEAR_ALL) ask(-1);
    else if (screen == CAR && !checking && i == NEW_CHECK) { screen = START; at[START] = ALL_MODULES; }
    else if (screen == CHOOSE && !checking && i >= EVERY_ONE) {
        int k, all = count_chosen() < ncar;
        if (i >= FIRST_BOX) chosen[i - FIRST_BOX] ^= 1;
        else for (k = 0; k < ncar; ++k) chosen[k] = (char)all;
        draw_choose_head();
        draw_box(0);
        if (i >= FIRST_BOX) draw_box(i - EVERY_ONE);
        else for (k = 1; k <= ncar; ++k) draw_box(k);
        return;
    } else if (screen == ASK && i == CANCEL) screen = asked_from;
    else if (screen == MODULE && i == CLEAR_THIS && shows_clear()) ask(open_tile);
    else if (screen == MODULE && i >= 0 && fault_at(i) >= 0) { scroll = 0; screen = DETAILS; }
    else return;
    draw_all();
}

static int back(void) /* 1 = close. What runs goes on, and shows when it is opened again */
{
    if (screen == CAR || (screen == CHOOSE && checking) || (screen == START && !has_result())) return 1;
    screen = screen == START ? CAR : screen == CHOOSE ? START : screen == ASK ? asked_from : screen == DETAILS ? MODULE : CAR;
    draw_all();
    return 0;
}
