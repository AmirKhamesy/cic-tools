/* HMI plugin: HmiMain loads it at boot, it only starts the boot script */
#define SCRIPT "/mnt/hbdebug/cic-tools/start.sh"
#define SHELL "/bin/ksh"
#define NULL_DEVICE "/dev/null"
#define RAN_MARK "/tmp/cictools-plugin-ran" /* in RAM: the menu shows HmiMain ran the plugin this start */
#define LOAD_MARK "/tmp/cictools-plugin-loaded" /* in RAM: HmiMain loaded the library this start, before create */
#define READABLE 4
#define READ_WRITE 2
#define WRITE_NEW 0x301 /* write only, create, truncate */
#define MARK_MODE 0644
#define STD_FDS 3
#define NEW_GROUP 0
#define SET_GROUP 0x1
#define SET_SIGMASK 0x2
#define SET_SIGDEF 0x4
#define NO_ZOMBIE 0x2000
#define INHERIT_BYTES 88 /* what this libc's own spawnve hands to spawn */

int access(const char *path, int mode);
int open(const char *path, int flags, ...);
int close(int fd);
int spawn(const char *path, int fd_count, const int fd_map[], const void *inherit, char *const argv[], char *const envp[]);
extern char **environ;

/* the CIC's struct inheritance, only the leading fields are set */
struct inheritance {
    unsigned int flags;
    int pgroup;
    unsigned int sigmask[2];
    unsigned int sigdefault[2];
    unsigned char rest[INHERIT_BYTES - 24];
};

/* what HmiMain looks up by name: three unused words, then create and destroy */
struct plugin_info {
    unsigned long unused[3];
    void *(*create)(void *dispatcher, const char *name, const void *dependencies, const void *parameters);
    void (*destroy)(void *app);
};

static int started;

/* leaves an empty marker in RAM, creating it, so the menu can read it later */
static void mark(const char *path)
{
    int fd = open(path, WRITE_NEW, MARK_MODE);
    if (fd >= 0)
        close(fd);
}

/* init: runs when HmiMain loads the library, before create */
__attribute__((visibility("hidden"))) void on_load(void)
{
    mark(LOAD_MARK);
}

/* new process group, no blocked or ignored signals, no zombie, stdin/out/err on /dev/null and no other files of HmiMain */
static void start_script(void)
{
    static char *argv[] = { "ksh", SCRIPT, 0 };
    struct inheritance how = { 0 };
    int fds[STD_FDS];
    int fd;

    if (access(SCRIPT, READABLE) != 0)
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

/* returns no app, so no menu entry, it only starts the script once */
static void *create(void *dispatcher, const char *name, const void *dependencies, const void *parameters)
{
    if (!started) {
        started = 1;
        mark(RAN_MARK);
        start_script();
    }
    return 0;
}

static void destroy(void *app)
{
}

const struct plugin_info pluginAppInfo = { { 0, 0, 0 }, create, destroy };
