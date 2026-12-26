/* screen: the whole screen monitor, live gauges and the graphs of the saved logs */
/* usage: screen FILES READER APP USB gauges|graphs /proc/<pid>...  or, after a crash, screen --off FILES */
/* FILES.log is ours. FILES.own is there while we have the screen or the knob, --off gives both back with it. FILES.page comes */
/* from the plugin: which of its pages is in front, M the Monitor page, L its logs, - none, and the events it got. */
/* FILES.open comes from screen.sh when the monitor is opened once more, FILES.logs when we ask it for the logs */
/* READER.want and .list tell the reader what to read, its values are in READER.txt (../main.c explains them) */
/* APP has screen.txt with the settings, screen.sh, read.sh and the logs, USB is where the stick is */
typedef struct FILE FILE;
extern FILE *fopen(const char *, const char *);
extern int fprintf(FILE *, const char *, ...);
extern int fflush(FILE *);
extern int fclose(FILE *);
extern int unlink(const char *);
extern int rename(const char *, const char *);
extern int getppid(void);
extern unsigned alarm(unsigned);
extern void (*signal(int, void (*)(int)))(int);
struct moment { long s, ns; };
extern int clock_gettime(int, struct moment *);
extern int setprio(int, int);
extern int gf_dev_select_zone(void *, int);

static FILE *lg;
static int loglines;
#define LOG(...) do { if (lg && loglines < 3000) { ++loglines; fprintf(lg, __VA_ARGS__); fflush(lg); } } while (0)
#define NOTE(what, ...) LOG("%ld.%02ld s " what "\n", ms() / 1000, ms() % 1000 / 10, ##__VA_ARGS__)

static volatile int stopping;
static void on_signal(int s) { stopping = s; }

#ifndef STEADY_CLOCK
#define STEADY_CLOCK 2 /* does not jump when the car sets the time */
#endif

static long ms(void) /* since the start */
{
    static struct moment first;
    struct moment t;
    if (clock_gettime(STEADY_CLOCK, &t) != 0) clock_gettime(0, &t);
    if (!first.s) first = t;
    return (t.s - first.s) * 1000 + (t.ns - first.ns) / 1000000;
}

#include "../../../shared/load.h"

static int due(long *at, int every) /* 1 = it is time again */
{
    if (ms() < *at) return 0;
    *at = ms() + every;
    return 1;
}

#include "../../../shared/run.h"
#include "../../../shared/knob.h"
#include "../../../shared/layer.h"
#include "draw.h"
#include "units.h"
#include "gauges.h"
#include "warm.h"
#include "settings.h"
#include "graphs.h"
#include "reader.h"
#include "crash.h"
#include "others.h"

#define TICK 50 /* all times here are in ms */
#define PAGE_EVERY 200 /* new values on the screen, less often when load.h says so */
#define OTHERS_EVERY 250
#define FRONT_EVERY 1000
#define KNOB_WAIT 5000
#define OPTIONS_IDLE 8000 /* without a turn or a press, then the gauges come back */
#define SETTINGS_IDLE 60000
#define GRAPHS_IDLE 300000
#define OVER_WAIT 60000 /* the reader ended, then we close */
#define HIDDEN_LIMIT 120000 /* when nothing is recorded */
#define SHOW_AFTER 1000 /* once nothing is in the way any more */
#define SAID 8000 /* how long a word about the last recording stays */
#define LONG_READ 300 /* then we say that a log is being read */
#define HANGS 5 /* s without a sign of life, then the alarm comes */
#define ALARMS 2 /* so often in a row while we hold the knob, then the system ends us and screen.sh tidies up */
#define ALARMS_FREE 3 /* the same while the iDrive still has its knob */
#define SLOW 1000 /* ms, standing still for longer goes in the log */
#define LAST_WORDS 4000 /* how long we say why we close */
#define KNOB_TRIES 3
#define KNOB_PAUSE 2000
#define BELOW_THE_IDRIVE 9 /* priority, programs normally have 10 */

static int hidden, repaint;
static const char *why; /* we close although nobody asked for it, in words for the owner */

/* A busy iDrive (its first minutes) can give us no time for many seconds. Then the alarm comes once and the program just goes on. */
/* One that really hangs gets here again and again */
static volatile int alarms; /* since the last sign of life */
static const char *doing = "starting";

static void on_alarm(int s)
{
    if (++alarms >= (held ? ALARMS : ALARMS_FREE)) { signal(s, (void (*)(int))0); alarm(1); return; }
    signal(s, on_alarm); /* QNX takes it away each time it ran */
    alarm(HANGS);
}

static void alive(const char *what)
{
    static long before;
    long now = ms();
    if (before && now - before > SLOW) NOTE("stood still for %ld ms at: %s", now - before, doing);
    if (alarms) repaint = 1; /* the alarm may have cut a drawing call short */
    before = now;
    doing = what;
    alarms = 0;
    alarm(HANGS);
}

static long last_input, knob_until, hidden_since;

/* painting, right on the one picture that shows. How long it takes goes in the log */

enum { TURN, UPDATE, WHOLE, KINDS };
static struct { long n, ms, most; } spent[KINDS];
static long painting_since;

static int start_painting(void)
{
    painting_since = ms();
    return !hidden && mine >= 0 && gf_context_set_surface(ctx, surf[0]) == 0 && gf_draw_begin(ctx) == 0;
}

static void end_painting(int kind)
{
    long t;
    gf_draw_flush(ctx); gf_draw_end(ctx);
    gf_layer_set_surfaces(own, &surf[0], 1);
    gf_layer_update(own, 0);
    t = ms() - painting_since;
    ++spent[kind].n;
    spent[kind].ms += t;
    if (t > spent[kind].most) spent[kind].most = t;
}

static void log_painting(void)
{
    static const char *const names[] = {"turns", "updates", "whole pictures"};
    int k;
    for (k = 0; k < KINDS; ++k) if (spent[k].n) NOTE("%s: %ld, %ld ms together, %ld ms at most", names[k], spent[k].n, spent[k].ms, spent[k].most);
    memset(spent, 0, sizeof spent);
    NOTE("%s", say_load());
}

static void paint_all(void)
{
    if (!start_painting()) return;
    if (screen >= LOGS) { want_all(); draw_parts(); } else draw_all();
    end_painting(WHOLE);
}

/* our picture is as big as the screen. The graphics memory has zones: ours has 3 MB, too little for it. BMW's layermanager */
/* gives programs two of that size from zone 1, which has 34 MB. We take one */
#define OUR_ZONE 0
#define BIG_ZONE 1

static int show_screen(void)
{
    int i, rc;
    if (SW != W || SH != H) { NOTE("unexpected screen size"); return -1; }
    for (i = 0; i < OUR_LAYERS; ++i) {
        if (take_layer(our_layers[i]) != 0) continue;
        if ((rc = gf_dev_select_zone(dev, BIG_ZONE)) == 0) rc = gf_surface_create_layer(&surf[0], &own, 1, 0, W, H, FMT, 0, 1);
        gf_dev_select_zone(dev, OUR_ZONE);
        NOTE("picture in zone %d rc=%d", BIG_ZONE, rc);
        if (rc != 0) { surf[0] = 0; drop(); return -1; } /* no other layer would help */
        if ((rc = gf_context_create(&ctx)) != 0) { ctx = 0; NOTE("drawing rc=%d", rc); drop(); return -1; }
        if (save_taken() != 0) { drop(); return -1; }
        paint_all();
        if (show_layer(W, H) == 0) { save_taken(); return 0; } /* once more, now with its place before */
        hide_screen();
    }
    NOTE("no layer could show the monitor");
    return -1;
}

/* while something else needs the screen: a call, the camera, the parking sensors or the USB menu. The reader goes on */
static void hide(void)
{
    give_all_back();
    hidden = 1;
    hidden_since = ms();
    if (screen < LOGS) screen = GAUGES;
    NOTE("hidden");
}

static int unhide(void)
{
    hidden = 0;
    NOTE("back");
    last_input = ms();
    knob_until = ms() + KNOB_WAIT;
    return show_screen();
}

static void stay_in_front(void) /* only the volume bar may be on top */
{
    static int raised;
    unsigned o[MAXL];
    int place = nl - 1, moved_it;
    if (get_order(o) != 0) return;
    if (o[nl - 1] == BAR_LAYER && mine != BAR_LAYER) --place;
    moved_it = move_to(mine, place);
    if (moved_it > 0 && ++raised <= 20) NOTE("moved to the front again");
}

/* what goes on whether the knob is turned or not, also while its place is searched */
static void live_on(void)
{
    static long front, news, others;
    int fresh, was = rec_seconds;

    alive("running");
    if (readers) keep_reader();
    if (due(&others, OTHERS_EVERY)) look_for_others();
    if (watch_load()) NOTE("CPU of 1000: us %d, all programs %d, pace %d", load.mine, load.all, load.slow);
    fresh = due(&news, PAGE_EVERY << load.slow) && take_page();
    if (hidden || mine < 0) return;
    if (due(&front, FRONT_EVERY)) stay_in_front();
    if (!shows_tiles()) return;
    if (recording && live && !rec_since) { rec_since = ms(); new_status = 1; }
    if (recording && rec_since) rec_seconds = (int)((ms() - rec_since) / 1000);
    if (said[0] && ms() - said_at > SAID) { said[0] = 0; new_status = 1; }
    if (!fresh && !new_status && rec_seconds == was) return;
    if (!start_painting()) return;
    if (new_status) draw_top(); else if (rec_seconds != was) draw_rec_time();
    new_status = 0;
    if (fresh) update_tiles();
    end_painting(UPDATE);
}

static void show_progress(int percent)
{
    (void)percent;
    live_on();
    if (in_the_way && !hidden) hide(); /* the camera does not wait for the search */
}

static void breathe(void)
{
    alive("reading a log");
    if (readers) { keep_reader(); take_page(); }
    if (reading_since && ms() - reading_since > LONG_READ && start_painting()) {
        reading_since = 0;
        fill(BACK, 0, FOOT_Y - text.above, W, H);
        draw_foot("Reading the log");
        end_painting(TURN);
    }
    usleep(1000);
}

static void show_view(int graphs)
{
    if (graphs) open_list();
    else {
        if (screen >= LOGS) screen = GAUGES;
        if (!readers || reader_over) { readers = reader_over = 0; start_reader(); }
    }
}

/* back from the list of logs. 1 = close */
static int leave_graphs(void)
{
    close_log_file();
    if (!readers) return 1;
    screen = GAUGES;
    home_page = 'M'; /* opened from the iDrive's page of logs, while the gauges were hidden: they hide again */
    look_at_page();
    if (!in_the_way) paint_all();
    return 0;
}

/* 1 = close */
static int use_knob(void)
{
    static int missed;
    int turned, pressed, back_pressed, closes = 0, idle = screen == OPTIONS ? OPTIONS_IDLE : screen >= LOGS ? GRAPHS_IDLE : SETTINGS_IDLE;
    if (read_knob(&turned, &pressed, &back_pressed) < 0) {
        if (held && ++missed < 10) return 0; /* one look that failed, try again */
        NOTE("the knob is gone, power mode %u", mode);
        if (held) { why = "The monitor had to close"; return 1; }
        knob_until = ms() + KNOB_WAIT; /* the iDrive took it back, maybe only for a moment */
        missed = 0;
        return 0;
    }
    missed = 0;
    if (other_key) { NOTE("another key, %u", other_key); return 1; }
    if (mode != taken.mode) save_taken();
    ++still;
    if (!turned && !pressed && !back_pressed) {
        if (screen == GAUGES || ms() - last_input < idle) return 0;
        NOTE("nothing turned or pressed");
        if (screen >= LOGS) return leave_graphs();
        screen = GAUGES;
        paint_all();
        return 0;
    }
    last_input = ms();
    if (screen >= LOGS) {
        if (use_graphs(turned, pressed, back_pressed)) return leave_graphs();
        if (start_painting()) { draw_parts(); end_painting(TURN); }
        return 0;
    }
    if (!start_painting()) return 0;
    if (turned) turn(turned);
    if (pressed) press();
    if (back_pressed) closes = back();
    end_painting(TURN);
    touched = 1;
    if (closes) NOTE("closed with BACK");
    if (open_logs) { open_logs = 0; open_list(); paint_all(); }
    return closes;
}

static void run(void)
{
    int parent = getppid(), deck;
    long looked = 0, painted = ms() + 60000, over_since = 0, clear_since = 0;

    while (!stopping) {
        live_on();
        if (due(&painted, 60000)) log_painting();
        if (getppid() != parent) { NOTE("screen.sh is gone"); return; } /* nobody would tidy up after us */
        if (due(&looked, 1000) && !knob_is_there() && !knob_is_there()) { NOTE("HmiMain is gone"); why = "The monitor had to close"; return; }
        if (repaint) { repaint = 0; paint_all(); }
        if (screen == GAUGES && (deck = check_warm())) {
            touched = 1;
            NOTE("warm up deck: %s", warming ? "on" : "off");
            if (deck == OTHER_DECK) paint_all();
        }
        if (readers && touched) { touched = 0; tell_choice(); }
        if (changed && screen == GAUGES) save_settings();
        if (listing && screen == LOGS && take_list()) paint_all();
        if (asked) { show_view(asked == 'L'); asked = 0; paint_all(); }
        if (!reader_over || screen >= LOGS) over_since = 0;
        else if (!over_since) over_since = ms();
        else if (hidden || ms() - over_since > OVER_WAIT) { NOTE("the reader ended"); why = status; return; }
        if (in_the_way) {
            clear_since = 0;
            if (!hidden) hide();
            if (!recording && ms() - hidden_since > HIDDEN_LIMIT) { NOTE("hidden for too long"); return; }
        } else if (hidden) {
            if (!clear_since) clear_since = ms();
            if (ms() - clear_since > SHOW_AFTER && unhide() != 0) return;
        } else if (held) {
            if (use_knob()) return;
        } else if (take_knob_safely() != 0 && ms() > knob_until) { NOTE("the knob is not free"); why = "The monitor could not open"; return; }
        usleep(TICK * 1000);
    }
}

/* says why we close, for a few seconds. The iDrive has its knob back by then, and leaving its page ends it at once */
static void last_words(void)
{
    long end = ms() + LAST_WORDS;
    if (!why || stopping || hidden || mine < 0) return;
    wait_for_let_go();
    give_knob_back();
    if (!start_painting()) return;
    fill(BACK, 0, 0, W, H);
    text_mid(&head, W / 2, 180, INK, BACK, why);
    text_mid(&text, W / 2, 240, DIM, BACK, "Please open it again");
    end_painting(WHOLE);
    while (ms() < end && !stopping && !in_the_way) { alive("last words"); look_for_others(); usleep(TICK * 1000); }
}

/* the iDrive may be busy or half asleep when we come up, so not only once */
static void look_for_knob(void)
{
    int i;
    long until;
    for (i = 0; i < KNOB_TRIES && !knob.ctl && !stopping; ++i) {
        for (until = ms() + (i ? KNOB_PAUSE : 0); ms() < until && !stopping; usleep(TICK * 1000)) show_progress(0);
        find_knob();
    }
}

int main(int argc, char **argv)
{
    int i, off = argc == 3 && argv[1][0] == '-';
    struct moment t;

    if (!off && argc < 6) return 2;
    files = argv[off ? 2 : 1];
    lg = fopen(path(files, ".log"), "a");
    if (off) return clean_up();
    setprio(0, BELOW_THE_IDRIVE);
    for (i = 1; i <= 15; ++i) if (i == 2 || i == 3 || i == 15) signal(i, on_signal);
    signal(1, (void (*)(int))1);
    signal(14, on_alarm);
    alive("starting");
    clock_gettime(STEADY_CLOCK, &t);
    NOTE("== opened with %s, %ld s after the iDrive started", argv[5], t.s);
    reader = argv[2];
    app = argv[3];
    lay_out_paths(argv[4]);
    load_settings();
    home_page = starts(argv[5], "graphs") ? 'L' : 'M';
    show_view(home_page == 'L');
    alive("looking for the screen");
    if (attach_screen() != 0) goto end;
    alive("looking for HmiMain");
    for (i = 6; i < argc && as < 0; ++i) open_hmi(argv[i]);
    if (as < 0) { NOTE("HmiMain is not there"); goto end; }
    alive("looking for the sound");
    find_sound(argv + 6, argc - 6);
    alive("the first picture");
    look_for_others();
    if (in_the_way) { hidden = 1; hidden_since = ms(); }
    else if (show_screen() != 0) goto end;
    look_for_knob();
    if (!knob.ctl) { NOTE("the knob was not found"); why = "The monitor could not open"; goto end; }
    last_input = ms();
    knob_until = ms() + KNOB_WAIT;
    run();
end:
    if (stopping) NOTE("signal %d", stopping);
    last_words();
    alive("closing");
    give_all_back();
    if (readers) tell_reader('-');
    if (changed) save_settings();
    log_painting();
    detach_screen();
    if (as >= 0) close(as);
    NOTE("closed");
    if (lg) fclose(lg);
    return why ? 3 : 0;
}
