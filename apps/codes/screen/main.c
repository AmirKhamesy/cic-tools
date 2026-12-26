/* screen: the whole screen fault code reader */
/* usage: screen FILES APP /proc/<pid>...  or, after a crash, screen --off FILES */
/* read.sh and clear.sh fill FILES.txt, save.sh takes FILES.report to the USB drive. FILES.log is ours, FILES.own is there while we have */
/* the screen or the knob, --off gives both back with it. FILES.open comes from screen.sh when it is opened once more, FILES.usb too */
#include "../../../shared/program.h"
#include "../../../shared/run.h"
#include "../../../shared/knob.h"
#include "../../../shared/layer.h"
#include "../../../shared/draw.h"
#define MAX_PATH 160
static const char *files, *app;
static int knob_is_ours, new_status;
#include "../../../shared/files.h"
#include "../../../shared/crash.h"
#include "../../../shared/others.h"
#define TICK 25
#include "../../../shared/window.h"
#include "car.h"
#include "report.h"
#include "view.h"

#define NEWS_EVERY 100
#define OTHERS_EVERY 250
#define FRONT_EVERY 1000
#define USB_EVERY 500
#define IDLE 300000
#define HIDDEN_LIMIT 120000
#define SHOW_AFTER 1000 /* once nothing is in the way any more */
#define OUR_PAGE 'C'
#define PRIORITY 10 /* as most programs. The iDrive has 11, with less than 10 nothing is left for us while it starts */

static long last_input, hidden_since;

static void paint_all(void)
{
    if (!start_painting()) return;
    draw_all();
    end_painting(WHOLE);
}

static void hide(void)
{
    without = 0;
    give_all_back();
    hidden = 1;
    hidden_since = ms();
    NOTE("hidden");
}

static int unhide(void)
{
    hidden = 0;
    NOTE("back");
    last_input = ms();
    return show_screen();
}

static void look_for_others(void)
{
    char word[12];
    if (read_file(path(files, ".open"), word, sizeof word)) { unlink(path(files, ".open")); last_input = ms(); NOTE("opened once more"); }
    look_at_camera();
    look_at_sound();
    look_at_page();
    look_at_menu();
}

/* what goes on whether the knob is turned or not, also while its place is searched */
static void live_on(void)
{
    static long front, news_at, others, usb_at;
    int fresh = 0, was = checking, said;

    alive("running");
    if (due(&others, OTHERS_EVERY)) look_for_others();
    if (watch_load()) NOTE("CPU of 1000: us %d, all programs %d, pace %d", load.mine, load.all, load.slow);
    if (!due(&news_at, checking ? NEWS_EVERY : NEWS_EVERY << load.slow)) return; /* a check only takes seconds */
    if (checking) fresh = take_news(0);
    said = look_at_saving();
    if (due(&usb_at, USB_EVERY)) said |= look_at_usb();
    if (was && !checking) {
        job_over();
        show_result();
        last_input = ms();
        fresh = 1;
        NOTE("%s ended: %s", mode_now == CLEAR ? "clear" : mode_now == FIND ? "search" : "check", mode_now == FIND ? status : result());
        if (refusal) NOTE("not cleared: %c", refusal);
    }
    if (hidden || mine < 0) return;
    if (due(&front, FRONT_EVERY)) stay_in_front();
    if (!fresh && !said && !checking && !drawn_wait && !is_waiting()) return;
    if (!start_painting()) return;
    update(fresh || said);
    end_painting(UPDATE);
}

static void show_progress(int percent)
{
    (void)percent;
    live_on();
    if (in_the_way && !hidden) hide(); /* the camera does not wait for the search */
}

/* 1 = close */
static int use_knob(void)
{
    static int missed;
    int turned, pressed, back_pressed, closes = 0;
    if (read_knob(&turned, &pressed, &back_pressed) < 0) {
        if (held && ++missed < 10) return 0; /* one look that failed, try again */
        missed = 0;
        lose_knob();
        return 0;
    }
    missed = 0;
    if (other_key) { NOTE("another key, %u", other_key); return 1; }
    if (mode != taken.mode) save_taken();
    if (!turned && !pressed && !back_pressed) {
        if (checking || ms() - last_input < IDLE) return 0;
        NOTE("nothing turned or pressed");
        return 1;
    }
    last_input = ms();
    touched = 1;
    if (pressed && !turned && press_button()) { paint_all(); return 0; }
    if (!start_painting()) return 0;
    if (turned) turn(turned);
    if (pressed) press();
    if (back_pressed) closes = back();
    end_painting(TURN);
    if (closes) NOTE("closed with BACK");
    return closes;
}

static void run(void)
{
    int parent = getppid();
    long looked = 0, painted = ms() + 60000, clear_since = 0;

    while (!stopping) {
        live_on();
        if (due(&painted, 60000)) log_painting();
        if (getppid() != parent) { NOTE("screen.sh is gone"); return; } /* nobody would tidy up after us */
        if (due(&looked, 1000) && !hmi_is_there() && !hmi_is_there()) { NOTE("HmiMain is gone"); why = "The fault codes had to close"; return; }
        if (repaint) { repaint = 0; paint_all(); }
        if (in_the_way) {
            clear_since = 0;
            if (!hidden) hide();
            if (!checking && !saving && ms() - hidden_since > HIDDEN_LIMIT) { NOTE("hidden for too long"); return; }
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

    if (!off && argc < 4) return 2;
    files = argv[off ? 2 : 1];
    lg = fopen(path(files, ".log"), "a");
    if (off) return clean_up();
    setprio(0, PRIORITY);
    for (i = 1; i <= 15; ++i) if (i == 2 || i == 3 || i == 15) signal(i, on_signal);
    signal(1, (void (*)(int))1);
    signal(14, on_alarm);
    alive("starting");
    NOTE("== opened");
    app = argv[2];
    home_page = OUR_PAGE;
    look_at_usb();
    if (find_last()) { if (checking) { sort_rows(); show_job(); } else show_result(); }
    alive("looking for the screen");
    if (attach_screen() != 0) goto end;
    alive("looking for HmiMain");
    for (i = 3; i < argc && as < 0; ++i) open_hmi(argv[i]);
    if (as < 0) { NOTE("HmiMain is not there"); goto end; }
    alive("looking for the sound");
    find_sound(argv + 3, argc - 3);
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
    log_painting();
    detach_screen();
    if (as >= 0) close(as);
    NOTE("closed");
    if (lg) fclose(lg);
    return why ? 3 : 0;
}
