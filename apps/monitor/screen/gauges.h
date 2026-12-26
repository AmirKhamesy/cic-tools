/* the main view: up to 8 tiles in one of the layouts */

#define PLACES 9 /* the warm up deck with the misfires has the most */
#define OWN_PLACES 8 /* in the owner's layouts */
#define SLOTS 8 /* characters of a number */
#define TOP 40 /* status line */
#define TOP_TEXT ((TOP - text.cap) / 2)
#define TOP_DOT ((TOP - 12) / 2)
#define EDGE 10 /* around and between the tiles, the focus frame goes there */
#define PAD 16 /* left and right in a tile */
#define PAD_Y 14
#define RED 0xff4545u
#define RED_BACK 0x8f1d1du /* the top line while a log is recorded */

enum { NO_BAR, ACROSS, UPRIGHT };
struct place { short x, y, w, h; const struct font *digits; unsigned char bar, scale; };
struct layout { const char *name; int n; struct place at[PLACES]; };

#define ALL_H (H - TOP - EDGE)
#define ROW_H ((ALL_H - EDGE) / 2)
#define ROW_2 (TOP + ROW_H + EDGE)
#define TALL_H 246
#define LOW_Y (TOP + TALL_H + EDGE)
#define LOW_H (ALL_H - TALL_H - EDGE)
#define HALF_W 625
#define THIRD_W 414
#define QUARTER_W 306
#define HALF(k, y, h, digits, scale) {EDGE + (k) * 635, y, HALF_W, h, &digits, ACROSS, scale}
#define THIRD(k, y, h, digits, bar) {EDGE + (k) * 423, y, THIRD_W, h, &digits, bar, 0}
#define QUARTER(k, y, h, bar) {EDGE + (k) * 318, y, QUARTER_W, h, &digits72, bar, 0}
#define BIG_W 826
#define LINE_H ((ALL_H - 3 * EDGE) / 4) /* name and max on the left, the number on the right, the bar under both */
#define LINE(k) {EDGE + BIG_W + EDGE, TOP + (k) * (LINE_H + EDGE), 424, LINE_H, &digits64, ACROSS, 0}
#define SIXTH(k, y, h, bar) {EDGE + (k) * 1059 / 5, y, 201, h, &digits64, bar, 0} /* a wide bar under the number */
#define SIX(y, h, bar) SIXTH(0, y, h, bar), SIXTH(1, y, h, bar), SIXTH(2, y, h, bar), SIXTH(3, y, h, bar), SIXTH(4, y, h, bar), SIXTH(5, y, h, bar)

static const struct layout layouts[] = {
    {"1", 1, {{EDGE, TOP, W - 2 * EDGE, ALL_H, &digits220, ACROSS, 1}}},
    {"3 tall", 3, {THIRD(0, TOP, ALL_H, digits108, UPRIGHT), THIRD(1, TOP, ALL_H, digits108, UPRIGHT), THIRD(2, TOP, ALL_H, digits108, UPRIGHT)}},
    {"2 + 2", 4, {HALF(0, TOP, ROW_H, digits84, 0), HALF(1, TOP, ROW_H, digits84, 0), HALF(0, ROW_2, ROW_H, digits84, 0), HALF(1, ROW_2, ROW_H, digits84, 0)}},
    {"1 + 4", 5, {HALF(0, TOP, ALL_H, digits160, 1), QUARTER(2, TOP, ROW_H, ACROSS), QUARTER(3, TOP, ROW_H, ACROSS),
        QUARTER(2, ROW_2, ROW_H, ACROSS), QUARTER(3, ROW_2, ROW_H, ACROSS)}},
    {"2 + 3", 5, {HALF(0, TOP, TALL_H, digits108, 0), HALF(1, TOP, TALL_H, digits108, 0),
        THIRD(0, LOW_Y, LOW_H, digits64, ACROSS), THIRD(1, LOW_Y, LOW_H, digits64, ACROSS), THIRD(2, LOW_Y, LOW_H, digits64, ACROSS)}},
    {"2 + 4", 6, {HALF(0, TOP, TALL_H, digits108, 0), HALF(1, TOP, TALL_H, digits108, 0),
        QUARTER(0, LOW_Y, LOW_H, NO_BAR), QUARTER(1, LOW_Y, LOW_H, NO_BAR), QUARTER(2, LOW_Y, LOW_H, NO_BAR), QUARTER(3, LOW_Y, LOW_H, NO_BAR)}},
    {"3 + 3", 6, {THIRD(0, TOP, ROW_H, digits84, ACROSS), THIRD(1, TOP, ROW_H, digits84, ACROSS), THIRD(2, TOP, ROW_H, digits84, ACROSS),
        THIRD(0, ROW_2, ROW_H, digits84, ACROSS), THIRD(1, ROW_2, ROW_H, digits84, ACROSS), THIRD(2, ROW_2, ROW_H, digits84, ACROSS)}},
    {"4 + 4", 8, {QUARTER(0, TOP, ROW_H, ACROSS), QUARTER(1, TOP, ROW_H, ACROSS), QUARTER(2, TOP, ROW_H, ACROSS), QUARTER(3, TOP, ROW_H, ACROSS),
        QUARTER(0, ROW_2, ROW_H, ACROSS), QUARTER(1, ROW_2, ROW_H, ACROSS), QUARTER(2, ROW_2, ROW_H, ACROSS), QUARTER(3, ROW_2, ROW_H, ACROSS)}},
    {"Big + 4", 5, {{EDGE, TOP, BIG_W, ALL_H, &digits220, ACROSS, 1}, LINE(0), LINE(1), LINE(2), LINE(3)}},
    {"6 tall", 6, {SIX(TOP, ALL_H, UPRIGHT)}},
    {"Warm up", 6, {THIRD(0, TOP, TALL_H, digits108, ACROSS), THIRD(1, TOP, TALL_H, digits108, ACROSS), THIRD(2, TOP, TALL_H, digits108, ACROSS),
        THIRD(0, LOW_Y, LOW_H, digits64, ACROSS), THIRD(1, LOW_Y, LOW_H, digits64, ACROSS), THIRD(2, LOW_Y, LOW_H, digits64, ACROSS)}},
    {"Misfires", 9, {THIRD(0, TOP, TALL_H, digits108, ACROSS), THIRD(1, TOP, TALL_H, digits108, ACROSS), THIRD(2, TOP, TALL_H, digits108, ACROSS), SIX(LOW_Y, LOW_H, ACROSS)}},
};
#define LAYOUTS ((int)(sizeof layouts / sizeof layouts[0]) - 2) /* the last two can not be picked, warm.h has them */

/* what the owner chose */
static int layout, shown[PLACES], plain[PLACES]; /* plain = a number without its bar */
static int second[PLACES]; /* one more value in the same place, -1 = none */
static int with_max[PLACES]; /* the highest value is shown too */
static unsigned char logged[VALUES];
enum { WARM_OFF, WARM_FUEL, WARM_MISFIRES };
static int warm_up; /* what the warm up deck has under the temperatures, or no such deck */
static int warming, warm_decided; /* that deck is on the screen, and it is clear which one belongs there */
static struct value warm_values[PLACES]; /* with other bars than usual */

/* what the reader says */
enum { NOT_YET, HERE, NOT_IN_CAR };
static struct reading { int state, now, most; } readings[VALUES];
static int live, recording, rec_seconds;
static long running_since; /* the engine, 0 = it does not run */
static long rec_asked, rec_since; /* since: when the car first answered, 0 = not yet */
static const char *status = "Connecting to the car", *trouble; /* trouble: why there is no recording */
static char said[40]; /* what became of the last recording, for a moment */
static long said_at;

/* what a tile looks like right now, so only the difference is painted */
struct small { char now[14]; int end, warn; }; /* a small number, painted from its left end. warn = it is in that colour */
static struct tile {
    int value, with, bar, state, warn, fill, mark, target; /* with = the second value. fill, mark and target in dots along the bar */
    int longest, longest_2; /* characters of the longest numbers so far */
    unsigned colour; /* of the bar */
    int hot, hot_2; /* the warnings of both values, as they were the last time */
    char digit[SLOTS + 1];
    struct small most, second;
} tiles[PLACES];

enum { NORMAL, BIG, TALL, LINE_SHAPE, COLUMN }; /* how a tile is arranged */
struct parts { /* where everything is in a tile */
    int shape, left, name_y, name_right, tag_right, tag_y, digit_y, number_right, unit_x, unit_y, bar_x, bar_y, bar_w, bar_h, scale_y;
    int max_y, most_x, most_y, second_x, second_y, name_2_x, name_2_y, unit_2_x, same_scale; /* same_scale: the second value is a mark on the bar too */
    const struct font *digits, *label, *most, *second; /* most is 0 when there is no room for the max */
    const char *unit, *name_2, *unit_2;
};

static const struct place *place_of(int i) { return &layouts[layout].at[i]; }
static const struct value *value_in(int i) { return warming ? &warm_values[i] : &values[shown[i]]; }
static unsigned tint(int i);
static int here(int v) { return v >= 0 && readings[v].state == HERE; }
static int with_it(int i) { return second[i] >= 0 && readings[second[i]].state == NOT_IN_CAR ? -1 : second[i]; } /* one the car does not have is left out */

static const char *nice_unit(const char *unit) { return same(unit, "C") ? "\xb0""C" : same(unit, "F") ? "\xb0""F" : same(unit, "deg") ? "\xb0" : unit; }
static const char *unit_of(const struct value *v) { return nice_unit(v->unit); }

static int characters(const struct value *v, int number)
{
    char s[14];
    return (int)(add_number(s, number, v->decimals) - s);
}

static int longest(const struct value *v)
{
    int a = characters(v, v->low), b = characters(v, v->high);
    return a > b ? a : b;
}

static int number_width(const struct font *f, const struct value *v, int n)
{
    int digit = glyph_of(f, '0')->wide;
    return n * digit - (v->decimals ? digit - glyph_of(f, '.')->wide : 0);
}

/* never cuts a digit off: a number too wide for its place gets the next smaller digits */
static const struct font *fitting(const struct font *f, const struct value *v, int n, int room)
{
    static const struct font *const sizes[] = {&digits220, &digits160, &digits108, &digits84, &digits72, &digits64, &digits48};
    int i;
    for (i = 0; i < 6 && (sizes[i]->cap > f->cap || number_width(sizes[i], v, n) > room); ++i) ;
    return sizes[i];
}

/* Boost target is just Target next to Boost, others get shorter until they fit */
static const char *second_name(const struct value *v, const struct value *w, const struct font *f, int room)
{
    static char part[24];
    int n = 0;
    if (starts(w->key, v->key)) while (v->key[n]) ++n;
    if (n && same(w->key + n, "_tgt") && width(f, "Target") <= room) return "Target";
    for (n = 0; v->name[n] && v->name[n] == w->name[n]; ++n) ;
    if (!v->name[n] && w->name[n] == ' ') {
        add(part, w->name + n + 1);
        if (part[0] >= 'a') part[0] -= 'a' - 'A';
        if (width(f, part) <= room) return part;
    }
    if (width(f, w->name) <= room) return w->name;
    if (width(f, w->brief) <= room) return w->brief;
    add(part, w->name);
    for (n = 0; part[n] && part[n] != ' '; ++n) ;
    part[n] = 0;
    return width(f, part) <= room ? part : "";
}

#define BAR_UP 44 /* the width of an upright bar next to a number */
#define TICK_W 10 /* the mark in front of the second name, in the colour of the one on the bar */
#define SECOND_NAME 180 /* next to a big number it gets no wider */
#define SMALL_BIG 72 /* the max and the second value next to a big number, above each other */
#define UNDER 10 /* from a small name to its number */

/* the second value of a big tile is over its max or takes its place, a tall tile has a line for it. In all others it is in the */
/* line with the max, at the right end, and when there is no room for both the max is only on the bar */
static void find_second(const struct place *p, const struct value *v, const struct value *w, int bar, int n, int n_2, struct parts *q)
{
    int right = p->x + p->w - PAD, from = q->left, unit, max = q->most ? q->most_x - q->left + number_width(&text, v, n) + 6 : 0;
    q->same_scale = bar && w->low == v->low && w->high == v->high && same(w->unit, v->unit);
    if (q->same_scale) from += TICK_W;
    q->unit_2 = same(w->unit, v->unit) || q->shape == BIG || q->shape == LINE_SHAPE ? "" : unit_of(w);
    unit = *q->unit_2 ? width(&text, q->unit_2) + 6 : 0;
    q->unit_2_x = right - unit + 6;
    if (q->shape == BIG) {
        q->second_x = q->left;
        q->second_y = q->most ? q->max_y - 26 - q->second->cap : q->most_y;
        q->name_2_x = from;
        q->name_2_y = q->second_y - UNDER - text.cap;
        q->name_2 = second_name(v, w, &text, SECOND_NAME);
        return;
    }
    q->name_2_y = q->most_y - (q->shape == TALL ? text.cap + PAD : 0);
    q->second_y = q->name_2_y - (q->second == &head ? (head.cap - text.cap) / 2 : q->second->cap - text.cap);
    if (q->shape == LINE_SHAPE) {
        q->most = 0;
        q->name_2 = second_name(v, w, &text, q->tag_right - from - 6 - number_width(q->second, w, n_2));
        if (!*q->name_2) { /* a smaller number leaves room for it */
            q->second = &text;
            q->second_y = q->name_2_y;
            q->name_2 = second_name(v, w, &text, q->tag_right - from - 6 - number_width(q->second, w, n_2));
        }
        q->name_2_x = from;
        q->second_x = from + width(&text, q->name_2) + 6;
        return;
    }
    q->second_x = right - unit - number_width(q->second, w, n_2);
    q->name_2 = second_name(v, w, &text, q->second_x - 8 - from - (q->shape == TALL ? 0 : max));
    if (!*q->name_2 && q->most) {
        q->most = 0;
        q->name_2 = second_name(v, w, &text, q->second_x - 8 - from);
    }
    q->name_2_x = q->second_x - 8 - width(&text, q->name_2);
}

/* the line under the bars, with the max or a second value. Tiles next to each other all have it or none, so their bars line up */
static int has_low_line(const struct place *p)
{
    int k;
    for (k = 0; k < layouts[layout].n; ++k) if (place_of(k)->y == p->y && (with_max[k] || with_it(k) >= 0)) return 1;
    return 0;
}

/* name, number, bar, scale and max under each other, with the room between them shared out */
static void find_rows(const struct place *p, const struct value *w, int bar, struct parts *q)
{
    int thick = p->h > 400 || (warming && p->h == TALL_H) ? 44 : p->h >= TALL_H ? 26 : p->h >= ROW_H ? 20 : 14, cap = q->label->cap, gaps = 1, gap, y;
    int digits = q->shape == BIG ? p->digits->cap : q->digits->cap, sum = cap + digits; /* next to a big number there are two small ones, they need the height */
    if (q->shape == TALL && !has_low_line(p)) { sum += 18 + text.cap; ++gaps; }
    if (q->shape != BIG && has_low_line(p)) { sum += w && p->scale ? q->second->cap : text.cap; ++gaps; }
    if (w && q->shape == TALL) { sum += q->second->cap; ++gaps; }
    if (bar == ACROSS) { sum += thick + (p->scale ? text.cap + 10 : 0); ++gaps; }
    gap = (p->h - 2 * PAD_Y - sum) / gaps;
    y = p->y + PAD_Y + cap + gap + digits;
    q->digit_y = y - q->digits->cap;
    q->unit_y = y - cap + (q->shape == TALL ? cap + 18 : 0); /* in a tall tile it is under the number */
    if (bar == UPRIGHT) { q->bar_x = p->x + PAD; q->bar_y = p->y + PAD; q->bar_w = BAR_UP; q->bar_h = p->h - 2 * PAD; }
    if (bar == ACROSS) { q->bar_y = y + gap; q->bar_h = thick; }
    if (bar == ACROSS && p->scale) q->scale_y = q->bar_y + thick + 10;
    if (q->shape != BIG) return;
    if (q->most) q->most = &digits72;
    q->most_x = q->left;
    q->most_y = y - SMALL_BIG;
    q->max_y = q->most_y - UNDER - text.cap;
}

static void find_line(const struct place *p, const struct value *v, const struct value *w, int n, struct parts *q)
{
    q->digit_y = p->y + 10;
    q->name_y = q->most || w ? p->y + 12 : q->digit_y + (q->digits->cap - text.cap) / 2;
    q->unit_y = q->digit_y + q->digits->cap - text.cap;
    q->tag_y = q->name_y;
    q->max_y = q->most_y = p->y + 48;
    q->bar_y = p->y + 81;
    q->bar_h = 10;
    q->tag_right = q->number_right - number_width(q->digits, v, n) - 6;
    q->name_right = q->tag_right - (v->warn_side ? width(&text, "HIGH") + 24 : 0);
    if (q->most_x + number_width(&text, v, n) > q->tag_right) q->most = 0;
}

#define COLUMN_TAG (width(&text, "HIGH") + 8) /* the word sticks out into the edge a little, next to three digits */

static void find_column(const struct place *p, const struct value *v, struct parts *q)
{
    q->digit_y = q->name_y + text.cap + 16 + digits64.cap - q->digits->cap;
    q->bar_y = q->digit_y + q->digits->cap + 18;
    q->bar_h = (has_low_line(p) ? q->most_y - 14 : p->y + p->h - PAD_Y) - q->bar_y;
    q->unit_y = q->name_y;
    q->name_right = q->unit_x - 6;
    q->tag_right = q->left + COLUMN_TAG;
    q->tag_y = q->digit_y + (q->digits->cap - text.cap) / 2;
}

static void find_parts(const struct place *p, const struct value *v, const struct value *w, int bar, int max, int n, int n_2, struct parts *q)
{
    int right = p->x + p->w - PAD, unit, room, small;
    memset(q, 0, sizeof *q);
    q->shape = p->w > HALF_W ? BIG : p->h <= LINE_H ? LINE_SHAPE : p->w < QUARTER_W ? COLUMN : bar == UPRIGHT ? TALL : NORMAL;
    q->label = p->w >= HALF_W ? &head : &text;
    q->left = p->x + PAD + (q->shape == TALL ? BAR_UP + PAD : 0);
    q->unit = unit_of(v);
    unit = width(q->label, q->unit);
    room = right - q->left - (unit ? unit + 8 : 0);
    if (q->shape == COLUMN ? width(&text, v->brief) > room : q->shape != TALL && number_width(&digits64, v, n) > room) { q->unit = ""; unit = 0; }
    q->unit_x = right - unit;
    q->number_right = right - (q->shape == TALL || q->shape == COLUMN || !unit ? 0 : unit + 8);
    q->second = q->shape == BIG ? &digits72 : q->shape == TALL || p->scale ? &digits64 : p->w >= HALF_W || q->shape == LINE_SHAPE ? &head : &text;
    small = max ? number_width(&digits72, v, n) : 0;
    if (w && number_width(&digits72, w, n_2) > small) small = number_width(&digits72, w, n_2);
    if (w && q->shape == BIG) { /* its name is over it */
        room = TICK_W + width(&text, second_name(v, w, &text, SECOND_NAME));
        if (room > small) small = room;
    }
    q->digits = fitting(p->digits, v, n, q->number_right - q->left - (q->shape == BIG && small ? small + 12 : q->shape == COLUMN && v->warn_side ? COLUMN_TAG : 0));
    if (q->shape == COLUMN && number_width(q->digits, v, n) > right - q->left) q->number_right += PAD / 2 + 1; /* six characters just fit */
    q->name_y = p->y + PAD_Y;
    q->tag_right = right;
    q->tag_y = q->name_y + (q->label->cap - text.cap) / 2;
    q->name_right = right - (v->warn_side ? width(&text, "HIGH") + 24 : 0);
    q->bar_x = q->left;
    q->bar_w = right - q->left;
    q->most = max ? &text : 0;
    q->most_x = q->left + width(&text, "Max ");
    q->max_y = q->most_y = p->y + p->h - PAD_Y - text.cap;
    if (q->shape == LINE_SHAPE) find_line(p, v, w, n, q);
    else if (q->shape == COLUMN) find_column(p, v, q);
    else find_rows(p, w, bar, q);
    if (w) find_second(p, v, w, bar, n, n_2, q);
}

static int along(const struct value *v, int now, int len)
{
    if (now < v->low) now = v->low;
    if (now > v->high) now = v->high;
    return (now - v->low) * len / (v->high - v->low);
}

#define MARK 4 /* the line at the max, and the one at the second value */
#define NO_MARK (-MARK)
#define GREY_TRACK 0x2f3137u /* next to other colours than blue */

/* the bar's dots from to until. A bar that goes both ways fills from its zero */
static void paint_bar(const struct parts *q, const struct value *v, const struct tile *t, int from, int until)
{
    int up = t->bar == UPRIGHT, len = up ? q->bar_h : q->bar_w, zero = v->both_ways ? along(v, 0, len) : 0, a, b, at, next;
    a = t->fill < zero ? t->fill : zero;
    b = t->fill < zero ? zero : t->fill;
    if (from < 0) from = 0;
    if (until > len) until = len;
    for (at = from; at < until; at = next) {
        const int ends[] = {t->target, t->target + MARK, t->mark, t->mark + MARK, a, b};
        int k;
        for (next = until, k = 0; k < 6; ++k) if (ends[k] > at && ends[k] < next) next = ends[k];
        color(at >= t->target && at < t->target + MARK ? ORANGE : at >= t->mark && at < t->mark + MARK ? INK : at < a || at >= b ? warming ? GREY_TRACK : TRACK : t->warn ? WARN : t->colour);
        if (up) box(q->bar_x, q->bar_y + len - next, q->bar_w, next - at);
        else box(q->bar_x + at, q->bar_y, next - at, q->bar_h);
    }
}

static void move_bar(const struct parts *q, const struct value *v, struct tile *t, int fill_to, int mark_to, int target_to, int whole)
{
    int f = t->fill, m = t->mark, g = t->target;
    t->fill = fill_to; t->mark = mark_to; t->target = target_to;
    if (whole) { paint_bar(q, v, t, 0, W); return; }
    if (f != fill_to) paint_bar(q, v, t, f < fill_to ? f : fill_to, f < fill_to ? fill_to : f);
    if (m != mark_to) { paint_bar(q, v, t, m, m + MARK); paint_bar(q, v, t, mark_to, mark_to + MARK); }
    if (g != target_to) { paint_bar(q, v, t, g, g + MARK); paint_bar(q, v, t, target_to, target_to + MARK); }
}

static int bar_place(const struct value *v, int now, int len) /* of a mark */
{
    int at = along(v, now, len);
    return at > len - MARK ? len - MARK : at;
}

/* every character has its own place, so a number that changes does not jump */
static void paint_digits(const struct font *f, const struct value *v, struct tile *t, int right, int y, int left, const char *s)
{
    int n = 0, i, x = right;
    while (s[n]) ++n;
    for (i = 0; i < SLOTS; ++i) {
        char ch = i < n ? s[n - 1 - i] : ' ';
        if (ch == '1' && i == n - 1 && n > 1) ch = NARROW_1;
        x -= glyph_of(f, v->decimals && i == v->decimals ? '.' : '0')->wide;
        if (x < left - 4) break;
        if (ch != t->digit[i]) letter(f, x, y, INK, TILE, 1, (unsigned char)ch);
        t->digit[i] = ch;
    }
}

#define WARN_LESS 2 /* back from the limit by this much, so a warning does not blink */
#define RUNS_FOR 3000 /* ms, before that a low oil pressure is no news */

/* 1 too high, -1 too low. on = it warns already */
static int warns(const struct value *v, int now, int on)
{
    int less = on ? WARN_LESS : 0;
    if (v->warn_side < 0) return running_since && ms() - running_since > RUNS_FOR && now <= v->warn + less ? -1 : 0;
    return v->warn_side && now >= v->warn - less;
}

/* a word on a coloured ground, or nothing. right = where it ends */
static void paint_tag(int right, int y, int warn)
{
    const char *s = warn > 0 ? "HIGH" : "LOW";
    int w = width(&text, "HIGH") + 16, h = text.cap + 8, x = right - w, end, l = clip_left, t = clip_top, r = clip_right, b = clip_bottom;
    if (!warn) { fill(TILE, x, y - 4, w, h); return; }
    clip(x > l ? x : l, y - 4 > t ? y - 4 : t, right < r ? right : r, y - 4 + h < b ? y - 4 + h : b); /* its letters have room around them */
    end = x + (w - width(&text, s)) / 2;
    fill(WARN, x, y - 4, end - x, h);
    for (; *s; ++s) end += letter(&text, end, y, BACK, WARN, 1, (unsigned char)*s);
    fill(WARN, end, y - 4, right - end, h);
    clip(l, t, r, b);
}

static void paint_scale(const struct parts *q, const struct value *v)
{
    int range = v->high - v->low, step = scale_step(range), at, x, w;
    char s[14];
    for (at = v->low; at <= v->high; at += step) {
        if (v->decimals == 1 && step % 10 == 0 && v->low % 10 == 0) add_number(s, at / 10, 0); else add_number(s, at, v->decimals);
        w = width(&text, s);
        x = q->bar_x + (at - v->low) * q->bar_w / range - w / 2;
        if (x < q->bar_x) x = q->bar_x;
        if (x + w > q->bar_x + q->bar_w) x = q->bar_x + q->bar_w - w;
        text_at(&text, x, q->scale_y, OFF, TILE, s, W);
    }
}

/* the parts that stay: name, unit, empty bar, scale */
static void clear_tile(int i)
{
    const struct place *p = place_of(i);
    int with = with_it(i), k, n = 0, n_2 = 0;
    const struct value *v = value_in(i), *w = with < 0 ? 0 : &values[with];
    struct tile *t = &tiles[i], was = *t;
    struct parts q;

    memset(t, 0, sizeof *t);
    t->value = shown[i];
    t->with = with;
    if (was.value == t->value) { n = was.longest; t->hot = was.hot; }
    if (was.with == with) { n_2 = was.longest_2; t->hot_2 = was.hot_2; }
    t->bar = plain[i] ? NO_BAR : p->bar;
    t->state = readings[shown[i]].state;
    t->colour = tint(i);
    t->mark = t->target = NO_MARK;
    t->longest = longest(v) > n ? longest(v) : n;
    if (w) t->longest_2 = longest(w) > n_2 ? longest(w) : n_2;
    for (k = 0; k < SLOTS; ++k) t->digit[k] = ' ';
    find_parts(p, v, w, t->bar, with_max[i], t->longest, t->longest_2, &q);
    fill(TILE, p->x, p->y, p->w, p->h);
    text_at(q.label, q.left, q.name_y, DIM, TILE, q.left + width(q.label, v->name) <= q.name_right ? v->name : v->brief, q.name_right);
    if (t->state == NOT_IN_CAR) { text_at(&text, q.left, q.most_y, OFF, TILE, "Not in this car", W); return; }
    text_at(q.label, q.unit_x, q.unit_y, DIM, TILE, q.unit, W);
    if (v->both_ways) t->fill = along(v, 0, t->bar == UPRIGHT ? q.bar_h : q.bar_w);
    if (t->bar) paint_bar(&q, v, t, 0, W);
    if (q.scale_y) paint_scale(&q, v);
    if (w) {
        text_at(&text, q.name_2_x, q.name_2_y, DIM, TILE, q.name_2, W);
        text_at(&text, q.unit_2_x, q.name_2_y, DIM, TILE, q.unit_2, W);
        if (q.same_scale) fill(ORANGE, q.name_2_x - TICK_W, q.name_2_y, MARK, text.cap);
    }
    if (t->state == NOT_YET) {
        for (k = 1; k <= 2; ++k) letter(q.digits, q.number_right - k * glyph_of(q.digits, '-')->wide, q.digit_y, OFF, TILE, 0, '-');
        return;
    }
    if (q.most) text_at(&text, q.left, q.max_y, DIM, TILE, "Max", W);
}

/* in wide steps every digit is as wide as the widest, so a number that changes all the time does not wobble */
static void paint_small(const struct font *f, int x, int y, struct small *was, const char *s, unsigned c, int warn, int wide_steps)
{
    int k, w, step = glyph_of(f, '4')->wide, spare, t = clip_top, b = clip_bottom;
    if (same(s, was->now) && warn == was->warn) return;
    clip(clip_left, y - 2 > t ? y - 2 : t, clip_right, y + f->cap + 2 < b ? y + f->cap + 2 : b); /* digits need no more, the bar is near */
    for (k = 0; s[k]; ++k) {
        w = glyph_of(f, (unsigned char)s[k])->wide;
        spare = wide_steps && s[k] != '.' && w < step ? step - w : 0;
        if (spare) { fill(TILE, x, y - f->above, spare / 2, f->h); fill(TILE, x + spare / 2 + w, y - f->above, spare - spare / 2, f->h); }
        letter(f, x + spare / 2, y, warn ? WARN : c, TILE, 1, (unsigned char)s[k]);
        x += w + spare;
    }
    if (x < was->end) fill(TILE, x, y - f->above, was->end - x, f->h);
    clip(clip_left, t, clip_right, b);
    was->end = x;
    was->warn = warn;
    add(was->now, s);
}

/* paints what changed in a tile */
static void update_tile(int i)
{
    const struct place *p = place_of(i);
    int with = with_it(i);
    const struct value *v = value_in(i), *w = with < 0 ? 0 : &values[with];
    const struct reading *r = &readings[shown[i]], *r_2 = w ? &readings[with] : 0;
    struct tile *t = &tiles[i];
    struct parts q;
    char s[14];
    int warn, len, n, n_2 = 0;

    if (r->state != t->state || shown[i] != t->value || with != t->with) clear_tile(i);
    if (r->state != HERE) return;
    n = characters(v, r->now);
    if (with_max[i] && characters(v, r->most) > n) n = characters(v, r->most);
    if (w) n_2 = here(with) ? characters(w, r_2->now) : 1;
    if (n > t->longest || n_2 > t->longest_2) {
        if (n > t->longest) t->longest = n;
        if (n_2 > t->longest_2) t->longest_2 = n_2;
        clear_tile(i);
    }
    find_parts(p, v, w, t->bar, with_max[i], t->longest, t->longest_2, &q);
    add_number(s, r->now, v->decimals);
    paint_digits(q.digits, v, t, q.number_right, q.digit_y, p->x, s);
    add_number(s, r->most, v->decimals);
    if (q.most) paint_small(q.most, q.most_x, q.most_y, &t->most, s, q.shape == BIG ? DIM : INK, 0, 0);
    if (w) {
        n = q.shape == BIG || q.shape == LINE_SHAPE ? 0 : t->longest_2 - n_2; /* blanks in front, so it ends where its unit begins */
        for (len = 0; len < n; ++len) s[len] = ' ';
        if (here(with)) add_number(s + len, r_2->now, w->decimals); else add(s + len, "-");
        t->hot_2 = here(with) ? warns(w, r_2->now, t->hot_2) : 0;
        paint_small(q.second, q.second_x, q.second_y, &t->second, s, INK, t->hot_2, 1);
    }
    warn = t->hot = warns(v, r->now, t->hot);
    if (warn != t->warn) paint_tag(q.tag_right, q.tag_y, warn);
    n = warn != t->warn || tint(i) != t->colour; /* then all of the bar */
    t->warn = warn;
    t->colour = tint(i);
    if (!t->bar) return;
    len = t->bar == UPRIGHT ? q.bar_h : q.bar_w;
    move_bar(&q, v, t, along(v, r->now, len), with_max[i] ? bar_place(v, r->most, len) : NO_MARK, q.same_scale && here(with) ? bar_place(v, r_2->now, len) : NO_MARK, n);
}

static void draw_tile(int i) { clear_tile(i); update_tile(i); }

#define REC_RIGHT (W - EDGE - 2)

static int top_is_red(void);

static void draw_rec_time(void)
{
    char s[20];
    const char *c;
    unsigned under = top_is_red() ? RED_BACK : BACK;
    int room = REC_RIGHT - width(&text, "000:00"), x;
    if (!rec_since) return;
    add_clock(s, rec_seconds);
    x = REC_RIGHT - width(&text, s);
    fill(under, room, 0, x - room, TOP);
    for (c = s; *c; ++c) x += letter(&text, x, TOP_TEXT, INK, under, 1, (unsigned char)*c);
}

/* the whole line is red while a log is recorded */
static void draw_status(const char *says, const char *right)
{
    int x = EDGE + 2, red = top_is_red();
    unsigned under = red ? RED_BACK : BACK;
    const char *what = rec_since ? "Recording" : "The log starts when the car answers";
    fill(under, 0, 0, W, TOP);
    fill(live ? red ? INK : BLUE : OFF, x, TOP_DOT, 12, 12);
    text_at(&text, x + 22, TOP_TEXT, red ? INK : DIM, under, says, W);
    if (recording) {
        x = REC_RIGHT - (rec_since ? width(&text, "  000:00") : 0) - width(&text, what);
        text_at(&text, x, TOP_TEXT, INK, under, what, W);
        fill(red ? INK : RED, x - 22, TOP_DOT, 12, 12);
        draw_rec_time();
    } else if (trouble) text_to(&text, REC_RIGHT, TOP_TEXT, WARN, BACK, trouble);
    else if (said[0]) text_to(&text, REC_RIGHT, TOP_TEXT, INK, BACK, said);
    else if (right) text_to(&text, REC_RIGHT, TOP_TEXT, OFF, BACK, right);
}
