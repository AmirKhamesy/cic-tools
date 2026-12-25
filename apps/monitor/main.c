/* monitor: reads the engine's live values for the CIC Tools page, only while that page is open */
/* usage: monitor OUT WANT LOG ID [ROWS [TABLE SUMMARY CLOCK]] */
/* OUT is for the page, WANT comes from the plugin (plugin.c explains both). ROWS has a letter for each value to read, a is the first */
/* Record log writes TABLE and SUMMARY and takes the date and time from CLOCK (record.h) */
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

static FILE *report;
static int reported;
#define MAX_REPORT 8000 /* pieces, the log is in memory */
#define LOG(...) do { if (reported < MAX_REPORT) { ++reported; fprintf(report, __VA_ARGS__); fflush(report); } } while (0)
static int given_up(void);
#include "car.h"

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
#define ENGINE 0x12
#define VALUE_WAIT 500 /* ms */
#define ROUND_PAUSE 100 /* ms */
#define LOOK_EVERY 100 /* ms, at WANT */
#define RETRY_PAUSE 2000 /* ms */
#define MAX_SILENT 3 /* values in a row without an answer, then the engine is gone */
#define PAGE_GONE 6 /* s without a sign from the page */
#ifndef ENGINE_OFF_LIMIT
#define ENGINE_OFF_LIMIT 180 /* s, so a parked car is left alone */
#endif
#ifndef SESSION_LIMIT
#define SESSION_LIMIT 7200 /* s, in case leaving the page goes unnoticed */
#endif
#define HANGS 120 /* s, then the system ends it */
#define LOG_EVERY 10 /* s */

/* numbers and scales from BMW's own list for this engine, CarTap saw MHD read all but the last two */
enum { BOOST, TARGET, SPEED, OIL_PRESSURE, RAIL, LAMBDA, TIMING, QUICK, OUTSIDE = QUICK, COOLANT, OIL, INTAKE, BATTERY, CHARGE, GEARBOX, VALUES };
enum { NOTHING, GOOD, REFUSED };
static const struct { unsigned short id; byte bytes, has_sign; } values[VALUES] = {
    [BOOST] = { 0x58DD, 2 }, [TARGET] = { 0x4AB0, 2 }, [SPEED] = { 0x4807, 2 }, [OIL_PRESSURE] = { 0x586F, 2, 1 },
    [RAIL] = { 0x58EF, 2 }, [LAMBDA] = { 0x5889, 2 }, [TIMING] = { 0x4A49, 2, 1 }, [OUTSIDE] = { 0x4201, 2 },
    [COOLANT] = { 0x4300, 1 }, [OIL] = { 0x4402, 2 }, [INTAKE] = { 0x580F, 1 }, [BATTERY] = { 0x586A, 2 },
    [CHARGE] = { 0x59D4, 2 }, [GEARBOX] = { 0x4650, 1 },
};
/* the rows of the page in its order, and what each needs */
#define ROWS 13
static const struct { const char *name, *unit; byte first, second, tenths; } rows[ROWS] = {
    { "Boost", "psi", BOOST, OUTSIDE, 1 }, { "Boost target", "psi", TARGET, OUTSIDE, 1 }, { "Engine speed", "rpm", SPEED, SPEED },
    { "Coolant", "C", COOLANT, COOLANT }, { "Oil temperature", "C", OIL, OIL }, { "Oil pressure", "psi", OIL_PRESSURE, OUTSIDE },
    { "Intake air", "C", INTAKE, INTAKE }, { "Charge air", "C", CHARGE, CHARGE }, { "Gearbox", "C", GEARBOX, GEARBOX },
    { "Fuel rail", "psi", RAIL, RAIL }, { "Air fuel ratio", "", LAMBDA, LAMBDA, 1 }, { "Ignition timing", "deg", TIMING, TIMING, 1 },
    { "Battery", "V", BATTERY, BATTERY, 1 },
};
static byte order[ROWS];
static int chosen_rows;
static byte wanted[VALUES];
static int raw[VALUES], state[VALUES];
static int peak, has_peak; /* boost since the page was opened */

static int out;
static const char *want;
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

#define PAGE_BYTES 1024
static char page[PAGE_BYTES];
static int filled;
#define ADD(...) (filled += sprintf(page + filled, __VA_ARGS__))

static int outside_ok(void) { return raw[OUTSIDE] >= 12800 && raw[OUTSIDE] <= 29440; }

/* 0.1 psi over the outside air, both in 5/128 hPa */
static int over_outside(int x)
{
    int p = (x - raw[OUTSIDE]) * 5666;
    return (p + (p < 0 ? -500000 : 500000)) / 1000000;
}

/* the number of a row, in 0.1 for some. Only GOOD when it makes sense */
static int number(int row, int *to)
{
    int v = rows[row].first, x = raw[v], good = 1;

    if (state[v] == REFUSED || state[rows[row].second] == REFUSED) return REFUSED;
    if (state[v] != GOOD || state[rows[row].second] != GOOD) return NOTHING;
    switch (v) {
    /* before the throttle, where it is 0 at idle. After it (580B) this engine idles at -0.7 psi */
    case BOOST: x *= 2; good = x >= 1280 && outside_ok(); x = over_outside(x); break; /* comes in 5/64 hPa */
    case TARGET: good = x >= 1280 && outside_ok(); x = over_outside(x); break;
    case SPEED: good = x <= 36000; x /= 4; break;
    case OIL_PRESSURE:
        good = x >= 300 && x <= 15000 && outside_ok();
        x = (x - raw[OUTSIDE] * 5 / 128) * 1000 / 68948; /* hPa to psi */
        if (x < 0) x = 0;
        break;
    case COOLANT: case OIL: case INTAKE: case GEARBOX: x = (x * 3 + 2) / 4 - 48; good = x > -45 && x < 200; break;
    case CHARGE: x = (x * 3 + 64) / 128 - 273; good = x > -45 && x < 200; break;
    case RAIL: x = x * 725 / 10000; break;
    case LAMBDA: good = x >= 2048 && x <= 8192; x = x * 147 / 4096; break;
    case TIMING: good = x >= -600 && x <= 800; break;
    case BATTERY: x = x / 400 + 60; break;
    }
    *to = x;
    return good ? GOOD : NOTHING;
}

static int add_number(char *to, int row, int v)
{
    if (!rows[row].tenths) return sprintf(to, "%d", v);
    return sprintf(to, "%s%d.%d", v < 0 ? "-" : "", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10);
}

static void add_rows(void)
{
    int i, v, r;

    for (i = 0; i < ROWS; ++i) {
        ADD("%s: ", rows[i].name);
        if ((r = number(i, &v)) != GOOD) { ADD(r == REFUSED ? "not available\n" : "--\n"); continue; }
        filled += add_number(page + filled, i, v);
        if (rows[i].unit[0]) ADD(" %s", rows[i].unit);
        if (rows[i].first == BOOST) {
            if (!has_peak || v > peak) peak = v;
            has_peak = 1;
            ADD(" (max ");
            filled += add_number(page + filled, i, peak);
            ADD(")");
        }
        ADD("\n");
    }
}

#include "record.h"

/* one write of a fixed size, the same count at both ends tells the plugin it is whole */
static void show(int over)
{
    static char count;
    count = count == '9' ? '0' : count < '0' ? '0' : count + 1;
    memset(page, 0, sizeof page);
    filled = 0;
    ADD("%c%c%c\n%s%s\n", id, count, over ? '.' : '+', status, over || !recording ? "" : recording == RECORDING ? ", recording" : ", log full");
    add_rows();
    page[PAGE_BYTES - 1] = count;
    lseek(out, 0, 0);
    write(out, page, sizeof page);
}

/* the page was left, or nothing wrote WANT for a while. Also keeps the page fed during long waits */
static int given_up(void)
{
    static char last[32], seen[32];
    static long changed, shown = -1, looked = -LOOK_EVERY;
    static int over;
    int i, f, n = 0, differs = 0;

    if (over) return 1;
    if (ms() - looked < LOOK_EVERY) return 0;
    looked = ms();
    memset(seen, 0, sizeof seen);
    if ((f = open(want, 0)) >= 0) {
        n = read(f, seen, sizeof seen - 1);
        close(f);
    }
    if (n >= 3) {
        for (i = 0; i < (int)sizeof seen; ++i) differs |= seen[i] != last[i];
        if (differs) {
            for (i = 3; i < (int)sizeof seen && seen[i] == last[i]; ++i) ;
            if (i < (int)sizeof seen) LOG("# page events %s\n", seen + 3);
            for (i = 0; i < (int)sizeof seen; ++i) last[i] = seen[i];
            changed = now();
        }
        if (seen[0] != id) { LOG("# the page was left\n"); return over = 1; }
        record(seen[2] == 'R');
    }
    if (now() - changed > PAGE_GONE) { LOG("# the page is gone\n"); return over = 1; }
    if (now() != shown) { shown = now(); alarm(HANGS); show(0); }
    return 0;
}

static void forget(void)
{
    int i;
    for (i = 0; i < VALUES; ++i) if (state[i] == GOOD) state[i] = NOTHING;
}

/* 1 answered, 0 silence, -1 connection lost */
static int read_value(byte tester, int v)
{
    struct question q = { { 0x22, values[v].id >> 8, values[v].id & 255 }, 3 };
    int r, x;

    if (state[v] == REFUSED) return 1;
    r = ask(tester, ENGINE, &q, VALUE_WAIT);
    if (r <= 0) return r;
    if (answer[0] == 0x7F) {
        LOG("# %04X: refused %02X\n", values[v].id, r > 2 ? answer[2] : 0);
        /* 11 to 14 and 31: this engine does not have it. Anything else can pass */
        state[v] = r > 2 && ((answer[2] >= 0x11 && answer[2] <= 0x14) || answer[2] == 0x31) ? REFUSED : NOTHING;
        return 1;
    }
    if (r != 3 + values[v].bytes) { LOG("# %04X: %d bytes\n", values[v].id, r - 3); state[v] = REFUSED; return 1; }
    x = values[v].bytes == 1 ? answer[3] : answer[3] << 8 | answer[4];
    raw[v] = values[v].has_sign && x >= 0x8000 ? x - 0x10000 : x;
    state[v] = GOOD;
    return 1;
}

static void log_values(int rounds)
{
    int i;
    LOG("# %d rounds:", rounds);
    for (i = 0; i < VALUES; ++i) if (state[i] == GOOD) LOG(" %04X=%d", values[i].id, raw[i]);
    LOG("\n");
}

static void pick_values(const char *letters)
{
    int row;
    wanted[SPEED] = 1; /* tells when the engine is off */
    for (; *letters && chosen_rows < ROWS; ++letters) {
        row = *letters - 'a';
        if (row < 0 || row >= ROWS) continue;
        order[chosen_rows++] = row;
        wanted[rows[row].first] = wanted[rows[row].second] = 1;
    }
}

static int too_long(void) { return now() - session > SESSION_LIMIT; }

/* the quick values every round, one of the slow ones in turn. Returns when the page is left or the engine went quiet */
static void watch(byte tester, long *ran)
{
    int v, r, slow = QUICK, silent = 0, rounds = 0, first = 1;
    long logged = now();

    while (!given_up()) {
        for (v = 0; v < VALUES; ++v) {
            if (!wanted[v] || (!first && v >= QUICK && v != slow)) continue;
            r = read_value(tester, v);
            if (r > 0) { silent = 0; continue; }
            if (r < 0 || ++silent >= MAX_SILENT) { LOG("# %s at %04X\n", r ? "connection lost" : "no answer", values[v].id); return; }
            state[v] = NOTHING;
        }
        first = 0;
        for (v = QUICK; v < VALUES; ++v) {
            if (++slow == VALUES) slow = QUICK;
            if (wanted[slow]) break;
        }
        if (state[SPEED] != GOOD || raw[SPEED]) *ran = now();
        status = state[SPEED] == GOOD && !raw[SPEED] ? "Live, engine off" : "Live";
        add_to_log();
        show(0);
        ++rounds;
        if (now() - logged >= LOG_EVERY || rounds == 1) { log_values(rounds); logged = now(); }
        if (now() - *ran > ENGINE_OFF_LIMIT || too_long()) return;
        usleep(ROUND_PAUSE * 1000);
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
    int tester = 0, waited;
    long ran = now();

    while (!given_up()) {
        if (!tester) tester = find_tester();
        else if (!sign_on(tester)) tester = 0;
        if (tester) watch(tester, &ran);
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

int main(int argc, char **argv)
{
    if (argc < 5 || !(report = fopen(argv[3], "w"))) return 2;
    setprio(0, BELOW_THE_IDRIVE);
    out = open(argv[1], WRITE_NEW, 0644);
    want = argv[2];
    id = argv[4][0];
    pick_values(argc > 5 ? argv[5] : "");
    if (argc > 8) { log_path = argv[6]; summary_path = argv[7]; clock_path = argv[8]; }
    if (out < 0) { LOG("# no file for the page\n"); return 2; }
    alarm(HANGS);
    signal(BROKEN_PIPE, IGNORE);
    session = now();
    stay();
    record(0);
    hang_up();
    return 0;
}
