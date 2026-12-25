/* the monitor's logs, shown as line graphs from the stick. Only reads, and only draws after a turn or a press */

#define MAXLOGS 60
#define COLUMNS 13
#define POINTS 1024 /* a longer log is squeezed into these */
#define MAX_ROW 300
#define AROUND 1000 /* a press without a turn zooms into this much on both sides of the line. In 0.01 s like all times here */
#define LEAST 200 /* the shortest part to zoom into */
#define TOO_SHORT 300
#define NOTHING (-0x7fffffff) /* an empty cell. All values are in 0.1 */
#define AFR_TOP 200 /* leaner than this the engine is coasting without fuel */
#define BLUE 0x338cedu
#define ORANGE 0xe76624u
#define GRID 0x33353au
#define MARKED 0x2f3d50u

struct log { char name[56], title[40]; int when, number; };
struct point { int low, high, first, last; short seen, broken; };
struct column { char name[24], unit[8]; int seen, low, high, low_at, high_at; };

static struct log logs[MAXLOGS];
static int nlogs, log_focus, log_top;
static struct column cols[COLUMNS];
static struct point points[COLUMNS][POINTS];
static int ncols, col, zoomed, log_first, log_last; /* what the open log covers */
static int from, wide_by; /* the first point's time and how much time a point covers */
static int row_at[POINTS], row_boost[POINTS], row_value[COLUMNS][POINTS]; /* the row with the most boost of each point. row_at is -1 without one */
static const char *log_problem;
enum { LINE_MOVES, CHOOSING, MARKING }; /* what the knob does */
static int role, line, marked_at; /* the points under the line and where marking began */
static int chosen; /* in the list next to the graph: 0 zooms, then the values */
static int still, pace, last_way; /* turning on without a pause moves the line further and further */
struct plot { int x, y, w, h, low, high, span; }; /* span: time from the left to the right edge */
static struct plot plot; /* the one on the screen */

static int digit(char c) { return c >= '0' && c <= '9'; }

static int digits(const char *s, int n) /* -1 when they are not all digits */
{
    int v = 0;
    for (; n; --n, ++s) { if (!digit(*s)) return -1; v = v * 10 + *s - '0'; }
    return v;
}

/* log-0012-2026-12-24_2015.csv becomes 24 DEC 20:15  LOG 12. An older name has no date */
static void name_log(struct log *l)
{
    static const char months[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
    const char *s = l->name + 4;
    int year, month, day, clock;
    for (l->number = 0; digit(*s) && l->number < 100000; ++s) l->number = l->number * 10 + *s - '0';
    l->when = 0;
    if (s[0] == '-' && (year = digits(s + 1, 4)) >= 2000 && s[5] == '-' && (month = digits(s + 6, 2)) >= 1 && month <= 12 &&
        s[8] == '-' && (day = digits(s + 9, 2)) >= 1 && s[11] == '_' && (clock = digits(s + 12, 4)) >= 0) {
        l->when = ((year - 2000) * 12 + month) * 31 + day;
        l->when = l->when * 1440 + clock / 100 * 60 + clock % 100;
        sprintf(l->title, "%d %.3s %02d:%02d  LOG %d", day, months + 3 * (month - 1), clock / 100, clock % 100, l->number);
    } else sprintf(l->title, "LOG %d", l->number);
}

static int later(const struct log *a, const struct log *b)
{
    return a->when != b->when ? a->when > b->when : a->number > b->number;
}

static void read_list(void) /* the names menu.sh found, sorted newest first */
{
    char line[LINE];
    FILE *in = fopen(file("logs"), "r");
    nlogs = log_focus = log_top = 0;
    if (!in) return;
    while (fgets(line, sizeof line, in)) {
        struct log l;
        int i;
        if (!starts_with(line, "log-")) continue;
        copy_word(l.name, sizeof l.name, line);
        if (!ends_with(l.name, ".csv")) continue;
        name_log(&l);
        for (i = nlogs; i > 0 && later(&l, &logs[i - 1]); --i) if (i < MAXLOGS) logs[i] = logs[i - 1];
        if (i < MAXLOGS) logs[i] = l;
        if (nlogs < MAXLOGS) ++nlogs;
    }
    fclose(in);
}

/* a number with some decimals as a whole one, 0 = the cell is empty. Moves past the comma */
static int cell(const char **s, int decimals, int *to)
{
    const char *p = *s;
    int minus = *p == '-', v = 0, any = 0, left = -1;
    if (minus) ++p;
    for (; *p && *p != ',' && *p != '\n' && *p != '\r'; ++p) {
        if (*p == '.') { left = decimals; continue; }
        if (!digit(*p) || left == 0 || v > 200000) continue;
        v = v * 10 + *p - '0';
        any = 1;
        if (left > 0) --left;
    }
    for (left = left < 0 ? decimals : left; left > 0; --left) v *= 10;
    *to = minus ? -v : v;
    *s = *p == ',' ? p + 1 : p;
    return any;
}

static void read_names(const char *s)
{
    ncols = 0;
    while (*s && *s != ',') ++s;
    while (*s == ',' && ncols < COLUMNS) {
        struct column *c = &cols[ncols++];
        int n = 0;
        memset(c, 0, sizeof *c);
        for (++s; *s && *s != ',' && *s != '(' && *s != '\n' && *s != '\r'; ++s) if (n < (int)sizeof c->name - 1) c->name[n++] = *s;
        while (n && c->name[n - 1] == ' ') c->name[--n] = 0;
        if (*s != '(') continue;
        for (n = 0, ++s; *s && *s != ')' && *s != ','; ++s) if (n < (int)sizeof c->unit - 1) c->unit[n++] = *s;
        if (*s == ')') ++s;
    }
}

static void join(struct point *a, const struct point *b)
{
    if (!b->seen) { a->broken |= b->broken; return; }
    if (!a->seen) { int broken = a->broken; *a = *b; a->broken |= broken; return; }
    if (b->low < a->low) a->low = b->low;
    if (b->high > a->high) a->high = b->high;
    a->last = b->last;
}

static void squeeze(void) /* two points become one */
{
    static const struct point none;
    int c, i;
    for (i = 0; i < POINTS; ++i) {
        int a = 2 * i, b = a + 1;
        if (a >= POINTS) { row_at[i] = -1; for (c = 0; c < ncols; ++c) points[c][i] = none; continue; }
        if (row_at[b] >= 0 && (row_at[a] < 0 || row_boost[b] >= row_boost[a])) a = b;
        row_at[i] = row_at[a]; row_boost[i] = row_boost[a];
        for (c = 0; c < ncols; ++c) {
            struct point p = points[c][2 * i];
            join(&p, &points[c][2 * i + 1]);
            points[c][i] = p;
            row_value[c][i] = row_value[c][a];
        }
    }
    wide_by *= 2;
}

static int find_column(const char *name)
{
    int c;
    for (c = 0; c < ncols; ++c) if (same_text(cols[c].name, name)) return c;
    return -1;
}

/* reads the log once, only the rows between two times */
static int read_log(int start, int end)
{
    static char line[MAX_ROW];
    char path[160];
    FILE *in;
    int c, i, t, rows = 0, boost, v[COLUMNS];
    sprintf(path, "%s/MONITOR-LOGS/%s", f.usb, logs[log_focus].name);
    if (!(in = fopen(path, "r"))) return -1;
    ncols = 0;
    if (fgets(line, sizeof line, in)) read_names(line);
    memset(points, 0, sizeof points);
    memset(row_at, 0xff, sizeof row_at);
    boost = find_column("Boost");
    wide_by = 4;
    while (ncols && !stopping && fgets(line, sizeof line, in)) {
        const char *s = line;
        if (!cell(&s, 2, &t) || t < start || (rows && t < log_last)) continue;
        if (t > end) break;
        if (!rows++) from = log_first = t;
        log_last = t;
        while ((t - from) / wide_by >= POINTS) squeeze();
        i = (t - from) / wide_by;
        for (c = 0; c < ncols; ++c) {
            struct point p = {0, 0, 0, 0, 1, 0};
            struct column *k = &cols[c];
            if (!cell(&s, 1, &v[c])) { p.seen = 0; p.broken = 1; v[c] = NOTHING; }
            else {
                p.low = p.high = p.first = p.last = v[c];
                if (!k->seen || v[c] < k->low) { k->low = v[c]; k->low_at = t; }
                if (!k->seen || v[c] > k->high) { k->high = v[c]; k->high_at = t; }
                k->seen = 1;
            }
            join(&points[c][i], &p);
        }
        if (row_at[i] < 0 || boost < 0 || v[boost] >= row_boost[i]) {
            row_at[i] = t;
            row_boost[i] = boost < 0 ? 0 : v[boost];
            for (c = 0; c < ncols; ++c) row_value[c][i] = v[c];
        }
        if (rows % 256 == 0) usleep(1000); /* go easy on the CIC */
    }
    fclose(in);
    return rows;
}

static int point_of(int t) { return (t - from) / wide_by; }

static int row_near(int i, int way) /* the first point with a row, from i on. -1 when there is none that way */
{
    for (; i >= 0 && i < POINTS; i += way) if (row_at[i] >= 0) return i;
    return -1;
}

static void line_to_highest(void) /* of the value on the graph */
{
    line = row_near(cols[col].seen ? point_of(cols[col].high_at) : 0, 1);
    if (line < 0) line = 0;
}

static void open_log(void)
{
    int rows = read_log(0, 0x7fffffff), boost = find_column("Boost");
    log_problem = rows < 0 ? "COULD NOT READ THIS LOG" : rows < 2 || log_last - log_first < TOO_SHORT ? "THIS LOG IS TOO SHORT TO SHOW" : 0;
    zoomed = 0;
    role = LINE_MOVES;
    col = boost > 0 ? boost : 0;
    line_to_highest();
    LOG("log %s: %d rows, %d values, %d points of %d0 ms\n", logs[log_focus].name, rows, ncols, POINTS, wide_by);
}

static void whole_log(void) /* the line stays where it is */
{
    int t = row_at[line];
    zoomed = 0;
    if (read_log(0, 0x7fffffff) < 2) { log_problem = "COULD NOT READ THIS LOG"; return; }
    line = row_near(point_of(t), -1);
    if (line < 0) line_to_highest();
}

static int can_zoom(void) { return log_last - from >= 2 * LEAST; }

static void move_line(int by)
{
    int way = by > 0 ? 1 : -1, next;
    pace = still < 6 && way == last_way ? (pace < 10 ? pace + 1 : 10) : 0;
    last_way = way;
    still = 0;
    for (; by; by -= way) {
        next = line + way * (1 + pace * point_of(log_last) / 500);
        if (next < 0) next = 0;
        if (next > point_of(log_last)) next = point_of(log_last);
        next = row_near(next, way);
        if (next < 0 || (next - line) * way <= 0) return;
        line = next;
    }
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

/* Boost and its target share a graph */
static int is_target(int c) { return same_text(cols[c].name, "Boost target") && find_column("Boost") >= 0; }

static void choose(int by) /* in the list next to the graph */
{
    chosen += by;
    if (chosen > ncols) chosen = ncols;
    if (chosen < !can_zoom()) chosen = !can_zoom();
}

static void pick_chosen(void)
{
    if (!chosen) { role = MARKING; marked_at = line; return; }
    col = is_target(chosen - 1) ? find_column("Boost") : chosen - 1;
    role = LINE_MOVES;
}

#define LIST_TOP (lay->rule1 + 8)
#define LIST_ROWS ((lay->foot_y - 4 - LIST_TOP) / lay->row_step)

static void turn_list(int by) /* the row after the last log is BACK */
{
    log_focus += by;
    if (log_focus > nlogs) log_focus = nlogs;
    if (log_focus < 0) log_focus = 0;
    if (log_focus < log_top) log_top = log_focus;
    if (log_focus >= log_top + LIST_ROWS) log_top = log_focus - LIST_ROWS + 1;
}

static void draw_list(void)
{
    char right[24];
    int i, h = lay->row_step, wide = W - 2 * lay->left;
    sprintf(right, "%d ON THE STICK", nlogs);
    title("LOGS", INK, right);
    for (i = log_top; i <= nlogs && i < log_top + LIST_ROWS; ++i) {
        int y = LIST_TOP + (i - log_top) * h;
        if (i == log_focus) focus_frame(y, h, wide);
        text(lay->left, y + (h - line_h(lay->body)) / 2, lay->body, INK, i < nlogs ? logs[i].title : "BACK", wide);
    }
    footer(nlogs ? "PRESS TO SEE THE GRAPHS" : "NO LOGS ON THE STICK YET");
}

static void put_value(char *to, int v, int whole)
{
    if (whole && v % 10 == 0) sprintf(to, "%d", v / 10);
    else sprintf(to, "%s%d.%d", v < 0 ? "-" : "", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10);
}

static void put_clock(char *to, int t) { t /= 100; sprintf(to, "%d:%02d", t / 60, t % 60); }

static void put_tenths(char *to, int t) { t /= 10; sprintf(to, "%d:%02d.%d", t / 600, t / 10 % 60, t % 10); }

static int scale(int v, int in, int out) /* v * out / in without running over */
{
    while (in > 0x7fffffff / 2048 || v > 0x7fffffff / 2048) { in >>= 1; v >>= 1; }
    return in > 0 ? v * out / in : 0;
}

static int y_of(const struct plot *p, int v)
{
    if (v > p->high) v = p->high;
    if (v < p->low) v = p->low;
    return p->y + p->h - 1 - scale(v - p->low, p->high - p->low, p->h - 1);
}

static int x_of(const struct plot *p, int t) { return p->x + scale(t - from, p->span, p->w - 2); }

static int line_x(int i) { return x_of(&plot, from + i * wide_by); }

/* one upright bar for each step to the right, two dots thick. Only from the point before the part to paint to the one after it */
static void draw_line(const struct plot *p, int c, unsigned colour)
{
    int i, x, y, px = -1, py = 0, start = 0;
    for (i = 0; i < POINTS && p->x + scale(i * wide_by, p->span, p->w - 2) < clip_left - 2; ++i) if (points[c][i].seen) start = i;
    color(colour);
    for (i = start; i < POINTS && px < clip_right; ++i) {
        const struct point *q = &points[c][i];
        int top, bottom;
        if (!q->seen) { if (q->broken) px = -1; continue; }
        x = p->x + scale(i * wide_by, p->span, p->w - 2);
        if (x > p->x + p->w - 2) x = p->x + p->w - 2;
        y = y_of(p, q->first);
        if (px >= 0) {
            int k, last = py;
            for (k = px + 1; k <= x; ++k) {
                int now = py + (y - py) * (k - px) / (x - px);
                top = now < last ? now : last; bottom = now < last ? last : now;
                box(k, top, 2, bottom - top + 2);
                last = now;
            }
        }
        top = y_of(p, q->high); bottom = y_of(p, q->low);
        if (x == px) { if (py < top) top = py; if (py > bottom) bottom = py; } /* no room for a step to the right */
        box(x, top, 2, bottom - top + 2);
        px = x; py = y_of(p, q->last);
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

static void draw_axes(const struct plot *p)
{
    char s[24];
    int s_h = line_h(lay->small), step = step_for(p->high - p->low, p->h / (3 * s_h) + 1), v, t;
    for (v = p->low / step * step; v <= p->high; v += step) {
        int y;
        if (v < p->low) continue;
        y = y_of(p, v);
        color(GRID); box(p->x, y, p->w, 1);
        put_value(s, v, step % 10 == 0);
        text(p->x - 8 - text_width(s, lay->small), y - s_h / 2, lay->small, DIM, s, p->x);
    }
    step = time_step(p->span, p->w / (6 * 6 * lay->small));
    for (t = (from + step - 1) / step * step; t <= from + p->span; t += step) {
        int x = x_of(p, t), w;
        put_clock(s, t);
        w = text_width(s, lay->small);
        color(RULE); box(x, p->y + p->h, 1, 5);
        if (x + w / 2 <= p->x + p->w) text(x - w / 2, p->y + p->h + 8, lay->small, DIM, s, W);
    }
    color(RULE); box(p->x, p->y + p->h, p->w, 1);
}

static const char *short_name(int c)
{
    static const char *const names[][2] = {
        {"Boost target", "TARGET"}, {"Engine speed", "REVS"}, {"Oil temperature", "OIL TEMP"}, {"Oil pressure", "OIL PRES"}, {"Intake air", "INTAKE"},
        {"Charge air", "CHARGE"}, {"Fuel rail", "FUEL"}, {"Air fuel ratio", "AFR"}, {"Ignition timing", "TIMING"},
    };
    unsigned i;
    for (i = 0; i < sizeof names / sizeof names[0]; ++i) if (same_text(cols[c].name, names[i][0])) return names[i][1];
    return cols[c].name;
}

/* the list next to the graph: the time at the line, zoom, then every value there */
static struct { int x, w, y, h, scale, units; } side; /* units: room for psi and so on, only on the whole screen */

static void lay_out_side(void)
{
    side.y = lay->rule1 + 8;
    side.h = (lay->foot_y - 6 - side.y) / (ncols + 2);
    if (side.h > 36) side.h = 36;
    side.scale = side.h >= 30 && W > 1000 ? 3 : 2;
    side.units = W > 1000 ? 4 * 6 * lay->small : 0;
    side.w = 14 * 6 * side.scale + 14 + side.units;
    side.x = W - lay->left - side.w;
}

static void side_row(int i, unsigned c, const char *name, unsigned dot)
{
    int y = side.y + (i + 1) * side.h;
    if (role == CHOOSING && i == chosen) {
        color(AMBER); box(side.x - 6, y, side.w + 12, side.h);
        color(FOCUS_FILL); box(side.x - 4, y + 2, side.w + 8, side.h - 4);
    }
    y += (side.h - line_h(side.scale)) / 2;
    if (dot) { color(dot); box(side.x, y, 6, line_h(side.scale)); }
    text(side.x + 14, y, side.scale, c, name, 9 * 6 * side.scale);
}

static void draw_side(void)
{
    char s[24];
    int c, target = same_text(cols[col].name, "Boost") ? find_column("Boost target") : -1;
    put_tenths(s, row_at[line]);
    text(side.x + side.w - side.units - text_width(s, side.scale), side.y + (side.h - line_h(side.scale)) / 2, side.scale, INK, s, side.w);
    text(side.x + 14, side.y + (side.h - line_h(side.scale)) / 2, side.scale, DIM, "TIME", side.w);
    side_row(0, role == MARKING ? AMBER : can_zoom() ? INK : OFF, "ZOOM IN", 0);
    for (c = 0; c < ncols; ++c) {
        int v = row_value[c][line], y = side.y + (c + 2) * side.h + (side.h - line_h(side.scale)) / 2;
        side_row(c + 1, c == col || c == target ? INK : DIM, short_name(c), c == col ? BLUE : c == target ? ORANGE : 0);
        if (v == NOTHING) sprintf(s, "-"); else put_value(s, v, !same_text(cols[c].unit, "psi") && !same_text(cols[c].unit, "V"));
        text(side.x + side.w - side.units - text_width(s, side.scale), y, side.scale, INK, s, side.w);
        if (side.units && v != NOTHING) text(side.x + side.w - side.units + 10, y + line_h(side.scale) - line_h(lay->small), lay->small, DIM, cols[c].unit, side.units);
    }
}

static void draw_dot(const struct plot *p, int c, unsigned colour) /* where the line meets a value */
{
    int v = row_value[c][line], x = line_x(line), y;
    if (v == NOTHING) return;
    y = y_of(p, v);
    color(INK); box(x - 4, y - 4, 10, 10);
    color(colour); box(x - 2, y - 2, 6, 6);
}

#define DOT 6 /* the line and its dots reach this far to each side */
#define SAYS_TOP (lay->rule1 + 8)
#define SAYS_BOTTOM (lay->rule1 + 12 + line_h(lay->small))

static void draw_graph(void)
{
    const struct column *c = &cols[col];
    int target = same_text(c->name, "Boost") ? find_column("Boost target") : -1, afr = same_text(c->name, "Air fuel ratio");
    int y = lay->rule1 + 10, s_h = line_h(lay->small), least, pad;
    char s[96], high[16], low[16], high_at[16], low_at[16];
    struct plot p;
    lay_out_side();
    if (log_problem) {
        title(logs[log_focus].title, INK, 0);
        text(lay->left, lay->status_y, lay->body, INK, log_problem, W - 2 * lay->left);
        footer("BACK: THE LOGS");
        return;
    }
    sprintf(s, c->unit[0] ? "%s (%s)" : "%s", c->name, c->unit);
    title(s, INK, logs[log_focus].title);
    footer(role == MARKING ? "TURN: MARK A PART  PRESS: ZOOM IN" : role == CHOOSING ? "PRESS: ZOOM IN OR SHOW A VALUE" :
        zoomed ? "TURN: MOVE THE LINE  PRESS: MORE  BACK: ALL" : "TURN: MOVE THE LINE  PRESS: MORE");
    draw_side();
    if (!c->seen) { text(lay->left, lay->status_y, lay->body, INK, "NO VALUES HERE", side.x - lay->left); return; }
    put_value(high, c->high, 1); put_value(low, c->low, 1);
    put_clock(high_at, c->high_at); put_clock(low_at, c->low_at);
    if (role == MARKING) {
        put_tenths(low_at, row_at[line < marked_at ? line : marked_at]); put_tenths(high_at, row_at[line < marked_at ? marked_at : line]);
        sprintf(s, "%s TO %s", low_at, high_at);
    } else if (target >= 0) sprintf(s, "HIGHEST %s AT %s", high, high_at);
    else if (afr) sprintf(s, "LOWEST %s AT %s, OVER %d IS COASTING", low, low_at, AFR_TOP / 10);
    else sprintf(s, "HIGHEST %s AT %s, LOWEST %s AT %s", high, high_at, low, low_at);
    text(lay->left, y, lay->small, INK, s, side.x - 12 - lay->left);

    p.low = c->low; p.high = c->high;
    if (target >= 0 && cols[target].seen) {
        if (cols[target].low < p.low) p.low = cols[target].low;
        if (cols[target].high > p.high) p.high = cols[target].high;
    }
    if (afr && p.high > AFR_TOP) p.high = AFR_TOP;
    least = same_text(c->unit, "V") ? 10 : 40;
    pad = (p.high - p.low) / 12;
    if (p.high - p.low + 2 * pad < least) pad = (least - (p.high - p.low)) / 2 + 1;
    p.low -= pad;
    p.high += pad;
    p.x = lay->left + 5 * 6 * lay->small + 8;
    p.y = y + s_h + 12;
    p.w = side.x - 20 - p.x;
    p.h = lay->foot_y - 10 - s_h - 10 - p.y;
    p.span = log_last - from > 0 ? log_last - from : 1;
    plot = p;
    if (role == MARKING) {
        int a = line_x(marked_at), b = line_x(line);
        color(MARKED); box(a < b ? a : b, p.y, a < b ? b - a : a - b, p.h);
    }
    draw_axes(&p);
    color(role == MARKING ? AMBER : INK); box(line_x(line), p.y, 2, p.h);
    if (role == MARKING) { color(AMBER); box(line_x(marked_at), p.y, 2, p.h); }
    if (target >= 0) draw_line(&p, target, ORANGE);
    draw_line(&p, col, BLUE);
    if (target >= 0) draw_dot(&p, target, ORANGE);
    draw_dot(&p, col, BLUE);
}
