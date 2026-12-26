/* monitor: reads the engine's live values for the CIC Tools page, only while that page is open */
/* usage: monitor OUT WANT LISTS LOG ID [TABLE NUMBER ROOM CLOCK] */
/* OUT is for the page, 4096 bytes in one write, the count is also its last byte: */
/*   ID, count, + or . when the reader ends itself */
/*   how it goes, in words */
/*   then a line for each shown value: key now lowest highest, in steps of its last decimal. - there is none yet, x this car does not have it */
/* WANT comes from the page: ID (another one ends the reader), a count that goes on, R to record or -, */
/*   a digit that changes to start lowest and highest again, a digit that changes when LISTS is new */
/* LISTS has the shown keys with commas, a line with the keys to log or all, and a line with a full stop */
/* Record log writes TABLE + NUMBER.csv and .sum, at most ROOM of them, and takes the date and time from CLOCK (record.h) */
typedef struct FILE FILE;
extern FILE *fopen(const char *, const char *);
extern int fprintf(FILE *, const char *, ...);
extern int fflush(FILE *);
extern int sprintf(char *, const char *, ...);
extern void *memset(void *, int, unsigned);
extern unsigned alarm(unsigned);
extern void (*signal(int, void (*)(int)))(int);
struct moment { long s, ns; };
extern int clock_gettime(int, struct moment *);
extern int setprio(int, int);
extern int open(const char *, int, ...);
extern int read(int, void *, unsigned);
extern int write(int, const void *, unsigned);
extern long lseek(int, long, int);
extern int fsync(int);
extern int rename(const char *, const char *);

static FILE *report;
static int reported;
#define MAX_REPORT 8000 /* pieces, the log is in memory */
#define LOG(...) do { if (reported < MAX_REPORT) { ++reported; fprintf(report, __VA_ARGS__); fflush(report); } } while (0)
static int given_up(void);
#include "car.h"
#include "values.h"

#ifndef WRITE_NEW
#define WRITE_NEW 0x301 /* write only, create, truncate */
#endif
#ifndef ADD_TO
#define ADD_TO 0x109 /* write only, create, at the end */
#endif
#ifndef STEADY_CLOCK
#define STEADY_CLOCK 2 /* does not jump when the car sets the time */
#endif
#define BELOW_THE_IDRIVE 9 /* priority, programs normally have 10 */
#define BROKEN_PIPE 13
#define IGNORE ((void (*)(int))1)
#define ROUND_PAUSE 100 /* ms */
#define ENGINE_OFF_PAUSE 1000 /* ms */
#define LOOK_EVERY 100 /* ms, at WANT */
#define RETRY_PAUSE 2000 /* ms */
#ifndef PAGE_GONE
#define PAGE_GONE 30 /* s without a sign from the page, a busy iDrive can hold it up for long */
#endif
#ifndef ENGINE_OFF_LIMIT
#define ENGINE_OFF_LIMIT 180 /* s, so a parked car is left alone */
#endif
#ifndef SESSION_LIMIT
#define SESSION_LIMIT 7200 /* s, in case leaving the page goes unnoticed */
#endif
#define HANGS 120 /* s, then the system ends it */
#define LOG_EVERY 10 /* s */
#define LOAD_LOG_EVERY 60 /* s */

#define MOST_SHOWN 32

static int out;
static int tester; /* our address on the car's network, 0 when not known */
static const char *want, *lists;
static char id;
static long session; /* s, when it began */
static const char *status = "Connecting to the car";

static long ms(void)
{
    static struct moment first;
    struct moment t;
    if (clock_gettime(STEADY_CLOCK, &t) != 0) clock_gettime(0, &t);
    if (!first.s) first = t;
    return (t.s - first.s) * 1000 + t.ns / 1000000;
}

static long now(void) { return ms() / 1000; } /* s */

#include "../../shared/load.h"
#include "engine.h"

static byte shown[MOST_SHOWN], logged[VALUES]; /* places in values, in the order of the page */
static int shown_n, logged_n;
static int lowest[VALUES], highest[VALUES]; /* since the page was opened */
static byte has_ends[VALUES];

#define PAGE_BYTES 4096
static char page[PAGE_BYTES];
static int filled;
#define ADD(...) (filled += sprintf(page + filled, __VA_ARGS__))

static int add_number(char *to, int v, int n)
{
    static const int tens[] = { 1, 10, 100, 1000 };
    int one = tens[values[v].decimals], size = n < 0 ? -n : n;

    if (one == 1) return sprintf(to, "%d", n);
    return sprintf(to, "%s%d.%0*d", n < 0 ? "-" : "", size / one, values[v].decimals, size % one);
}

#include "record.h"

static void note_ends(void)
{
    int i, v, n;

    for (i = 0; i < shown_n; ++i) {
        v = shown[i];
        if (number(v, &n) != GOOD) continue;
        if (!has_ends[v] || n < lowest[v]) lowest[v] = n;
        if (!has_ends[v] || n > highest[v]) highest[v] = n;
        has_ends[v] = 1;
    }
}

/* one write of a fixed size, the same count at both ends tells the page it is whole */
static void show(int over)
{
    static char count;
    int i, v, n, r;

    lately = ms();
    note_ends();
    count = count == '9' ? '0' : count < '0' ? '0' : count + 1;
    memset(page, 0, sizeof page);
    filled = 0;
    ADD("%c%c%c\n%s%s\n", id, count, over ? '.' : '+', status, over || !recording ? "" : recording == RECORDING ? ", recording" : ", log full");
    for (i = 0; i < shown_n; ++i) {
        v = shown[i];
        ADD("%s ", values[v].key);
        if ((r = number(v, &n)) == GOOD) ADD("%d", n); else ADD(r == REFUSED ? "x" : "-");
        if (has_ends[v]) ADD(" %d %d\n", lowest[v], highest[v]); else ADD(" - -\n");
    }
    page[PAGE_BYTES - 1] = count;
    lseek(out, 0, 0);
    write(out, page, sizeof page);
}

/* the readings that the shown values, the logged ones and the running log need */
static void note_needs(void)
{
    int i;

    need_nothing();
    for (i = 0; i < shown_n; ++i) need(shown[i], 1);
    for (i = 0; i < logged_n; ++i) need(logged[i], 0);
    if (!(is_logging = recording == RECORDING)) return;
    for (i = 0; i < columns_n; ++i) need(columns[i], 0);
    need(speed_v, 0); /* for the summary */
}

/* reads keys up to the end of the line, leaves out what it does not know. Returns how many */
static int take_keys(const char **from, byte *to, int most)
{
    const char *p = *from;
    int n = 0, i, v;

    if (p[0] == 'a' && p[1] == 'l' && p[2] == 'l' && p[3] == '\n') for (; n < VALUES && n < most; ++n) to[n] = n;
    while (*p && *p != '\n') {
        if ((v = find_value(p)) >= 0) {
            for (i = 0; i < n && to[i] != v; ++i) ;
            if (i == n && n < most) to[n++] = v;
        }
        while (*p && *p != '\n' && *p++ != ',') ;
    }
    *from = *p ? p + 1 : p;
    return n;
}

/* 0 when the file is not complete yet, then everything stays as it was */
static int read_lists(void)
{
    static char text[PAGE_BYTES];
    const char *p = text;
    byte stays[VALUES];
    int f, n, i;

    if ((f = open(lists, 0)) < 0) return 0;
    n = read(f, text, sizeof text - 1);
    close(f);
    text[n > 0 ? n : 0] = 0;
    for (n = 0; *p && n < 2; ++p) n += *p == '\n';
    if (*p != '.') return 0;
    p = text;
    shown_n = take_keys(&p, shown, MOST_SHOWN);
    logged_n = take_keys(&p, logged, VALUES);
    memset(stays, 0, sizeof stays);
    for (i = 0; i < shown_n; ++i) stays[shown[i]] = 1;
    for (i = 0; i < VALUES; ++i) if (!stays[i]) has_ends[i] = 0;
    note_needs();
    LOG("# %d shown, %d to log\n", shown_n, logged_n);
    return 1;
}

/* the page was left, or nothing wrote WANT for a while. Also keeps the page fed during long waits */
static int given_up(void)
{
    static char seen[8], count, ends, list;
    static long changed, fed = -1, looked = -LOOK_EVERY;
    static int over;
    int f, n = 0;

    if (over) return 1;
    if (ms() - looked < LOOK_EVERY) return 0;
    looked = ms();
    memset(seen, 0, sizeof seen);
    if ((f = open(want, 0)) >= 0) {
        n = read(f, seen, 5);
        close(f);
    }
    if (n >= 3) {
        if (seen[1] != count) changed = now();
        count = seen[1];
        if (seen[0] != id) { LOG("# the page was left\n"); return over = 1; }
        if (seen[3] != ends) memset(has_ends, 0, sizeof has_ends);
        ends = seen[3];
        if (!seen[4]) seen[4] = '-';
        if (seen[4] != list && read_lists()) list = seen[4];
        record(seen[2] == 'R');
    }
    if (now() - changed > PAGE_GONE) { LOG("# the page is gone\n"); return over = 1; }
    if (now() != fed) { fed = now(); alarm(HANGS); show(0); }
    return 0;
}

static void log_values(int rounds)
{
    int i;
    LOG("# %d rounds:", rounds);
    for (i = 0; i < shown_n; ++i) if (first[shown[i]]->state == GOOD) LOG(" %04X=%d", first[shown[i]]->thing.id, first[shown[i]]->raw);
    LOG("\n");
}

static int too_long(void) { return now() - session > SESSION_LIMIT; }

/* returns when the page is left or the engine went quiet */
static void watch(long *ran)
{
    int rounds = 0, told_rounds = 0, engine_off, was_off = 1;
    long reported_at = now(), load_told = now();

    while (!given_up()) {
        plan_round();
        if (!ask_round()) return;
        lately = ms();
        engine_off = speed->state == GOOD && !speed->raw;
        if (speed->state == REFUSED || (speed->state == GOOD && speed->raw)) *ran = now(); /* no answer does not count as running */
        status = engine_off ? "Live, engine off" : "Live";
        add_to_log();
        if (engine_off && !was_off) save_log(); /* the CIC may lose its power soon */
        was_off = engine_off;
        show(0);
        ++rounds;
        if (now() - reported_at >= LOG_EVERY || rounds == 1) { log_values(rounds); reported_at = now(); }
        if (now() - load_told >= LOAD_LOG_EVERY) {
            LOG("# %s, %d rounds in %ld s\n", say_load(), rounds - told_rounds, now() - load_told);
            load_told = now();
            told_rounds = rounds;
        }
        if (now() - *ran > ENGINE_OFF_LIMIT || too_long()) return;
        watch_load();
        usleep(((engine_off ? ENGINE_OFF_PAUSE : ROUND_PAUSE) << load.slow) * 1000);
    }
}

static int pause_page(const char *why)
{
    LOG("# %s\n", why);
    status = why;
    show(1);
    return 0;
}

static int stay(void)
{
    int waited;
    long ran = now();

    while (!given_up()) {
        if (!tester) tester = find_tester();
        else if (!sign_on(tester)) tester = 0;
        if (tester) watch(&ran);
        save_log();
        hang_up();
        forget();
        if (now() - ran > ENGINE_OFF_LIMIT) return pause_page("Paused, the engine is off. Open again");
        if (too_long()) return pause_page("Paused after 2 hours. Open again");
        status = "No answer. Turn the ignition on";
        for (waited = 0; waited < RETRY_PAUSE && !given_up(); waited += TICK) usleep(TICK_US);
    }
    return 0;
}

static int whole(const char *text)
{
    int n = 0;
    for (; *text >= '0' && *text <= '9'; ++text) n = n * 10 + *text - '0';
    return n;
}

int main(int argc, char **argv)
{
    if (argc < 6 || !(report = fopen(argv[4], "w"))) return 2;
    setprio(0, BELOW_THE_IDRIVE);
    out = open(argv[1], WRITE_NEW, 0644);
    want = argv[2];
    lists = argv[3];
    id = argv[5][0];
    if (argc > 9) { table_path = argv[6]; table_number = whole(argv[7]); room = whole(argv[8]); clock_path = argv[9]; }
    if (out < 0) { LOG("# no file for the page\n"); return 2; }
    alarm(HANGS);
    signal(BROKEN_PIPE, IGNORE);
    session = now();
    prepare_readings();
    need_nothing();
    stay();
    record(0);
    hang_up();
    return 0;
}
