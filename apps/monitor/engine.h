/* decides what to ask the engine when, and keeps its answers */
/* What is shown is asked every round, what is only logged shares the rest of the time, and only while a log is running. */
/* A value is asked by itself until it has answered once. */
/* After that up to MOST go into one question, if the car takes that. It is tried with 2, 4 and 8, only with values that are known to answer */
#define ENGINE 0x12
#define VALUE_WAIT 500 /* ms */
#define MAX_SILENT 3 /* values in a row without an answer, then the engine is gone */
#define FRESH 10000 /* ms, an older answer does not count any more */
#define TOGETHER 1000 /* ms between the two answers a value is made of */
#define BUSY 0x21

/* how much an answer is needed */
enum { UNUSED, HELPS, TELLS, SHOWN };
static const short every[] = { 0, 5000, 1000, 0 }; /* ms. HELPS: the outside air. TELLS: the engine speed, says whether it runs */
enum { NEW, NOTHING, GOOD, REFUSED };

static struct reading {
    struct thing thing;
    byte has_sign, fast, state;
    byte use; /* why it is asked for */
    byte logged; /* it also gets its share of the time that is left */
    byte alone; /* 1 until it has answered by itself */
    byte told; /* its first answer is in the report */
    byte turn; /* in this round */
    int raw;
    long at, asked; /* ms */
    struct reading *partner; /* the other half of a value, best read in the same question */
} readings[VALUES], *speed;
static int readings_n;
static struct reading *first[VALUES], *second[VALUES]; /* what each value is made of, second is 0 when it needs only one */
static struct reading *turns[VALUES];
static int turns_n;
static int works = 1, tries = MOST; /* values in one question: known to work, and worth a try */
static int silent; /* values in a row without an answer */
static int is_logging; /* when not, the logged ones are asked just once, to know which ones the car has */

/* the next free one when it is not there yet */
static struct reading *reading_of(int id)
{
    int i;
    for (i = 0; i < readings_n && readings[i].thing.id != id; ++i) ;
    return readings + i;
}

static void prepare_readings(void)
{
    struct reading *r;
    int v;

    for (v = 0; v < VALUES; ++v) {
        r = first[v] = reading_of(values[v].id);
        if (r < readings + readings_n) continue;
        ++readings_n;
        r->thing.id = values[v].id;
        r->thing.bytes = values[v].bytes;
        r->has_sign = values[v].has_sign;
        r->fast = values[v].fast;
        r->alone = 1;
    }
    for (v = 0; v < VALUES; ++v) {
        if (!values[v].id2) continue;
        second[v] = reading_of(values[v].id2);
        if (second[v]->fast) first[v]->partner = second[v];
    }
    speed = reading_of(0x4807);
}

static void need_one(struct reading *r, int is_shown)
{
    if (is_shown) r->use = SHOWN; else r->logged = 1;
}

static void need(int v, int is_shown)
{
    struct reading *b = second[v];

    need_one(first[v], is_shown);
    if (b && b->fast) need_one(b, is_shown);
    else if (b && b->use < HELPS) b->use = HELPS;
}

static void need_nothing(void)
{
    int i;
    for (i = 0; i < readings_n; ++i) readings[i].use = readings[i].logged = 0;
    speed->use = TELLS;
}

/* the connection is new, old answers do not count */
static void forget(void)
{
    int i;
    for (i = 0; i < readings_n; ++i) if (readings[i].state != REFUSED) readings[i].state = NEW;
    silent = 0;
}

static long lately; /* ms(), only asked a few times a round */

static int is_fresh(const struct reading *r) { return r->state == GOOD && lately - r->at <= FRESH; }

static int same_time(const struct reading *a, const struct reading *b)
{
    return a->at - b->at <= TOGETHER && b->at - a->at <= TOGETHER;
}

/* a value in steps of its last decimal. Only GOOD when it is fresh and makes sense */
static int number(int v, int *to)
{
    const struct value *k = values + v;
    const struct reading *a = first[v], *b = second[v];
    int x = a->raw, y = b ? b->raw : 0, n;

    if (a->state == REFUSED || (b && b->state == REFUSED)) return REFUSED;
    if (!is_fresh(a) || (b && !is_fresh(b)) || (b && b->fast && !same_time(a, b))) return NOTHING;
    n = k->made == PRODUCT ? x * y : x * k->a + y * k->b + k->add;
    n = (n + (n < 0 ? -(k->div / 2) : k->div / 2)) / k->div;
    if (n < k->least || n > k->most) return NOTHING;
    *to = k->made == SUM_FROM_0 && n < 0 ? 0 : n;
    return GOOD;
}

static void keep(struct reading *r, const byte *p)
{
    int x = r->thing.bytes == 1 ? p[0] : p[0] << 8 | p[1], top = r->thing.bytes == 1 ? 0x80 : 0x8000;

    r->raw = r->has_sign && x >= top ? x - 2 * top : x;
    r->state = GOOD;
    r->at = r->asked = ms();
    silent = 0;
    if (!r->told) LOG("# %04X=%d\n", r->thing.id, r->raw);
    r->told = 1;
}

/* these reasons will not go away: 11 to 14 and 31 the engine does not have it, 33 it does not give it to us */
static int is_final(int reason) { return (reason >= 0x11 && reason <= 0x14) || reason == 0x31 || reason == 0x33; }

/* 0 when the engine is gone */
static int ask_one(struct reading *r)
{
    int got = ask(tester, ENGINE, &r->thing, 1, VALUE_WAIT);

    r->asked = ms();
    if (got == LOST) { LOG("# connection lost at %04X\n", r->thing.id); return 0; }
    if (got == ANSWER) { r->alone = 0; keep(r, part[0]); return 1; }
    if (got == SILENCE) {
        r->state = NOTHING;
        if (++silent < MAX_SILENT) return 1;
        LOG("# no answer at %04X\n", r->thing.id);
        return 0;
    }
    silent = 0;
    /* one that has answered before may have met a late answer to something else */
    r->state = got == REFUSAL ? is_final(why) ? REFUSED : NOTHING : r->alone ? REFUSED : NOTHING;
    r->alone = 1;
    if (!r->told || r->state == REFUSED) {
        if (got == REFUSAL) LOG("# %04X: refused %02X\n", r->thing.id, why); else LOG("# %04X: odd answer\n", r->thing.id);
    }
    r->told = 1;
    return 1;
}

/* 0 when the engine is gone */
static int ask_together(struct reading **r, int n)
{
    static const char *const what[] = { "no answer", "", "refused", "odd answer" };
    struct thing t[MOST];
    int i, got, not_them = 1;

    for (i = 0; i < n; ++i) { t[i].id = r[i]->thing.id; t[i].bytes = r[i]->thing.bytes; }
    got = ask(tester, ENGINE, t, n, VALUE_WAIT);
    if (got == LOST) {
        LOG("# connection lost at %d in one question\n", n);
        if (network_on && n > works) tries = works; /* maybe because of it, so never again */
        return 0;
    }
    if (got == ANSWER) {
        for (i = 0; i < n; ++i) keep(r[i], part[i]);
        if (n > works) { works = n; LOG("# %d in one question works\n", n); }
        return 1;
    }
    if (got == REFUSAL && why == BUSY) return 1;
    LOG("# %d in one question: %s", n, what[got]);
    if (got == REFUSAL) LOG(" %02X", why);
    LOG("\n");
    /* one of them can be the reason. When each still answers by itself it is the question */
    for (i = 0; i < n; ++i) {
        if (!ask_one(r[i])) return 0;
        if (r[i]->state != GOOD) { r[i]->alone = 1; not_them = 0; }
    }
    if (not_them) {
        tries = n > works ? works : 1;
        works = works < tries ? works : tries;
        LOG("# at most %d in one question from now on\n", tries);
    }
    return 1;
}

static int is_due(const struct reading *r)
{
    long age = lately - r->asked;

    if (r->state == REFUSED || r->use == UNUSED) return 0;
    if (r->state == NEW) return 1;
    if (r->state == NOTHING && age < 2000) return 0; /* a quiet one must not hold up the others every time */
    if (r->use == SHOWN && tries == 1 && !r->fast) return age >= 1000; /* only single questions, so the fast ones go first */
    return age >= every[r->use];
}

/* the logged value that has waited longest, a fast one counts four times. Slow ones rest for 2 s */
static struct reading *longest_waiting(void)
{
    struct reading *r, *best = 0;
    long wait, longest = -1;

    for (r = readings; r < readings + readings_n; ++r) {
        if (r->turn || r->state == REFUSED || !r->logged) continue;
        wait = lately - r->asked;
        if (r->state == NEW) wait = 100000000;
        else if (!is_logging) continue;
        else if (r->fast && r->state == GOOD) wait *= 4;
        else if (wait < 2000) continue;
        if (wait > longest) { longest = wait; best = r; }
    }
    return best;
}

/* returns how much of a question it takes */
static int give_turn(struct reading *r)
{
    struct reading *p = r->partner;
    int size = r->alone && tries > 1 ? tries / 2 : 1;

    r->turn = 1;
    turns[turns_n++] = r;
    if (p && !p->turn && (p->use == SHOWN || p->logged) && p->state != REFUSED) size += give_turn(p);
    return size;
}

static void plan_round(void)
{
    struct reading *r;
    int room;

    turns_n = 0;
    lately = ms();
    for (r = readings; r < readings + readings_n; ++r) r->turn = 0;
    for (r = readings; r < readings + readings_n; ++r) if (!r->turn && is_due(r)) give_turn(r);
    /* what is only logged fills up the last question, and gets one more when that is too little */
    room = tries - turns_n % tries;
    if (room < 1 + turns_n / 3) room += tries;
    while (room > 0 && (r = longest_waiting())) room -= give_turn(r);
}

/* asks for everything whose turn it is. 0 when the engine is gone or the page was left */
static int ask_round(void)
{
    struct reading *some[MOST];
    int i, n, most;

    for (i = n = 0; i <= turns_n; ++i) {
        most = works * 2 < tries ? works * 2 : tries;
        if (n && (n >= most || i == turns_n)) {
            if (given_up()) return 0;
            if (!(n > 1 ? ask_together(some, n) : ask_one(some[0]))) return 0;
            n = 0;
        }
        if (i < turns_n && !turns[i]->alone) { turns[i]->turn = 0; some[n++] = turns[i]; }
    }
    for (i = 0; i < turns_n; ++i) {
        if (!turns[i]->turn) continue;
        if (given_up()) return 0;
        if (!ask_one(turns[i])) return 0;
    }
    return 1;
}
