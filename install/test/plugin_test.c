/* checks the HMI plugin on the Mac with the CIC's libc calls faked: ./plugin_test CASE */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#define access m_access
#define open m_open
#define close m_close
#define spawn m_spawn
#define environ m_environ
#include "../plugin.c"
#undef access
#undef open
#undef close
#undef spawn
#undef environ

#define FAKE_FD 7
#define MARK_FD 8
static char *fake_env[] = { "PATH=/bin", 0 };
char **m_environ = fake_env;
static int script_there = 1, null_opens = 1, mark_opens = 1, marked, mark_closed, spawns, closed = -1;
static const char *spawn_path;
static int spawn_count, spawn_fds[STD_FDS];
static struct inheritance spawn_how;
static char *const *spawn_argv, *const *spawn_envp;

int m_access(const char *path, int mode) { return script_there && !strcmp(path, SCRIPT) && mode == READABLE ? 0 : -1; }
int m_open(const char *path, int flags, ...)
{
    if (!strcmp(path, RAN_MARK) && flags == WRITE_NEW) {
        if (!mark_opens) return -1;
        marked++;
        return MARK_FD;
    }
    return null_opens && !strcmp(path, NULL_DEVICE) && flags == READ_WRITE ? FAKE_FD : -1;
}
int m_close(int fd)
{
    if (fd == MARK_FD) mark_closed++;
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
    } else {
        check(0, "unknown case");
    }
    return fails != 0;
}
