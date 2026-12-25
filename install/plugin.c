/* HMI plugin: starts the boot script and adds the CIC Tools page to the Multimedia menu */
#define BASE "/mnt/hbdebug/cic-tools"
#define SCRIPT BASE "/start.sh"
#define SWITCH BASE "/switch.sh"
#define OPEN BASE "/open.sh"
#define READ_ENGINE BASE "/apps/monitor/read.sh"
/* the reader writes: id, count, + or . for the last one, status, a line for each row, count as the last byte */
#define VALUES_FILE "/tmp/cictools-monitor.txt"
#define VALUES_BYTES 1024
/* we write: id of the reader that may run, count, R while Record log is on, page events */
#define WANT_FILE "/tmp/cictools-monitor.want"
#define WANT_BYTES 32
#define NO_READER '-'
#define EVENTS_AT 3
/* the rows on the Monitor page in their order: a letter for each, a is the first of row_names. - fills it up */
#define CHOICE_FILE BASE "/apps/monitor/rows"
#define NO_ROW '-'
/* we write the car's date and time for the reader: 2026-12-24 20:15 */
#define CLOCK_FILE "/tmp/cictools-monitor.clock"
#define CLOCK_BYTES 16
/* logs.sh explains its list. It keeps it up to date while WATCH_FILE has its id, and puts the summaries of the stick's logs */
/* in RAM, so we never wait for the stick. Their names start with u */
#define LIST_LOGS BASE "/apps/monitor/logs.sh"
#define LOGS_FILE "/tmp/cictools-logs.txt"
#define WATCH_FILE "/tmp/cictools-logs.watch"
#define STICK_SUMS "/tmp/cictools-"
#define LOG_FOLDER BASE "/apps/monitor/logs/"
/* sync.sh writes how it goes, with a full stop in front when it is done */
#define COPY_LOGS BASE "/apps/monitor/sync.sh"
#define COPY_FILE "/tmp/cictools-sync.txt"
#define STICK_MENU "/fs/usb0/APPS/install/run.sh"
#define VERSION_FILE BASE "/version"
#define VOLUME_OFF BASE "/apps/volume/off"
#define VOLUME_MODERN BASE "/apps/volume/modern"
#define TRIES BASE "/state/menu" /* starts left to try the page */
#define SHELL "/bin/ksh"
#define NULL_DEVICE "/dev/null"
#define RAN_MARK "/tmp/cictools-plugin-ran" /* in RAM: create ran this start */
#define LOAD_MARK "/tmp/cictools-plugin-loaded" /* in RAM: the library was loaded this start */
#define EXISTS 0
#define READABLE 4
#define READ_ONLY 0
#define READ_WRITE 2
#define WRITE_NEW 0x301 /* write only, create, truncate */
#define WRITE_OVER 0x101 /* write only, create */
#define MARK_MODE 0644
#define NO_TRIES_LEFT 'x'
#define BIND_NOW 2
#define STD_FDS 3
#define NEW_GROUP 0
#define SET_GROUP 0x1
#define SET_SIGMASK 0x2
#define SET_SIGDEF 0x4
#define NO_ZOMBIE 0x2000
#define INHERIT_BYTES 88
#define APP_BYTES 512 /* more than BMW's PluginApp needs */
#define TEXT_BYTES 48
#define CHECK_MS 300
#define VALUES_QUIET (10 * 1000 / CHECK_MS)
#define MAX_ROWS 40
#define MAX_LOGS 30
#define NAME_BYTES 16
#define LIST_BYTES (MAX_LOGS * (NAME_BYTES + TEXT_BYTES) + TEXT_BYTES + 8)
#define LIST_QUIET (10 * 1000 / CHECK_MS)
#define WATCH_MS 1000 /* once the list is there */
#define COPY_QUIET (90 * 1000 / CHECK_MS)
#define MAX_READERS 5 /* started again this often while the page is open */

/* the numbers in CicTools.xml */
enum { TOOLS_PAGE = 10, VOLUME_PAGE = 20, LOOK_PAGE = 30, MONITOR_PAGE = 50, CHOOSE_PAGE = 80, LOGS_PAGE = 250, LOG_PAGE = 260 };
enum { SWITCH_VOLUME = 101, OPEN_MENU = 103, PICK_CLASSIC = 122, PICK_MODERN = 125 };
enum { PICK_VALUE = 110, SWITCH_LOG = 118, PRESS_COPY = 241, PICK_LOG = 244, PRESS_GRAPHS = 272 };
enum { VOLUME_ON = 111, VOLUME_TEXT = 112, VERSION_TEXT = 113, VOLUME_LINK = 114, LOOK_LINK = 115, OPEN_TEXT = 116 };
enum { CLASSIC_ON = 131, CLASSIC_TEXT = 132, MODERN_ON = 133, MODERN_TEXT = 134 };
enum { MONITOR_LINK = 135, MONITOR_STATUS = 136, CHOOSE_LINK = 137, LOG_TEXT = 138 };
enum { CAR_CLOCK = 240, LOGS_LINK = 246, COPY_TEXT = 247, LOGS_LIST = 248, LOG_LIST = 249 };
enum { STICK_TEXT = 270, GRAPHS_TEXT = 271, COPY_ON = 273, GRAPHS_ON = 274 };
/* the rows of apps/monitor, in its order */
enum { BOOST = 141, BOOST_TARGET = 142, ENGINE_SPEED = 143, COOLANT = 144, OIL = 145, OIL_PRESSURE = 146, INTAKE_AIR = 147 };
enum { CHARGE_AIR = 148, GEARBOX = 149, FUEL_RAIL = 150, AIR_FUEL = 151, TIMING = 152, BATTERY = 153 };
#define ROWS (BATTERY - BOOST + 1)
/* one for each row, counting up from here */
enum { EACH_VISIBLE = 161, EACH_CHOSEN = 181, EACH_CHOOSE = 201, EACH_NAME = 221 };
#define ON_FOCUS 1
#define ON_VISIBLE 11
#define FOCUS_KEY 4 /* where the event says yes or no */
#define VISIBLE_KEY 23

int access(const char *path, int mode);
int open(const char *path, int flags, ...);
int read(int fd, void *to, unsigned int bytes);
int write(int fd, const void *from, unsigned int bytes);
long lseek(int fd, long at, int from);
int fsync(int fd);
int close(int fd);
void *dlopen(const char *path, int mode);
void *dlsym(void *library, const char *name);
int spawn(const char *path, int fd_count, const int fd_map[], const void *inherit, char *const argv[], char *const envp[]);
extern char **environ;

/* the CIC's struct inheritance */
struct inheritance {
    unsigned int flags;
    int pgroup;
    unsigned int sigmask[2];
    unsigned int sigdefault[2];
    unsigned char rest[INHERIT_BYTES - 24];
};

/* what HmiMain looks up by name */
struct plugin_info {
    unsigned long unused[3];
    void *(*create)(void *dispatcher, const char *name, const void *dependencies, const void *parameters);
    void (*destroy)(void *app);
};

/* BMW's Delegate: HmiMain calls call(object, parcel) */
struct delegate {
    void *object;
    int (*call)(void *object, const void *parcel);
};

/* BMW's Runnable: HmiMain calls run(task) and never frees it */
struct task {
    void *const *functions;
};

/* BMW's Variant with a yes or no, or a text */
struct cell {
    void **functions;
    union {
        unsigned char yes;
        void *string;
    };
};

/* BMW's functions, found by name */
static struct {
    void *(*allocate)(unsigned int bytes);
    void (*make_string)(void *string, const char *text);
    void (*free_string)(void *string);
    void (*make_app)(void *app, void *dispatcher, void *name, const void *dependencies, const void *parameters);
    void (*on_action)(void *app, unsigned int action, const struct delegate *to);
    void (*on_event)(void *app, unsigned int page, unsigned int event, const struct delegate *to);
    void (*set_bool)(void *app, unsigned int model, int on);
    void (*set_text)(void *app, unsigned int model, const char *text);
    void (*run_later)(void *app, const struct task *task, unsigned int ms);
    struct cell **(*cell_at)(void *map, const unsigned int *key);
    void (*on_event_map)(void *app, unsigned int page, unsigned int event, const struct delegate *to);
    void (*set_list)(void *app, unsigned int model, const void *table);
    void (*make_map)(void *map, int blocks);
    void (*clear_map)(void *map);
    void (*make_table)(void *table, void *map, unsigned int columns);
    void (*make_wide_string)(void *string, const unsigned short *text);
    unsigned int (*parcel_size)(const void *parcel);
    const unsigned char *(*parcel_byte)(const void *parcel, unsigned int at);
    void **text_cell;
    void (*on_data)(void *app, unsigned int request, const struct delegate *to);
    void (*want_data)(void *app, unsigned int request, int on);
    void (*make_time)(void *time);
    int (*read_time)(const void *parcel, void *time);
    void (*split_time)(const void *time, unsigned char *day, unsigned char *month, unsigned short *year, unsigned char *hour,
                       unsigned char *minute, unsigned char *second);
} bmw;

static const struct look {
    unsigned int action, on, text;
    char *name, *link, *option; /* the row, the row that opens the list, what switch.sh calls it */
} looks[] = {
    { PICK_CLASSIC, CLASSIC_ON, CLASSIC_TEXT, "Classic", "Look: Classic", "classic" },
    { PICK_MODERN, MODERN_ON, MODERN_TEXT, "Modern", "Look: Modern", "modern" },
};
#define LOOKS (sizeof looks / sizeof looks[0])

static const char *const row_names[ROWS] = {
    "Boost", "Boost target", "Engine speed", "Coolant", "Oil temperature", "Oil pressure", "Intake air",
    "Charge air", "Gearbox", "Fuel rail", "Air fuel ratio", "Ignition timing", "Battery",
};
static char choice[ROWS + 1]; /* what is in CHOICE_FILE, the reader gets it too */

static void *page_app;
static const struct look *look;
static int started, volume_on;

static struct {
    int open, checking, quiet, readers, events, recording;
    char id, count, seen, event[WANT_BYTES - EVENTS_AT - 1], line[ROWS + 1][TEXT_BYTES];
} monitor;

struct rows {
    char text[MAX_ROWS][TEXT_BYTES];
    int count;
};

static struct {
    struct rows list, page;
    char name[MAX_LOGS][NAME_BYTES]; /* the file of each row, without its ending */
    int watching, listing, copying, checking, quiet, told; /* told: the button says how the last copy ended */
    int to_copy; /* logs that are not on the stick yet, -1 without a stick */
    char id;
} logs;

static void mark(const char *path)
{
    int fd = open(path, WRITE_NEW, MARK_MODE);
    if (fd >= 0)
        close(fd);
}

/* runs when the library is loaded, before create */
__attribute__((visibility("hidden"))) void on_load(void)
{
    mark(LOAD_MARK);
}

/* shares nothing with HmiMain: own process group, default signals, only /dev/null open */
static void run_script(char *const argv[])
{
    struct inheritance how = { 0 };
    int fds[STD_FDS];
    int fd;

    if (access(argv[1], READABLE) != 0)
        return;
    fd = open(NULL_DEVICE, READ_WRITE);
    if (fd < 0)
        return;
    fds[0] = fds[1] = fds[2] = fd;
    how.flags = SET_GROUP | SET_SIGMASK | SET_SIGDEF | NO_ZOMBIE;
    how.pgroup = NEW_GROUP;
    how.sigdefault[0] = how.sigdefault[1] = ~0U;
    spawn(SHELL, STD_FDS, fds, &how, argv, environ);
    close(fd);
}

/* uses up a try first, so a page that crashes the iDrive stops coming back */
static int may_show_page(void)
{
    char left = 0;
    int show, saved = 0;
    int fd = open(TRIES, READ_WRITE);

    if (fd < 0)
        return 0;
    if (read(fd, &left, 1) != 1)
        left = 0;
    show = left >= '1' && left <= '9';
    if (show || left == '0') {
        left = show ? left - 1 : NO_TRIES_LEFT;
        saved = lseek(fd, 0, 0) == 0 && write(fd, &left, 1) == 1 && fsync(fd) == 0;
    }
    close(fd);
    return show && saved;
}

static int find_bmw(void)
{
    static const struct {
        const char *name;
        void **to;
    } wanted[] = {
        { "_Znwj", (void **)&bmw.allocate },
        { "_ZN3bmw11BasicStringIcEC1EPKc", (void **)&bmw.make_string },
        { "_ZN3bmw11BasicStringIcED1Ev", (void **)&bmw.free_string },
        { "_ZN3bmw9PluginAppC1ERNS_11IDispatcherENS_11BasicStringIcEERKNS_6BundleES7_", (void **)&bmw.make_app },
        { "_ZN3bmw9PluginApp10addHandlerEjRKNS_8DelegateIbRKNS_6ParcelEvvvEE", (void **)&bmw.on_action },
        { "_ZN3bmw9PluginApp10addHandlerEjjRKNS_8DelegateIbRKNS_6ParcelEvvvEE", (void **)&bmw.on_event },
        { "_ZN3bmw9PluginApp11updateModelEjb", (void **)&bmw.set_bool },
        { "_ZN3bmw9PluginApp11updateModelEjPKc", (void **)&bmw.set_text },
        { "_ZN3bmw9PluginApp4postEPNS_8RunnableEj", (void **)&bmw.run_later },
        { "_ZN3bmw3MapIjNS_7VariantEEixERKj", (void **)&bmw.cell_at },
        { "_ZN3bmw9PluginApp17addHandlerWithMapEjjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE", (void **)&bmw.on_event_map },
        { "_ZN3bmw9PluginApp11updateModelEjRKNS_13DataTableBaseE", (void **)&bmw.set_list },
        { "_ZN3bmw3MapIjNS_7VariantEEC1Ei", (void **)&bmw.make_map },
        { "_ZN3bmw3MapIjNS_7VariantEE9removeAllEv", (void **)&bmw.clear_map },
        { "_ZN3bmw13DataTableBaseC2EPNS_3MapIjNS_7VariantEEEj", (void **)&bmw.make_table },
        { "_ZN3bmw11BasicStringItEC1EPKt", (void **)&bmw.make_wide_string },
        { "_ZNK3bmw6Parcel4sizeEv", (void **)&bmw.parcel_size },
        { "_ZN3bmw6ParcelixEj", (void **)&bmw.parcel_byte },
        { "_ZTVN3bmw7Variant15ObjectContainerINS_11BasicStringItEEEE", (void **)&bmw.text_cell },
        { "_ZN3bmw9PluginApp20addDataUpdateHandlerEjRKNS_8DelegateIbRKNS_6ParcelEvvvEE", (void **)&bmw.on_data },
        { "_ZN3bmw9PluginApp18activateDataUpdateEjb", (void **)&bmw.want_data },
        { "_ZN3bmw8DateTimeC1Ev", (void **)&bmw.make_time },
        { "_ZNK3bmw6Parcel12readDateTimeERNS_8DateTimeE", (void **)&bmw.read_time },
        { "_ZNK3bmw8DateTime11getDateTimeERhS1_RtS1_S1_S1_", (void **)&bmw.split_time },
    };
    void *program = dlopen(0, BIND_NOW);
    unsigned int i;

    if (!program)
        return 0;
    for (i = 0; i < sizeof wanted / sizeof wanted[0]; ++i)
        if (!(*wanted[i].to = dlsym(program, wanted[i].name)))
            return 0;
    return 1;
}

static void show_version(void *app)
{
    static const char label[] = "Version ";
    char text[32];
    int at, got = 0;
    int fd = open(VERSION_FILE, READ_ONLY);

    for (at = 0; label[at]; ++at)
        text[at] = label[at];
    if (fd >= 0) {
        got = read(fd, text + at, sizeof text - 1 - at);
        close(fd);
    }
    for (got = got > 0 ? at + got : at; at < got && text[at] >= ' ' && text[at] <= '~'; ++at)
        ;
    text[at] = 0;
    bmw.set_text(app, VERSION_TEXT, text);
}

static int stick_there(void *app)
{
    int there;

    if (logs.copying) { /* asking a busy stick would hold up the iDrive */
        bmw.set_text(app, OPEN_TEXT, "Copying logs to the stick");
        return 0;
    }
    there = access(STICK_MENU, EXISTS) == 0;
    bmw.set_text(app, OPEN_TEXT, there ? "USB stick plugged in: open its menu" : "No USB stick plugged in");
    return there;
}

static void show_look(void)
{
    const struct look *l;

    for (l = looks; l < looks + LOOKS; ++l) {
        bmw.set_text(page_app, l->text, l->name);
        bmw.set_bool(page_app, l->on, l == look);
    }
    bmw.set_text(page_app, LOOK_LINK, look->link);
}

static void copy_text(char *to, const char *from, int bytes)
{
    int i;

    for (i = 0; i < bytes - 1 && from[i]; ++i)
        to[i] = from[i];
    to[i] = 0;
}

static int length(const char *text)
{
    int n = 0;

    while (text[n])
        ++n;
    return n;
}

static void add_text(char *to, const char *from, int bytes)
{
    int n = length(to);

    copy_text(to + n, from, bytes - n);
}

static int same_text(const char *a, const char *b)
{
    for (; *a && *a == *b; ++a, ++b)
        ;
    return *a == *b;
}

static void no_op(void *task)
{
}

/* the last page events, apps/monitor logs them */
static void note_event(char what)
{
    if (monitor.events == sizeof monitor.event - 1)
        monitor.events = 0;
    monitor.event[monitor.events++] = what;
    monitor.event[monitor.events] = 0;
}

/* the reader stops when its id is gone or the count stands still */
static void tell_reader(char id)
{
    char want[WANT_BYTES] = { 0 };
    int i;
    int fd = open(WANT_FILE, WRITE_OVER, MARK_MODE);

    if (fd < 0)
        return;
    monitor.count = monitor.count >= '0' && monitor.count < '9' ? monitor.count + 1 : '0';
    want[0] = id;
    want[1] = monitor.count;
    want[2] = monitor.recording ? 'R' : '-';
    for (i = 0; monitor.event[i]; ++i)
        want[i + EVENTS_AT] = monitor.event[i];
    write(fd, want, sizeof want);
    close(fd);
}

static void start_reader(void)
{
    static char id[2];
    static char *argv[] = { "ksh", READ_ENGINE, id, choice, 0 };

    monitor.id = monitor.id >= 'a' && monitor.id < 'z' ? monitor.id + 1 : 'a';
    id[0] = monitor.id;
    monitor.quiet = 0;
    ++monitor.readers;
    tell_reader(monitor.id);
    run_script(argv);
}

static void show_line(int i, const char *text)
{
    if (same_text(monitor.line[i], text))
        return;
    copy_text(monitor.line[i], text, TEXT_BYTES);
    bmw.set_text(page_app, i ? BOOST + i - 1 : MONITOR_STATUS, monitor.line[i]);
}

static int chosen(void)
{
    int i, n = 0;

    for (i = 0; i < ROWS; ++i)
        n += choice[i] != NO_ROW;
    return n;
}

/* where a row is shown, ROWS when it is not */
static int place_of(int row)
{
    int i;

    for (i = 0; i < ROWS && choice[i] != 'a' + row; ++i)
        ;
    return i;
}

/* shows what the reader wrote: 0 nothing new, 1 new, 2 it was the last one. The chosen rows go to the top in their order */
static int take_values(void)
{
    char page[VALUES_BYTES], line[TEXT_BYTES];
    int i, at = 4, k, got, place;
    int fd = open(VALUES_FILE, READ_ONLY);

    if (fd < 0)
        return 0;
    got = read(fd, page, sizeof page);
    close(fd);
    if (got != sizeof page || page[0] != monitor.id || page[1] != page[sizeof page - 1] || page[1] == monitor.seen)
        return 0;
    monitor.seen = page[1];
    for (i = 0; i <= ROWS; ++i) {
        for (k = 0; at < VALUES_BYTES - 1 && page[at] && page[at] != '\n'; ++at)
            if (k < TEXT_BYTES - 1)
                line[k++] = page[at];
        line[k] = 0;
        if (page[at] != '\n')
            break;
        ++at;
        place = i ? place_of(i - 1) : -1;
        if (place < ROWS)
            show_line(place + 1, line);
    }
    return page[2] == '.' ? 2 : 1;
}

static void check_engine(void *task)
{
    int news;

    monitor.checking = 0;
    if (!monitor.open) {
        tell_reader(NO_READER);
        return;
    }
    if (!monitor.readers) {
        start_reader();
    } else {
        tell_reader(monitor.id);
        news = take_values();
        if (news == 2)
            return;
        if (news) {
            monitor.quiet = 0;
        } else if (++monitor.quiet > VALUES_QUIET) {
            if (monitor.readers >= MAX_READERS) {
                tell_reader(NO_READER);
                show_line(0, "Stopped. Open this page again");
                return;
            }
            start_reader();
        }
    }
    monitor.checking = 1;
    bmw.run_later(page_app, task, CHECK_MS);
}

static void leave_monitor(void)
{
    if (monitor.open)
        tell_reader(NO_READER);
    monitor.open = 0;
}

/* one of our own pages came after it, so the log is done too */
static void end_monitor(void)
{
    monitor.recording = 0;
    leave_monitor();
}

static void show_log_switch(void)
{
    bmw.set_text(page_app, LOG_TEXT, monitor.recording ? "Record log: on" : "Record log: off");
}

/* the reader writes it, to the hard disk. Off again when the page is left for another one of ours */
static int on_switch_log(void *app, const void *parcel)
{
    monitor.recording = !monitor.recording;
    show_log_switch();
    if (monitor.open && monitor.readers)
        tell_reader(monitor.id);
    return 1;
}

static void leave_logs(void);

static int on_monitor_page(void *app, const void *parcel)
{
    static void *const functions[] = { (void *)no_op, (void *)no_op, (void *)check_engine };
    static const struct task check = { functions };
    int i, there, rows = chosen();

    leave_logs();
    note_event('F');
    if (!monitor.open || !monitor.checking)
        monitor.readers = 0;
    there = access(READ_ENGINE, READABLE) == 0;
    monitor.open = there && rows;
    copy_text(monitor.line[0], !there ? "Not installed. Pick it in the USB menu" : rows ? "Connecting to the car" : "Nothing chosen", TEXT_BYTES);
    bmw.set_text(app, CHOOSE_LINK, "Choose values");
    bmw.set_text(app, LOGS_LINK, "Logs");
    show_log_switch();
    for (i = 0; i < ROWS; ++i)
        bmw.set_bool(app, EACH_VISIBLE + i, i < rows);
    for (i = 0; i <= ROWS; ++i)
        bmw.set_text(app, i ? BOOST + i - 1 : MONITOR_STATUS, monitor.line[i]);
    if (monitor.open && !monitor.checking) {
        monitor.checking = 1;
        bmw.run_later(app, &check, CHECK_MS);
    }
    return 1;
}

/* the same event with its details, right after on_monitor_page. key is where the yes or no is */
static int on_monitor_detail(void *key, const void *map)
{
    const unsigned int *k = key;
    struct cell **value = bmw.cell_at((void *)map, k);
    int yes;

    if (!*value) {
        note_event('?');
        return 1;
    }
    yes = (*value)->yes;
    note_event(*k == VISIBLE_KEY ? yes ? 'V' : 'v' : yes ? 'Y' : 'n');
    if (*k == VISIBLE_KEY && !yes)
        leave_monitor();
    else if (*k == VISIBLE_KEY && !monitor.open)
        on_monitor_page(page_app, 0); /* something covered it */
    else if (*k == FOCUS_KEY && !yes)
        leave_monitor();
    return 1;
}

/* only boost until the owner chooses. A letter that makes no sense is left out */
static void load_choice(void)
{
    char saved[ROWS];
    int i, n = 0, got = 0;
    int fd = open(CHOICE_FILE, READ_ONLY);

    if (fd >= 0) {
        got = read(fd, saved, ROWS);
        close(fd);
    }
    for (i = 0; i < ROWS; ++i)
        choice[i] = NO_ROW;
    for (i = 0; i < got; ++i)
        if (saved[i] >= 'a' && saved[i] < 'a' + ROWS && place_of(saved[i] - 'a') == ROWS)
            choice[n++] = saved[i];
    if (!n && (got < 1 || saved[0] != NO_ROW))
        choice[0] = 'a';
}

/* a chosen row has its place in front of its name */
static void show_choice(void)
{
    char text[TEXT_BYTES];
    int i, at, place;

    for (i = 0; i < ROWS; ++i) {
        at = 0;
        place = place_of(i) + 1;
        if (place <= ROWS) {
            if (place > 9)
                text[at++] = '1';
            text[at++] = '0' + place % 10;
            text[at++] = '.';
            text[at++] = ' ';
        }
        copy_text(text + at, row_names[i], sizeof text - at);
        bmw.set_text(page_app, EACH_NAME + i, text);
        bmw.set_bool(page_app, EACH_CHOSEN + i, place <= ROWS);
    }
}

static int on_choose_page(void *app, const void *parcel)
{
    end_monitor();
    show_choice();
    return 1;
}

/* a new row goes to the end, taking one away moves the later ones up */
static int on_choose(void *picked, const void *parcel)
{
    int row = (const char *const *)picked - row_names;
    int i = place_of(row), fd;

    if (i == ROWS) {
        choice[chosen()] = 'a' + row;
    } else {
        for (; i < ROWS - 1; ++i)
            choice[i] = choice[i + 1];
        choice[ROWS - 1] = NO_ROW;
    }
    show_choice();
    for (i = 1; i <= ROWS; ++i)
        monitor.line[i][0] = 0; /* the rows move */
    fd = open(CHOICE_FILE, WRITE_NEW, MARK_MODE);
    if (fd >= 0) {
        write(fd, choice, ROWS);
        close(fd);
    }
    return 1;
}

static int on_pick_nothing(void *app, const void *parcel)
{
    return 1;
}

static struct cell *make_cell(const char *text)
{
    struct cell *cell = bmw.allocate(sizeof *cell);
    unsigned short wide[TEXT_BYTES];
    int i;

    for (i = 0; i < TEXT_BYTES - 1 && text[i]; ++i)
        wide[i] = text[i];
    wide[i] = 0;
    cell->functions = bmw.text_cell + 2;
    bmw.make_wide_string(&cell->string, wide);
    return cell;
}

/* HmiMain copies the table, the cells go at the next clear_map */
static void show_rows(unsigned int model, const struct rows *rows)
{
    static unsigned long map[8], table[4]; /* more than BMW's Map and DataTableBase need */
    unsigned int i, count = rows->count;

    if (!map[0])
        bmw.make_map(map, 10);
    bmw.clear_map(map);
    for (i = 0; i < count; ++i)
        *bmw.cell_at(map, &i) = make_cell(rows->text[i]);
    bmw.make_table(table, map, 1);
    bmw.set_list(page_app, model, table);
}

static void add_row(struct rows *rows, const char *text)
{
    if (rows->count < MAX_ROWS)
        copy_text(rows->text[rows->count++], text, TEXT_BYTES);
}

/* a small file as a text, returns how much */
static int read_text(const char *path, char *to, int bytes)
{
    int got = 0;
    int fd = open(path, READ_ONLY);

    if (fd >= 0) {
        got = read(fd, to, bytes - 1);
        close(fd);
    }
    if (got < 0)
        got = 0;
    to[got] = 0;
    return got;
}

/* ends the line at *at and moves there, returns it or 0 after the last one */
static char *next_line(char **at)
{
    char *line = *at, *c;

    for (c = line; *c && *c != '\n'; ++c)
        ;
    if (!*c)
        return 0;
    *c = 0;
    *at = c + 1;
    return line;
}

/* grey when there is nothing to copy. During a copy it says how far that is */
static void show_copy(void)
{
    char text[TEXT_BYTES] = "Copy logs to USB";
    int n = logs.to_copy, at = 5; /* after "Copy " */

    bmw.set_bool(page_app, COPY_ON, logs.copying || n > 0);
    bmw.set_bool(page_app, GRAPHS_ON, n >= 0);
    if (logs.copying || logs.told)
        return;
    if (n > 0) {
        if (n > 9)
            text[at++] = '0' + n / 10 % 10;
        text[at++] = '0' + n % 10;
        copy_text(text + at, n > 1 ? " logs to USB" : " log to USB", sizeof text - at);
    } else if (n == 0) {
        copy_text(text, logs.name[0][0] == 'l' ? "All logs are on the USB stick" : "No logs to copy", sizeof text);
    }
    bmw.set_text(page_app, COPY_TEXT, text);
}

/* 1 when there is a new list */
static int take_logs(void)
{
    static char news[LIST_BYTES], last[LIST_BYTES];
    char *at = news, *line, *c;
    int i, n = 0, got = read_text(LOGS_FILE, news, sizeof news);

    if (got < 2 || news[got - 1] != '\n' || news[got - 2] != '.')
        return 0;
    if (same_text(news, last) && !logs.listing)
        return 0;
    copy_text(last, news, sizeof last);
    if (!(line = next_line(&at)) || *line == '.')
        return 0;
    for (c = line; *c >= '0' && *c <= '9'; ++c)
        n = n * 10 + *c - '0';
    if (*line == '-') {
        n = -1;
        ++c;
    }
    if (logs.to_copy < 0 && n >= 0)
        logs.told = 0; /* that was about another stick */
    logs.to_copy = n;
    if (!logs.copying)
        bmw.set_text(page_app, STICK_TEXT, *c ? c + 1 : c);
    logs.list.count = 0;
    logs.name[0][0] = 0;
    while (logs.list.count < MAX_LOGS && (line = next_line(&at)) && *line != '.') {
        for (c = line, i = 0; *c && *c != ' '; ++c)
            if (i < NAME_BYTES - 1)
                logs.name[logs.list.count][i++] = *c;
        logs.name[logs.list.count][i] = 0;
        add_row(&logs.list, *c ? c + 1 : line);
    }
    show_copy();
    return 1;
}

static void list_logs(void);

static void end_copy(void)
{
    logs.copying = 0;
    logs.told = 1;
    if (logs.watching)
        list_logs(); /* the stick has more now */
}

static void check_logs(void *task)
{
    static char last[TEXT_BYTES];
    char now[TEXT_BYTES], *c;

    logs.checking = 0;
    ++logs.quiet;
    if (((logs.listing || logs.watching) && take_logs()) || (logs.listing && logs.quiet > LIST_QUIET)) {
        logs.listing = 0;
        if (!logs.list.count) {
            logs.name[0][0] = 0;
            add_row(&logs.list, "No logs yet. Turn on Record log");
        }
        show_rows(LOGS_LIST, &logs.list);
    }
    if (logs.copying && read_text(COPY_FILE, now, sizeof now)) {
        for (c = now; *c && *c != '\n'; ++c)
            ;
        *c = 0;
        if (!same_text(now, last)) {
            logs.quiet = 0;
            copy_text(last, now, sizeof last);
            bmw.set_text(page_app, COPY_TEXT, now + (now[0] == '.'));
        }
        if (now[0] == '.')
            end_copy();
    }
    if (logs.copying && logs.quiet > COPY_QUIET) {
        bmw.set_text(page_app, COPY_TEXT, "The stick does not answer");
        end_copy();
    }
    if (!logs.copying)
        last[0] = 0;
    if (!logs.checking && (logs.listing || logs.copying || logs.watching)) {
        logs.checking = 1;
        bmw.run_later(page_app, task, logs.listing || logs.copying ? CHECK_MS : WATCH_MS);
    }
}

/* a script does the work and we look at what it wrote. The old news go first */
static void start_logs(const char *script, char *id, const char *news)
{
    static void *const functions[] = { (void *)no_op, (void *)no_op, (void *)check_logs };
    static const struct task check = { functions };
    char *argv[] = { "ksh", (char *)script, id, 0 };

    mark(news);
    run_script(argv);
    logs.quiet = 0;
    if (!logs.checking) {
        logs.checking = 1;
        bmw.run_later(page_app, &check, CHECK_MS);
    }
}

static void tell_lister(char id)
{
    char text[] = { id, '\n' };
    int fd = open(WATCH_FILE, WRITE_NEW, MARK_MODE);

    if (fd < 0)
        return;
    write(fd, text, sizeof text);
    close(fd);
}

static void list_logs(void)
{
    static char id[2];

    logs.id = logs.id >= 'a' && logs.id < 'z' ? logs.id + 1 : 'a';
    id[0] = logs.id;
    tell_lister(logs.id);
    logs.watching = logs.listing = 1;
    start_logs(LIST_LOGS, id, LOGS_FILE);
}

static void leave_logs(void)
{
    if (logs.watching)
        tell_lister(NO_READER);
    logs.watching = logs.listing = 0;
}

static int on_logs_page(void *app, const void *parcel)
{
    end_monitor();
    bmw.set_text(app, GRAPHS_TEXT, "Open graphs");
    if (!logs.copying) {
        logs.to_copy = -1; /* until the list is there */
        logs.told = 0;
        logs.name[0][0] = 0;
        show_copy();
    }
    return 1;
}

/* the same event with its details, right after on_logs_page, also when the page is left */
static int on_logs_detail(void *key, const void *map)
{
    struct cell **yes = bmw.cell_at((void *)map, key);

    if (*yes && !(*yes)->yes)
        leave_logs();
    else if (!logs.watching)
        list_logs();
    return 1;
}

/* the stick's menu draws them, this page only has lists */
static int on_open_graphs(void *app, const void *parcel)
{
    static char *argv[] = { "ksh", OPEN, "logs", 0 };
    int there = stick_there(app);

    bmw.set_text(app, GRAPHS_TEXT, there ? "Open graphs" : logs.copying ? "Open graphs: wait for the copy" : "Open graphs: plug in the USB stick");
    if (there)
        run_script(argv);
    return 1;
}

static int on_copy_logs(void *app, const void *parcel)
{
    if (logs.copying || logs.to_copy <= 0)
        return 1;
    logs.copying = 1;
    logs.told = 0;
    show_copy();
    bmw.set_text(app, STICK_TEXT, "Saving to the USB stick. Leave it in");
    bmw.set_text(app, COPY_TEXT, "Saving");
    start_logs(COPY_LOGS, 0, COPY_FILE);
    return 1;
}

static int on_pick_log(void *app, const void *parcel)
{
    static char news[2048];
    char path[sizeof LOG_FOLDER + NAME_BYTES + 4], *at = news, *line;
    unsigned int size = bmw.parcel_size(parcel), i;
    int row = 0;

    for (i = size < 4 ? size : size - 4; i < size; ++i) /* the row is the last number in it */
        row = row << 8 | *bmw.parcel_byte(parcel, i);
    logs.page.count = 0;
    if (row >= 0 && row < logs.list.count && logs.name[row][0]) {
        add_row(&logs.page, logs.list.text[row]);
        copy_text(path, logs.name[row][0] == 'u' ? STICK_SUMS : LOG_FOLDER, sizeof path);
        add_text(path, logs.name[row], sizeof path);
        add_text(path, ".sum", sizeof path);
        read_text(path, news, sizeof news);
        next_line(&at);
        next_line(&at);
        while ((line = next_line(&at)) && *line != 'B') /* older versions drew bars from "Boost around the highest" on */
            add_row(&logs.page, line);
        if (logs.page.count == 1)
            add_row(&logs.page, "Nothing to show for this one");
    }
    show_rows(LOG_LIST, &logs.page);
    return 1;
}

static int on_log_page(void *app, const void *parcel)
{
    leave_logs();
    show_rows(LOG_LIST, &logs.page);
    return 1;
}

static void two_digits(char *to, int v)
{
    to[0] = '0' + v / 10 % 10;
    to[1] = '0' + v % 10;
}

/* the car's clock, whenever it changes. All zero when the car has none */
static int on_clock(void *app, const void *parcel)
{
    static char text[] = "0000-00-00 00:00";
    static int last_minute = -1;
    unsigned long time[4] = { 0 }; /* more than BMW's DateTime needs */
    unsigned char day = 0, month = 0, hour = 0, minute = 0, second = 0;
    unsigned short year = 0;
    int fd;

    bmw.make_time(time);
    if (!(bmw.read_time(parcel, time) & 255))
        return 1;
    bmw.split_time(time, &day, &month, &year, &hour, &minute, &second);
    if (year < 2012 || year > 2099 || month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || minute == last_minute)
        return 1;
    last_minute = minute;
    two_digits(text, year / 100);
    two_digits(text + 2, year % 100);
    two_digits(text + 5, month);
    two_digits(text + 8, day);
    two_digits(text + 11, hour);
    two_digits(text + 14, minute);
    fd = open(CLOCK_FILE, WRITE_OVER, MARK_MODE);
    if (fd >= 0) {
        write(fd, text, CLOCK_BYTES);
        close(fd);
    }
    return 1;
}

static int on_page(void *app, const void *parcel)
{
    static int clock_on;

    end_monitor();
    leave_logs();
    if (!clock_on) { /* BMW's own plugin asks for it once its page is up too */
        clock_on = 1;
        bmw.want_data(app, CAR_CLOCK, 1);
    }
    bmw.set_text(app, MONITOR_LINK, "Monitor");
    bmw.set_text(app, VOLUME_LINK, "Volume bar");
    bmw.set_text(app, VOLUME_TEXT, "Show volume bar");
    bmw.set_bool(app, VOLUME_ON, volume_on);
    show_look();
    stick_there(app);
    show_version(app);
    return 1;
}

static void switch_volume(char *to)
{
    char *argv[] = { "ksh", SWITCH, "volume", to, 0 };

    run_script(argv);
}

static int on_switch_volume(void *app, const void *parcel)
{
    volume_on = !volume_on;
    switch_volume(volume_on ? "on" : "off");
    bmw.set_bool(app, VOLUME_ON, volume_on);
    return 1;
}

static int on_pick_look(void *picked, const void *parcel)
{
    look = picked;
    switch_volume(look->option);
    show_look();
    return 1;
}

static int on_open_menu(void *app, const void *parcel)
{
    static char *argv[] = { "ksh", OPEN, 0 };

    if (stick_there(app))
        run_script(argv);
    return 1;
}

typedef int handler(void *object, const void *parcel);

static void add_page_handlers(void *app)
{
    static const struct {
        unsigned int page;
        handler *call;
    } pages[] = {
        { TOOLS_PAGE, on_page }, { VOLUME_PAGE, on_page }, { LOOK_PAGE, on_page },
        { MONITOR_PAGE, on_monitor_page }, { CHOOSE_PAGE, on_choose_page }, { LOGS_PAGE, on_logs_page }, { LOG_PAGE, on_log_page },
    };
    static unsigned int focus_key = FOCUS_KEY, visible_key = VISIBLE_KEY;
    struct delegate to = { app };
    unsigned int i;

    for (i = 0; i < sizeof pages / sizeof pages[0]; ++i) {
        to.call = pages[i].call;
        bmw.on_event(app, pages[i].page, ON_FOCUS, &to);
    }
    /* after the ones above, HmiMain calls them in this order */
    to.object = &focus_key;
    to.call = on_monitor_detail;
    bmw.on_event_map(app, MONITOR_PAGE, ON_FOCUS, &to);
    to.call = on_logs_detail;
    bmw.on_event_map(app, LOGS_PAGE, ON_FOCUS, &to);
    to.object = &visible_key;
    to.call = on_monitor_detail;
    bmw.on_event_map(app, MONITOR_PAGE, ON_VISIBLE, &to);
}

static void add_press_handlers(void *app)
{
    static const struct {
        unsigned int action;
        handler *call;
    } presses[] = {
        { SWITCH_VOLUME, on_switch_volume }, { OPEN_MENU, on_open_menu }, { PICK_VALUE, on_pick_nothing }, { SWITCH_LOG, on_switch_log },
        { PRESS_COPY, on_copy_logs }, { PRESS_GRAPHS, on_open_graphs }, { PICK_LOG, on_pick_log },
    };
    struct delegate to = { app };
    unsigned int i;

    for (i = 0; i < sizeof presses / sizeof presses[0]; ++i) {
        to.call = presses[i].call;
        bmw.on_action(app, presses[i].action, &to);
    }
    to.call = on_pick_look;
    for (i = 0; i < LOOKS; ++i) {
        to.object = (void *)&looks[i];
        bmw.on_action(app, looks[i].action, &to);
    }
    to.call = on_choose;
    for (i = 0; i < ROWS; ++i) {
        to.object = (void *)&row_names[i];
        bmw.on_action(app, EACH_CHOOSE + i, &to);
    }
}

static void *make_page(void *dispatcher, const char *name, const void *dependencies, const void *parameters)
{
    void *string[4] = { 0 };
    struct delegate clock = { 0, on_clock };
    void *app;

    if (!find_bmw() || !(app = bmw.allocate(APP_BYTES)))
        return 0;
    bmw.make_string(string, name);
    bmw.make_app(app, dispatcher, string, dependencies, parameters);
    bmw.free_string(string);
    /* read once, switch.sh saves a change too late for the next page */
    volume_on = access(VOLUME_OFF, EXISTS) != 0;
    look = &looks[access(VOLUME_MODERN, EXISTS) == 0];
    load_choice();
    page_app = clock.object = app;
    add_page_handlers(app);
    add_press_handlers(app);
    bmw.on_data(app, CAR_CLOCK, &clock);
    return app;
}

/* HmiMain carries on when it gets no app */
static void *create(void *dispatcher, const char *name, const void *dependencies, const void *parameters)
{
    static char *argv[] = { "ksh", SCRIPT, 0 };

    if (started)
        return 0;
    started = 1;
    mark(RAN_MARK);
    run_script(argv);
    return may_show_page() ? make_page(dispatcher, name, dependencies, parameters) : 0;
}

/* the second function of BMW's object frees it */
static void destroy(void *app)
{
    if (app)
        (*(void (***)(void *))app)[1](app);
}

const struct plugin_info pluginAppInfo = { { 0, 0, 0 }, create, destroy };
