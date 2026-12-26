/* what is known about the car: FILES.txt while it grows, ../main.c explains its lines. They stay in memory as they came, cut at the tabs */
/* FILES.mode says what runs: f looks for the modules, r reads all, p reads some, c clears. FILES.last has what was known before a clear */
#include "../modules.h"

#define MOST_NEWS 600000
#define MOST_TILES 128
#define MOST_FAULTS 600
#define QUIET 60000 /* ms without news, then nothing runs any more */
#define MOST_STEPS 8
#define STEP_SHOWS 300 /* ms at least, the car answers faster than anyone can read */
#define MODULE_SHOWS 150
#define AIRBAG 0x01 /* never cleared here */

enum { WAITING, ANSWERED, SILENT, REFUSED };
enum { FAULT, MESSAGE, HIDDEN, ENERGY, VOLTAGE };
enum { P_CODES, TEXT, MEANING, REASONS, CHECKS, DRIVING, PARTS };
enum { FIND = 'f', READ_ALL = 'r', READ_SOME = 'p', CLEAR = 'c' };
/* how a clear went for a module: as in the x lines, or it was not its turn, or it could not be read again */
enum { NO_CLEAR = 0, CLEARED = '1', NOT_THERE = '0', NOT_ALLOWED = '-', KEPT = 'k', NOT_DONE = 'n', NOT_KNOWN = 'u' };

static struct tile { int address, state, faults, active, messages, notes, done, asked, outcome, dirty; } tiles[MOST_TILES];
static struct fault { int tile, group, other_software; char state; const char *code, *part[PARTS]; } faults[MOST_FAULTS];
static int ntiles, nfaults;
static unsigned char car[MOST_TILES]; /* every module this car has, for the list to choose from */
static char chosen[MOST_TILES]; /* of car */
static int ncar;
static char news[MOST_NEWS], raw[MOST_NEWS], status[80], when[20];
static int have, done_to, base; /* bytes read, how many of them were whole lines, and where FILES.txt begins */
static int checking, now_at, now_of, now_tile; /* how many modules are done, of how many, and the one that is on now */
static int last_tile; /* the faults that come are its */
static char steps[MOST_STEPS][60], stage[60]; /* until the first module, and the one that is on now */
static int nsteps;
static char mode_now, refusal; /* why nothing was cleared, a letter of the ! line */
static long heard, module_since;

static const struct module *module_of(const struct tile *t)
{
    int i = module_at(t->address);
    return i < MODULES ? &modules[i] : 0;
}

static const char *shorter(const struct tile *t)
{
    static char name[3];
    const struct module *m = module_of(t);
    if (m) return m->shorter;
    name[0] = "0123456789ABCDEF"[t->address >> 4 & 15];
    name[1] = "0123456789ABCDEF"[t->address & 15];
    return name;
}

static const char *name_of(const struct tile *t) { return module_of(t) ? module_of(t)->name : "Other module"; }
static const char *full_name(const struct tile *t) { return module_of(t) ? module_of(t)->full : "A module without a known name"; }

static int nibble(char c) { return c >= 'A' ? c - 'A' + 10 : c - '0'; }

static void set_dirty(int i) { if (i >= 0) tiles[i].dirty = 1; }

static int find_tile(int address) { int i; for (i = 0; i < ntiles; ++i) if (tiles[i].address == address) return i; return -1; }

static int address_of(const char *s) { return nibble(s[0]) * 16 + nibble(s[1]); }

static int tile_for(int address) /* a new one when it is not there yet */
{
    int i = find_tile(address);
    if (i >= 0) return i;
    if (ntiles == MOST_TILES) return MOST_TILES - 1;
    memset(&tiles[ntiles], 0, sizeof tiles[0]);
    tiles[ntiles].address = address;
    return ntiles++;
}

static int number(const char *s) { int v = 0; whole(s, &v); return v; }

static void take_fault(char **field, int n)
{
    static char none[] = "";
    struct fault *f = &faults[nfaults];
    int i;
    if (nfaults == MOST_FAULTS || last_tile < 0 || n < 4) return;
    f->tile = last_tile;
    f->state = field[0][0];
    f->group = number(field[1]);
    f->code = field[2];
    f->other_software = field[3][0] == '1';
    for (i = 0; i < PARTS; ++i) f->part[i] = 4 + i < n ? field[4 + i] : none;
    if (f->group == MESSAGE) ++tiles[last_tile].messages;
    else if (f->group == ENERGY) ++tiles[last_tile].notes;
    else { ++tiles[last_tile].faults; tiles[last_tile].active += f->state == 'A'; }
    set_dirty(last_tile);
    ++nfaults;
}

static void forget_faults(int i)
{
    int from, to;
    for (from = to = 0; from < nfaults; ++from) if (faults[from].tile != i) faults[to++] = faults[from];
    nfaults = to;
    tiles[i].faults = tiles[i].active = tiles[i].messages = tiles[i].notes = 0;
}

/* what was read before a clear stays, only its own modules are looked at again */
static void begin_clear(void)
{
    int i;
    for (i = 0; i < ntiles; ++i) tiles[i].asked = tiles[i].outcome = tiles[i].done = 0;
    mode_now = CLEAR;
    refusal = 0;
}

static void take_answer(int i, char c) /* a module was read */
{
    struct tile *t = &tiles[i];
    last_tile = -1;
    t->done = t->dirty = 1;
    if (mode_now == CLEAR && c != '1') { /* what was known before is all there is */
        if (t->outcome == CLEARED || !t->outcome) t->outcome = NOT_KNOWN;
        return;
    }
    forget_faults(i);
    t->state = c == '1' ? ANSWERED : c == '0' ? SILENT : REFUSED;
    last_tile = i;
}

static int text_length(const char *s) { int n = 0; while (s[n]) ++n; return n; }

static void take_step(const char *s)
{
    int i;
    *stage = 0;
    if (text_length(s) < (int)sizeof stage) add(stage, s);
    if (now_tile >= 0) { set_dirty(now_tile); return; }
    for (i = 0; i < nsteps && !same(steps[i], stage); ++i) ;
    if (i == MOST_STEPS) return;
    add(steps[i], stage);
    nsteps = i + 1; /* a step that is done once more takes the later ones with it */
}

static void take_line(char *s)
{
    char *field[4 + PARTS], *c;
    int n = 0, i;
    if (s[0] == '.') { checking = 0; return; }
    if (s[0] == '&') { begin_clear(); return; }
    if (!s[0] || s[0] == '#' || s[1] != ' ') return;
    if (s[0] == '*') { take_step(s + 2); return; }
    field[n++] = s + 2;
    for (c = s + 2; *c; ++c) if (*c == '\t') { *c = 0; if (n < 4 + PARTS) field[n++] = c + 1; }
    if (s[0] == '=') { *status = 0; if (c - s < (int)sizeof status) add(status, s + 2); }
    if (s[0] == '?') {
        i = tile_for(address_of(field[0]));
        if (mode_now == CLEAR) tiles[i].asked = 1;
    }
    if (s[0] == '>' && n == 3) {
        set_dirty(now_tile);
        now_tile = find_tile(address_of(field[0]));
        set_dirty(now_tile);
        now_at = number(field[1]);
        now_of = number(field[2]);
        module_since = ms();
        *stage = 0;
    }
    if (s[0] == 'x' && n == 2) { i = tile_for(address_of(field[0])); tiles[i].asked = tiles[i].dirty = 1; tiles[i].outcome = field[1][0]; }
    if (s[0] == '+' && n == 2) take_answer(tile_for(address_of(field[0])), field[1][0]);
    if (s[0] == '!') refusal = field[0][0];
    if (s[0] == '-') take_fault(field, n);
}

static int wants_time(char c) /* ms that what is on the screen stays before a line like this */
{
    return c == '*' && now_tile < 0 ? STEP_SHOWS : c == '>' || c == '.' ? MODULE_SHOWS : 0;
}

/* 1 = there is something new */
static int take_file(const char *name, int at_once)
{
    static long shown;
    int fd = open64(name, 0), n = 0, i, was = done_to;
    if (fd >= 0) {
        if (lseek64(fd, have - base, 0) == have - base) n = read(fd, news + have, MOST_NEWS - 1 - have);
        close(fd);
    }
    if (n > 0) { have += n; heard = ms(); }
    for (i = done_to; i < have; ++i) if (news[i] == '\n') {
        int stays = wants_time(news[done_to]);
        if (!at_once && ms() - shown < stays) break;
        if (stays) shown = ms();
        news[i] = 0;
        take_line(news + done_to);
        done_to = i + 1;
    }
    return done_to != was;
}

static int take_news(int at_once)
{
    int fresh = take_file(path(files, ".txt"), at_once);
    if (!*when) read_file(path(files, ".when"), when, sizeof when);
    if (!checking || ms() - heard <= QUIET) return fresh;
    checking = 0;
    *status = 0;
    add(status, "Stopped. Try again");
    return 1;
}

static void forget(void)
{
    ntiles = nfaults = have = done_to = base = now_at = now_of = nsteps = 0;
    last_tile = now_tile = -1;
    refusal = 0;
    *when = *status = 0;
}

static void start_job(char mode, const char *script, char **words) /* read.sh or clear.sh, words end with a 0 */
{
    static char name[MAX_PATH];
    char *argv[MOST_TILES + 4] = {"ksh", name};
    int i;
    for (i = 0; words[i]; ++i) argv[2 + i] = words[i];
    add(name, path(app, script));
    unlink(path(files, ".txt"));
    if (write_file(path(files, ".mode"), WRITE_NEW, &mode, 1) != 0) NOTE("no room for the mode");
    mode_now = mode;
    now_at = now_of = 0;
    now_tile = last_tile = -1;
    *status = *stage = nsteps = 0;
    checking = 1;
    heard = ms();
    run_script(argv);
    NOTE("started %s %c", script, mode);
}

static char *address_word(int address)
{
    static char words[256][3];
    words[address][0] = "0123456789ABCDEF"[address >> 4];
    words[address][1] = "0123456789ABCDEF"[address & 15];
    return words[address];
}

static void start_finding(void)
{
    char *words[] = {"find", 0};
    unlink(path(files, ".last"));
    forget();
    start_job(FIND, "/read.sh", words);
}

static void start_reading(int some) /* some = the chosen ones */
{
    char *words[MOST_TILES + 2] = {"read"};
    int i, n = 1;
    for (i = 0; some && i < ncar; ++i) if (chosen[i]) words[n++] = address_word(car[i]);
    unlink(path(files, ".last"));
    unlink(path(files, ".when"));
    forget();
    start_job(some ? READ_SOME : READ_ALL, "/read.sh", words);
}

static int has_codes(const struct tile *t) { return t->faults || t->messages; }
static int can_clear(const struct tile *t) { return t->state == ANSWERED && has_codes(t) && t->address != AIRBAG && t->outcome != KEPT; }

/* so a screen that is opened during the clear knows the rest of the car too */
static void keep_last(void)
{
    static const char mark[] = "&\n";
    int n = read_file(path(files, ".last"), raw, MOST_NEWS / 2);
    n += read_file(path(files, ".txt"), raw + n, MOST_NEWS - n - 3);
    add(raw + n, mark);
    if (write_file(path(files, ".last"), WRITE_NEW, raw, n + 2) != 0) unlink(path(files, ".last"));
}

static void start_clearing(int only) /* one module, or -1 = every one that can be cleared */
{
    char *words[MOST_TILES + 1] = {0};
    int i, n = 0, this_one[MOST_TILES];
    for (i = 0; i < ntiles; ++i) if ((this_one[i] = can_clear(&tiles[i]) && (only < 0 || only == i))) words[n++] = address_word(tiles[i].address);
    if (!n) return;
    keep_last();
    begin_clear();
    for (i = 0; i < ntiles; ++i) tiles[i].asked = this_one[i];
    base = have = done_to; /* the new file goes behind the old one */
    start_job(CLEAR, "/clear.sh", words);
}

static int count_state(int state) { int i, n = 0; for (i = 0; i < ntiles; ++i) n += tiles[i].state == state; return n; }

static void job_over(void) /* what a run that has ended leaves open */
{
    int i;
    now_tile = -1;
    if (ntiles && (mode_now == FIND || mode_now == READ_ALL)) {
        for (ncar = 0; ncar < ntiles; ++ncar) car[ncar] = (unsigned char)tiles[ncar].address;
        write_file(path(files, ".car"), WRITE_NEW, car, ncar);
    }
    if (mode_now == FIND && ntiles) ntiles = *status = 0;
    if (mode_now != CLEAR) return;
    for (i = 0; i < ntiles; ++i) {
        struct tile *t = &tiles[i];
        if (refusal) t->asked = t->outcome = 0;
        else if (t->asked && !t->done) t->outcome = !t->outcome ? NOT_DONE : t->outcome == CLEARED ? NOT_KNOWN : t->outcome;
    }
}

static int is_running(const char *pid_file)
{
    char pid[12];
    int n;
    return read_file(pid_file, pid, sizeof pid) > 0 && whole(pid, &n) && n > 1 && kill(n, 0) == 0;
}

/* opened again: what still runs goes on, what got to its end is shown. 0 = nothing to show */
static int find_last(void)
{
    char last[2];
    int runs = is_running(path(files, ".pid"));
    forget();
    ncar = read_file(path(files, ".car"), (char *)car, sizeof car);
    if (!read_file(path(files, ".mode"), last, sizeof last)) return 0;
    if (last[0] == CLEAR) {
        mode_now = READ_SOME;
        take_file(path(files, ".last"), 1);
        begin_clear();
        base = have = done_to;
    }
    mode_now = last[0];
    checking = 1;
    heard = ms();
    take_news(1);
    if (checking && runs) { NOTE("goes on with %c", mode_now); return 1; }
    if (checking) {
        checking = 0;
        *status = 0;
        add(status, "Stopped. Try again");
        if (mode_now != CLEAR) ntiles = 0;
    }
    job_over();
    if (ntiles) NOTE("shows the last check");
    return ntiles;
}

static int count_groups(int messages) /* or the active faults */
{
    int i, n = 0;
    for (i = 0; i < ntiles; ++i) n += messages ? tiles[i].messages : tiles[i].active;
    return n;
}

static int count_faults(void) { int i, n = 0; for (i = 0; i < ntiles; ++i) n += tiles[i].faults; return n; }
static int count_bad(void) { int i, n = 0; for (i = 0; i < ntiles; ++i) n += tiles[i].faults > 0; return n; }
static int shows_notes(void) { return !count_faults() && !count_groups(1); } /* energy saving is only worth a word on its own */

static char *add_count(char *to, int n, const char *one, const char *more) { return add(add(add_number(to, n, 0), " "), n == 1 ? one : more); }

static const char *result(void) /* in a few words */
{
    static char s[60];
    if (count_faults()) add_count(add(add_count(s, count_faults(), "error", "errors"), " in "), count_bad(), "module", "modules");
    else add(s, *status && (count_state(WAITING) || !count_state(ANSWERED)) ? status : "No errors found");
    return s;
}

static const char *when_text(void) /* 25 Dec 18:20, empty without a clock */
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static char s[16];
    char *e = s;
    int month, i;
    *s = 0;
    month = when[0] == '2' ? number(when + 5 + (when[5] == '0')) : 0;
    if (month < 1 || month > 12) return s;
    e = add_number(e, number(when + 8 + (when[8] == '0')), 0);
    *e++ = ' ';
    for (i = 0; i < 3; ++i) *e++ = months[3 * month - 3 + i];
    *e++ = ' ';
    for (i = 11; i < 16; ++i) *e++ = when[i];
    *e = 0;
    return s;
}

static const char *state_name(char state) { return state == 'A' ? "Active now" : state == 'S' ? "Stored" : "Pending"; }
