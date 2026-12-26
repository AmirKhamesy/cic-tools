/* Record log: the logged values as a table on the hard disk, never on the flash. Each recording is a log of its own */
/* rows are kept in memory and written in one piece now and then, so the disk stays quiet */
/* the summary next to it: when it began (- if the car did not say), a title, then a line for each value worth a look */
#define KEEP 65536
#define LONGEST_ROW 4096 /* the names of all values fit too */
#define WRITE_EVERY 120 /* s, and when the engine goes off */
#define SHORTEST_LOG 3000 /* ms, anything less was a slip */
#define ROW_PACE 5 /* ms for each column, so a wide log has fewer rows and not a bigger file */
#ifndef MAX_LOG
#define MAX_LOG 8000000 /* bytes, read.sh counts with it too */
#endif

enum { NOT_RECORDING, RECORDING, LOG_FULL };
static const char *table_path = "", *clock_path = "";
static int table_number, room; /* of the next log, and how many there can still be */
static int recording;
static byte columns[VALUES]; /* what this recording logs, stays the same to its end */
static int columns_n;
static char kept[KEEP];
static int kept_bytes, log_bytes, log_file = -1;
static long log_started, log_written, log_ended, last_row; /* ms */
static char began[20]; /* 2026-12-24 20:15, empty when the car did not say */

/* psi over the outside air from which the engine counts as under boost, and near its target, both in 0.1 */
#define UNDER_BOOST 50
#define NEAR_TARGET 15
#define FAST 3000 /* rpm, below it a low oil pressure is normal */
enum { HIGHEST, LOWEST, LOWEST_FAST, LOWEST_BOOST, HIGHEST_BOOST, BELOW_TARGET };
static const struct { const char *key, *name; byte what; } sums[] = {
    { "boost", "Highest boost", HIGHEST }, { "boost_tgt", "Most below boost target", BELOW_TARGET },
    { "rpm", "Highest engine speed", HIGHEST }, { "coolant", "Highest coolant", HIGHEST }, { "oil", "Highest oil temperature", HIGHEST },
    { "oil_press", "Lowest oil pressure over 3000 rpm", LOWEST_FAST },
    { "intake", "Highest intake air", HIGHEST }, { "charge", "Highest charge air", HIGHEST }, { "gearbox", "Highest gearbox", HIGHEST },
    { "rail", "Lowest fuel rail under boost", LOWEST_BOOST }, { "afr", "Leanest air fuel ratio under boost", HIGHEST_BOOST },
    { "timing1", "Lowest timing under boost", LOWEST_BOOST },
};
#define SUMS ((int)(sizeof sums / sizeof *sums))
static struct { int v, is_logged, seen, value, speed; } sum[SUMS];
static int boost_v, speed_v; /* their places in values */

static void note_needs(void);

/* the page writes the car's clock as 2026-12-24 20:15 */
static void read_clock(void)
{
    int f = open(clock_path, 0), n;

    if (f < 0) return;
    n = read(f, began, 16);
    close(f);
    if (n != 16 || began[0] != '2' || began[4] != '-' || began[13] != ':') n = 0;
    began[n] = 0;
}

static void start_log(void)
{
    int i, k;

    log_bytes = kept_bytes = 0;
    log_started = log_ended = log_written = ms();
    began[0] = 0;
    read_clock();
    for (columns_n = 0; columns_n < logged_n; ++columns_n) columns[columns_n] = logged[columns_n];
    boost_v = find_value("boost");
    speed_v = find_value("rpm");
    for (k = 0; k < SUMS; ++k) {
        sum[k].v = find_value(sums[k].key);
        sum[k].seen = 0;
        for (i = 0; i < columns_n && columns[i] != sum[k].v; ++i) ;
        sum[k].is_logged = i < columns_n;
    }
    note_needs();
}

/* the log's own files: part while it grows, then csv, and sum */
static const char *file_of(const char *end)
{
    static char path[2][256];
    static int k;
    k = !k;
    sprintf(path[k], "%.200s%04d.%s", table_path, table_number, end);
    return path[k];
}

static void end_log(int state)
{
    if (log_file >= 0) {
        fsync(log_file);
        close(log_file);
        rename(file_of("part"), file_of("csv"));
        ++table_number;
        --room;
    }
    log_file = -1;
    log_bytes = kept_bytes = 0;
    recording = state;
    note_needs();
}

/* the gap to the target, -1 when it does not count. Boost must have been near its target before, which leaves out the turbo getting going, */
/* two readings in a row must have the gap, and a falling target is the driver letting go */
static int below_target(int target, int boost)
{
    static int reached, before, last;
    static long read_at;
    int gap = target - boost, both, falling = target < last - 1;

    if (first[boost_v]->at == read_at) return -1; /* the same reading again */
    read_at = first[boost_v]->at;
    last = target;
    if (target < UNDER_BOOST) { reached = before = 0; return -1; }
    if (gap <= NEAR_TARGET) reached = 1;
    if (falling) before = 0;
    if (!reached || falling) return -1;
    if (gap < 0) gap = 0;
    both = gap < before ? gap : before;
    before = gap;
    return both;
}

/* a value that was read together with v */
static int number_with(int v, int other, int *to) { return number(other, to) == GOOD && same_time(first[v], first[other]); }

static void sum_up(void)
{
    int k, v, n, boost, speed, has_boost, has_speed, what;

    for (k = 0; k < SUMS; ++k) {
        v = sum[k].v;
        what = sums[k].what;
        if (!sum[k].is_logged || number(v, &n) != GOOD) continue;
        has_boost = number_with(v, boost_v, &boost);
        has_speed = number_with(v, speed_v, &speed);
        if (what == LOWEST_FAST && (!has_speed || speed < FAST)) continue;
        if ((what == LOWEST_BOOST || what == HIGHEST_BOOST) && (!has_boost || boost < UNDER_BOOST)) continue;
        if (what == BELOW_TARGET && (!has_boost || (n = below_target(n, boost)) < 0)) continue;
        if (sum[k].seen && (what == HIGHEST || what == HIGHEST_BOOST || what == BELOW_TARGET ? n <= sum[k].value : n >= sum[k].value)) continue;
        sum[k].seen = 1;
        sum[k].value = n;
        sum[k].speed = has_speed ? speed : -1;
    }
}

static int is_taken(const char *end)
{
    int f = open(file_of(end), 0);
    if (f >= 0) close(f);
    return f >= 0;
}

static void write_summary(void)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char text[1024], *to = text;
    int k, month, f, s = (log_ended - log_started) / 1000;

    if (!began[0]) read_clock();
    month = began[0] ? (began[5] - '0') * 10 + began[6] - '1' : 0;
    if (began[0] && month >= 0 && month < 12) {
        to += sprintf(to, "%.10s_%.2s%.2s\n", began, began + 11, began + 14);
        to += sprintf(to, "%d %.3s %.5s, ", (began[8] - '0') * 10 + began[9] - '0', months + month * 3, began + 11);
    } else {
        to += sprintf(to, "-\n");
    }
    to += s < 60 ? sprintf(to, "%d s", s) : sprintf(to, "%d min", (s + 30) / 60);
    if (sum[0].seen) { to += sprintf(to, ", "); to += add_number(to, boost_v, sum[0].value); to += sprintf(to, " psi"); }
    to += sprintf(to, "\n");
    for (k = 0; k < SUMS; ++k) {
        if (!sum[k].seen) continue;
        to += sprintf(to, "%s: ", sums[k].name);
        to += add_number(to, sum[k].v, sum[k].value);
        if (values[sum[k].v].unit[0]) to += sprintf(to, " %s", values[sum[k].v].unit);
        if (!k && sum[k].speed >= 0) to += sprintf(to, " at %d rpm", sum[k].speed);
        to += sprintf(to, "\n");
    }
    if ((f = open(file_of("sum"), WRITE_NEW, 0644)) < 0) return;
    write(f, text, to - text);
    close(f);
}

static void write_log(void)
{
    int n = kept_bytes;

    log_written = ms();
    if (!n) return;
    if (log_file < 0) {
        while (is_taken("part") || is_taken("csv")) ++table_number; /* another reader was quicker */
        log_file = open(file_of("part"), ADD_TO, 0644);
    }
    if (log_file < 0 || write(log_file, kept, n) != n) { LOG("# the log could not be written\n"); end_log(LOG_FULL); return; }
    kept_bytes = 0;
    write_summary();
    if ((log_bytes += n) >= MAX_LOG) { LOG("# the log is full\n"); end_log(LOG_FULL); }
}

/* writes what is in memory, unless the whole log is just a slip */
static void save_log(void)
{
    if (recording == RECORDING && (log_bytes || log_ended - log_started >= SHORTEST_LOG)) write_log();
}

static void record(int on)
{
    if (!on && recording) {
        save_log();
        end_log(NOT_RECORDING);
    }
    if (!on || recording) return;
    recording = room > 0 ? RECORDING : LOG_FULL;
    if (recording == RECORDING) start_log();
}

static void add_names(void)
{
    const struct value *v;
    char *to = kept;
    int i;

    to += sprintf(to, "Time (s)");
    for (i = 0; i < columns_n; ++i) {
        v = values + columns[i];
        to += sprintf(to, v->unit[0] ? ",%s (%s)" : ",%s", v->name, v->unit);
    }
    to += sprintf(to, "\n");
    kept_bytes = to - kept;
}

static void add_to_log(void)
{
    char *to;
    long t = ms();
    int i, n;

    if (recording != RECORDING) return;
    sum_up();
    if (!log_bytes && !kept_bytes) { add_names(); log_started = t; } else if (t - last_row < columns_n * ROW_PACE) return;
    last_row = log_ended = t;
    t -= log_started;
    to = kept + kept_bytes;
    to += sprintf(to, "%ld.%02ld", t / 1000, t % 1000 / 10);
    for (i = 0; i < columns_n; ++i) {
        to += sprintf(to, ",");
        if (number(columns[i], &n) == GOOD) to += add_number(to, columns[i], n);
    }
    to += sprintf(to, "\n");
    kept_bytes = to - kept;
    if (kept_bytes > KEEP - LONGEST_ROW || ms() - log_written >= WRITE_EVERY * 1000) write_log();
}
