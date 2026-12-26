/* HMI plugin: starts the boot script and adds the CIC Tools page to the Multimedia menu */
#define BASE "/mnt/hbdebug/cic-tools"
#define SCRIPT BASE "/start.sh"
#define SWITCH BASE "/switch.sh"
#define OPEN BASE "/open.sh"
/* opens the monitor on the whole screen, or its graphs */
#define SCREEN BASE "/apps/monitor/screen.sh"
/* we write which page is in front, M the Monitor page, L its logs, C the Fault codes or -, then the last page events. */
/* The monitor and the fault codes hide without their page */
#define PAGE_FILE "/tmp/cictools-screen.page"
#define PAGE_BYTES 32
#define NO_PAGE '-'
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
#define CODES_SCREEN BASE "/apps/codes/screen.sh"
#define STICK_MENU "/fs/usb0/APPS/install/run.sh"
#define VERSION_FILE BASE "/version"
#define VOLUME_APP BASE "/apps/volume/run.sh"
#define VOLUME_OFF BASE "/apps/volume/off"
#define VOLUME_MODERN BASE "/apps/volume/modern"
#define TRIES BASE "/state/menu" /* starts left to try the page */
#define RAN_MARK "/tmp/cictools-plugin-ran" /* in RAM: create ran this start */
#define LOAD_MARK "/tmp/cictools-plugin-loaded" /* in RAM: the library was loaded this start */
#define EXISTS 0
#define READ_ONLY 0
#define WRITE_NEW 0x301 /* write only, create, truncate */
#define WRITE_OVER 0x101 /* write only, create */
#define MARK_MODE 0644
#define NO_TRIES_LEFT 'x'
#define BIND_NOW 2
#define APP_BYTES 512 /* more than BMW's PluginApp needs */
#define TEXT_BYTES 48
#define CHECK_MS 300
#define MAX_ROWS 40
#define MAX_LOGS 30
#define NAME_BYTES 16
#define LIST_BYTES (MAX_LOGS * (NAME_BYTES + TEXT_BYTES) + TEXT_BYTES + 8)
#define LIST_QUIET (10 * 1000 / CHECK_MS)
#define WATCH_MS 1000 /* once the list is there */
#define COPY_QUIET (90 * 1000 / CHECK_MS)

/* the numbers in CicTools.xml */
enum { TOOLS_PAGE = 10, VOLUME_PAGE = 20, LOOK_PAGE = 30, MONITOR_PAGE = 50, LOGS_PAGE = 250, LOG_PAGE = 260, CODES_PAGE = 300 };
enum { SWITCH_VOLUME = 101, OPEN_MENU = 103, PICK_CLASSIC = 122, PICK_MODERN = 125 };
enum { PRESS_MONITOR = 118, PRESS_COPY = 241, PICK_LOG = 244, PRESS_GRAPHS = 272, PRESS_CODES = 330 };
enum { VOLUME_ON = 111, VOLUME_TEXT = 112, VERSION_TEXT = 113, VOLUME_LINK = 114, LOOK_LINK = 115, OPEN_TEXT = 116 };
enum { CLASSIC_ON = 131, CLASSIC_TEXT = 132, MODERN_ON = 133, MODERN_TEXT = 134 };
enum { MONITOR_LINK = 135, MONITOR_TEXT = 138 };
enum { CAR_CLOCK = 240, LOGS_LINK = 246, COPY_TEXT = 247, LOGS_LIST = 248, LOG_LIST = 249 };
enum { STICK_TEXT = 270, GRAPHS_TEXT = 271, COPY_ON = 273, GRAPHS_ON = 274 };
enum { CODES_LINK = 340, CODES_TEXT = 341 };
#define ON_FOCUS 1
#define ON_VISIBLE 11
#define FOCUS_KEY 4 /* where the event says yes or no */
#define VISIBLE_KEY 23

#include "../shared/run.h"
int read(int fd, void *to, unsigned int bytes);
int write(int fd, const void *from, unsigned int bytes);
long lseek(int fd, long at, int from);
int fsync(int fd);
void *dlopen(const char *path, int mode);
void *dlsym(void *library, const char *name);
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

static void *page_app;
static const struct look *look;
static int started, volume_on;

static struct {
    char front, events[PAGE_BYTES - 1];
    int n, from_tools; /* came from the CIC Tools page, not back from the logs */
} monitor = { NO_PAGE };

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

/* the last events of the page, the monitor logs them */
static void note_event(char what, char front)
{
    char page[PAGE_BYTES] = { 0 };
    int i, fd;

    if (monitor.n == sizeof monitor.events - 1)
        monitor.n = 0;
    monitor.events[monitor.n++] = what;
    monitor.events[monitor.n] = 0;
    page[0] = monitor.front = front;
    for (i = 0; monitor.events[i]; ++i)
        page[i + 1] = monitor.events[i];
    fd = open(PAGE_FILE, WRITE_OVER, MARK_MODE);
    if (fd < 0)
        return;
    write(fd, page, sizeof page);
    close(fd);
}

static int on_open_monitor(void *app, const void *parcel)
{
    static char *argv[] = { "ksh", SCREEN, 0 };

    if (parcel) /* its button was pressed, so this page is in front whatever the events said */
        note_event('O', 'M');
    run_script(argv);
    return 1;
}

static void leave_logs(void);

static int on_monitor_page(void *app, const void *parcel)
{
    leave_logs();
    note_event('F', monitor.front);
    bmw.set_text(app, MONITOR_TEXT, access(SCREEN, READABLE) == 0 ? "Open monitor" : "Not installed. Pick it in the USB menu");
    bmw.set_text(app, LOGS_LINK, "Logs");
    return 1;
}

/* the same event with its details, right after on_monitor_page, also when the page is left. key is where the yes or no is */
static int on_monitor_detail(void *key, const void *map)
{
    const unsigned int *k = key;
    struct cell **value = bmw.cell_at((void *)map, k);
    int yes = !*value || (*value)->yes;

    note_event(!*value ? '?' : *k == VISIBLE_KEY ? yes ? 'V' : 'v' : yes ? 'Y' : 'n', yes ? 'M' : NO_PAGE);
    if (yes && monitor.from_tools) {
        monitor.from_tools = 0;
        on_open_monitor(page_app, 0);
    }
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
    bmw.set_bool(page_app, GRAPHS_ON, logs.name[0][0]);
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
            add_row(&logs.list, "No logs yet. Press Record in the monitor");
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
        tell_lister(NO_PAGE);
    logs.watching = logs.listing = 0;
}

static int on_logs_page(void *app, const void *parcel)
{
    monitor.from_tools = 0;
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
    struct cell **value = bmw.cell_at((void *)map, key);
    int yes = !*value || (*value)->yes;

    note_event(yes ? 'L' : 'l', yes ? 'L' : NO_PAGE);
    if (!yes)
        leave_logs();
    else if (!logs.watching)
        list_logs();
    return 1;
}

static int on_open_graphs(void *app, const void *parcel)
{
    static char *argv[] = { "ksh", SCREEN, "graphs", 0 };

    note_event('G', 'L');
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

static int on_open_codes(void *app, const void *parcel)
{
    static char *argv[] = { "ksh", CODES_SCREEN, 0 };

    if (parcel)
        note_event('O', 'C');
    run_script(argv);
    return 1;
}

static int on_codes_page(void *app, const void *parcel)
{
    leave_logs();
    note_event('F', monitor.front);
    bmw.set_text(app, CODES_TEXT, access(CODES_SCREEN, READABLE) == 0 ? "Open fault codes" : "Not installed. Pick it in the USB menu");
    return 1;
}

/* the same event with its details, also when the page is left */
static int on_codes_detail(void *key, const void *map)
{
    struct cell **value = bmw.cell_at((void *)map, key);
    int yes = !*value || (*value)->yes;

    note_event(yes ? 'C' : 'c', yes ? 'C' : NO_PAGE);
    if (yes && monitor.from_tools) {
        monitor.from_tools = 0;
        on_open_codes(page_app, 0);
    }
    return 1;
}

static int on_page(void *app, const void *parcel)
{
    static int clock_on;

    leave_logs();
    if (!clock_on) { /* BMW's own plugin asks for it once its page is up too */
        clock_on = 1;
        bmw.want_data(app, CAR_CLOCK, 1);
    }
    bmw.set_text(app, MONITOR_LINK, "Monitor");
    bmw.set_text(app, CODES_LINK, access(CODES_SCREEN, READABLE) == 0 ? "Fault codes" : "Fault codes (not installed)");
    bmw.set_text(app, VOLUME_LINK, access(VOLUME_APP, READABLE) == 0 ? "Volume bar" : "Volume bar (not installed)");
    bmw.set_text(app, VOLUME_TEXT, "Show volume bar");
    bmw.set_bool(app, VOLUME_ON, volume_on);
    show_look();
    stick_there(app);
    show_version(app);
    return 1;
}

/* the same event of the CIC Tools page with its details, also when the page is left */
static int on_tools_detail(void *key, const void *map)
{
    struct cell **value = bmw.cell_at((void *)map, key);

    if (!*value || (*value)->yes)
        monitor.from_tools = 1;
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
        { MONITOR_PAGE, on_monitor_page }, { LOGS_PAGE, on_logs_page }, { LOG_PAGE, on_log_page },
        { CODES_PAGE, on_codes_page },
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
    to.call = on_tools_detail;
    bmw.on_event_map(app, TOOLS_PAGE, ON_FOCUS, &to);
    to.call = on_monitor_detail;
    bmw.on_event_map(app, MONITOR_PAGE, ON_FOCUS, &to);
    to.call = on_logs_detail;
    bmw.on_event_map(app, LOGS_PAGE, ON_FOCUS, &to);
    to.call = on_codes_detail;
    bmw.on_event_map(app, CODES_PAGE, ON_FOCUS, &to);
    to.object = &visible_key;
    to.call = on_monitor_detail;
    bmw.on_event_map(app, MONITOR_PAGE, ON_VISIBLE, &to);
    to.call = on_codes_detail;
    bmw.on_event_map(app, CODES_PAGE, ON_VISIBLE, &to);
}

static void add_press_handlers(void *app)
{
    static const struct {
        unsigned int action;
        handler *call;
    } presses[] = {
        { SWITCH_VOLUME, on_switch_volume }, { OPEN_MENU, on_open_menu }, { PRESS_MONITOR, on_open_monitor },
        { PRESS_COPY, on_copy_logs }, { PRESS_GRAPHS, on_open_graphs }, { PICK_LOG, on_pick_log },
        { PRESS_CODES, on_open_codes },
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
