/* codes: reads and clears the fault codes of the car's modules, through the CIC's own link to the car */
/* usage: codes OUT LIST find                    only lists the modules */
/*        codes OUT LIST read [AA BB..]          all of them without an address */
/*        codes OUT LIST clear BACKUP AA [BB..]  the codes are in BACKUP before a module is cleared */
/* LIST has the texts, without it only the codes are shown */
/* OUT is read while it grows. A line starts with what it is, the rest is separated by tabs: */
/* = what is going on, or how it ended        * the step that is being done        ? address: a module of this car        > address, how many so far, of how many: its turn */
/* + address, 1 it answered, 0 not, - it will not tell        - state, group, code, 1 made for other software, P codes, text, meaning, */
/* reasons, checks, driving: a fault of that module, worst first. The last four can be empty        . end        # log */
/* x address, 1 it took the clear, 0 no answer, - refused, k never cleared here        ! why nothing was cleared at all: */
/* E engine runs, M car moves, V battery weak, U not sure of these, B no backup */
typedef struct FILE FILE;
extern FILE *fopen(const char *, const char *);
extern int fprintf(FILE *, const char *, ...);
extern int fflush(FILE *);
extern int fclose(FILE *);
extern int open(const char *, int, ...);
extern int read(int, void *, unsigned);
extern int write(int, const void *, unsigned);
extern int fsync(int);
extern int unlink(const char *);
extern int usleep(unsigned);
extern unsigned alarm(unsigned);
extern void (*signal(int, void (*)(int)))(int);
extern int close(int);
extern int fcntl(int, int, ...);
extern int *__get_errno_ptr(void);
extern int socket(int, int, int);
extern int connect(int, const void *, unsigned);
extern int send(int, const void *, unsigned, int);
extern int recv(int, void *, unsigned, int);

typedef unsigned char byte;

#include "modules.h"

#ifndef PORT
#define PORT 10200
#define NONBLOCK 0x80
#define TRY_AGAIN 11
#define TICK_US 10000
#define ADD_TO 0x109 /* write only, create, at the end */
#endif
#define TICK 10 /* ms */
#define INTERNET 2
#define STREAM 1
#define TCP 6
#define SET_FLAGS 4
#define BROKEN_PIPE 13
#define IGNORE ((void (*)(int))1)

/* ms */
#define NETWORK_WAIT 20000
#define SETTLE 2000
#define FIND_WAIT 1500
#define PROBE_WAIT 400
#define FAULT_WAIT 3000
#define PENDING_WAIT 5000
#define LONGEST_WAIT 15000
#define CLEAR_WAIT 5000
#define LONGEST_CLEAR 30000
#define AFTER_CLEAR 1000
#define BUSY_PAUSE 300
#define BUSY_TRIES 4
#define MAX_LOST 3
#define TIME_LIMIT 240 /* s, then the system ends it. Starts again with each module to clear */

#define GATEWAY 0x10
#define BODY 0x40
#define THIS_CIC 0x63 /* cannot ask itself */
#define MAX_FITTED 128
#define MAX_FAULTS 600
#define ENGINE 0x12
#define AIRBAG 0x01 /* never cleared here */
#define LIST_BYTES 1000000
#define BACKUP_BYTES 400000

/* everything this program can send to the car. All of it only reads, except clear */
static const struct question { byte bytes[4]; int size, answer_starts; } who = { { 0x22, 0xF1, 0x50 }, 3, 3 },
    fitted = { { 0x22, 0x3F, 0x07 }, 3, 3 }, faults = { { 0x19, 0x02, 0x0C }, 3, 2 },
    revs = { { 0x22, 0x48, 0x07 }, 3, 3 }, speed = { { 0x22, 0x4A, 0xB1 }, 3, 3 }, volts = { { 0x22, 0x58, 0x6A }, 3, 3 },
    clear = { { 0x14, 0xFF, 0xFF, 0xFF }, 4, 1 };

static FILE *out;
#define SAY(...) do { fprintf(out, __VA_ARGS__); fflush(out); } while (0)

#define STEP(...) SAY("* " __VA_ARGS__) /* what is being done, for the screen */

static int line = -1; /* the connection */
static byte in[16384]; /* the last message */
static int in_size;
static byte offered[32]; /* one bit for each tester address the CIC has */
static int got_offers, network_on;

static void hang_up(void)
{
    if (line >= 0) close(line);
    line = -1;
}

/* 1 done, 0 nothing came in time, -1 connection lost */
static int take(byte *to, int n, int ms)
{
    int got = 0, waited = 0;
    while (got < n) {
        int r = recv(line, to + got, n - got, 0);
        if (r > 0) { got += r; waited = 0; continue; }
        if (r == 0 || *__get_errno_ptr() != TRY_AGAIN) return -1;
        if (waited >= ms) return got ? -1 : 0;
        usleep(TICK_US);
        waited += TICK;
    }
    return 1;
}

static int put(const byte *b, int n)
{
    int waited = 0;
    while (n) {
        int r = send(line, b, n, 0);
        if (r > 0) { b += r; n -= r; continue; }
        if (r == 0 || *__get_errno_ptr() != TRY_AGAIN || waited >= 1000) return 0;
        usleep(TICK_US);
        waited += TICK;
    }
    return 1;
}

static void note_offers(void)
{
    int full = in[9] == 1, i = full ? 12 : 13, k;
    int added;
    if (!full && in_size < 13) return;
    added = full || in[12] == 3;
    if (full) for (k = 0; k < 32; ++k) offered[k] = 0;
    for (; i + 4 <= in_size; i += 4) {
        byte bit = 1 << (in[i + 3] & 7);
        if (in[i + 2] != 6) continue;
        if (added) offered[in[i + 3] >> 3] |= bit; else offered[in[i + 3] >> 3] &= ~bit;
    }
    if (full) got_offers = 1;
}

/* next message, same results as take */
static int next(int ms)
{
    int r = take(in, 4, ms), left;
    if (r <= 0) return r;
    in_size = in[0] << 8 | in[1];
    if (in_size < 4) return -1;
    if (in_size > (int)sizeof in) { /* too long to be for us */
        for (left = in_size - 4; left; left -= r) {
            r = left > (int)sizeof in ? (int)sizeof in : left;
            if (take(in, r, 1000) != 1) return -1;
        }
        in[2] = 0;
        in_size = 4;
        return 1;
    }
    if (in_size > 4 && take(in + 4, in_size - 4, 1000) != 1) return -1;
    if (in[2] == 3 && in_size == 4) { if (in[3] == 4) network_on = 1; else if (in[3] == 5 || in[3] == 2) network_on = 0; }
    if (in_size >= 12 && in[2] == 2 && in[3] == 0xDB && in[6] == 2 && in[8] == 10 && in[9] <= 1 && in[10] == 12) note_offers();
    return 1;
}

/* connects and waits until the CIC says its network is up */
static int call(void)
{
    static const byte hello[] = { 0, 8, 6, 0xDB, 0, 1, 0, 2 }, ready[] = { 0, 4, 1, 9 };
    byte address[16] = { 0, INTERNET, PORT >> 8, PORT & 255, 127, 0, 0, 1 };
    static int called;
    int waited, r;

    hang_up();
    got_offers = network_on = 0;
    if (!called) STEP("Opening the connection\n");
    if ((line = socket(INTERNET, STREAM, TCP)) < 0) { SAY("# no socket\n"); return 0; }
    if (connect(line, address, sizeof address) != 0) { SAY("# the service is not there\n"); hang_up(); return 0; }
    if (fcntl(line, SET_FLAGS, NONBLOCK) < 0 || !put(hello, sizeof hello) || !put(ready, sizeof ready)) {
        SAY("# the service does not talk\n"); hang_up(); return 0;
    }
    if (!called) STEP("Waiting for the car network\n");
    called = 1;
    for (waited = 0; !(got_offers && network_on); waited += TICK) {
        if ((r = next(TICK)) < 0) { SAY("# the service hung up\n"); hang_up(); return 0; }
        if (waited >= NETWORK_WAIT) {
            SAY("# network %s, tester list %s\n", network_on ? "on" : "off", got_offers ? "seen" : "missing");
            hang_up();
            return 0;
        }
    }
    return 1;
}

static int sign_on(byte tester)
{
    byte model[] = { 0, 8, 1, 0, 5, 6, tester, 0 };
    int waited;
    if (!call() || !put(model, sizeof model)) return 0;
    for (waited = 0; waited < SETTLE; waited += TICK) if (next(TICK) < 0) return 0;
    return network_on;
}

static const byte *answer;

/* size of the answer, 0 when none came, -1 connection lost. A clear is sent once, whatever happens */
static int ask(byte tester, byte module, const struct question *q, int ms)
{
    byte m[] = { 0, 14 + q->size, 2, 0xDB, 0, 0, 6, tester, 0, 0x50, 0, 0, tester, module, q->bytes[0], q->bytes[1], q->bytes[2], q->bytes[3] };
    int waited = 0, total = 0, tries = q == &clear ? BUSY_TRIES : 1, longest = q == &clear ? LONGEST_CLEAR : LONGEST_WAIT, i, r, n;

    if (q == &clear && (module == AIRBAG || module == THIS_CIC)) return 0;
    if (!put(m, m[1])) return -1;
    for (;;) {
        if ((r = next(TICK)) < 0 || !network_on) return -1;
        if (r == 0) {
            waited += TICK; total += TICK;
            if (waited >= ms || total >= longest) return 0;
            continue;
        }
        if (in_size < 12 || in[2] != 2 || in[3] != 0xDB || in[6] != 6 || in[7] != tester || in[8] || in[9] != 0x50) continue;
        if (in[10] == 0x0F || in[10] == 9) return 0; /* the CIC could not deliver it */
        if ((in[10] != 12 && in[10] != 13) || in_size < 15 || in[12] != module) continue;
        answer = in + 14;
        n = in_size - 14;
        if (n >= 3 && answer[0] == 0x7F && answer[1] == q->bytes[0]) {
            if (answer[2] == 0x78) { waited = 0; ms = PENDING_WAIT; continue; }
            if (answer[2] == 0x21 && tries++ < BUSY_TRIES) {
                usleep(TICK_US * (BUSY_PAUSE / TICK));
                if (!put(m, m[1])) return -1;
                waited = 0;
                continue;
            }
            return n;
        }
        if (n < q->answer_starts || answer[0] != q->bytes[0] + 0x40) continue;
        for (i = 1; i < q->answer_starts && answer[i] == q->bytes[i]; ++i) ;
        if (i == q->answer_starts) return n;
    }
}

static void step_module(const char *what, byte module)
{
    const struct module *m = &modules[module_at(module)];
    STEP("%s %s %s\n", what, m->shorter, m->name);
}

static int is_offered(int t) { return offered[t >> 3] >> (t & 7) & 1; }

/* the address that gets an answer from the car */
static int find_tester(void)
{
    static const byte first[] = { 0xF7, 0xFA, 0xF4 };
    byte tries[40];
    int n = 0, i, t;

    if (!call()) { SAY("= Could not reach the car. Try again\n"); return 0; }
    SAY("# testers:");
    for (t = 0; t < 256; ++t) if (is_offered(t)) SAY(" %02X", t);
    SAY("\n");
    for (i = 0; i < 3; ++i) if (is_offered(first[i])) tries[n++] = first[i];
    for (t = 0xE0; t < 0xFF; ++t) {
        for (i = 0; i < 3 && t != first[i]; ++i) ;
        if (i == 3 && t != 0xF1 && is_offered(t)) tries[n++] = t; /* F1 belongs to a tester on the plug */
    }
    for (i = 0; i < n; ++i) {
        int r = 0;
        STEP("Signing on to the car\n");
        if (!sign_on(tries[i])) { SAY("# tester %02X: refused\n", tries[i]); continue; }
        step_module("Checking connection to", GATEWAY);
        if ((r = ask(tries[i], GATEWAY, &who, FIND_WAIT)) == 0) {
            step_module("Checking connection to", BODY);
            r = ask(tries[i], BODY, &who, FIND_WAIT);
        }
        SAY("# tester %02X: %s\n", tries[i], r > 0 ? "answered" : r ? "lost" : "no answer");
        if (r > 0) return tries[i];
    }
    SAY("= No answer. Turn the ignition on\n");
    return 0;
}

/* the list: tab separated lines
   K kind group meaning reasons checks
   T module software, then its codes, most important module first
   CODE kind pcodes text reasons checks driving */
enum { FAULT, MESSAGE, HIDDEN, QUIET, VOLTAGE }; /* the groups, QUIET only shows when nothing else does */
enum { ACTIVE, STORED, PENDING };
static char list[LIST_BYTES];

static struct fault {
    byte code[3], state, group;
    const char *line; /* in the list, 0 for an unknown code */
} found[MAX_FAULTS]; /* of one module */
static int nfound;
static int answered, nfaults, nmessages, bad_modules, lost_contact; /* of the car */

static void load_list(const char *path)
{
    int fd = open(path, 0), n = 0, r;
    if (fd < 0) return;
    while (n < LIST_BYTES - 1 && (r = read(fd, list + n, LIST_BYTES - 1 - n)) > 0) n += r;
    close(fd);
    if (n == LIST_BYTES - 1) n = 0; /* cut off */
    list[n] = 0;
}

static const char *next_line(const char *p)
{
    while (*p && *p != '\n') ++p;
    return *p ? p + 1 : 0;
}

static int starts(const char *p, const char *with)
{
    while (*with) if (*p++ != *with++) return 0;
    return 1;
}

static const char *field(const char *p, int n)
{
    for (; n; ++p) {
        if (*p == '\t') --n;
        else if (!*p || *p == '\n') return "";
    }
    return p;
}

static int ends(char c) { return !c || c == '\t' || c == '\n'; }

static int length(const char *p)
{
    int n = 0;
    while (!ends(p[n])) ++n;
    return n;
}

static void hex(char *to, const byte *from, int n)
{
    int i;
    for (i = 0; i < 2 * n; ++i) to[i] = "0123456789ABCDEF"[from[i / 2] >> (i & 1 ? 0 : 4) & 15];
    to[i] = 0;
}

/* the module's part of the list */
static const char *find_module(byte module)
{
    char head[6] = "T\t";
    const char *p;
    hex(head + 2, &module, 1);
    for (p = list; p && *p; p = next_line(p)) if (starts(p, head)) return p;
    return 0;
}

static const char *find_code(const char *part, const byte *code)
{
    char want[7];
    hex(want, code, 3);
    if (part) while ((part = next_line(part)) && *part && *part != 'T') if (starts(part, want)) return part;
    return 0;
}

static const char *find_kind(char letter)
{
    const char *p;
    for (p = list; p && *p == 'K'; p = next_line(p)) if (p[2] == letter) return p;
    return "";
}

static int rank(const struct fault *f)
{
    return f->state & 1 ? ACTIVE : f->state & 8 ? STORED : PENDING;
}

static void say_field(const char *own, const char *kind)
{
    const char *p = ends(*own) ? kind : own;
    SAY("\t%.*s", length(p), p);
}

/* nobody should work on an airbag because of a text here */
#define AIRBAG_ADVICE "Do not unplug or measure anything. Have a workshop look at it."

static void say_fault(byte module, const struct fault *f, int other_software)
{
    const char *line = f->line ? f->line : "", *kind = f->line ? find_kind(f->line[7]) : "";
    char code[7];

    hex(code, f->code, 3);
    SAY("- %c\t%d\t%s\t%d", "ASP"[rank(f)], f->group, code, f->line && other_software);
    say_field(field(line, 2), "");
    say_field(field(line, 3), "");
    if (module == AIRBAG) SAY("\t" AIRBAG_ADVICE "\t\t\t");
    else {
        say_field(field(kind, 3), "");
        say_field(field(line, 4), field(kind, 4));
        say_field(field(line, 5), field(kind, 5));
        say_field(field(line, 6), "");
    }
    SAY("\n");
}

/* messages after the faults, then active, stored, pending */
static void say_faults(byte module, int other_software)
{
    int i, last, state;
    for (last = 0; last < 2; ++last)
        for (state = ACTIVE; state <= PENDING; ++state)
            for (i = 0; i < nfound; ++i)
                if (rank(&found[i]) == state && (found[i].group == MESSAGE || found[i].group == QUIET) == last) say_fault(module, &found[i], other_software);
}

/* sorts out an answer with faults */
static void take_faults(byte module, int n)
{
    const char *part = find_module(module);
    int i;

    for (i = 3, nfound = 0; i + 4 <= n && nfound < MAX_FAULTS; i += 4) {
        struct fault *f = &found[nfound];
        if (!(answer[i + 3] & 0x0C)) continue;
        f->code[0] = answer[i]; f->code[1] = answer[i + 1]; f->code[2] = answer[i + 2];
        f->state = answer[i + 3];
        f->line = find_code(part, f->code);
        f->group = FAULT;
        if (f->line && !ends(*field(find_kind(f->line[7]), 2))) f->group = *field(find_kind(f->line[7]), 2) - '0';
        if (f->group != HIDDEN) ++nfound;
    }
}

/* -1 when the connection is lost */
static int say_module(byte tester, byte module, int n)
{
    int i, r, faults = 0, messages = 0, power = 0, other_software = 0;
    const char *part = find_module(module);
    char software[7];

    take_faults(module, n);
    for (i = 0; i < nfound; ++i) {
        faults += found[i].group == FAULT || found[i].group == VOLTAGE;
        messages += found[i].group == MESSAGE;
        power += found[i].group == VOLTAGE;
    }
    nfaults += faults;
    nmessages += messages;
    bad_modules += faults > 0;
    lost_contact += messages || power;
    if (nfound && part) STEP("Reading its software version\n");
    r = nfound && part ? ask(tester, module, &who, FIND_WAIT) : 0;
    if (r >= 6 && answer[0] == 0x62) {
        hex(software, answer + 3, 3);
        other_software = !starts(field(part, 2), software);
        SAY("# %02X: software %s\n", module, software);
    }
    SAY("+ %02X\t1\n", module);
    say_faults(module, other_software);
    return r < 0 ? -1 : 0;
}

static void say_result(void)
{
    if (!answered) SAY("= No answer. Turn the ignition on\n");
    else if (answered > 3 && 2 * lost_contact > answered) SAY("= Many modules lost contact, check the battery\n"); /* one cause, not many */
    else if (nfaults) SAY("= %d fault%s in %d module%s\n", nfaults, nfaults == 1 ? "" : "s", bad_modules, bad_modules == 1 ? "" : "s");
    else if (nmessages) SAY("= Only communication messages\n");
    else SAY("= No faults found\n");
}

/* the known ones in the order of modules.h, then the others */
static void sort_fitted(byte *fitted, int n)
{
    int i, k;
    for (i = 1; i < n; ++i)
        for (k = i; k && module_at(fitted[k]) < module_at(fitted[k - 1]); --k) {
            byte b = fitted[k];
            fitted[k] = fitted[k - 1];
            fitted[k - 1] = b;
        }
}

static byte wanted[256]; /* the addresses that were asked for */
static int nwanted;
static byte in_car[MAX_FITTED];
static int listed; /* the car has a list of its modules, and it is known */
static int times_lost;

/* what to go through: the car's own list, only the wanted ones. Returns how many */
static int find_modules(byte tester)
{
    int r, n = 0, all = 0, i;

    STEP("Reading the list of modules\n");
    r = ask(tester, GATEWAY, &fitted, FAULT_WAIT);
    listed = r > 5 && answer[0] == 0x62;
    if (listed) {
        for (i = 5; i < r && n < MAX_FITTED; ++i) {
            if (answer[i] == THIS_CIC) continue;
            ++all;
            if (!nwanted || wanted[answer[i]]) in_car[n++] = answer[i];
        }
    } else {
        for (i = 1; i < 0x80; ++i) if (i != THIS_CIC && (!nwanted || wanted[i])) in_car[n++] = i;
    }
    sort_fitted(in_car, n);
    SAY("# modules: %d %s\n", listed ? all : n, listed ? "fitted" : "to try");
    return n;
}

static void say_modules(int n)
{
    int i;
    for (i = 0; i < n; ++i) SAY("? %02X\n", in_car[i]);
}

/* the answer with a module's faults, as from ask. Connects again when it has to, -1 when that is no use any more */
static int read_module(byte tester, byte module, int ms)
{
    int r;
    STEP("Reading fault codes\n");
    while ((r = line < 0 ? -1 : ask(tester, module, &faults, ms)) < 0) {
        SAY("# connection lost at %02X\n", module);
        if (++times_lost > MAX_LOST) return -1;
        STEP("Connecting again\n");
        if (!sign_on(tester)) hang_up();
    }
    return r;
}

/* 1 when it told its faults */
static int say_answer(byte tester, byte module, int r)
{
    if (r <= 0) {
        if (listed) SAY("+ %02X\t0\n", module);
        return 0;
    }
    if (answer[0] == 0x7F) {
        SAY("# %02X: cannot say (%02X)\n+ %02X\t-\n", module, answer[2], module);
        return 0;
    }
    if (say_module(tester, module, r) < 0) hang_up();
    return 1;
}

static int find(byte tester)
{
    int n, i, k;

    SAY("= Looking for modules\n");
    n = find_modules(tester);
    if (!listed) {
        STEP("Asking every module\n");
        for (i = k = 0; i < n && line >= 0; ++i) {
            int r = ask(tester, in_car[i], &who, PROBE_WAIT);
            if (r < 0 && (++times_lost > MAX_LOST || !sign_on(tester))) hang_up();
            if (r > 0) in_car[k++] = in_car[i];
        }
        n = k;
    }
    say_modules(n);
    if (n) SAY("= %d module%s found\n", n, n == 1 ? "" : "s"); else SAY("= No answer. Turn the ignition on\n");
    return !n;
}

static int scan(byte tester)
{
    int n = find_modules(tester), i, r;

    if (listed) say_modules(n);
    if (!n) { SAY("= This car does not have it\n"); return 1; }
    for (i = 0; i < n; ++i) {
        SAY("> %02X\t%d\t%d\n", in_car[i], i, n);
        r = read_module(tester, in_car[i], listed ? FAULT_WAIT : PROBE_WAIT);
        if (r < 0) { SAY("= Connection lost. Try again\n"); return 1; }
        answered += r > 0;
        say_answer(tester, in_car[i], r);
    }
    say_result();
    return !answered;
}

#include "clear.h"

/* AA, as the screen writes it */
static int want(const char *s)
{
    int i, n = 0;
    for (i = 0; i < 2; ++i) {
        if (s[i] >= '0' && s[i] <= '9') n = n * 16 + s[i] - '0';
        else if (s[i] >= 'A' && s[i] <= 'F') n = n * 16 + s[i] - 'A' + 10;
        else return 0;
    }
    if (s[2]) return 0;
    nwanted += !wanted[n];
    wanted[n] = 1;
    return 1;
}

int main(int argc, char **argv)
{
    char mode = argc > 3 ? argv[3][0] : 0; /* find, read or clear */
    int tester, r = 1, i;

    if (mode != 'f' && mode != 'r' && mode != 'c') return 2;
    for (i = mode == 'c' ? 5 : 4; i < argc; ++i) if (!want(argv[i])) return 2;
    if ((mode == 'c' && !nwanted) || !(out = fopen(argv[1], "w"))) return 2;
    load_list(argv[2]);
    alarm(TIME_LIMIT);
    signal(BROKEN_PIPE, IGNORE);
    SAY("= Connecting to the car\n");
    if ((tester = find_tester())) r = mode == 'f' ? find(tester) : mode == 'r' ? scan(tester) : clear_all(tester, argv[4]);
    else if (mode == 'c') SAY("! U\n");
    hang_up();
    SAY(".\n");
    fclose(out);
    return r;
}
