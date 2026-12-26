/* what else needs the screen. Everything that comes and goes is logged with its time, to see which signs can be trusted */
extern int kill(int, int);

#ifndef MENU_PID
#define MENU_PID "/tmp/cictools-menu.pid" /* there while the USB menu is up */
#endif
#define BAR_LAYER 7 /* the volume bar's, it may stay in front of ours */

enum { CAMERA = 1, OTHER_PAGE = 2, PARKING = 4, USB_MENU = 8 };
static int in_the_way;
static char home_page; /* the page of the iDrive we belong to, M or L */
static char asked; /* the same, when the monitor was opened once more */

/* BMW's main program knows where the sound comes from. Only read, and only where it was on every start so far */
#define ROOT_CODE 0x466444u
#define ROOT_DATA 0x84a7444u
#define SOUND_AT 0x85b4444u
#define SOUND_CLASS 0x842fb80u /* its first word */
#define SOUND_ID 0x10017u /* at +0x08 */
#define SOUND_SOURCE 0x4cu
#define PARKING_BEEPS 38

static int sound_fd = -1;

static int sound_source(void) /* -1 = it can not be read */
{
    unsigned char b[SOUND_SOURCE + 4] __attribute__((aligned(8)));
    if (sound_fd < 0 || peek_in(sound_fd, SOUND_AT, b, sizeof b) != 0 || le32(b) != SOUND_CLASS || le32(b + 8) != SOUND_ID) return -1;
    return b[SOUND_SOURCE];
}

static void find_sound(char **procs, int n)
{
    int i;
    for (i = 0; i < n && sound_fd < 0 && !stopping; ++i) sound_fd = open_program(procs[i], "Root", ROOT_CODE, ROOT_DATA, 0);
    NOTE("sound source %d", sound_source());
}

static void set_in_the_way(int what, int on, const char *name)
{
    if (!!(in_the_way & what) == on) return;
    in_the_way ^= what;
    NOTE("%s %s", name, on ? "in the way" : "gone");
}

/* these count from the moment they change, what is there when we open was there on purpose */
static void look_at_camera(void)
{
    static int was = -1;
    int src[4], dst[4], now = nl > CAPTURE && layer_on(CAPTURE, src, dst) > 0;
    if (was >= 0 && now != was) { NOTE("layer %d %s", CAPTURE, now ? "on" : "off"); set_in_the_way(CAMERA, now, "camera or video"); }
    was = now;
}

static void look_at_sound(void)
{
    static int was = -1;
    int now = sound_source();
    if (now >= 0 && was >= 0 && now != was) { NOTE("sound source %d", now); set_in_the_way(PARKING, now == PARKING_BEEPS, "parking sensors"); }
    was = now;
}

static void look_at_page(void)
{
    static char last[33];
    char now[33];
    read_file(path(files, ".page"), now, sizeof now);
    if (!now[0]) return;
    if (!same(now, last)) { add(last, now); NOTE("page %s", now); }
    set_in_the_way(OTHER_PAGE, now[0] != home_page, "another page");
}

static void look_at_menu(void)
{
    char pid[12];
    int n;
    set_in_the_way(USB_MENU, read_file(MENU_PID, pid, sizeof pid) > 0 && whole(pid, &n) && n > 1 && kill(n, 0) == 0, "USB menu");
}

static void look_at_request(void)
{
    char word[12];
    if (!read_file(path(files, ".open"), word, sizeof word)) return;
    unlink(path(files, ".open"));
    NOTE("opened once more with %s", word);
    asked = starts(word, "graphs") ? 'L' : 'M';
    home_page = asked;
}

static void look_for_others(void)
{
    look_at_request();
    look_at_camera();
    look_at_sound();
    look_at_page();
    look_at_menu();
}
