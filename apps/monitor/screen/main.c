/* screen: the whole screen monitor, live gauges and the graphs of the saved logs */
/* usage: screen FILES READER APP USB gauges|graphs /proc/<pid>...  or, after a crash, screen --off FILES */
/* FILES.log is ours. FILES.own is there while we have the screen or the knob, --off gives both back with it. FILES.page comes */
/* from the plugin: which of its pages is in front, M the Monitor page, L its logs, - none, and the events it got. */
/* FILES.open comes from screen.sh when the monitor is opened once more, FILES.logs when we ask it for the logs */
/* READER.want and .list tell the reader what to read, its values are in READER.txt (../main.c explains them) */
/* APP has screen.txt with the settings, screen.sh, read.sh and the logs, USB is where the stick is */
#include "../../../shared/program.h"
#include "../../../shared/run.h"
#include "../../../shared/knob.h"
#include "../../../shared/layer.h"
#include "../../../shared/draw.h"
#include "units.h"
#include "gauges.h"
#include "warm.h"
#include "settings.h"
#include "graphs.h"
#include "reader.h"
#include "../../../shared/crash.h"
#include "../../../shared/others.h"
#include "../../../shared/window.h"

#define PAGE_EVERY 200 /* new values on the screen, less often when load.h says so */
#define OTHERS_EVERY 250
#define FRONT_EVERY 1000
#define OPTIONS_IDLE 8000 /* without a turn or a press, then the gauges come back */
#define SETTINGS_IDLE 60000
#define GRAPHS_IDLE 300000
#define OVER_WAIT 60000 /* the reader ended, then we close */
#define HIDDEN_LIMIT 120000 /* when nothing is recorded */
#define SHOW_AFTER 1000 /* once nothing is in the way any more */
#define SAID 8000 /* how long a word about the last recording stays */
#define LONG_READ 300 /* then we say that a log is being read */
#define BELOW_THE_IDRIVE 9 /* priority, programs normally have 10 */

static char asked; /* the page, when the monitor was opened once more */
static long last_input, hidden_since;

static void paint_all(void)
{
    if (!start_painting()) return;
    if (screen >= LOGS) { want_all(); draw_parts(); } else draw_all();
    end_painting(WHOLE);
}

/* while something else needs the screen: a call, the camera, the parking sensors or the USB menu. The reader goes on */
static void hide(void)
{
    without = 0;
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
    return show_screen();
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
        missed = 0;
        lose_knob();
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
        if (due(&looked, 1000) && !hmi_is_there() && !hmi_is_there()) { NOTE("HmiMain is gone"); why = "The monitor had to close"; return; }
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
        } else if (get_knob() < 0) { NOTE("the knob is not free"); why = "The iDrive is still busy"; return; }
        usleep(TICK * 1000);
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
    last_input = ms();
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
