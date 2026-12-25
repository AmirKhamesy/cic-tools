/* Record log: the chosen values as a table on the hard disk, never on the flash */
/* rows are kept in memory and written in one piece now and then, so the disk stays quiet */
/* the summary next to it: when it began (- if the car did not say), a title, then a line for each value worth a look */
#define KEEP 16384
#define WRITE_EVERY 30 /* s */
#define SHORTEST_LOG 3000 /* ms, anything less was a slip */
#ifndef MAX_LOG
#define MAX_LOG 2000000 /* bytes, over two hours */
#endif

enum { NOT_RECORDING, RECORDING, LOG_FULL };
static const char *log_path = "", *summary_path = "", *clock_path = ""; /* no log_path: there is no room for another log */
static int recording;
static char kept[KEEP];
static int kept_bytes, log_bytes, log_file = -1, has_header;
static long log_started, log_written, log_ended; /* ms */

/* psi over the outside air from which the engine counts as under boost, and near its target, both in 0.1 */
#define UNDER_BOOST 50
#define NEAR_TARGET 15
#define FAST 3000 /* rpm, below it a low oil pressure is normal */
enum { HIGHEST, LOWEST, LOWEST_FAST, LOWEST_BOOST, HIGHEST_BOOST, BELOW_TARGET };
static const struct { const char *name; byte what; } sums[ROWS] = {
    { "Highest boost", HIGHEST }, { "Most below boost target", BELOW_TARGET }, { "Highest engine speed", HIGHEST },
    { "Highest coolant", HIGHEST }, { "Highest oil temperature", HIGHEST }, { "Lowest oil pressure over 3000 rpm", LOWEST_FAST },
    { "Highest intake air", HIGHEST }, { "Highest charge air", HIGHEST }, { "Highest gearbox", HIGHEST },
    { "Lowest fuel rail under boost", LOWEST_BOOST }, { "Leanest air fuel ratio under boost", HIGHEST_BOOST }, { "Lowest timing under boost", LOWEST_BOOST },
    { "Lowest battery", LOWEST },
};
static struct { int seen, value, speed; } sum[ROWS];

static void end_log(int state)
{
    if (log_file >= 0) close(log_file);
    log_file = -1;
    kept_bytes = 0;
    recording = state;
}

/* the gap to the target, -1 when it does not count. Boost must have been near its target before, which leaves out the turbo getting going, */
/* two readings in a row must have the gap, and a falling target is the driver letting go */
static int below_target(int target, int boost)
{
    static int reached, before, last;
    int gap = target - boost, both, falling = target < last - 1;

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

static void sum_up(void)
{
    int i, row, v, boost, speed, has_boost, has_speed, what;

    has_boost = number(0, &boost) == GOOD;
    has_speed = number(2, &speed) == GOOD;
    for (i = 0; i < chosen_rows; ++i) {
        row = order[i];
        what = sums[row].what;
        if (number(row, &v) != GOOD) continue;
        if (what == LOWEST_FAST && (!has_speed || speed < FAST)) continue;
        if ((what == LOWEST_BOOST || what == HIGHEST_BOOST) && (!has_boost || boost < UNDER_BOOST)) continue;
        if (what == BELOW_TARGET && (!has_boost || (v = below_target(v, boost)) < 0)) continue;
        if (sum[row].seen && (what == HIGHEST || what == HIGHEST_BOOST || what == BELOW_TARGET ? v <= sum[row].value : v >= sum[row].value)) continue;
        sum[row].seen = 1;
        sum[row].value = v;
        sum[row].speed = has_speed ? speed : -1;
    }
}

/* the plugin writes the car's clock as 2026-12-24 20:15 */
static int read_clock(char *to)
{
    int f = open(clock_path, 0), n;

    if (f < 0) return 0;
    n = read(f, to, 16);
    close(f);
    to[16] = 0;
    return n == 16 && to[0] == '2' && to[4] == '-' && to[13] == ':';
}

static void write_summary(void)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static char began[20];
    char text[1024], *to = text;
    int i, row, month, f, s = (log_ended - log_started) / 1000;

    if (!*summary_path) return;
    if (!began[0] && !read_clock(began)) began[0] = 0;
    month = began[0] ? (began[5] - '0') * 10 + began[6] - '1' : 0;
    if (began[0] && month >= 0 && month < 12) {
        to += sprintf(to, "%.10s_%.2s%.2s\n", began, began + 11, began + 14);
        to += sprintf(to, "%d %.3s %.5s, ", (began[8] - '0') * 10 + began[9] - '0', months + month * 3, began + 11);
    } else {
        to += sprintf(to, "-\n");
    }
    to += s < 60 ? sprintf(to, "%d s", s) : sprintf(to, "%d min", (s + 30) / 60);
    if (sum[0].seen) { to += sprintf(to, ", "); to += add_number(to, 0, sum[0].value); to += sprintf(to, " psi"); }
    to += sprintf(to, "\n");
    for (i = 0; i < chosen_rows; ++i) {
        row = order[i];
        if (!sum[row].seen) continue;
        to += sprintf(to, "%s: ", sums[row].name);
        to += add_number(to, row, sum[row].value);
        if (rows[row].unit[0]) to += sprintf(to, " %s", rows[row].unit);
        if (!row && sum[row].speed >= 0) to += sprintf(to, " at %d rpm", sum[row].speed);
        to += sprintf(to, "\n");
    }
    if ((f = open(summary_path, WRITE_NEW, 0644)) < 0) return;
    write(f, text, to - text);
    close(f);
}

static void write_log(void)
{
    int n = kept_bytes;

    log_written = ms();
    if (!n) return;
    if (log_file < 0) log_file = open(log_path, ADD_TO, 0644);
    if (log_file < 0 || write(log_file, kept, n) != n) { LOG("# the log could not be written\n"); end_log(LOG_FULL); return; }
    kept_bytes = 0;
    write_summary();
    if ((log_bytes += n) >= MAX_LOG) { LOG("# the log is full\n"); end_log(LOG_FULL); }
}

/* writes what is in memory, unless the whole log is just a slip */
static void save_log(void)
{
    if (log_bytes || log_ended - log_started >= SHORTEST_LOG) write_log();
}

static void record(int on)
{
    if (!on && recording) {
        save_log();
        end_log(NOT_RECORDING);
        if (!log_bytes) has_header = 0;
    }
    if (!on || recording) return;
    recording = *log_path && log_bytes < MAX_LOG ? RECORDING : LOG_FULL;
    log_written = ms();
}

static void add_to_log(void)
{
    char *to = kept + kept_bytes;
    long t;
    int i, v;

    if (recording != RECORDING) return;
    if (!has_header) log_started = ms();
    t = ms() - log_started;
    if (!has_header) {
        to += sprintf(to, "Time (s)");
        for (i = 0; i < chosen_rows; ++i) to += sprintf(to, rows[order[i]].unit[0] ? ",%s (%s)" : ",%s", rows[order[i]].name, rows[order[i]].unit);
        to += sprintf(to, "\n");
        has_header = 1;
    }
    to += sprintf(to, "%ld.%02ld", t / 1000, t % 1000 / 10);
    for (i = 0; i < chosen_rows; ++i) {
        to += sprintf(to, ",");
        if (number(order[i], &v) == GOOD) to += add_number(to, order[i], v);
    }
    to += sprintf(to, "\n");
    kept_bytes = to - kept;
    log_ended = ms();
    sum_up();
    if (kept_bytes > KEEP - 512 || ms() - log_written >= WRITE_EVERY * 1000) write_log();
}
