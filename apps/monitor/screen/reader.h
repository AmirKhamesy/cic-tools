/* the reader, the settings file and the list of logs: everything that goes through files */

#define PAGE_BYTES 4096 /* what the reader writes, in one piece */
#define TELL_EVERY 1000 /* ms, so it knows we are there */
#define QUIET 25000 /* ms without a new page, then it is started again. A busy iDrive can hold it up for long */
#define MAX_READERS 5 /* in a row, one that works for a minute starts the count again */
#define WORKS_WELL 60000
#define ROOM_KNOWN 2000 /* ms after the start of a recording, then "log full" is about this one */
#define AT_ONCE 10000 /* full this soon means there is no room for another log */
#define WRITE_NEW 0x301 /* write only, create, truncate */
#define WRITE_OVER 0x101 /* write only, create */
#define LIST_WAIT 15000 /* ms, a stick that does not answer does not hold up the list */

static const char *files, *reader, *app;
static char read_script[MAX_PATH], our_script[MAX_PATH], stick_folder[MAX_PATH];
static char id; /* of the reader that may run */
static int readers, reader_over, touched, new_status; /* touched: the owner may have changed something */
static char most_digit = '0', list_digit = '0';
static long heard, reader_since;

static const char *path(const char *folder, const char *name)
{
    static char to[MAX_PATH + 20];
    add(add(to, folder), name);
    return to;
}

static int read_file(const char *name, char *to, int most) /* as a text, returns its length */
{
    int fd = open(name, 0), n = 0;
    if (fd >= 0) { n = read(fd, to, most - 1); close(fd); }
    to[n > 0 ? n : 0] = 0;
    return n > 0 ? n : 0;
}

static int write_file(const char *name, int how, const void *from, int n)
{
    int fd = open(name, how, 0644), done;
    if (fd < 0) return -1;
    done = write(fd, from, n);
    close(fd);
    return done == n ? 0 : -1;
}

static char next_digit(char c) { return c == '9' ? '0' : c + 1; }

static void tell_reader(char who)
{
    static char count = '0';
    char want[5];
    count = next_digit(count);
    want[0] = who; want[1] = count; want[2] = recording ? 'R' : '-'; want[3] = most_digit; want[4] = list_digit;
    write_file(path(reader, ".want"), WRITE_OVER, want, sizeof want);
}

/* what is on the screen, what to log and a full stop. 1 = it is new */
static int write_lists(void)
{
    static char last[PAGE_BYTES];
    char now[PAGE_BYTES], *e = now;
    int i, n = 0;
    for (i = 0; i < layouts[layout].n; ++i) {
        e = add(add(e, i ? "," : ""), values[shown[i]].key);
        if (second[i] >= 0) e = add(add(e, ","), values[second[i]].key);
    }
    if (warm_up && !warm_decided && !warming) e = add(e, ",oil"); /* it picks the deck */
    e = add(e, "\n");
    if (all_logged() == VALUES) e = add(e, "all");
    else for (i = 0; i < VALUES; ++i) if (logged[i]) e = add(add(e, n++ ? "," : ""), values[i].key);
    e = add(e, "\n.\n");
    if (same(now, last)) return 0;
    add(last, now);
    write_file(path(reader, ".list"), WRITE_NEW, now, (int)(e - now));
    list_digit = next_digit(list_digit);
    return 1;
}

static void start_reader(void)
{
    static char name[2];
    char *argv[] = {"ksh", read_script, name, 0};
    if (!id) read_file(path(reader, ".txt"), name, sizeof name); /* the last reader may still be busy, this one gets another id */
    id = name[0] = name[0] >= 'a' && name[0] < 'z' ? name[0] + 1 : 'a';
    ++readers;
    reader_since = heard = ms();
    write_lists();
    tell_reader(id);
    run_script(argv);
    NOTE("reader %s", name);
}

static void tell_choice(void) /* after a turn or a press */
{
    static int told;
    int news = write_lists();
    if (reset_most) { reset_most = 0; most_digit = next_digit(most_digit); news = 1; }
    if (recording != told) { told = recording; news = 1; NOTE("recording %s", recording ? "on" : "off"); }
    if (news) tell_reader(id);
}

static void end_recording(const char *why)
{
    if (recording) { touched = 1; NOTE("recording ended: %s", why ? why : "no reader"); }
    recording = 0;
    trouble = why;
    new_status = 1;
}

static void keep_reader(void)
{
    static long told;
    if (reader_over) return;
    if (due(&told, TELL_EVERY)) tell_reader(id);
    if (ms() - heard < QUIET) return;
    NOTE("the reader is quiet");
    if (readers < MAX_READERS) { start_reader(); return; }
    reader_over = 1;
    live = 0;
    status = "Nothing reads the car. Close the monitor and open it again";
    end_recording(0);
}

static int whole(const char *s, int *to) /* 1 = it is a number */
{
    int minus = *s == '-', v = 0;
    if (minus) ++s;
    if (!digit(*s)) return 0;
    for (; digit(*s); ++s) v = v * 10 + *s - '0';
    *to = minus ? -v : v;
    return 1;
}

static const char *take_status(const char *s)
{
    static char now[80];
    char text[80];
    int n, full = 0;
    for (n = 0; *s && *s != '\n'; ++s) {
        if (starts(s, ", recording")) { s += 10; continue; } /* we show that ourselves */
        if (starts(s, ", log full")) { full = 1; s += 9; continue; }
        if (n < (int)sizeof text - 1) text[n++] = *s;
    }
    text[n] = 0;
    if (!same(text, now) || status != now) { add(now, text); status = now; new_status = 1; NOTE("reader: %s", now); }
    if (full && recording && ms() - rec_asked > ROOM_KNOWN)
        end_recording(ms() - rec_asked < AT_ONCE ? "No room for another log, copy them to a USB stick" : "This log is full, record a new one");
    live = starts(now, "Live");
    if (!same(now, "Live")) running_since = 0; else if (!running_since) running_since = ms() + 1;
    return *s ? s + 1 : s;
}

/* id, count, + or . when the reader ends, its status, then "key now lowest highest" on each line. 1 = there was a new page */
static int take_page(void)
{
    static char page[PAGE_BYTES + 1], count;
    const char *s = page;
    int v, i;
    if (!readers || reader_over) return 0;
    memset(page, 0, sizeof page);
    if (read_file(path(reader, ".txt"), page, sizeof page) != PAGE_BYTES) return 0;
    if (page[0] != id || page[1] == count || page[1] != page[PAGE_BYTES - 1]) return 0;
    count = page[1];
    heard = ms();
    if (heard - reader_since > WORKS_WELL) readers = 1;
    while (*s && *s++ != '\n') ;
    s = take_status(s);
    for (i = 0; i < VALUES; ++i) if (readings[i].state == HERE) readings[i].state = NOT_YET;
    while (*s) {
        struct reading *r = &readings[(v = find_value(s)) < 0 ? 0 : v];
        const char *now = next_word(s), *most = next_word(next_word(now));
        while (*s && *s++ != '\n') ;
        if (v < 0) continue;
        r->state = *now == 'x' ? NOT_IN_CAR : NOT_YET;
        if (!whole(now, &r->now)) continue;
        r->state = HERE;
        if (!whole(most, &r->most)) r->most = r->now;
        r->now = in_unit(change[v], r->now);
        r->most = in_unit(change[v], r->most);
    }
    if (page[2] != '.') return 1;
    NOTE("the reader ended");
    reader_over = 1;
    end_recording(0);
    return 1;
}

static void load_settings(void)
{
    static char text[SETTINGS_BYTES];
    int n = read_file(path(app, "/screen.txt"), text, sizeof text);
    read_settings(text);
    NOTE("settings: %d bytes, layout %s", n, layouts[layout].name);
}

static void save_settings(void) /* a full disk or a power loss leaves the old ones */
{
    char text[SETTINGS_BYTES], to[MAX_PATH];
    int n = write_settings(text), rc;
    changed = 0;
    add(to, path(app, "/screen.txt"));
    rc = write_file(path(app, "/screen.new"), WRITE_NEW, text, n);
    if (rc == 0) rc = rename(path(app, "/screen.new"), to);
    else unlink(path(app, "/screen.new"));
    NOTE("settings saved, rc=%d", rc);
}

static long list_until;

static void open_list(void) /* screen.sh looks for the logs, the program never waits for the stick */
{
    static char *argv[] = {"ksh", our_script, "list", 0};
    unlink(path(files, ".logs"));
    run_script(argv);
    screen = LOGS;
    listing = 1;
    nlogs = log_focus = log_top = 0;
    list_until = ms() + LIST_WAIT;
}

static int take_list(void) /* 1 = there is more in it */
{
    static char text[16384];
    static long looked;
    static int had;
    int n;
    if (!due(&looked, 200)) return 0;
    n = read_file(path(files, ".logs"), text, sizeof text);
    if (n != had || ms() > list_until) {
        had = n;
        read_list(text);
        if (n == sizeof text - 1 || ms() > list_until) listing = 0;
        return 1;
    }
    return 0;
}

static void lay_out_paths(const char *usb)
{
    add(add(read_script, app), "/read.sh");
    add(add(our_script, app), "/screen.sh");
    add(add(stick_folder, usb), "/MONITOR-LOGS/");
    stick_logs = stick_folder;
}
