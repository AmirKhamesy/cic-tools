/* one picture over the whole screen, for as long as nothing else needs it. The program that includes this has paint_all and look_for_others */
/* all times here are in ms */
#ifndef TICK
#define TICK 50
#endif
#define HANGS 5 /* s without a sign of life, then the alarm comes */
#define ALARMS 3 /* so often in a row while we hold the knob, then the system ends us and screen.sh tidies up */
#define ALARMS_FREE 12 /* the same while the iDrive still has its knob: nobody is held up by us */
#define SLOW 1000 /* ms, standing still for longer goes in the log */
#define LAST_WORDS 4000 /* how long we say why we close */
#define LOOK_EVERY 1000 /* for the knob, while it is not ours */
#define SEARCH_EVERY 20000 /* the same in all of the memory, that is a lot of work */
#define PATIENCE 30000

static void paint_all(void);
static void look_for_others(void);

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
    text_mid(&text, W / 2, 240, DIM, BACK, "Please open it again in a moment");
    end_painting(WHOLE);
    while (ms() < end && !stopping && !in_the_way) { alive("last words"); look_for_others(); usleep(TICK * 1000); }
}

static int hmi_is_there(void)
{
    int ok = 1;
    return word(P_HEADER, &ok) == ELF && ok;
}

static long without; /* since when we wait for the knob, 0 = not at all */

/* the iDrive can be busy or half asleep, and it can take its knob back. 0 = it is ours, 1 = not yet, -1 = that took too long */
static int get_knob(void)
{
    static long look, search;
    if (!without) without = ms();
    if (!knob_is_there()) knob.ctl = 0;
    if (!knob.ctl && due(&look, LOOK_EVERY)) find_knob(due(&search, SEARCH_EVERY));
    if (!knob.ctl || take_knob_safely() != 0) return ms() - without > PATIENCE ? -1 : 1;
    NOTE("the knob is ours after %ld ms", ms() - without);
    if (ms() - without > SLOW) repaint = 1;
    without = 0;
    return 0;
}

static void lose_knob(void)
{
    NOTE("the knob is gone, power mode %u", mode);
    give_knob_back();
    knob_is_ours = 0;
    new_status = 1;
}
