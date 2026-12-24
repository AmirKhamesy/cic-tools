/* HMI plugin: starts the boot script and adds the CIC Tools page to the Multimedia menu */
#define BASE "/mnt/hbdebug/cic-tools"
#define SCRIPT BASE "/start.sh"
#define SWITCH BASE "/switch.sh"
#define OPEN BASE "/open.sh"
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

/* the numbers in CicTools.xml */
enum { TOOLS_PAGE = 10, VOLUME_PAGE = 20, LOOK_PAGE = 30 };
enum { SWITCH_VOLUME = 101, OPEN_MENU = 103, PICK_CLASSIC = 122, PICK_MODERN = 125 };
enum { VOLUME_ON = 111, VOLUME_TEXT = 112, VERSION_TEXT = 113, VOLUME_LINK = 114, LOOK_LINK = 115, OPEN_TEXT = 116 };
enum { CLASSIC_ON = 131, CLASSIC_TEXT = 132, MODERN_ON = 133, MODERN_TEXT = 134 };
#define ON_FOCUS 1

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
    int there = access(STICK_MENU, EXISTS) == 0;

    bmw.set_text(app, OPEN_TEXT, there ? "Open USB menu" : "Plug in the USB stick to update");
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

static int on_page(void *app, const void *parcel)
{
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

static void *make_page(void *dispatcher, const char *name, const void *dependencies, const void *parameters)
{
    void *string[4] = { 0 };
    struct delegate to;
    unsigned int i;
    void *app;

    if (!find_bmw() || !(app = bmw.allocate(APP_BYTES)))
        return 0;
    bmw.make_string(string, name);
    bmw.make_app(app, dispatcher, string, dependencies, parameters);
    bmw.free_string(string);
    /* read once, switch.sh saves a change too late for the next page */
    volume_on = access(VOLUME_OFF, EXISTS) != 0;
    look = &looks[access(VOLUME_MODERN, EXISTS) == 0];
    page_app = to.object = app;
    to.call = on_page;
    bmw.on_event(app, TOOLS_PAGE, ON_FOCUS, &to);
    bmw.on_event(app, VOLUME_PAGE, ON_FOCUS, &to);
    bmw.on_event(app, LOOK_PAGE, ON_FOCUS, &to);
    to.call = on_switch_volume;
    bmw.on_action(app, SWITCH_VOLUME, &to);
    to.call = on_open_menu;
    bmw.on_action(app, OPEN_MENU, &to);
    to.call = on_pick_look;
    for (i = 0; i < LOOKS; ++i) {
        to.object = (void *)&looks[i];
        bmw.on_action(app, looks[i].action, &to);
    }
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
