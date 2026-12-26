/* checks what the fault code screen draws and what the knob does, on the Mac with the CIC's screen faked: look_test check|xclear|many|save FOLDER */
/* The pictures go to FOLDER, NEWS=FILE also draws a real check */
struct moment;
static int test_clock(int, struct moment *);
#define clock_gettime test_clock /* stands still, so a picture can be painted twice */
#define main screen_main
#include "../main.c"
#undef main
#undef clock_gettime
#include "../../../../shared/test/look.h"

static void whole_picture(void) { draw_all(); }

static char dir[300];
static long clock_at = 1000;
static int test_clock(int which, struct moment *t) { t->s = clock_at; t->ns = 0; return 0; }
static const char start[] = "# tester F7: answered\n# modules: 6 fitted\n? 12\n? 18\n? 40\n? 01\n? 60\n? 5A\n";

static void tell(const char *more) /* the reader writes a little more */
{
    int fd = open(path(files, ".txt"), O_ADD, 0644);
    write(fd, more, strlen(more));
    close(fd);
}

static void begin(void) /* all modules, from the first page */
{
    screen = START; at[START] = ALL_MODULES;
    touched = saving = saved = 0; *trouble = 0;
    press_button();
    paint_all();
}

static int step(void) /* one round of the main loop, 1 = what was painted is all there is to paint */
{
    int was = checking, fresh = 0, i;
    for (i = 0; i < 2 || fresh > i - 2; ++i, ++clock_at) fresh += take_news(0); /* one line after the other, until there are no more */
    if (was && !checking) { job_over(); show_result(); }
    update(fresh);
    return same_as_whole();
}

static void end_check(const char *rest)
{
    tell(rest);
    tell(".\n");
    step();
}

static int wrote(const char *name, const char *what) { static char s[400]; read_file(path(files, name), s, sizeof s); return !strcmp(s, what); }

static const char *says(int row) { unsigned c; return found_word(&tiles[order[row]], &c); }

static void go(int i) { turn(-200); while (at[screen] < i) { int was = at[screen]; turn(1); if (at[screen] == was) break; } }

#define FOUND "> 12\t0\t6\n+ 12\t1\n- A\t0\t102A3B\t0\tP0100\tAir mass meter\tNo current.\tPlug;Wire\tLook\tSlowly\n- S\t0\t1F2030\t0\t\tOil level\t\t\t\t\n> 18\t1\t6\n+ 18\t1\n> 40\t2\t6\n+ 40\t0\n> 01\t3\t6\n+ 01\t1\n- S\t0\t930001\t0\t\tAirbag fault\t\t\t\t\n> 60\t4\t6\n+ 60\t1\n- S\t1\tE12C00\t0\t\tMessage missing\t\t\t\t\n> 5A\t5\t6\n+ 5A\t1\n= 3 faults in 2 modules\n"

static int fits(const struct font *f, const char *s, int room, const char *what)
{
    if (width(f, s) <= room) return 1;
    printf("       %s: %s is %d too wide\n", what, s, width(f, s) - room);
    return 0;
}

static void test_check(void)
{
    ntiles = 0; screen = START; *status = 0;
    whole_picture();
    save("1-start");
    turn(1);
    check(at[START] == SOME_MODULES && same_as_whole(), "the first page has two buttons");
    turn(5); turn(-1);
    check(at[START] == ALL_MODULES && same_as_whole() && back() == 1, "  and BACK closes it");
    begin();
    check(checking && screen == CAR && !ntiles && wrote(".mode", "r"), "one press checks everything");
    tell("* Opening the connection\n* Waiting for the car network\n");
    ++clock_at; take_news(0); update(1);
    check(nsteps == 1 && same_as_whole(), "what is done to get to the car comes one by one");
    check(step() && nsteps == 2, "  each stays for a moment");
    tell("* Signing on to the car\n* Checking connection to ZGW Gateway\n");
    check(step() && nsteps == 4, "  what is done has a check mark");
    save("connecting");
    tell("* Signing on to the car\n");
    check(step() && nsteps == 3, "  a step that is done once more takes the later ones with it");
    tell(start);
    check(step() && ntiles == 6 && nrows == 6, "every module of the car gets a row");
    save("2-found");
    tell("> 12\t0\t6\n* Reading fault codes\n");
    check(step() && now_tile == 0 && now_of == 6 && !strcmp(stage, "Reading fault codes") && nsteps == 3, "  the one that is read has the loading mark, and says what is done");
    tell("# 12: software 0F1910\n+ 12\t1\n- A\t0\t102A3B\t0\tP0100 P0101\tAir mass meter, signal: short circuit to battery positive\tThe wire has battery voltage on it.\tRubbed wire;Wrong plug\tLook at the plug;Measure the wire\tDrive slowly\n"
         "- S\t0\t1F20");
    check(step() && nfaults == 1 && tiles[0].active == 1, "  its faults come in, a line only once it is whole");
    tell("30\t1\t\t\t\t\t\t\n- P\t1\t2C5D01\t0\t\tMessage from the gateway missing\tNot heard.\tIt is off\tCheck its fuse\t\n> 18\t1\t6\n");
    check(step() && nfaults == 3 && tiles[0].faults == 2 && tiles[0].messages == 1 && !strcmp(says(0), "2 errors"), "  messages are counted apart");
    save("checking");
    turn(1);
    check(at[CAR] == FIRST_ROW && same_as_whole(), "a turn during the check goes to the first row");
    press();
    check(screen == MODULE && rows_in_list() == 3 && labelled(2) && !shows_clear(), "  a press opens what is known so far, without a clear");
    check(back() == 0 && screen == CAR && same_as_whole(), "  BACK goes back");
    tell("+ 18\t1\n> 40\t2\t6\n+ 40\t0\n> 01\t3\t6\n+ 01\t-\n> 60\t4\t6\n+ 60\t1\n- S\t1\tE12C00\t0\t\tMessage missing\tNot heard.\t\t\t\n> 5A\t5\t6\n+ 5A\t1\n- S\t0\t777777\t0\t\t\t\t\t\t\n= 3 faults in 2 modules\n");
    check(step(), "answers of all kinds");
    end_check("");
    check(!checking && at[CAR] == FIRST_ROW && !strcmp(result(), "3 errors in 2 modules") && same_as_whole(), "the end: the knob stays on the module it was on");
    check(order[0] == 0 && order[1] == 5 && !strcmp(says(2), "1 message") && !strcmp(says(5), "No errors") && !strcmp(says(3), "No answer") && !strcmp(says(4), "Cannot be read"), "  errors come first, what is well comes last");
    save("result");
    turn(-9);
    check(at[CAR] == CLEAR_ALL && same_as_whole(), "without a USB drive saving is passed over");
    usb = 1; drawn_save = -1; update(1);
    check(same_as_whole() && (turn(-1), at[CAR] == SAVE) && same_as_whole(), "  with one it is not");
    turn(99);
    check(at[CAR] == FIRST_ROW + 5 && same_as_whole(), "a fast turn stops at the last row");
    go(FIRST_ROW + 1); press();
    save("unknown");
    check(!strcmp(text_of(&faults[fault_at(0)]), "Unknown code") && !strcmp(shorter(&tiles[5]), "5A"), "an unknown code and an unknown module have their numbers");
    turn(-1);
    check(at[MODULE] == CLEAR_THIS && same_as_whole(), "  the clear button is above the faults");
    turn(1); press();
    check(screen == DETAILS && same_as_whole(), "  they open too");
    back(); back();
    go(FIRST_ROW); press(); press();
    save("details");
    check(screen == DETAILS && same_as_whole(), "a fault opens its page");
    back(); back();
    check(screen == CAR && back() == 1, "BACK on the result closes it");
    go(NEW_CHECK); press();
    check(screen == START && back() == 0 && screen == CAR, "a new check can be left again");
}

static void test_wait(void)
{
    ntiles = 0; screen = START; *status = 0; checking = 0;
    whole_picture();
    without = ms();
    update(0);
    check(!drawn_wait && same_as_whole(), "a short wait for the iDrive does not show");
    ++clock_at;
    update(0);
    check(drawn_wait && same_as_whole(), "a longer one has a page");
    save("busy");
    without = 0;
    update(0);
    check(!drawn_wait && same_as_whole(), "  that goes by itself");
}

static void test_choose(void)
{
    int i;
    ncar = ntiles = 0; screen = START; at[START] = SOME_MODULES; mode_now = 0;
    check(press_button() && checking && screen == CHOOSE && wrote(".mode", "f"), "choosing looks for the modules first");
    paint_all();
    tell("= Looking for modules\n");
    check(step(), "  and says so");
    tell(start);
    end_check("= 6 modules found\n");
    check(screen == CHOOSE && ncar == 6 && !count_chosen() && !has_result() && same_as_whole(), "  then lists them, none is chosen");
    turn(-5);
    check(at[CHOOSE] == EVERY_ONE, "  the check button can not be pressed yet");
    press();
    check(count_chosen() == 6 && same_as_whole(), "the first row chooses all of them");
    press();
    check(!count_chosen() && same_as_whole(), "  or none");
    turn(2); press(); turn(3); press();
    check(chosen[1] && chosen[4] && count_chosen() == 2 && same_as_whole(), "a press on a module chooses it");
    save("choose");
    turn(-20);
    check(at[CHOOSE] == CHECK_THEM && same_as_whole() && press_button() && checking && screen == CAR && wrote(".mode", "p"), "Check reads only these");
    tell("? 18\n? 60\n> 18\t0\t2\n+ 18\t1\n> 60\t1\t2\n+ 60\t1\n");
    end_check("= No faults found\n");
    check(ntiles == 2 && ncar == 6 && !strcmp(result(), "No errors found"), "  the list to choose from stays whole");
    go(NEW_CHECK); press(); turn(1); press_button();
    check(screen == CHOOSE && !checking && !count_chosen(), "  and is there at once the next time");
    back(); back();
    check(screen == CAR && ntiles == 2, "  BACK leads to the result again");
    ncar = ntiles = 0; screen = START; at[START] = SOME_MODULES;
    press_button(); paint_all();
    end_check("= No answer. Turn the ignition on\n");
    check(screen == START && !strcmp(status, "No answer. Turn the ignition on") && same_as_whole(), "no answer: back to the first page, which says why");
    for (i = 0; i < 3; ++i) turn(1);
    check(same_as_whole(), "  and goes on as always");
}

static void test_picks(void)
{
    begin();
    tell(start);
    end_check("> 12\t0\t6\n+ 12\t1\n- S\t0\t111111\t0\t\tOld\t\t\t\t\n+ 18\t1\n- A\t0\t222222\t0\t\tNew\t\t\t\t\n= 2 faults in 2 modules\n");
    check(at[CAR] == FIRST_ROW && order[0] == 1, "ends on the first module with an active fault");
    usb = 0;
    begin();
    tell("? 12\n? 18\n> 12\t0\t2\n+ 12\t1\n");
    end_check("+ 18\t1\n- S\t3\t333333\t0\t\tEnergy saving\t\t\t\t\n= No faults found\n");
    check(at[CAR] == NEW_CHECK && shows_notes() && !any_to_clear() && same_as_whole(), "without faults on the button, and there is nothing to clear");
    save("no-errors");
    open_tile = 1; screen = MODULE;
    check(rows_in_list() == 1, "  an energy saving note shows when it is the only thing");
    begin();
    end_check("= No answer. Turn the ignition on\n");
    save("no-answer");
    check(!ntiles && screen == START && same_as_whole(), "no answer: says so, and can only try again");
    begin();
    tell(start);
    step();
    heard -= QUIET + 1000;
    check(take_news(0) && !checking && !strcmp(status, "Stopped. Try again"), "a reader that says nothing for a minute is over");
}

static void ready_to_clear(void)
{
    begin();
    tell(start);
    end_check(FOUND);
    go(CLEAR_ALL); press();
}

static void test_clear(void)
{
    char pid[12];
    usb = 0;
    ready_to_clear();
    check(screen == ASK && at[ASK] == CANCEL && ask_for == -1 && any_to_clear() == 2 && same_as_whole(), "Clear codes asks once, on Cancel, without the airbag");
    save("ask");
    turn(1);
    check(at[ASK] == CLEAR_NOW && same_as_whole(), "  saving is passed over without a USB drive");
    turn(-1); press();
    check(screen == CAR && !checking, "  Cancel goes back");
    press(); back();
    check(screen == CAR && !checking, "  BACK too");
    usb = 1; press(); turn(1);
    check(at[ASK] == SAVE_FIRST && press_button() && saving && screen == ASK, "  with a drive the codes can be saved first");
    write_file(path(files, ".saved"), WRITE_NEW, ".Saved to USB: a.txt\n", 21);
    look_at_saving(); update(1);
    check(save_state() == IS_SAVED && same_as_whole(), "  which it says");
    turn(1);
    check(press_button() && checking && screen == CAR && wrote(".mode", "c") && ntiles == 6 && !tiles[0].outcome, "then it clears, what was found stays in the list");
    paint_all();
    check(tiles[0].asked && tiles[4].asked && !tiles[3].asked && !tiles[1].asked, "  only the modules with codes");
    tell("? 12\n? 60\n> 60\t0\t2\n");
    check(step(), "  it says which one is on");
    save("clearing");
    tell("x 60\t1\n");
    check(step() && tiles[4].messages == 1, "  the codes go only when the module was read again");
    tell("+ 60\t1\n> 12\t1\t2\nx 12\t1\n+ 12\t1\n- A\t0\t102A3B\t0\tP0100\tAir mass meter\tNo current.\tPlug;Wire\tLook\tSlowly\n");
    step();
    end_check("= 2 codes cleared, 1 still there\n");
    check(!strcmp(says(0), "1 error still there") && !strcmp(says(row_of(4)), "Cleared") && !strcmp(says(row_of(3)), "1 error") && nfaults == 2 && same_as_whole(), "the end: each module says how it went");
    save("cleared");
    check(!strcmp(result(), "2 errors in 2 modules") && !strcmp(found_line(), "2 codes cleared, 1 still there"), "  and the top what is left");
    find_last(); show_result();
    check(ntiles == 6 && nfaults == 2 && !strcmp(says(0), "1 error still there") && !strcmp(says(row_of(4)), "Cleared") && tiles[2].state == SILENT, "opened again: the same, with the modules that were not cleared");

    go(FIRST_ROW); press(); turn(-1); press();
    check(screen == ASK && ask_for == 0 && same_as_whole(), "one module is cleared from its own page");
    save("ask-one");
    go(CLEAR_NOW); press_button();
    tell("? 12\n> 12\t0\t1\nx 12\t-\n+ 12\t1\n- A\t0\t102A3B\t0\tP0100\tAir mass meter\t\t\t\t\n");
    snprintf(pid, sizeof pid, "%d\n", getpid());
    write_file(path(files, ".pid"), WRITE_NEW, pid, strlen(pid));
    find_last(); sort_rows(); show_job(); paint_all();
    check(checking && ntiles == 6 && !strcmp(says(0), "1 error, refused"), "opened again while it runs: goes on with it");
    unlink(path(files, ".pid"));
    end_check("= Nothing cleared, 1 code still there\n");
    check(!checking && tiles[0].outcome == NOT_ALLOWED && !tiles[4].outcome, "  only the last clear counts");
    go(FIRST_ROW + 1); press();
    check(tiles[open_tile].address == AIRBAG && !shows_clear(), "the airbag has no clear button");
    save("airbag");
    turn(-3);
    check(at[MODULE] == 0 && same_as_whole(), "  the knob does not get there either");
}

static void test_not_cleared(void)
{
    static const char why[] = "EMVUB";
    int i, ok = 1;
    char s[60];
    for (i = 0; i < 5; ++i) {
        ready_to_clear(); go(CLEAR_NOW); press_button(); paint_all();
        snprintf(s, sizeof s, "? 12\n? 60\n! %c\n= Not now\n", why[i]);
        end_check(s);
        ok = ok && refusal == why[i] && nfaults == 4 && !tiles[0].outcome && !strcmp(says(0), "2 errors") && fits(&text, why_not(), SAVE_X - EDGE - 16, "reason") && same_as_whole();
        if (!i) save("engine-runs");
    }
    check(ok, "nothing was cleared: every reason has its words, all codes are still there");
    ready_to_clear(); go(CLEAR_NOW); press_button(); paint_all();
    tell("? 60\n? 12\n> 60\t0\t2\nx 60\t0\n+ 60\t0\n");
    end_check("= Stopped, the engine runs\n");
    check(tiles[4].messages == 1 && !strcmp(says(row_of(4)), "1 message, no answer") && !strcmp(says(0), "2 errors, not cleared"), "no answer, or stopped before its turn: says so and keeps the codes");
    save("stopped");
    ready_to_clear(); go(CLEAR_NOW); press_button(); paint_all();
    tell("? 60\n? 12\n> 60\t0\t2\nx 60\t1\n+ 60\t0\n> 12\t1\t2\nx 12\t1\n");
    step();
    heard -= QUIET + 1000;
    step();
    check(!checking && tiles[4].outcome == NOT_KNOWN && tiles[0].outcome == NOT_KNOWN && !strcmp(says(row_of(0)), "Cleared, not checked again"), "never says cleared for one that could not be read again");
    ready_to_clear(); go(CLEAR_NOW); press_button(); paint_all();
    end_check("? 12\n? 01\n> 01\t0\t2\nx 01\tk\n+ 01\t1\n- S\t0\t930001\t0\t\tAirbag fault\t\t\t\t\n= No codes to clear\n");
    check(!strcmp(says(row_of(3)), "1 error, kept"), "a module that is kept says so");
}

static void test_many(void)
{
    char s[400];
    int i, k, ok = 1;
    begin();
    for (i = 1; i <= 60; ++i) { snprintf(s, sizeof s, "? %02X\n", i); tell(s); }
    for (i = 1; i <= 60; ++i) {
        snprintf(s, sizeof s, "> %02X\t%d\t60\n", i, i - 1); tell(s);
        if (i % 6 == 0) ok = ok && step(); else { ++clock_at; take_news(0); update(1); }
        snprintf(s, sizeof s, "+ %02X\t1\n", i); tell(s);
    }
    check(ok && top[CAR] == 54, "sixty modules: the rows follow the reader");
    for (i = 0; i < 700; ++i) { snprintf(s, sizeof s, "- S\t%d\t%06X\t0\t\tA rather long text about a fault, number %d, that needs more than a single line because it goes on and on: and on, until the very end\t\t\t\t\n", i % 2, i, i); tell(s); }
    end_check("= Many modules lost contact, check the battery\n");
    save("many");
    check(nfaults == MOST_FAULTS, "more faults than fit do no harm");
    for (ok = 1, i = 0; i < 70; ++i) { turn(i % 7 == 6 ? -3 : 2); ok = ok && same_as_whole(); }
    check(ok, "  turning through them paints it right");
    go(FIRST_ROW); press();
    for (ok = 1, i = 0; i < 40; ++i) {
        turn(i % 9 == 8 ? -4 : i % 5 + 1);
        k = row_top(at[MODULE]) - list_top;
        ok = ok && k >= 0 && k + row_height(at[MODULE]) <= LIST_H && same_as_whole();
    }
    check(ok, "  also in a long list, what is picked can always be seen");
    save("many-faults");
    back(); go(NEW_CHECK); press(); turn(1); press_button(); paint_all();
    for (ok = 1, i = 0; i < 40; ++i) { turn(i % 7 == 6 ? -3 : 3); if (i % 3 == 0) press(); ok = ok && same_as_whole(); }
    check(ok && count_chosen() > 5, "  and in the list to choose from");
}

static void test_words(void)
{
    static const char *const ends[] = {"Many modules lost contact, check the battery", "Stop the recording in the monitor first", "Could not reach the car. Try again", "Stopped, not sure that the engine is off", "Not every module could be read again", "Nothing cleared, 88 codes still there", "The USB drive does not answer", "28 Dec 18:20, 18 without an answer"};
    static const int saves[] = {0, 1, 2, 3};
    char s[120];
    int i, ok = 1;
    for (i = 0; i < MODULES; ++i) {
        struct tile t;
        memset(&t, 0, sizeof t);
        t.address = modules[i].address;
        ok = fits(&head, modules[i].shorter, FULL_X - NAME_X - 10, "short name") && ok;
        ok = fits(&head, modules[i].name, ROW_RIGHT - FULL_X - width(&head, "Cleared, not checked again") - 20, "name") && ok;
        ok = fits(&text, modules[i].full, 620, "full name") && ok;
        add(add_module(add(s, "Clear the codes of "), &t), "?");
        ok = fits(&head, s, W - 2 * EDGE, "question") && ok;
        ok = module_at(modules[i].address) == i && ok;
    }
    for (i = 0; i < (int)(sizeof ends / sizeof ends[0]); ++i) ok = fits(&text, ends[i], SAVE_X - EDGE - 16, "line") && ok;
    ok = fits(&head, "88 errors in 20 modules", SAVE_X - EDGE - 16, "result") && ok;
    for (i = 0; i < 4; ++i) {
        saving = saves[i] == IS_SAVING; saved = saves[i] == IS_SAVED; usb = saves[i] == CAN_SAVE;
        ok = fits(&text, save_word(), SAVE_W - 16, "button") && ok;
    }
    saving = saved = usb = 0;
    check(ok, "no name and no sentence is cut off");
}

static void test_save(void)
{
    static char text_now[MOST_REPORT];
    int n;
    begin();
    write_file(path(files, ".when"), WRITE_NEW, "2026-12-05 08:07\n", 17);
    tell(start);
    end_check("> 12\t0\t6\n+ 12\t1\n- A\t0\t102A3B\t0\tP0100\tAir mass meter\tNo current.\tPlug;Wire\tLook\tSlowly\n+ 40\t0\n= 1 fault in 1 module\n");
    check(!strcmp(when_text(), "5 Dec 08:07"), "knows when it was");
    at[CAR] = SAVE;
    whole_picture();
    check(press_button() && !saving, "without a USB drive the button does nothing");
    write_file(path(files, ".usb"), WRITE_NEW, "1\n", 2);
    check(look_at_usb() && usb && !look_at_usb(), "a drive that is plugged in is noticed");
    update(1);
    check(same_as_whole() && press_button() && saving, "  then it writes a report and starts the script");
    n = read_file(path(files, ".report"), text_now, sizeof text_now);
    check(n > 200 && strstr(text_now, "DME  Engine (Digital Motor Electronics): 1 error\r\n\r\n  102A3B / P0100  Active now\r\n    Air mass meter\r\n    No current.\r\n    Could be:\r\n    - Plug\r\n    - Wire\r\n")
        && strstr(text_now, "2026-12-05 08:07\r\n1 error in 1 module\r\n") && strstr(text_now, "FEM  Front electronics (Front Electronic Module): no answer\r\n"), "  with everything in words");
    check(!look_at_saving(), "  waits for the script");
    write_file(path(files, ".saved"), WRITE_NEW, ".Saved to USB: FAULT-CODES/codes-2026-12-05_0807-2.txt\n", 55);
    check(look_at_saving() && save_state() == IS_SAVED, "  and says how it went");
    update(1);
    check(same_as_whole(), "  on the button");
    write_file(path(files, ".usb"), WRITE_NEW, "0\n", 2);
    check(look_at_usb() && save_state() == NO_USB, "pulled out: the button is grey again");
    usb = 1; start_saving();
    write_file(path(files, ".saved"), WRITE_NEW, ".The USB is full or not working\n", 32);
    check(look_at_saving() && save_state() == CAN_SAVE && !strcmp(trouble, "The USB is full or not working"), "not saved: says why");
    saved_at -= SAID + 1;
    check(look_at_saving() && !*trouble, "  for a few seconds");
    start_saving();
    saved_at -= SAVE_WAIT + 1;
    check(look_at_saving() && !strcmp(trouble, "The USB drive does not answer"), "a dead drive does not hold it up");
}

static void test_again(void)
{
    char pid[12];
    begin();
    tell(start);
    end_check("+ 12\t1\n+ 18\t1\n+ 40\t1\n+ 01\t1\n+ 60\t1\n+ 5A\t1\n= No faults found\n");
    ncar = 0;
    check(find_last() && !checking && ntiles == 6 && ncar == 6, "opened again: shows the last check");
    begin();
    tell("? 12\n> 12\t0\t1\n");
    snprintf(pid, sizeof pid, "%d\n", getpid());
    write_file(path(files, ".pid"), WRITE_NEW, pid, strlen(pid));
    check(find_last() && checking && ntiles == 1, "  or goes on with one that still runs");
    unlink(path(files, ".pid"));
    check(!find_last() && !checking && !ntiles && !strcmp(status, "Stopped. Try again"), "  one that did not get to its end leads to the first page");
    unlink(path(files, ".mode"));
    check(!find_last() && !checking && !*status, "  as does the first time");
}

static void add_news(const char *all, int n) { int fd = open(path(files, ".txt"), O_ADD, 0644); write(fd, all, n); close(fd); }

static void draw_real(const char *file)
{
    static char all[MOST_NEWS];
    char name[40];
    int fd = open(file, 0), n = read(fd, all, sizeof all - 1), i, half;
    close(fd);
    all[n > 0 ? n : 0] = 0;
    begin();
    write_file(path(files, ".when"), WRITE_NEW, "2026-12-25 18:20\n", 17);
    half = strstr(all, "> 40") ? (int)(strstr(strstr(all, "> 40"), "* ") - all) + 22 : n / 2;
    add_news(all, half); step(); module_since -= 500; whole_picture(); save("real-reading");
    add_news(all + half, n - half); step(); save("real-result");
    usb = 1; whole_picture(); save("real-usb");
    for (i = 0; i < nrows; ++i) if (tiles[order[i]].faults || tiles[order[i]].messages) {
        go(FIRST_ROW + i); press();
        snprintf(name, sizeof name, "real-%s", shorter(&tiles[order[i]])); save(name);
        turn(1); press();
        snprintf(name, sizeof name, "real-%s-fault", shorter(&tiles[order[i]])); save(name);
        back(); back();
    }
    go(CLEAR_ALL); press(); save("real-ask"); back();
    go(NEW_CHECK); press(); turn(1); press_button(); whole_picture(); turn(2); press(); turn(1); press(); save("real-choose");
}

int main(int argc, char **argv)
{
    static struct { int layer; } fake;
    folder = argv[2];
    snprintf(dir, sizeof dir, "%s/%s", folder, argv[1]);
    files = app = dir;
    ctx = own = surf[0] = &fake;
    mine = 5;
    if (argv[1][0] == 'c') { test_check(); test_wait(); test_choose(); test_picks(); }
    if (argv[1][0] == 'x') { test_clear(); test_not_cleared(); }
    if (argv[1][0] == 'm') test_many();
    if (argv[1][0] == 's') { test_words(); test_save(); test_again(); if (getenv("NEWS")) draw_real(getenv("NEWS")); }
    check(!outside, "nothing is painted outside the screen");
    return fails != 0;
}
