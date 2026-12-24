/* checks the HMI plugin on the Mac with the CIC's libc calls faked: ./plugin_test CASE */
#include <stddef.h>
#include <stdio.h>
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
static char *fake_env[] = { "PATH=/bin", 0 };
char **m_environ = fake_env;
static int script_there = 1, null_opens = 1, mark_opens = 1, marked, mark_closed, spawns, closed = -1;
static char tries, *missing = "";
static int synced, sync_works = 1, volume_off, open_files, apps_made, destroyed;
static int stick_in, modern_there, shown, on[200], first_new_after_sync;
static char text[200][32], app_name[32];
static struct delegate focus[40], press[200];
static const char *spawn_path;
static int spawn_count, spawn_fds[STD_FDS];
static struct inheritance spawn_how;
static const char *asked;
static char *const *spawn_argv, *const *spawn_envp;

int m_access(const char *path, int mode)
{
    if (!strcmp(path, VOLUME_OFF)) return volume_off ? 0 : -1;
    if (!strcmp(path, STICK_MENU)) return stick_in ? 0 : -1;
    if (!strcmp(path, VOLUME_MODERN)) return modern_there ? 0 : -1;
    return script_there && (!strcmp(path, SCRIPT) || !strcmp(path, SWITCH) || !strcmp(path, OPEN)) && mode == READABLE ? 0 : -1;
}
int m_read(int fd, void *to, unsigned int n)
{
    if (fd == TRIES_FD) { *(char *)to = tries; return 1; }
    if (fd == VERSION_FD && n >= 6) { memcpy(to, "0.4.0\n", 6); return 6; }
    return -1;
}
int m_write(int fd, const void *from, unsigned int n) { if (fd == TRIES_FD && n == 1) tries = *(const char *)from; return n; }
long m_lseek(int fd, long at, int from) { return at; }
int m_fsync(int fd) { synced = 1; return sync_works ? 0 : -1; }
void *m_dlopen(const char *path, int mode) { return path ? 0 : &fake_env; }

static void app_destroy(void *app) { destroyed++; }
static void (*app_functions[])(void *) = { 0, app_destroy };
static void *app_memory[APP_BYTES / sizeof(void *)];
static void *f_new(unsigned int n) { first_new_after_sync = synced; return n <= sizeof app_memory ? app_memory : 0; }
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
static void f_bool(void *app, unsigned int m, int value) { on[m] = value; shown++; }
static void f_text(void *app, unsigned int m, const char *t) { snprintf(text[m], sizeof text[m], "%s", t); shown++; }
static void go(struct delegate to) { to.call(to.object, 0); }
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
    if (!strcmp(path, TRIES) && flags == READ_WRITE) { open_files += !!tries; return tries ? TRIES_FD : -1; }
    if (!strcmp(path, VERSION_FILE) && flags == READ_ONLY) { open_files++; return VERSION_FD; }
    return null_opens && !strcmp(path, NULL_DEVICE) && flags == READ_WRITE ? FAKE_FD : -1;
}
int m_close(int fd)
{
    if (fd == MARK_FD) mark_closed++;
    else if (fd == TRIES_FD || fd == VERSION_FD) open_files--;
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
        check(focus[TOOLS_PAGE].call && focus[VOLUME_PAGE].call && focus[LOOK_PAGE].call, "listens for its three pages");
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
        check(spawns == 5 && !strcmp(text[OPEN_TEXT], "Plug in the USB stick to update"), "asks for the stick when it is not in");
        stick_in = 1;
        go(press[OPEN_MENU]);
        check(spawns == 6 && !strcmp(spawn_argv[1], OPEN) && !strcmp(text[OPEN_TEXT], "Open USB menu"), "opens the stick's menu when it is in");
        check(open_files == 0, "no file left open");
        pluginAppInfo.destroy(app);
        check(destroyed == 1, "destroy frees the page");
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
