/* checks the HMI plugin on the Mac with the CIC's libc calls faked: ./plugin_test CASE */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define access m_access
#define open m_open
#define close m_close
#define spawn m_spawn
#define environ m_environ
#define read m_read
#define write m_write
#define lseek m_lseek
#define fsync m_fsync
#define dlopen m_dlopen
#define dlsym m_dlsym
#include "../plugin.c"
#undef access
#undef open
#undef close
#undef spawn
#undef environ
#undef read
#undef write
#undef lseek
#undef fsync
#undef dlopen
#undef dlsym

#define FAKE_FD 7
#define MARK_FD 8
#define TRIES_FD 9
#define VERSION_FD 10
#define VALUES_FD 12
#define WANT_FD 13
#define CHOICE_FD 14
#define CLOCK_FD 15
#define LOGS_FD 16
#define COPY_FD 17
#define SUM_FD 18
#define WATCH_FD 19
static char *fake_env[] = { "PATH=/bin", 0 };
char **m_environ = fake_env;
static int script_there = 1, null_opens = 1, mark_opens = 1, marked, mark_closed, spawns, closed = -1;
static char tries, *missing = "";
static int synced, sync_works = 1, volume_off, open_files, apps_made, destroyed;
static int stick_in, modern_there, shown, on[300], first_new_after_sync;
static char text[300][48], app_name[32];
static struct delegate focus[300], press[300], focus_detail[300], visible_detail[300], data[300];
static char values[VALUES_BYTES], want[WANT_BYTES];
static char saved[ROWS + 1];
static int no_detail, reader_there = 1;
static char watch_id, clock_text[20], logs_text[6000], copy_text_now[60], sum_text[2000], sum_path[200], list[300][MAX_ROWS][48];
static int list_rows[300], wants[300], clocks, stick_asked, picked;
static struct { int good, day, month, year, hour, minute; } car = { 1, 24, 12, 2026, 20, 5 };
static int later;
static const struct task *task;
static unsigned int task_ms;
static const char *spawn_path;
static int spawn_count, spawn_fds[STD_FDS];
static struct inheritance spawn_how;
static const char *asked;
static char *const *spawn_argv, *const *spawn_envp;

int m_access(const char *path, int mode)
{
    if (!strcmp(path, VOLUME_OFF)) return volume_off ? 0 : -1;
    if (!strcmp(path, STICK_MENU)) { stick_asked++; return stick_in ? 0 : -1; }
    if (!strcmp(path, VOLUME_MODERN)) return modern_there ? 0 : -1;
    return script_there && (!strcmp(path, SCRIPT) || !strcmp(path, SWITCH) || !strcmp(path, OPEN) || !strcmp(path, LIST_LOGS) || !strcmp(path, COPY_LOGS) || (reader_there && !strcmp(path, READ_ENGINE))) && mode == READABLE ? 0 : -1;
}
int m_read(int fd, void *to, unsigned int n)
{
    if (fd == TRIES_FD) { *(char *)to = tries; return 1; }
    if (fd == VERSION_FD && n >= 6) { memcpy(to, "0.4.0\n", 6); return 6; }
    if (fd == CHOICE_FD) { memcpy(to, saved, strlen(saved)); return strlen(saved); }
    if (fd == VALUES_FD) { memcpy(to, values, n); return n; }
    if (fd == LOGS_FD || fd == COPY_FD || fd == SUM_FD) {
        const char *t = fd == LOGS_FD ? logs_text : fd == COPY_FD ? copy_text_now : sum_text;
        if (strlen(t) < n) n = strlen(t);
        memcpy(to, t, n);
        return n;
    }
    return -1;
}
int m_write(int fd, const void *from, unsigned int n) { if (fd == TRIES_FD && n == 1) tries = *(const char *)from; if (fd == WANT_FD) memcpy(want, from, n); if (fd == WATCH_FD) watch_id = *(const char *)from; if (fd == CHOICE_FD) memcpy(saved, from, n); if (fd == CLOCK_FD) { memcpy(clock_text, from, n); clocks++; } return n; }
long m_lseek(int fd, long at, int from) { return at; }
int m_fsync(int fd) { synced = 1; return sync_works ? 0 : -1; }
void *m_dlopen(const char *path, int mode) { return path ? 0 : &fake_env; }

static void app_destroy(void *app) { destroyed++; }
static void (*app_functions[])(void *) = { 0, app_destroy };
static void *app_memory[APP_BYTES / sizeof(void *)];
static struct cell *cells[MAX_ROWS], pool[MAX_ROWS];
static int used;
static void *f_new(unsigned int n)
{
    if (n == sizeof(struct cell)) return &pool[used++];
    first_new_after_sync = synced;
    return n <= sizeof app_memory ? app_memory : 0;
}
static void f_string(void *s, const char *text) { *(const char **)s = text; }
static void f_free(void *s) { *(void **)s = 0; }
static void f_app(void *app, void *d, void *name, const void *dep, const void *par)
{
    apps_made++;
    *(void **)app = app_functions;
    snprintf(app_name, sizeof app_name, "%s", *(const char **)name);
}
static void f_action(void *app, unsigned int a, const struct delegate *to) { press[a] = *to; }
static void f_event(void *app, unsigned int p, unsigned int e, const struct delegate *to) { if (e == ON_FOCUS) focus[p] = *to; }
static void f_event_map(void *app, unsigned int p, unsigned int e, const struct delegate *to) { if (e == ON_FOCUS) focus_detail[p] = *to; if (e == ON_VISIBLE) visible_detail[p] = *to; }
static void f_bool(void *app, unsigned int m, int value) { on[m] = value; shown++; }
static void f_text(void *app, unsigned int m, const char *t) { snprintf(text[m], sizeof text[m], "%s", t); shown++; }
static struct cell detail_cell, *detail = &detail_cell;
static struct cell **f_cell(void *map, const unsigned int *key)
{
    static struct cell *none;
    if (*(void **)map == cells) return &cells[*key];
    if (map != &detail) abort();
    return no_detail ? &none : &detail;
}
static void f_later(void *app, const struct task *t, unsigned int ms) { task = t; task_ms = ms; later++; }
static void wait_once(void) { const struct task *t = task; task = 0; later--; ((void (*)(const void *))t->functions[2])(t); }
static void go(struct delegate to) { to.call(to.object, 0); }
static void go_detail(struct delegate to, int yes) { detail_cell.yes = yes; to.call(to.object, &detail); }
static void open_monitor(void) { go(focus[MONITOR_PAGE]); go_detail(focus_detail[MONITOR_PAGE], 1); go_detail(visible_detail[MONITOR_PAGE], 1); }
static void reader_writes(char id, char count, char state, const char *first)
{
    int i, n;
    memset(values, 0, sizeof values);
    n = snprintf(values, sizeof values, "%c%c%c\n%s\n", id, count, state, first);
    for (i = 1; i <= ROWS; i++) n += snprintf(values + n, sizeof values - n, "Row %d: %c\n", i, count);
    values[VALUES_BYTES - 1] = count;
}
static void f_list(void *app, unsigned int m, const void *table)
{
    void *const *map = *(void *const *const *)table;
    int i;
    (void)map;
    list_rows[m] = 0;
    for (i = 0; i < MAX_ROWS && cells[i]; i++) snprintf(list[m][list_rows[m]++], 48, "%s", (char *)cells[i]->string);
}
static void f_map(void *map, int blocks) { *(void **)map = cells; }
static void f_clear(void *map) { int i; for (i = 0; i < MAX_ROWS; i++) { if (cells[i]) { free(cells[i]->string); cells[i] = 0; } } used = 0; }
static void f_table(void *table, void *map, unsigned int columns) { if (columns != 1) abort(); *(void **)table = map; }
static void f_wide(void *string, const unsigned short *t) { char *c = calloc(1, 64); int i; for (i = 0; t[i]; i++) c[i] = t[i]; *(char **)string = c; }
static unsigned int f_size(const void *parcel) { return 8; }
static const unsigned char *f_byte(const void *parcel, unsigned int at) { static unsigned char b; b = at == 7 ? picked : 0; return &b; }
static void *text_functions[4];
static void f_data(void *app, unsigned int m, const struct delegate *to) { data[m] = *to; }
static void f_want(void *app, unsigned int m, int yes) { wants[m] = yes; }
static void f_time(void *time) { memset(time, 0, 8); }
static int f_read_time(const void *parcel, void *time) { return car.good; }
static void f_split(const void *time, unsigned char *d, unsigned char *m, unsigned short *y, unsigned char *h, unsigned char *n, unsigned char *s) { *d = car.day; *m = car.month; *y = car.year; *h = car.hour; *n = car.minute; *s = 0; }
static void pick(struct delegate to, int row) { picked = row; to.call(to.object, ""); }
void *m_dlsym(void *lib, const char *name)
{
    static const struct { const char *name; void *f; } all[] = {
        { "_Znwj", f_new },
        { "_ZN3bmw11BasicStringIcEC1EPKc", f_string },
        { "_ZN3bmw11BasicStringIcED1Ev", f_free },
        { "_ZN3bmw9PluginAppC1ERNS_11IDispatcherENS_11BasicStringIcEERKNS_6BundleES7_", f_app },
        { "_ZN3bmw9PluginApp10addHandlerEjRKNS_8DelegateIbRKNS_6ParcelEvvvEE", f_action },
        { "_ZN3bmw9PluginApp10addHandlerEjjRKNS_8DelegateIbRKNS_6ParcelEvvvEE", f_event },
        { "_ZN3bmw9PluginApp11updateModelEjb", f_bool },
        { "_ZN3bmw9PluginApp11updateModelEjPKc", f_text },
        { "_ZN3bmw9PluginApp4postEPNS_8RunnableEj", f_later },
        { "_ZN3bmw3MapIjNS_7VariantEEixERKj", f_cell },
        { "_ZN3bmw9PluginApp17addHandlerWithMapEjjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE", f_event_map },
        { "_ZN3bmw9PluginApp11updateModelEjRKNS_13DataTableBaseE", f_list },
        { "_ZN3bmw3MapIjNS_7VariantEEC1Ei", f_map },
        { "_ZN3bmw3MapIjNS_7VariantEE9removeAllEv", f_clear },
        { "_ZN3bmw13DataTableBaseC2EPNS_3MapIjNS_7VariantEEEj", f_table },
        { "_ZN3bmw11BasicStringItEC1EPKt", f_wide },
        { "_ZNK3bmw6Parcel4sizeEv", f_size },
        { "_ZN3bmw6ParcelixEj", (void *)f_byte },
        { "_ZTVN3bmw7Variant15ObjectContainerINS_11BasicStringItEEEE", text_functions },
        { "_ZN3bmw9PluginApp20addDataUpdateHandlerEjRKNS_8DelegateIbRKNS_6ParcelEvvvEE", f_data },
        { "_ZN3bmw9PluginApp18activateDataUpdateEjb", f_want },
        { "_ZN3bmw8DateTimeC1Ev", f_time },
        { "_ZNK3bmw6Parcel12readDateTimeERNS_8DateTimeE", f_read_time },
        { "_ZNK3bmw8DateTime11getDateTimeERhS1_RtS1_S1_S1_", f_split },
    };
    size_t i;
    if (!strcmp(name, missing)) return 0;
    for (i = 0; i < sizeof all / sizeof all[0]; i++) if (!strcmp(all[i].name, name)) return all[i].f;
    return 0;
}
int m_open(const char *path, int flags, ...)
{
    if (!strcmp(path, RAN_MARK) && flags == WRITE_NEW) {
        if (!mark_opens) return -1;
        marked++;
        return MARK_FD;
    }
    if (!strcmp(path, VALUES_FILE) && flags == READ_ONLY) { if (!values[0]) return -1; open_files++; return VALUES_FD; }
    if (!strcmp(path, WANT_FILE) && flags == WRITE_OVER) { open_files++; return WANT_FD; }
    if (!strcmp(path, CHOICE_FILE) && (flags == WRITE_NEW || (flags == READ_ONLY && saved[0]))) { open_files++; return CHOICE_FD; }
    if (!strcmp(path, CLOCK_FILE) && flags == WRITE_OVER) { open_files++; return CLOCK_FD; }
    if (!strcmp(path, LOGS_FILE) || !strcmp(path, COPY_FILE)) {
        char *t = !strcmp(path, LOGS_FILE) ? logs_text : copy_text_now;
        if (flags == WRITE_NEW) *t = 0; else if (flags != READ_ONLY) return -1;
        open_files++;
        return t == logs_text ? LOGS_FD : COPY_FD;
    }
    if (!strcmp(path, WATCH_FILE) && flags == WRITE_NEW) { open_files++; return WATCH_FD; }
    if (strstr(path, LOG_FOLDER) == path || strstr(path, STICK_SUMS "usb-") == path) { snprintf(sum_path, sizeof sum_path, "%s", path); if (!sum_text[0]) return -1; open_files++; return SUM_FD; }
    if (!strcmp(path, TRIES) && flags == READ_WRITE) { open_files += !!tries; return tries ? TRIES_FD : -1; }
    if (!strcmp(path, VERSION_FILE) && flags == READ_ONLY) { open_files++; return VERSION_FD; }
    return null_opens && !strcmp(path, NULL_DEVICE) && flags == READ_WRITE ? FAKE_FD : -1;
}
int m_close(int fd)
{
    if (fd == MARK_FD) mark_closed++;
    else if (fd == TRIES_FD || fd == VERSION_FD || fd == VALUES_FD || fd == WANT_FD || fd == CHOICE_FD || (fd >= CLOCK_FD && fd <= WATCH_FD)) open_files--;
    else closed = fd;
    return 0;
}

int m_spawn(const char *path, int count, const int map[], const void *how, char *const argv[], char *const envp[])
{
    spawns++;
    spawn_path = path;
    spawn_count = count;
    memcpy(spawn_fds, map, sizeof spawn_fds);
    memcpy(&spawn_how, how, sizeof spawn_how);
    spawn_argv = argv;
    asked = argv[2] ? argv[3] : "";
    spawn_envp = envp;
    return 123;
}

static int fails;

static void check(int good, const char *what)
{
    printf("%s plugin: %s\n", good ? "ok  " : "FAIL", what);
    fails += !good;
}

static int no_other_fields(void)
{
    size_t i;
    for (i = 0; i < sizeof spawn_how.rest; i++)
        if (spawn_how.rest[i]) return 0;
    return spawn_how.pgroup == 0 && spawn_how.sigmask[0] == 0 && spawn_how.sigmask[1] == 0;
}

int main(int argc, char **argv)
{
    const char *c = argc > 1 ? argv[1] : "";

    if (!strcmp(c, "layout")) {
        check(!pluginAppInfo.unused[0] && !pluginAppInfo.unused[1] && !pluginAppInfo.unused[2], "first three words are zero");
        check(pluginAppInfo.create && pluginAppInfo.destroy, "create and destroy are set");
        check(sizeof(struct inheritance) == INHERIT_BYTES, "spawn settings are 88 bytes");
        check(offsetof(struct inheritance, sigdefault) == 16, "signal defaults at 16");
        pluginAppInfo.destroy(0);
    } else if (!strcmp(c, "start")) {
        void *app = pluginAppInfo.create(0, "CicTools", 0, 0);
        check(app == 0, "create returns no app");
        check(spawns == 1, "start script spawned once");
        check(spawn_path && !strcmp(spawn_path, SHELL), "with the shell");
        check(spawn_argv && !strcmp(spawn_argv[0], "ksh") && !strcmp(spawn_argv[1], SCRIPT) && !spawn_argv[2], "on the start script");
        check(spawn_envp == fake_env, "with HmiMain's environment");
        check(spawn_count == STD_FDS && spawn_fds[0] == FAKE_FD && spawn_fds[1] == FAKE_FD && spawn_fds[2] == FAKE_FD, "only /dev/null as its files");
        check(closed == FAKE_FD, "/dev/null closed again");
        check(spawn_how.flags == 0x2007, "new group, clean signals, no zombie");
        check(spawn_how.sigdefault[0] == ~0U && spawn_how.sigdefault[1] == ~0U, "every signal back to default");
        check(no_other_fields(), "nothing else set");
        check(marked == 1 && mark_closed == 1, "leaves its mark in RAM and closes it");
        pluginAppInfo.create(0, "CicTools", 0, 0);
        check(spawns == 1 && marked == 1, "a second create starts nothing");
    } else if (!strcmp(c, "no-script")) {
        script_there = 0;
        check(pluginAppInfo.create(0, "CicTools", 0, 0) == 0 && spawns == 0, "no start script, nothing spawned");
        check(marked == 1, "  but the mark says HmiMain ran it");
    } else if (!strcmp(c, "no-null")) {
        null_opens = 0;
        check(pluginAppInfo.create(0, "CicTools", 0, 0) == 0 && spawns == 0 && closed == -1, "no /dev/null, nothing spawned");
    } else if (!strcmp(c, "no-mark")) {
        mark_opens = 0;
        check(pluginAppInfo.create(0, "CicTools", 0, 0) == 0 && spawns == 1 && mark_closed == 0, "no mark possible, still starts");
    } else if (!strcmp(c, "page")) {
        void *app;
        tries = '3';
        app = pluginAppInfo.create(&fails, "CicTools", 0, 0);
        check(app == app_memory && apps_made == 1 && !strcmp(app_name, "CicTools"), "makes the page");
        check(tries == '2' && first_new_after_sync, "a try is used up and saved before BMW's code runs");
        check(spawns == 1 && !strcmp(spawn_argv[1], SCRIPT), "the start script was started first");
        check(focus[TOOLS_PAGE].call && focus[VOLUME_PAGE].call && focus[LOOK_PAGE].call && focus[MONITOR_PAGE].call, "listens for its pages");
        check(!shown, "shows nothing before a page is up");
        go(focus[TOOLS_PAGE]);
        check(!strcmp(text[VOLUME_LINK], "Volume bar") && !strcmp(text[VERSION_TEXT], "Version 0.4.0"), "the first page leads to the volume bar and shows the version");
        go(focus[VOLUME_PAGE]);
        check(on[VOLUME_ON] && !strcmp(text[VOLUME_TEXT], "Show volume bar"), "the volume page shows the bar is on");
        go(press[SWITCH_VOLUME]);
        check(spawns == 2 && !strcmp(spawn_path, SHELL) && !strcmp(asked, "off") && !on[VOLUME_ON], "a press turns it off");
        go(press[SWITCH_VOLUME]);
        check(spawns == 3 && !strcmp(asked, "on") && on[VOLUME_ON], "another press turns it on");
        go(focus[LOOK_PAGE]);
        check(!strcmp(text[CLASSIC_TEXT], "Classic") && !strcmp(text[MODERN_TEXT], "Modern"), "the list names every look");
        check(on[CLASSIC_ON] && !on[MODERN_ON] && !strcmp(text[LOOK_LINK], "Look: Classic"), "classic is picked at first");
        go(press[PICK_MODERN]);
        check(spawns == 4 && !strcmp(asked, "modern"), "picking modern switches to it");
        check(!on[CLASSIC_ON] && on[MODERN_ON] && !strcmp(text[LOOK_LINK], "Look: Modern"), "and shows it as the only one picked");
        go(focus[VOLUME_PAGE]);
        check(!strcmp(text[LOOK_LINK], "Look: Modern") && on[MODERN_ON], "also when the next page comes before it is saved");
        go(press[PICK_CLASSIC]);
        check(spawns == 5 && !strcmp(asked, "classic") && on[CLASSIC_ON] && !on[MODERN_ON], "picking classic goes back");
        go(press[OPEN_MENU]);
        check(spawns == 5 && !strcmp(text[OPEN_TEXT], "No USB stick plugged in"), "asks for the stick when it is not in");
        stick_in = 1;
        go(press[OPEN_MENU]);
        check(spawns == 6 && !strcmp(spawn_argv[1], OPEN) && !strcmp(text[OPEN_TEXT], "USB stick plugged in: open its menu"), "opens the stick's menu when it is in");
        check(open_files == 0, "no file left open");
        pluginAppInfo.destroy(app);
        check(destroyed == 1, "destroy frees the page");
    } else if (!strcmp(c, "monitor")) {
        int i;
        tries = '3';
        strcpy(saved, "abcdefghijklm");
        pluginAppInfo.create(0, "CicTools", 0, 0);
        go(focus[TOOLS_PAGE]);
        check(!strcmp(text[MONITOR_LINK], "Monitor") && !want[0], "the first page leads to the monitor");
        open_monitor();
        check(later == 1 && task_ms == CHECK_MS && spawns == 1 && !strcmp(text[MONITOR_STATUS], "Connecting to the car"), "opening the page connects by itself");
        wait_once();
        check(spawns == 2 && !strcmp(spawn_argv[1], READ_ENGINE) && !strcmp(spawn_argv[2], "a") && !strcmp(spawn_argv[3], "abcdefghijklm") && !spawn_argv[4], "starts one reader for every row");
        check(want[0] == 'a' && !strcmp(want + 2, "-FYV"), "and lets it run");
        check(!strcmp(text[LOG_TEXT], "Record log: off"), "records nothing by itself");
        go(press[SWITCH_LOG]);
        check(want[0] == 'a' && want[2] == 'R' && !strcmp(text[LOG_TEXT], "Record log: on"), "a press records");
        go(press[SWITCH_LOG]);
        check(want[2] == '-' && !strcmp(text[LOG_TEXT], "Record log: off"), "another press stops it");
        i = want[1];
        reader_writes('a', '1', '+', "Live");
        wait_once();
        check(want[1] != i && spawns == 2 && later == 1, "keeps it running");
        check(!strcmp(text[MONITOR_STATUS], "Live") && !strcmp(text[BOOST], "Row 1: 1") && !strcmp(text[BATTERY], "Row 13: 1"), "shows every row");
        i = shown;
        reader_writes('a', '2', '+', "Live");
        values[VALUES_BYTES - 1] = '1';
        wait_once();
        reader_writes('z', '2', '+', "Live");
        wait_once();
        check(shown == i, "ignores half a page and another reader");
        reader_writes('a', '2', '+', "Live");
        wait_once();
        check(shown == i + ROWS && !strcmp(text[BOOST], "Row 1: 2"), "only changed rows are sent to the iDrive");
        go(press[PICK_VALUE]);
        go(press[SWITCH_LOG]);
        go(focus[TOOLS_PAGE]);
        check(want[0] == NO_READER && !monitor.recording, "going back stops it and the recording");
        go(focus[MONITOR_PAGE]);
        go_detail(focus_detail[MONITOR_PAGE], 0);
        go_detail(visible_detail[MONITOR_PAGE], 0);
        wait_once();
        check(!later && want[0] == NO_READER && spawns == 2, "the event that it lost the focus does not start it again");
        open_monitor();
        check(!strcmp(text[BOOST], "Row 1: 2"), "opening it again");
        wait_once();
        check(spawns == 3 && want[0] == 'b' && !strcmp(spawn_argv[2], "b"), "  starts a new reader");
        go_detail(visible_detail[MONITOR_PAGE], 0);
        check(want[0] == NO_READER, "leaving with the menu key stops it");
        wait_once();
        check(!later, "  and the checks");
        go_detail(visible_detail[MONITOR_PAGE], 1);
        check(later == 1, "it comes back when a popup goes away");
        go_detail(visible_detail[MONITOR_PAGE], 0);
        wait_once();
        no_detail = 1;
        open_monitor();
        wait_once();
        check(spawns == 4 && want[0] == 'c' && strchr(want + EVENTS_AT, '?'), "works without the details too");
        for (i = 0; i < VALUES_QUIET; i++) wait_once();
        check(spawns == 4, "waits for a slow reader");
        wait_once();
        check(spawns == 5 && want[0] == 'd', "starts another when it is gone");
        for (i = 0; later && i < 1000; i++) wait_once();
        check(!later && spawns == 3 + MAX_READERS && !strcmp(text[MONITOR_STATUS], "Stopped. Open this page again"), "but not forever");
        open_monitor();
        wait_once();
        check(spawns == 4 + MAX_READERS, "opening the page again tries again");
        reader_writes(want[0], '3', '.', "Paused, the engine is off. Open again");
        wait_once();
        check(!later && !strncmp(text[MONITOR_STATUS], "Paused", 6), "a parked car ends it");
        no_detail = 0;
        reader_there = 0;
        i = spawns;
        open_monitor();
        check(!later && spawns == i && !strncmp(text[MONITOR_STATUS], "Not installed", 13), "says so when it was not picked in the USB menu");
        for (i = 0; i < 200; i++) { note_event('V'); tell_reader('q'); }
        check(want[0] == 'q' && !want[WANT_BYTES - 1], "a long list of events fits");
        reader_there = 1;
        for (i = 0; later && i < 9; i++) wait_once();
        open_monitor();
        go(press[SWITCH_LOG]);
        wait_once();
        go_detail(focus_detail[MONITOR_PAGE], 0);
        check(want[0] == NO_READER, "a popup or the menu key stops it at once");
        open_monitor();
        wait_once();
        check(want[0] != NO_READER && want[2] == 'R', "  and it goes on recording after a popup");
        check(!open_files, "no file left open");
    } else if (!strcmp(c, "choose")) {
        int i, up;
        tries = '3';
        pluginAppInfo.create(0, "CicTools", 0, 0);
        open_monitor();
        for (up = i = 0; i < ROWS; i++) up += on[EACH_VISIBLE + i];
        check(up == 1 && on[EACH_VISIBLE] && !strcmp(text[CHOOSE_LINK], "Choose values"), "only one row until more are chosen");
        wait_once();
        check(!strcmp(spawn_argv[3], "a------------"), "  and only boost is read");
        reader_writes('a', '1', '+', "Live");
        wait_once();
        check(!strcmp(text[BOOST], "Row 1: 1") && !text[BOOST + 1][0], "  and shown");
        go(focus[CHOOSE_PAGE]);
        check(want[0] == NO_READER, "choosing stops the reader");
        check(on[EACH_CHOSEN] && !on[EACH_CHOSEN + 1] && !strcmp(text[EACH_NAME], "1. Boost") && !strcmp(text[EACH_NAME + 12], "Battery"), "lists every value, the chosen one with its place");
        go(press[EACH_CHOOSE + 12]);
        go(press[EACH_CHOOSE + 2]);
        check(!strcmp(saved, "amc----------") && !strcmp(text[EACH_NAME + 12], "2. Battery") && !strcmp(text[EACH_NAME + 2], "3. Engine speed"), "a press puts a value at the end and saves");
        wait_once();
        open_monitor();
        wait_once();
        check(!strcmp(spawn_argv[3], "amc----------"), "the reader gets the order");
        reader_writes(want[0], '2', '+', "Live");
        wait_once();
        check(!strcmp(text[BOOST], "Row 1: 2") && !strcmp(text[BOOST + 1], "Row 13: 2") && !strcmp(text[BOOST + 2], "Row 3: 2") && !text[BOOST + 3][0], "the page has that order");
        go(focus[CHOOSE_PAGE]);
        go(press[EACH_CHOOSE]);
        check(!strcmp(saved, "mc-----------") && !on[EACH_CHOSEN] && !strcmp(text[EACH_NAME], "Boost") && !strcmp(text[EACH_NAME + 12], "1. Battery"), "another press takes it away, the others move up");
        go(press[EACH_CHOOSE]);
        check(!strcmp(saved, "mca----------") && !strcmp(text[EACH_NAME], "3. Boost"), "off and on again moves it to the end");
        wait_once();
        open_monitor();
        check(on[EACH_VISIBLE + 2] && !on[EACH_VISIBLE + 3] && !text[BOOST][0] && !text[BOOST + 2][0], "no old values in the new order");
        go(focus[CHOOSE_PAGE]);
        for (i = 0; i < ROWS; i++) if (place_of(i) == ROWS) go(press[EACH_CHOOSE + i]);
        check(chosen() == ROWS && !strcmp(saved, "mcabdefghijkl") && !strcmp(text[EACH_NAME + 11], "13. Ignition timing") && !strcmp(text[EACH_NAME + 8], "10. Gearbox"), "all of them fit");
        for (i = 0; i < ROWS; i++) go(press[EACH_CHOOSE + i]);
        check(!strcmp(saved, "-------------"), "all of them can go");
        wait_once();
        i = spawns;
        open_monitor();
        check(!later && spawns == i && !on[EACH_VISIBLE] && !strcmp(text[MONITOR_STATUS], "Nothing chosen"), "nothing chosen, nothing read");
        load_choice();
        check(!chosen(), "  also after a restart");
        strcpy(saved, "cca!z\n");
        load_choice();
        check(!strcmp(choice, "ca-----------"), "a damaged choice is cleaned up");
        strcpy(saved, "1011111111111");
        load_choice();
        check(!strcmp(choice, "a------------"), "the choice of an older version starts with boost");
        check(!open_files, "no file left open");
    } else if (!strcmp(c, "logs")) {
        int i, asked_before;
        tries = '3';
        stick_in = 1;
        pluginAppInfo.create(0, "CicTools", 0, 0);
        go(focus[LOGS_PAGE]); go_detail(focus_detail[LOGS_PAGE], 1);
        check(spawns == 2 && !strcmp(spawn_argv[1], LIST_LOGS) && spawn_argv[2][0] == watch_id && later == 1 && !strcmp(text[COPY_TEXT], "Copy logs to USB"), "the logs page asks for the list");
        wait_once();
        check(later == 1 && !list_rows[LOGS_LIST], "  and waits for it");
        strcpy(logs_text, "2 USB stick plugged in, 1 log on it\nlog-0012 24 Dec 20:15, 3 min, 15.0 psi\nlog-0011 Log 11: 48 s\nusb-3 USB: 25 Dec 03:33, 7 min\n");
        wait_once();
        check(!list_rows[LOGS_LIST], "  until it is whole");
        strcat(logs_text, ".\n");
        wait_once();
        check(list_rows[LOGS_LIST] == 3 && !strcmp(list[LOGS_LIST][0], "24 Dec 20:15, 3 min, 15.0 psi") && !strcmp(list[LOGS_LIST][1], "Log 11: 48 s") && !strcmp(list[LOGS_LIST][2], "USB: 25 Dec 03:33, 7 min"), "shows them, the newest first");
        check(!strcmp(text[STICK_TEXT], "USB stick plugged in, 1 log on it"), "  and the stick");
        check(on[COPY_ON] && on[GRAPHS_ON] && !strcmp(text[COPY_TEXT], "Copy 2 logs to USB"), "  and how many logs are not on it yet");
        list_rows[LOGS_LIST] = 0;
        wait_once();
        check(later == 1 && task_ms == WATCH_MS && !list_rows[LOGS_LIST], "  then only looks now and then, and leaves the same list alone");
        strcpy(logs_text, "- No USB stick plugged in\nlog-0012 24 Dec 20:15, 3 min, 15.0 psi\n.\n");
        wait_once();
        check(list_rows[LOGS_LIST] == 1 && !strcmp(text[STICK_TEXT], "No USB stick plugged in"), "a stick that is pulled out goes from the page");
        check(!on[COPY_ON] && !on[GRAPHS_ON] && !strcmp(text[COPY_TEXT], "Copy logs to USB"), "  the copy button is grey without a stick");
        go(press[PRESS_COPY]);
        check(!logs.copying && spawns == 2, "  and does nothing");
        strcpy(logs_text, "2 USB stick plugged in, 1 log on it\nlog-0012 24 Dec 20:15, 3 min, 15.0 psi\nlog-0011 Log 11: 48 s\nusb-3 USB: 25 Dec 03:33, 7 min\n.\n");
        wait_once();
        check(list_rows[LOGS_LIST] == 3 && spawns == 2, "  and one that is plugged in comes back, without another script");
        go(press[PRESS_GRAPHS]);
        check(spawns == 3 && !strcmp(spawn_argv[1], OPEN) && !strcmp(spawn_argv[2], "logs"), "open graphs opens the stick's menu at the logs");
        stick_in = 0; go(press[PRESS_GRAPHS]);
        check(spawns == 3 && !strcmp(text[GRAPHS_TEXT], "Open graphs: plug in the USB stick"), "  and asks for a stick");
        stick_in = 1;
        strcpy(sum_text, "2026-12-24_2015\n24 Dec 20:15, 3 min, 15.0 psi\nHighest boost: 15.0 psi at 6500 rpm\nHighest coolant: 104 C\nBoost around the highest, every half second:\n|||||  3.1 psi, 2900 rpm\n");
        pick(press[PICK_LOG], 2);
        check(!strcmp(sum_path, "/tmp/cictools-usb-3.sum") && !strcmp(list[LOG_LIST][0], "USB: 25 Dec 03:33, 7 min") && list_rows[LOG_LIST] == 3, "a log on the stick opens from its copy in memory");
        pick(press[PICK_LOG], 0);
        go(focus[LOGS_PAGE]); go_detail(focus_detail[LOGS_PAGE], 0);
        go(focus[LOG_PAGE]);
        check(watch_id == NO_READER && !logs.watching, "leaving the logs page ends the watch");
        wait_once();
        check(!later && spawns == 3, "  and nothing runs any more");
        check(!strcmp(sum_path, LOG_FOLDER "log-0012.sum") && list_rows[LOG_LIST] == 3 && !strcmp(list[LOG_LIST][0], "24 Dec 20:15, 3 min, 15.0 psi") && !strcmp(list[LOG_LIST][2], "Highest coolant: 104 C"), "a press opens the log, without the bars of an older one");
        sum_text[0] = 0;
        pick(press[PICK_LOG], 1);
        check(list_rows[LOG_LIST] == 2 && !strcmp(list[LOG_LIST][1], "Nothing to show for this one"), "a log without a summary says so");
        pick(press[PICK_LOG], 200);
        check(list_rows[LOG_LIST] == 0, "a row that is not there opens nothing");
        go(focus[LOGS_PAGE]); go_detail(focus_detail[LOGS_PAGE], 1);
        strcpy(logs_text, "2 USB stick plugged in, 1 log on it\nlog-0012 24 Dec 20:15, 3 min\nlog-0011 Log 11: 48 s\n.\n");
        wait_once();
        go_detail(focus_detail[LOGS_PAGE], 0);
        wait_once();
        i = spawns;
        strcpy(copy_text_now, ".old news");
        go(press[PRESS_COPY]);
        check(spawns == i + 1 && !strcmp(spawn_argv[1], COPY_LOGS) && !copy_text_now[0] && !strcmp(text[COPY_TEXT], "Saving") && on[COPY_ON] && !strcmp(text[STICK_TEXT], "Saving to the USB stick. Leave it in"), "the button starts a copy and says so");
        go(press[PRESS_COPY]);
        check(spawns == i + 1 && later == 1, "  only one at a time");
        strcpy(copy_text_now, "Saving 1 of 2\n");
        wait_once();
        check(!strcmp(text[COPY_TEXT], "Saving 1 of 2"), "  shows how it goes");
        asked_before = stick_asked;
        go(focus[TOOLS_PAGE]);
        check(stick_asked == asked_before && !strcmp(text[OPEN_TEXT], "Copying logs to the stick"), "  leaves a busy stick alone");
        strcpy(copy_text_now, ".2 logs saved to USB\n");
        wait_once();
        check(!later && !logs.copying && !strcmp(text[COPY_TEXT], "2 logs saved to USB"), "  and how it ended");
        go(press[PRESS_COPY]);
        for (i = 0; later && i < 2000; i++) wait_once();
        check(!later && i < 400 && !strcmp(text[COPY_TEXT], "The stick does not answer"), "gives up on a dead stick");
        i = spawns;
        go(focus[LOGS_PAGE]); go_detail(focus_detail[LOGS_PAGE], 1);
        check(!on[COPY_ON], "the copy button waits for the list");
        strcpy(logs_text, "1 USB stick plugged in, 3 logs on it\nlog-0012 24 Dec 20:15, 3 min\n.\n");
        wait_once();
        check(on[COPY_ON] && !strcmp(text[COPY_TEXT], "Copy 1 log to USB"), "  one log");
        go(press[PRESS_COPY]);
        strcpy(copy_text_now, ".1 log saved to USB\n");
        wait_once();
        check(spawns == i + 3 && !strcmp(spawn_argv[1], LIST_LOGS) && spawn_argv[2][0] == watch_id, "a copy lists the logs again");
        strcpy(logs_text, "0 USB stick plugged in, 4 logs on it\nlog-0012 24 Dec 20:15, 3 min\n.\n");
        wait_once();
        check(!on[COPY_ON] && on[GRAPHS_ON] && !strcmp(text[COPY_TEXT], "1 log saved to USB") && !strcmp(text[STICK_TEXT], "USB stick plugged in, 4 logs on it"), "  then the button is grey and says what was saved");
        strcpy(logs_text, "- No USB stick plugged in\nlog-0012 24 Dec 20:15, 3 min\n.\n");
        wait_once();
        strcpy(logs_text, "0 USB stick plugged in, 4 logs on it\nlog-0012 24 Dec 20:15, 3 min\n.\n");
        wait_once();
        check(!on[COPY_ON] && !strcmp(text[COPY_TEXT], "All logs are on the USB stick"), "  a stick that has them all");
        strcpy(logs_text, "0 USB stick plugged in, 4 logs on it\nusb-1 USB: 24 Dec 20:15, 3 min\n.\n");
        wait_once();
        check(!on[COPY_ON] && !strcmp(text[COPY_TEXT], "No logs to copy"), "  nothing recorded on this CIC");
        strcpy(logs_text, "- No USB stick plugged in\n.\n");
        wait_once();
        check(list_rows[LOGS_LIST] == 1 && !strncmp(list[LOGS_LIST][0], "No logs yet", 11), "says so without logs");
        pick(press[PICK_LOG], 0);
        check(list_rows[LOG_LIST] == 0, "  and picking that row opens nothing");
        logs_text[0] = 0;
        go(focus[LOGS_PAGE]); go_detail(focus_detail[LOGS_PAGE], 1);
        strcpy(logs_text, "12 USB stick plugged in, 40 logs on it\n");
        for (i = 0; i < 40; i++) snprintf(logs_text + strlen(logs_text), 80, "log-%04d Log %d: 1 min, a rather long title that goes on and on and on\n", 100 - i, 100 - i);
        strcat(logs_text, ".\n");
        for (i = 0; logs.listing && i < 2000; i++) wait_once();
        check(!logs.listing && list_rows[LOGS_LIST] <= MAX_LOGS, "more than fit do no harm");
        go(focus[TOOLS_PAGE]);
        wait_once();
        check(!later && watch_id == NO_READER, "the first page ends the watch too");
        check(!open_files, "no file left open");
    } else if (!strcmp(c, "clock")) {
        tries = '3';
        pluginAppInfo.create(0, "CicTools", 0, 0);
        check(data[CAR_CLOCK].call && !wants[CAR_CLOCK], "does not ask for the clock at the start of the iDrive");
        go(focus[TOOLS_PAGE]);
        check(wants[CAR_CLOCK], "asks for it once the page is up");
        go(data[CAR_CLOCK]);
        check(!strcmp(clock_text, "2026-12-24 20:05"), "writes the car's date and time");
        go(data[CAR_CLOCK]);
        check(clocks == 1, "  once a minute");
        car.minute = 6; car.good = 0; go(data[CAR_CLOCK]);
        car.good = 1; car.day = car.month = car.year = 0; go(data[CAR_CLOCK]);
        check(clocks == 1, "a car without a clock writes nothing");
        check(!open_files, "no file left open");
    } else if (!strcmp(c, "saved")) {
        tries = '3';
        modern_there = volume_off = 1;
        pluginAppInfo.create(0, "CicTools", 0, 0);
        go(focus[VOLUME_PAGE]);
        check(!on[VOLUME_ON] && on[MODERN_ON] && !on[CLASSIC_ON] && !strcmp(text[LOOK_LINK], "Look: Modern"), "shows what was saved before");
    } else if (!strcmp(c, "last-try")) {
        tries = '1';
        check(pluginAppInfo.create(0, "CicTools", 0, 0) && tries == '0', "the last try still shows the page");
    } else if (!strcmp(c, "no-tries")) {
        tries = '0';
        check(!pluginAppInfo.create(0, "CicTools", 0, 0) && tries == NO_TRIES_LEFT && spawns == 1 && !apps_made, "no tries left, no page, the volume bar still starts");
    } else if (!strcmp(c, "held")) {
        tries = NO_TRIES_LEFT;
        check(!pluginAppInfo.create(0, "CicTools", 0, 0) && tries == NO_TRIES_LEFT && !apps_made, "held off stays held off");
    } else if (!strcmp(c, "no-tries-file")) {
        check(!pluginAppInfo.create(0, "CicTools", 0, 0) && !apps_made && spawns == 1, "no hard disk, no page");
    } else if (!strcmp(c, "no-sync")) {
        tries = '3';
        sync_works = 0;
        check(!pluginAppInfo.create(0, "CicTools", 0, 0) && !apps_made, "a try that cannot be saved shows no page");
    } else if (!strcmp(c, "no-function")) {
        tries = '3';
        missing = "_ZN3bmw9PluginApp11updateModelEjb";
        check(!pluginAppInfo.create(0, "CicTools", 0, 0) && !apps_made, "a missing BMW function, no page");
    } else {
        check(0, "unknown case");
    }
    return fails != 0;
}
