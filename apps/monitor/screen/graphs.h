/* the saved logs as line graphs, from this CIC and from the USB stick. Only reads, and only draws after a turn or a press */
/* a log can have every value in it, so only the one or two on the graph are kept. The row under the line is read again */

#define MAX_LOGS 60
#define COLUMNS 128
#define POINTS 1024 /* a longer log is squeezed into these */
#define MAX_ROW 4096 /* the line with the names is the longest */
#define MAX_PATH 160
#define AROUND 1000 /* a press without a turn zooms into this much on both sides of the line. In 0.01 s like all times here */
#define LEAST 200 /* the shortest part to zoom into */
#define TOO_SHORT 300
#define GAP 1500 /* with many values each comes only now and then, so shorter gaps are bridged */
#define NOTHING (-0x7fffffff) /* an empty cell. All values are in steps of their last decimal */
#define GRID 0x33353au
#define RULE 0x45474cu
#define MARKED 0x2f3d50u

struct log { char path[MAX_PATH], title[64]; int when, number, on_stick; };
struct point { int low, high, first, last, seen; };
struct column { char name[24], unit[8]; int value, decimals, in_file, change; }; /* value: its place in values, -1 when that is not known. in_file: its decimals there */
struct line { int col, seen, low, high, low_at, high_at; struct point at[POINTS]; }; /* one on the graph. col is -1 without one */

static const char *stick_logs; /* the folder on the stick */
static struct log logs[MAX_LOGS];
static int nlogs, log_focus, log_top, listing; /* listing: the list is still being made */
static char log_path[MAX_PATH];
static struct column cols[COLUMNS];
static struct line lines[2]; /* the picked value, and its target */
static int ncols, zoomed, log_first, log_last; /* what the open log covers */
static int from, wide_by; /* the first point's time and how much time a point covers */
static int row_at[POINTS], row_boost[POINTS], row_offset[POINTS]; /* the row with the most boost of each point. row_at is -1 without one */
static int line_value[COLUMNS]; /* the row under the line */
static const char *log_problem;
enum { LINE_MOVES, CHOOSING, MARKING }; /* what the knob does */
static int role, line, marked_at; /* the points under the line and where marking began */
static int order[COLUMNS], chosen, side_top; /* the list next to the graph: the values on the main view first. chosen: 0 zooms, then the values */
static int still, pace, last_way; /* turning on without a pause moves the line further and further */
static struct { int x, y, w, h, low, high, span; } plot; /* span: time from the left to the right edge */

/* the parts of the screen to paint next */
static struct { int left, top, right, bottom; } parts[6];
static int nparts;

static void want(int left, int top, int right, int bottom)
{
    if (nparts == 6) { nparts = 1; left = top = 0; right = W; bottom = H; }
    parts[nparts].left = left; parts[nparts].top = top; parts[nparts].right = right; parts[nparts++].bottom = bottom;
}

static void want_all(void) { nparts = 0; want(0, 0, W, H); }

static int digit(char c) { return c >= '0' && c <= '9'; }

static int digits(const char *s, int n) /* -1 when they are not all digits */
{
    int v = 0;
    for (; n; --n, ++s) { if (!digit(*s)) return -1; v = v * 10 + *s - '0'; }
    return v;
}

/* 2026-12-24_2015 as minutes, so logs can be sorted. 0 when it is no date */
static int read_date(const char *s, int *day, int *month, int *clock)
{
    int year = digits(s, 4);
    if (year < 2000 || s[4] != '-' || (*month = digits(s + 5, 2)) < 1 || *month > 12 || s[7] != '-') return 0;
    if ((*day = digits(s + 8, 2)) < 1 || s[10] != '_' || (*clock = digits(s + 11, 4)) < 0) return 0;
    return (((year - 2000) * 12 + *month) * 31 + *day) * 1440 + *clock / 100 * 60 + *clock % 100;
}

/* a title ends with the highest boost, like 14.0 psi */
static void put_title_in_bar(char *title)
{
    int n = 0, end, x = 0;
    while (title[n]) ++n;
    end = n - 4;
    if (!in_bar || end < 3 || !same(title + end, " psi") || title[end - 2] != '.') return;
    for (n = end; n > 0 && (digit(title[n - 1]) || title[n - 1] == '.'); --n) ;
    for (end = n; title[n] != ' '; ++n) if (digit(title[n])) x = x * 10 + title[n] - '0';
    add(add_number(title + end, in_unit(TO_FINE_BAR, x), 2), " bar");
}

/* a line of the list: path, a blank, when it began or -, a blank, the title of its summary */
static int read_entry(struct log *l, const char *s)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *name;
    char *to;
    int n, day, month, clock;
    memset(l, 0, sizeof *l);
    for (n = 0; *s && *s != ' ' && n < MAX_PATH - 1; ++s) l->path[n++] = *s;
    for (; n && l->path[n - 1] != '/'; --n) ;
    name = l->path + n;
    if (*s != ' ' || !starts(name, "log-") || !digit(name[4])) return 0;
    l->on_stick = starts(l->path, stick_logs);
    for (name += 4; digit(*name) && l->number < 100000; ++name) l->number = l->number * 10 + *name - '0';
    l->when = read_date(++s, &day, &month, &clock);
    if (!l->when && *name == '-') l->when = read_date(name + 1, &day, &month, &clock); /* a copy on the stick has it in its name */
    while (*s && *s != ' ') ++s;
    if (*s) ++s;
    if (*s && l->when) { for (n = 0; *s && n < (int)sizeof l->title - 1; ++s) l->title[n++] = *s; return 1; }
    to = add_number(add(l->title, "Log "), l->number, 0);
    if (!l->when) {
        if (*s) for (n = (int)(add(to, ": ") - l->title); *s && n < (int)sizeof l->title - 1; ++s) { l->title[n++] = *s; l->title[n] = 0; }
        return 1;
    }
    to = add_number(add(to, ", "), day, 0);
    sprintf(to, " %.3s %02d:%02d", months + 3 * (month - 1), clock / 100 % 100, clock % 100);
    return 1;
}

static int later(const struct log *a, const struct log *b) { return a->when != b->when ? a->when > b->when : a->number > b->number; }

/* what screen.sh found so far, newest first. A log that is in both places is listed once. A full stop ends the list */
static void read_list(const char *s)
{
    char text[MAX_PATH + 100];
    struct log l;
    int i, n;
    listing = 1;
    for (nlogs = 0; *s; ) {
        for (n = 0; *s && *s != '\n'; ++s) if (n < (int)sizeof text - 1) text[n++] = *s;
        text[n] = 0;
        if (!*s) break; /* still being written */
        ++s;
        if (text[0] == '.') { listing = 0; break; }
        if (!read_entry(&l, text)) continue;
        put_title_in_bar(l.title);
        for (i = 0; i < nlogs && !(l.on_stick && !logs[i].on_stick && l.when && l.when == logs[i].when && l.number == logs[i].number); ++i) ;
        if (i < nlogs) continue;
        for (i = nlogs; i > 0 && later(&l, &logs[i - 1]); --i) if (i < MAX_LOGS) logs[i] = logs[i - 1];
        if (i < MAX_LOGS) logs[i] = l;
        if (nlogs < MAX_LOGS) ++nlogs;
    }
    log_focus = moved(log_focus, 0, nlogs ? nlogs : 1);
    want_all();
}

/* reading a log */

static char block[32768], row_text[MAX_ROW];
static int log_fd = -1, block_n, block_i, block_at; /* block_at: where the block after this one starts in the file */

static long reading_since; /* 0 = no log is being read */
static void breathe(void); /* between the blocks, a long log takes a while */

static int open_log_file(void)
{
    add(log_path, logs[log_focus].path);
    return (log_fd = open64(log_path, 0)) >= 0 ? 0 : -1;
}

static void close_log_file(void)
{
    if (log_fd >= 0) close(log_fd);
    log_fd = -1;
}

static void read_from(int offset)
{
    lseek64(log_fd, offset, 0);
    block_n = block_i = 0;
    block_at = offset;
}

static int next_row(void) /* into row_text, returns where it starts in the file. -1 = that was all */
{
    int n = 0, start = block_at - block_n + block_i;
    for (;;) {
        if (block_i == block_n) {
            block_n = read(log_fd, block, sizeof block);
            block_i = 0;
            if (block_n <= 0) { block_n = 0; break; }
            block_at += block_n;
            breathe();
        }
        if (block[block_i] == '\n') { ++block_i; row_text[n] = 0; return start; }
        if (n < MAX_ROW - 1) row_text[n++] = block[block_i];
        ++block_i;
    }
    row_text[n] = 0;
    return n ? start : -1;
}

/* a number with some decimals as a whole one, 0 = the cell is empty. Moves past the comma */
static int cell(const char **s, int decimals, int *to)
{
    const char *p = *s;
    int minus = *p == '-', v = 0, any = 0, left = -1;
    if (minus) ++p;
    for (; *p && *p != ',' && *p != '\r'; ++p) {
        if (*p == '.') { left = decimals; continue; }
        if (!digit(*p) || left == 0 || v > 20000000) continue;
        v = v * 10 + *p - '0';
        any = 1;
        if (left > 0) --left;
    }
    for (left = left < 0 ? decimals : left; left > 0 && v < 200000000; --left) v *= 10;
    *to = minus ? -v : v;
    *s = *p == ',' ? p + 1 : p;
    return any;
}

static const char *skip_cell(const char *s)
{
    while (*s && *s != ',') ++s;
    return *s ? s + 1 : s;
}

static int value_named(const char *name)
{
    int i = VALUES - 1;
    while (i >= 0 && !same(values[i].name, name)) --i;
    return i;
}

static int read_cell(const char **s, int c) /* in the unit it is shown in, or NOTHING */
{
    int x;
    return cell(s, cols[c].in_file, &x) ? in_unit(cols[c].change, x) : NOTHING;
}

static int column_of(int value) /* -1 = the log does not have it */
{
    int c = value < 0 ? -1 : ncols - 1;
    while (c >= 0 && cols[c].value != value) --c;
    return c;
}

static int column_key(const char *key) { return column_of(find_value(key)); }

static void read_names(const char *s)
{
    int i, c, n;
    s = skip_cell(s);
    for (ncols = 0; *s && ncols < COLUMNS; ++ncols) {
        struct column *k = &cols[ncols];
        memset(k, 0, sizeof *k);
        for (n = 0; *s && *s != ',' && *s != '(' && *s != '\r'; ++s) if (n < (int)sizeof k->name - 1) k->name[n++] = *s;
        while (n && k->name[n - 1] == ' ') k->name[--n] = 0;
        if (*s == '(') for (n = 0, ++s; *s && *s != ')' && *s != ','; ++s) if (n < (int)sizeof k->unit - 1) k->unit[n++] = *s;
        s = skip_cell(s);
        k->value = value_named(k->name);
        k->in_file = k->value < 0 ? 1 : as_read[k->value].decimals;
        k->change = change_for(k->unit, k->value < 0 ? 0 : as_read[k->value].high);
        k->decimals = k->in_file + (k->change == TO_FINE_BAR);
        if (k->change) add(k->unit, unit_in(k->change, k->unit));
    }
    for (i = n = 0; i < PLACES; ++i) if ((c = column_of(shown[i])) >= 0) order[n++] = c;
    for (c = 0; c < ncols; ++c) {
        for (i = 0; i < n && order[i] != c; ++i) ;
        if (i == n) order[n++] = c;
    }
}

static void join(struct point *a, const struct point *b)
{
    if (!b->seen) return;
    if (!a->seen) { *a = *b; return; }
    if (b->low < a->low) a->low = b->low;
    if (b->high > a->high) a->high = b->high;
    a->last = b->last;
}

static void squeeze(void) /* two points become one */
{
    static const struct point none;
    int k, i;
    for (i = 0; i < POINTS; ++i) {
        int a = 2 * i, b = a + 1;
        if (a >= POINTS) { row_at[i] = -1; for (k = 0; k < 2; ++k) lines[k].at[i] = none; continue; }
        for (k = 0; k < 2; ++k) {
            struct point p = lines[k].at[a];
            join(&p, &lines[k].at[b]);
            lines[k].at[i] = p;
        }
        if (row_at[b] >= 0 && (row_at[a] < 0 || row_boost[b] >= row_boost[a])) a = b;
        row_at[i] = row_at[a]; row_boost[i] = row_boost[a]; row_offset[i] = row_offset[a];
    }
    wide_by *= 2;
}

static void add_reading(struct line *k, int i, int t, int v)
{
    struct point p = {v, v, v, v, 1};
    if (v == NOTHING) return;
    if (!k->seen || v < k->low) { k->low = v; k->low_at = t; }
    if (!k->seen || v > k->high) { k->high = v; k->high_at = t; }
    k->seen = 1;
    join(&k->at[i], &p);
}

/* reads the log once: the values on the graph, of the rows between two times. Returns how many rows */
static int read_log(int start, int end)
{
    int c, k, i, t, rows = 0, boost, offset, v[2], b;
    for (k = 0; k < 2; ++k) { c = lines[k].col; memset(&lines[k], 0, sizeof lines[k]); lines[k].col = c; }
    memset(row_at, 0xff, sizeof row_at);
    log_first = log_last = from = 0;
    wide_by = 4;
    boost = column_key("boost");
    if (log_fd < 0) return -1;
    reading_since = ms();
    read_from(0);
    next_row();
    while (!stopping && (offset = next_row()) >= 0) {
        const char *s = row_text;
        if (!cell(&s, 2, &t) || t < start || (rows && t < log_last)) continue;
        if (t > end) break;
        if (!rows++) from = log_first = t;
        log_last = t;
        while ((t - from) / wide_by >= POINTS) squeeze();
        i = (t - from) / wide_by;
        v[0] = v[1] = b = NOTHING;
        for (c = 0; c < ncols; ++c) {
            int x, needed = c == boost || c == lines[0].col || c == lines[1].col;
            if (!needed) { s = skip_cell(s); continue; }
            x = read_cell(&s, c);
            if (c == boost) b = x;
            for (k = 0; k < 2; ++k) if (c == lines[k].col) v[k] = x;
        }
        for (k = 0; k < 2; ++k) if (lines[k].col >= 0) add_reading(&lines[k], i, t, v[k]);
        if (row_at[i] < 0 || b >= row_boost[i]) { row_at[i] = t; row_boost[i] = b; row_offset[i] = offset; }
    }
    reading_since = 0;
    return rows;
}

static void read_line_row(void) /* every value at the line, or its last one shortly before */
{
    int c, t, v, i = line;
    for (c = 0; c < ncols; ++c) line_value[c] = NOTHING;
    if (log_fd < 0 || row_at[line] < 0) return;
    for (c = line; c >= 0 && (line - c) * wide_by <= GAP; --c) if (row_at[c] >= 0) i = c;
    read_from(row_offset[i]);
    while (next_row() >= 0) {
        const char *s = row_text;
        if (!cell(&s, 2, &t) || t > row_at[line]) break;
        for (c = 0; c < ncols; ++c) if ((v = read_cell(&s, c)) != NOTHING) line_value[c] = v;
    }
}

static int point_of(int t) { return (t - from) / wide_by; }

static int row_near(int i, int way) /* the first point with a row, from i on. -1 when there is none that way */
{
    for (; i >= 0 && i < POINTS; i += way) if (row_at[i] >= 0) return i;
    return -1;
}

static void put_line(int i) { line = i < 0 ? 0 : i; read_line_row(); }

static void line_to_highest(void) { put_line(row_near(lines[0].seen ? point_of(lines[0].high_at) : 0, 1)); }

/* values that share a graph with their target */
static const char *const pairs[][2] = {
    {"boost", "boost_tgt"}, {"manifold", "manif_tgt"}, {"rail", "rail_tgt"}, {"afr", "afr_tgt"}, {"lambda", "lambda_tgt"}, {"timing_act", "timing_tgt"},
    {"coolant", "coolant_tgt"}, {"oil_press", "oil_ptgt"}, {"load", "load_tgt"}, {"airflow", "air_tgt"}, {"throttle", "throt_tgt"},
    {"vanos_in", "vanos_in_tgt"}, {"vanos_ex", "vanos_ex_tgt"}, {"lift", "lift_tgt"},
};

static void pick_column(int c) /* what is on the graph */
{
    unsigned i;
    lines[0].col = c;
    lines[1].col = -1;
    for (i = 0; i < sizeof pairs / sizeof pairs[0]; ++i) {
        int is = column_key(pairs[i][0]), target = column_key(pairs[i][1]);
        if (is < 0 || target < 0 || (c != is && c != target)) continue;
        lines[0].col = is;
        lines[1].col = target;
    }
}

static void open_log(void)
{
    int rows = -1, boost;
    long began = ms();
    zoomed = role = side_top = ncols = 0;
    log_problem = 0;
    if (open_log_file() == 0) {
        read_from(0);
        if (next_row() >= 0) read_names(row_text);
        boost = column_key("boost");
        if (ncols) { pick_column(boost < 0 ? order[0] : boost); rows = read_log(0, 0x7fffffff); }
    }
    if (rows < 0) log_problem = "This log could not be read";
    else if (rows < 2 || log_last - log_first < TOO_SHORT) log_problem = "This log is too short to show";
    else line_to_highest();
    NOTE("log %s: %d rows, %d values, %d points of %d0 ms, read in %ld ms", log_path, rows, ncols, POINTS, wide_by, ms() - began);
}

static void read_again(int start, int end) /* the line stays where it is */
{
    int t = row_at[line];
    if (read_log(start, end) < 2) { log_problem = "This log could not be read"; return; }
    put_line(row_near(point_of(t < from ? from : t), -1));
}

static void whole_log(void) { zoomed = 0; read_again(0, 0x7fffffff); }

static int can_zoom(void) { return log_last - from >= 2 * LEAST; }

static int quicker(int by, int most) /* how much further each click goes when turning on */
{
    int way = by > 0 ? 1 : -1;
    pace = still < 6 && way == last_way ? (pace < most ? pace + 1 : most) : 0;
    last_way = way;
    still = 0;
    return pace;
}

static void move_line(int by)
{
    int way = by > 0 ? 1 : -1, end = point_of(log_last), step = 1 + quicker(by, 10) * end / 500, next = line;
    for (; by; by -= way) {
        int to = row_near(moved(next, way * step, end + 1), way);
        if (to < 0 || (to - next) * way <= 0) break;
        next = to;
    }
    if (next != line) put_line(next);
}

static void zoom_in(void) /* to what is marked, or around the line */
{
    int a = row_at[marked_at], b = row_at[line], t;
    if (a > b) { t = a; a = b; b = t; }
    if (b - a < LEAST) {
        t = (log_last - from) / 4;
        if (t > AROUND) t = AROUND;
        a -= t; b += t;
    }
    role = LINE_MOVES;
    zoomed = 1;
    if (read_log(a, b) < 2) { whole_log(); return; } /* nothing was recorded there */
    line_to_highest();
}

/* the list next to the graph: the time at the line, zoom, then every value there */
#define PLOT_X 82
#define PLOT_Y 104
#define PLOT_H 298
#define FOOT_Y 450
#define SAYS_Y 64
#define SIDE_W 372
#define SIDE_X (W - 22 - SIDE_W)
#define SIDE_Y 58
#define SIDE_H 35
#define SIDE_ROWS 9 /* values that fit */
#define SIDE_NAME 216 /* room for a name */
#define SIDE_NUMBER 306 /* numbers end here */

static int row_y(int i) { return SIDE_Y + i * SIDE_H; }

static void choose(int by) /* in the list next to the graph */
{
    int step = ncols > 2 * SIDE_ROWS ? 1 + quicker(by, 9) / 3 : 1; /* a long list does not take hundreds of clicks */
    chosen = moved(chosen, by * step, ncols + 1);
    if (chosen < !can_zoom()) chosen = !can_zoom();
    if (chosen && chosen - 1 < side_top) side_top = chosen - 1;
    if (chosen > side_top + SIDE_ROWS) side_top = chosen - SIDE_ROWS;
    if (chosen <= 1) side_top = 0;
}

static void pick_chosen(void)
{
    if (!chosen) { role = MARKING; marked_at = line; return; }
    pick_column(order[chosen - 1]);
    role = LINE_MOVES;
    if (zoomed) read_again(log_first, log_last); else whole_log();
}

static int scaled(int v, int in, int out) /* v * out / in without running over */
{
    while (in > 0x7fffffff / 2048 || v > 0x7fffffff / 2048) { in >>= 1; v >>= 1; }
    return in > 0 ? v * out / in : 0;
}

static int y_of(int v)
{
    if (v > plot.high) v = plot.high;
    if (v < plot.low) v = plot.low;
    return plot.y + plot.h - 1 - scaled(v - plot.low, plot.high - plot.low, plot.h - 1);
}

static int x_of(int t) { return plot.x + scaled(t - from, plot.span, plot.w - 2); }

static int line_x(int i) { return x_of(from + i * wide_by); }

static int is_afr(int c) { return cols[c].value >= 0 && same(values[cols[c].value].key, "afr"); }

#define COASTING 200 /* leaner than this the engine is coasting without fuel */

static void lay_out_plot(void) /* the scale leaves a little room over and under the lines */
{
    const struct line *a = &lines[0], *b = &lines[1];
    const struct column *c = &cols[a->col];
    int low = a->low, high = a->high, least = c->decimals == 0 ? 4 : c->decimals == 2 || same(c->unit, "V") ? 10 : 40, pad;
    if (b->col >= 0 && b->seen) { if (b->low < low) low = b->low; if (b->high > high) high = b->high; }
    if (is_afr(a->col) && high > COASTING) high = COASTING;
    pad = (high - low) / 12;
    if (high - low + 2 * pad < least) pad = (least - (high - low)) / 2 + 1;
    plot.low = low - pad;
    plot.high = high + pad;
    plot.x = PLOT_X; plot.y = PLOT_Y;
    plot.w = SIDE_X - 22 - PLOT_X; plot.h = PLOT_H;
    plot.span = log_last - from > 0 ? log_last - from : 1;
}

/* one upright bar for each step to the right, two dots thick. Only from the point before the part to paint to the one after it */
static void draw_line(const struct line *l, unsigned colour)
{
    int i, x, y, px = -1, py = 0, start = 0, before = 0;
    for (i = 0; i < POINTS && line_x(i) < clip_left - 2; ++i) if (l->at[i].seen) start = i;
    color(colour);
    for (i = start; i < POINTS && px < clip_right; ++i) {
        const struct point *q = &l->at[i];
        int up, down;
        if (!q->seen) continue;
        if ((i - before) * wide_by > GAP && i - before > 1) px = -1;
        before = i;
        x = line_x(i);
        if (x > plot.x + plot.w - 2) x = plot.x + plot.w - 2;
        y = y_of(q->first);
        if (px >= 0) {
            int k, last = py;
            for (k = px + 1; k <= x; ++k) {
                int now = py + (y - py) * (k - px) / (x - px);
                up = now < last ? now : last; down = now < last ? last : now;
                box(k, up, 2, down - up + 2);
                last = now;
            }
        }
        up = y_of(q->high); down = y_of(q->low);
        if (x == px) { if (py < up) up = py; if (py > down) down = py; } /* no room for a step to the right */
        box(x, up, 2, down - up + 2);
        px = x; py = y_of(q->last);
    }
}

static int step_for(int span, int most) /* 1, 2 or 5 with zeros */
{
    int s = 1;
    while (span / s > most) {
        if (span / (s * 2) <= most) return s * 2;
        if (span / (s * 5) <= most) return s * 5;
        s *= 10;
    }
    return s;
}

static int time_step(int span, int most) /* most labels next to each other */
{
    static const int steps[] = {200, 500, 1000, 3000, 6000, 12000, 30000, 60000, 120000};
    unsigned i;
    for (i = 0; i < sizeof steps / sizeof steps[0] - 1 && span / steps[i] >= most; ++i) ;
    return steps[i];
}

static char *put_tenths(char *to, int t) { return add_number(add(add_clock(to, t / 100), "."), t / 10 % 10, 0); }

static void draw_axes(void)
{
    int decimals = cols[lines[0].col].decimals, one = decimals == 0 ? 1 : decimals == 1 ? 10 : 100;
    int step = step_for(plot.high - plot.low, 6), v, t, x, w;
    char s[24];
    for (v = plot.low / step * step; v <= plot.high; v += step) {
        if (v < plot.low) continue;
        fill(GRID, plot.x, y_of(v), plot.w, 1);
        if (step % one == 0) add_number(s, v / one, 0); else add_number(s, v, decimals);
        text_to(&text, plot.x - 10, y_of(v) - text.cap / 2, DIM, BACK, s);
    }
    step = time_step(plot.span, 9);
    for (t = (from + step - 1) / step * step; t <= from + plot.span; t += step) {
        x = x_of(t);
        add_clock(s, t / 100);
        w = width(&text, s);
        fill(RULE, x, plot.y + plot.h, 1, 6);
        if (x + w / 2 <= plot.x + plot.w) text_mid(&text, x, plot.y + plot.h + 10, DIM, BACK, s);
    }
    fill(RULE, plot.x, plot.y + plot.h, plot.w, 1);
}

static void side_row(int row, int picked, unsigned c, const char *name, unsigned dot)
{
    int y = row_y(row);
    if (picked) { fill(FOCUS_FILL, SIDE_X - 6, y, SIDE_W + 12, SIDE_H - 1); frame(FOCUS, SIDE_X - 6, y, SIDE_W + 12, SIDE_H - 1, 3); }
    y += (SIDE_H - text.cap) / 2;
    if (dot) fill(dot, SIDE_X, y, 7, text.cap);
    text_at(&text, SIDE_X + 16, y, c, picked ? FOCUS_FILL : BACK, name, SIDE_X + 16 + SIDE_NAME);
}

static void side_value(int row, int picked, int c)
{
    int on = c == lines[0].col ? 1 : c == lines[1].col ? 2 : 0, y = row_y(row) + (SIDE_H - text.cap) / 2;
    unsigned under = picked ? FOCUS_FILL : BACK;
    const char *name = cols[c].name;
    char s[24];
    if (width(&text, name) > SIDE_NAME && cols[c].value >= 0) name = values[cols[c].value].brief;
    side_row(row, picked, on ? INK : DIM, name, on == 1 ? BLUE : on ? ORANGE : 0);
    if (line_value[c] == NOTHING) { text_to(&text, SIDE_X + SIDE_NUMBER, y, DIM, under, "-"); return; }
    add_number(s, line_value[c], cols[c].decimals);
    text_to(&text, SIDE_X + SIDE_NUMBER, y, INK, under, s);
    text_at(&text, SIDE_X + SIDE_NUMBER + 8, y, picked ? DIM : OFF, under, nice_unit(cols[c].unit), W);
}

static void draw_side(void)
{
    int i, y = row_y(0) + (SIDE_H - text.cap) / 2, bar = SIDE_ROWS * SIDE_H;
    char s[24];
    put_tenths(s, row_at[line]);
    text_at(&text, SIDE_X + 16, y, DIM, BACK, "Time", W);
    text_to(&text, SIDE_X + SIDE_NUMBER, y, INK, BACK, s);
    side_row(1, role == CHOOSING && !chosen, role == MARKING ? FOCUS : can_zoom() ? INK : OFF, "Zoom in", 0);
    for (i = 0; i < SIDE_ROWS && side_top + i < ncols; ++i) side_value(i + 2, role == CHOOSING && chosen == side_top + i + 1, order[side_top + i]);
    if (ncols <= SIDE_ROWS) return;
    fill(TRACK, W - 6, row_y(2), 4, bar);
    fill(DIM, W - 6, row_y(2) + side_top * bar / ncols, 4, SIDE_ROWS * bar / ncols);
}

static void draw_dot(const struct line *l, unsigned colour) /* where the line meets a value */
{
    int x = line_x(line), y;
    if (l->col < 0 || line_value[l->col] == NOTHING) return;
    y = y_of(line_value[l->col]);
    fill(INK, x - 4, y - 4, 10, 10);
    fill(colour, x - 2, y - 2, 6, 6);
}

static void say_ends(void) /* over the graph: the marked part, or the highest and lowest */
{
    const struct line *l = &lines[0];
    int decimals = cols[l->col].decimals;
    char s[96], *e = s;
    if (role == MARKING) {
        e = add(put_tenths(e, row_at[line < marked_at ? line : marked_at]), " to ");
        put_tenths(e, row_at[line < marked_at ? marked_at : line]);
    } else if (is_afr(l->col)) {
        e = add(add_number(add(e, "Lowest "), l->low, decimals), " at ");
        e = add(add_number(add(add_clock(e, l->low_at / 100), ", over "), COASTING / 10, 0), " is coasting");
    } else {
        e = add(add_number(add(e, "Highest "), l->high, decimals), " at ");
        e = add_clock(e, l->high_at / 100);
        if (lines[1].col < 0) add_clock(add(add_number(add(e, ", lowest "), l->low, decimals), " at "), l->low_at / 100);
    }
    text_at(&text, PLOT_X, SAYS_Y, INK, BACK, s, SIDE_X - 12);
}

static void draw_foot(const char *s) { text_at(&text, EDGE + 12, FOOT_Y, DIM, BACK, s, W); }

static void draw_graph(void)
{
    const struct column *c = &cols[lines[0].col];
    const char *title = logs[log_focus].title;
    char s[48];
    int x;
    if (log_problem) {
        draw_title(title, 0);
        text_at(&text, EDGE + 12, SAYS_Y + 40, INK, BACK, log_problem, W);
        draw_foot("Back: the logs");
        return;
    }
    if (c->unit[0]) add(add(add(add(s, c->name), " ("), nice_unit(c->unit)), ")"); else add(s, c->name);
    draw_title(s, title);
    draw_foot(role == MARKING ? "Turn: mark a part     Press: zoom in     Back: stop" :
        role == CHOOSING ? "Turn and press: zoom in or show another value     Back: the line" :
        zoomed ? "Turn: move the line     Press: more     Back: the whole log" : "Turn: move the line     Press: more     Back: the logs");
    draw_side();
    if (!lines[0].seen) { text_at(&text, PLOT_X, SAYS_Y, INK, BACK, "No values here", SIDE_X); return; }
    say_ends();
    lay_out_plot();
    x = line_x(line);
    if (role == MARKING) { int m = line_x(marked_at); fill(MARKED, x < m ? x : m, plot.y, x < m ? m - x : x - m, plot.h); }
    draw_axes();
    fill(role == MARKING ? FOCUS : INK, x, plot.y, 2, plot.h);
    if (role == MARKING) fill(FOCUS, line_x(marked_at), plot.y, 2, plot.h);
    if (lines[1].col >= 0) draw_line(&lines[1], ORANGE);
    draw_line(&lines[0], BLUE);
    draw_dot(&lines[1], ORANGE);
    draw_dot(&lines[0], BLUE);
}

static void draw_log_list(void)
{
    char s[40];
    int i;
    add(add_number(s, nlogs, 0), nlogs == 1 ? " log" : " logs");
    draw_title("Saved logs", listing ? "Looking for logs" : s);
    if (!nlogs && !listing) text_at(&text, EDGE + 12, LIST_Y + IN_ROW, INK, BACK, "No logs yet. Record one first, or plug in a USB stick with logs", W);
    for (i = log_top; i < nlogs && i < log_top + ROWS; ++i) {
        int y = LIST_Y + (i - log_top) * ROW, on = i == log_focus;
        unsigned under = on ? FOCUS_FILL : TILE;
        draw_row(EDGE, y, W - 2 * EDGE, under, on);
        text_at(&text, EDGE + 18, y + IN_ROW, INK, under, logs[i].title, W);
        if (logs[i].on_stick) text_to(&text, W - EDGE - 18, y + IN_ROW, DIM, under, "USB stick");
    }
    top = log_top;
    draw_scrollbar(nlogs);
}

static void draw_parts(void)
{
    int i;
    for (i = 0; i < nparts; ++i) {
        clip(parts[i].left, parts[i].top, parts[i].right, parts[i].bottom);
        fill(BACK, 0, 0, W, H);
        if (screen == LOGS) draw_log_list(); else draw_graph();
    }
    clip(0, 0, W, H);
    nparts = 0;
}

#define DOT 6 /* the line and its dots reach this far to each side */
#define PLOT_BOTTOM (plot.y + plot.h + 7)

static void slide_line(int by) /* only what the line moved over changes */
{
    int was = line_x(line), now, left, right;
    move_line(by);
    now = line_x(line);
    left = now < was ? now : was; right = now < was ? was : now;
    if (role == MARKING) want(0, SAYS_Y - text.above, SIDE_X - 12, SAYS_Y - text.above + text.h);
    if (role == MARKING || right - left < 3 * DOT) want(left - DOT, plot.y - DOT, right + DOT + 2, PLOT_BOTTOM);
    else {
        want(was - DOT, plot.y - DOT, was + DOT + 2, PLOT_BOTTOM);
        want(now - DOT, plot.y - DOT, now + DOT + 2, PLOT_BOTTOM);
    }
    want(SIDE_X + 60, row_y(0), W, row_y(1));
    want(SIDE_X + 16 + SIDE_NAME, row_y(2), W, row_y(2 + SIDE_ROWS));
}

static void turn_log_list(int by)
{
    log_focus = moved(log_focus, by, nlogs ? nlogs : 1);
    if (log_focus < log_top) log_top = log_focus;
    if (log_focus >= log_top + ROWS) log_top = log_focus - ROWS + 1;
    want(0, LIST_Y, W, H);
}

/* 1 = back from the list of logs */
static int use_graphs(int turned, int pressed, int back)
{
    if (screen == LOGS) {
        if (back) return 1;
        if (!pressed) { turn_log_list(turned); return 0; }
        if (!nlogs) return 0;
        open_log();
        screen = GRAPH;
    } else if (log_problem) {
        if (pressed || back) { close_log_file(); screen = LOGS; }
    } else if (role == CHOOSING) {
        if (back) role = LINE_MOVES;
        else if (pressed) pick_chosen();
        else { choose(turned); want(SIDE_X - 6, SIDE_Y, W, FOOT_Y - text.above); return 0; }
    } else if (back) {
        if (role == MARKING) role = LINE_MOVES;
        else if (zoomed) whole_log();
        else { close_log_file(); screen = LOGS; }
    } else if (pressed) {
        if (role == MARKING) zoom_in();
        else { role = CHOOSING; chosen = side_top ? side_top + 1 : !can_zoom(); }
    } else { slide_line(turned); return 0; }
    want_all();
    return 0;
}
