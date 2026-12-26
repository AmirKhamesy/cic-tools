/* the iDrive's knob, read from the memory of BMW's HmiMain. While we hold it the iDrive leaves it alone */
/* the program that includes this has LOG, stopping and show_progress, which is called while the memory is searched */
extern int open64(const char *, int, ...);
extern int close(int);
extern int read(int, void *, unsigned);
extern int write(int, const void *, unsigned);
extern long long lseek64(int, long long, int);
extern int devctl(int, int, void *, unsigned, int *);
extern int usleep(unsigned);
extern int sprintf(char *, const char *, ...);
extern void *memset(void *, int, unsigned long);

#define ELF 0x464c457fu
#define P_HEADER 0x8040000u /* where BMW's programs start */
#define H_CODE 0x1139924u /* code size in the header, at +0x84 */
#define H_DATA 0x917a924u /* where the data starts, at +0x9c */
#define CONTROLLER 0x0917eb60u /* first word of the knob's controller (CMainMenuCCSController) */
#define TURNS 0x0920c874u /* first word of what the knob last sent: turns (CccsRotaryEncoder) */
#define PRESSES 0x0920c830u /* and presses (CccsPushButton) */
#define C_MODE 0xb4u /* the controller's power mode: it only acts on the knob in modes 3 to 5 */
#define C_COPY 0x44u /* points to the controller's own copy of the knob position, at +0x22 */
#define COPY_POS 0x22u
#define T_POS 0x84u /* count byte, then the position at +0x86 */
#define PAIR 0x94u /* from the turns to the presses, side by side in memory */
#define P_COUNT 0x84u
#define P_STATE 0x88u /* 1 pressed, 0 let go */
#define P_FIELD 0x90u /* 0x1e the knob, 0 the keys around it */
#define P_BITS 0x94u
#define FIELD_KNOB 0x1eu
#define KEY_BACK 2u
#define HELD_MODE 0u /* a mode in which the controller leaves the knob alone */
#define DCMD_NAME 0x40100803
#define DCMD_MAPINFO 0x40300802 /* 48 bytes each: address, size, flags */
#define MAXMAP 1500
#ifndef KNOB_FILE
#define KNOB_FILE "/tmp/cictools-knob" /* in RAM: where the knob was found, so the next search is short */
#endif

static struct { char hmi[24]; unsigned ctl, turns, copy_at; } knob; /* hmi: /proc/ and the number of HmiMain */
static int as = -1;
static unsigned mode, last_pos, last_count, other_key; /* other_key: one that is neither the knob nor BACK was pressed */
static int held;
static const unsigned held_mode = HELD_MODE;
static unsigned char chunk[32768] __attribute__((aligned(8)));
static unsigned char maps[MAXMAP * 48] __attribute__((aligned(8)));

static unsigned le32(const unsigned char *p) { return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }

static int ends_with(const char *s, const char *e)
{
    int a = 0, b = 0;
    while (s[a]) ++a;
    while (e[b]) ++b;
    if (b > a) return 0;
    for (a -= b; *e; ++e, ++a) if (s[a] != *e) return 0;
    return 1;
}

static int peek_in(int fd, unsigned at, void *to, unsigned n)
{
    if (lseek64(fd, (long long)at, 0) != (long long)at) return -1;
    return read(fd, to, n) == (int)n ? 0 : -1;
}

static int peek(unsigned at, void *to, unsigned n) { return peek_in(as, at, to, n); }

static int poke(unsigned at, const void *from, unsigned n)
{
    if (lseek64(as, (long long)at, 0) != (long long)at) return -1;
    return write(as, from, n) == (int)n ? 0 : -1;
}

static unsigned word(unsigned at, int *ok)
{
    unsigned char b[4] __attribute__((aligned(4)));
    if (peek(at, b, 4) != 0) { *ok = 0; return 0; }
    return le32(b);
}

/* the memory of one of BMW's programs, only of the version we know. -1 = it is something else */
static int open_program(const char *proc, const char *name, unsigned code, unsigned data, int way)
{
    static unsigned char nm[520] __attribute__((aligned(8)));
    char path[64];
    int i, rc, fd;
    for (i = 0; proc[i]; ++i) if (i > 40) return -1;
    sprintf(path, "%s/as", proc);
    if ((fd = open64(path, way)) < 0) return -1;
    memset(nm, 0, sizeof nm);
    if (devctl(fd, DCMD_NAME, nm, 513, 0) == 0 && nm[8] && ends_with((const char *)nm + 8, name)) {
        memset(chunk, 0, 0xa0);
        rc = peek_in(fd, P_HEADER, chunk, 0xa0);
        LOG("%s: %s code size %08x data %08x\n", proc, nm + 8, le32(chunk + 0x84), le32(chunk + 0x9c));
        if (rc == 0 && le32(chunk) == ELF && le32(chunk + 0x84) == code && le32(chunk + 0x9c) == data) return fd;
    }
    close(fd);
    return -1;
}

static int open_hmi(const char *proc) /* 1 = this is HmiMain, opened for writing */
{
    int i;
    if ((as = open_program(proc, "HmiMain", H_CODE, H_DATA, 2)) < 0) return 0;
    for (i = 0; i < (int)sizeof knob.hmi - 1 && proc[i]; ++i) knob.hmi[i] = proc[i];
    knob.hmi[i] = 0;
    return 1;
}

#define MAXFOUND 6

static void show_progress(int pct);

/* finds the controller and turns that agree on the knob position */
static void search_knob(void)
{
    unsigned found[3][MAXFOUND], total = 0, all = 0;
    int nfound[3] = {0, 0, 0}, n = 0, i, a, b, ok, pass;
    if (devctl(as, DCMD_MAPINFO, maps, sizeof maps, &n) != 0 || n <= 0) { LOG("memory list failed\n"); return; }
    if (n > MAXMAP) n = MAXMAP;
    for (pass = 0; pass < 2; ++pass)
    for (i = 0, total = 0; i < n && !stopping; ++i) {
        const unsigned char *m = maps + i * 48;
        unsigned at = le32(m), size = le32(m + 8), flags = le32(m + 16), o;
        if (le32(m + 4) || le32(m + 12) || size > 0x8000000u || (at & 3)) continue;
        /* private, not a device, read + write, not a stack */
        if ((flags & 3) != 2 || (flags & 0x10000) || (flags & 0x300) != 0x300 || (flags & 0x1000)) continue;
        if (total + size > 0x8000000u) continue;
        total += size;
        if (pass == 0) { all = total; continue; } /* the first pass only adds up the sizes, for the progress bar */
        for (o = 0; o < size && !stopping; o += sizeof chunk) {
            unsigned want = size - o > sizeof chunk ? sizeof chunk : size - o, k;
            if ((o & 0x7ffff) == 0) show_progress(10 + (int)(85 * ((total - size + o) >> 10) / ((all >> 10) + 1)));
            if (peek(at + o, chunk, want) != 0) continue;
            for (k = 0; k + 4 <= want; k += 4) {
                unsigned w = *(const unsigned *)(const void *)(chunk + k);
                int kind = w == CONTROLLER ? 0 : w == TURNS ? 1 : w == PRESSES ? 2 : -1;
                if (kind >= 0 && nfound[kind] < MAXFOUND) found[kind][nfound[kind]++] = at + o + k;
            }
            usleep(1000); /* go easy on the CIC */
        }
    }
    LOG("searched %u KB: %d controllers, %d turns, %d presses\n", total >> 10, nfound[0], nfound[1], nfound[2]);
    /* stray copies of these first words exist, only the real turns and presses are a pair */
    for (b = n = 0; b < nfound[1]; ++b)
        for (a = 0; a < nfound[2]; ++a)
            if (found[2][a] == found[1][b] + PAIR) { found[1][n++] = found[1][b]; break; }
    nfound[1] = n;
    for (a = 0; a < nfound[0]; ++a)
        for (b = 0; b < nfound[1]; ++b) {
            unsigned c = found[0][a], t = found[1][b], md, copy, pos;
            ok = 1;
            md = word(c + C_MODE, &ok);
            copy = word(c + C_COPY, &ok) + COPY_POS;
            pos = word(t + T_POS, &ok) >> 16;
            LOG("controller 0x%x mode %u, turns 0x%x position %u\n", c, md, t, pos);
            if (!ok || md < 3 || md > 5 || (copy & 1) || (word(copy - 2, &ok) >> 16) != pos || !ok) continue;
            knob.ctl = c; knob.turns = t; knob.copy_at = copy;
            LOG("knob: controller 0x%x, turns 0x%x\n", c, t);
            return;
        }
    /* no copy that matches: the knob still works, it may only jump once it is given back */
    for (a = 0; a < nfound[0] && nfound[1]; ++a) {
        unsigned md;
        ok = 1;
        md = word(found[0][a] + C_MODE, &ok);
        if (!ok || md < 3 || md > 5) continue;
        knob.ctl = found[0][a]; knob.turns = found[1][0]; knob.copy_at = 0;
        LOG("knob: controller 0x%x, turns 0x%x, its position copy not found\n", knob.ctl, knob.turns);
        return;
    }
}

static int knob_is_there(void)
{
    int ok = 1;
    return word(knob.ctl, &ok) == CONTROLLER && word(knob.turns, &ok) == TURNS && word(knob.turns + PAIR, &ok) == PRESSES && ok;
}

/* where it was last time, if it still is there */
static int recall_knob(void)
{
    char hmi[sizeof knob.hmi];
    int i, ok = 1, fd = open64(KNOB_FILE, 0), n;
    if (fd < 0) return 0;
    for (i = 0; i < (int)sizeof hmi; ++i) hmi[i] = knob.hmi[i];
    n = read(fd, &knob, sizeof knob);
    close(fd);
    for (i = 0; i < (int)sizeof hmi && n == sizeof knob && knob.hmi[i] == hmi[i]; ++i) ;
    if (i == sizeof hmi && knob_is_there() && (!knob.copy_at || word(knob.ctl + C_COPY, &ok) + COPY_POS == knob.copy_at)) {
        LOG("knob: still at 0x%x and 0x%x\n", knob.ctl, knob.turns);
        return 1;
    }
    memset(&knob, 0, sizeof knob);
    for (i = 0; i < (int)sizeof hmi; ++i) knob.hmi[i] = hmi[i];
    return 0;
}

static void find_knob(void) /* knob.ctl is 0 when it is not found */
{
    int fd;
    if (recall_knob()) return;
    search_knob();
    if (!knob.ctl || (fd = open64(KNOB_FILE, 0x301, 0644)) < 0) return; /* write only, create, truncate */
    write(fd, &knob, sizeof knob);
    close(fd);
}

static int take_knob(void)
{
    static unsigned refused = ~0u;
    int ok = 1;
    unsigned now = word(knob.ctl + C_MODE, &ok);
    if (!ok || now < 3 || now > 5) {
        if (now != refused) LOG("knob: power mode %u, not taken\n", now);
        refused = now;
        return -1;
    }
    mode = now;
    last_pos = word(knob.turns + T_POS, &ok) >> 16;
    last_count = word(knob.turns + PAIR + P_COUNT, &ok) & 0xff;
    if (!ok || poke(knob.ctl + C_MODE, &held_mode, 4) != 0) { LOG("knob: could not take it\n"); return -1; }
    held = 1;
    refused = ~0u;
    LOG("knob: taken from power mode %u at position %u\n", mode, last_pos);
    return 0;
}

/* so HmiMain never sees half a press */
static void wait_for_let_go(void)
{
    int i, ok = 1;
    for (i = 0; i < 50 && held; ++i) {
        if (word(knob.turns + PAIR + P_STATE, &ok) == 0 || !ok) return;
        usleep(30000);
    }
}

static void give_knob_back(void)
{
    int ok = 1, rc;
    unsigned now;
    unsigned short pos;
    if (!held) return;
    held = 0;
    if (!knob_is_there()) { LOG("knob: no longer there, nothing to give back\n"); return; }
    now = word(knob.ctl + C_MODE, &ok);
    if (!ok || now != HELD_MODE) { LOG("knob: HmiMain set power mode %u itself, left as it is\n", now); return; }
    pos = (unsigned short)(word(knob.turns + T_POS, &ok) >> 16);
    if (ok && knob.copy_at) poke(knob.copy_at, &pos, 2);
    rc = poke(knob.ctl + C_MODE, &mode, 4);
    LOG("knob: given back, power mode %u, rc=%d\n", mode, rc);
}

/* turns since the last call, and whether the knob or BACK was pressed; -1 = the knob is no longer ours */
static int read_knob(int *turned, int *pressed, int *back)
{
    int ok = 1;
    unsigned w, count, now, presses = knob.turns + PAIR;
    *turned = *pressed = *back = 0;
    other_key = 0;
    now = word(knob.ctl + C_MODE, &ok);
    if (!ok) return -1;
    if (now != HELD_MODE) {
        if (now < 3 || now > 5) { LOG("knob: HmiMain went to power mode %u\n", now); held = 0; return -1; }
        mode = now; /* HmiMain changed modes while awake: keep holding */
        poke(knob.ctl + C_MODE, &held_mode, 4);
    }
    w = word(knob.turns + T_POS, &ok) >> 16;
    *turned = (short)(unsigned short)(w - last_pos);
    last_pos = w;
    count = word(presses + P_COUNT, &ok) & 0xff;
    if (count != last_count) {
        unsigned state = word(presses + P_STATE, &ok), field = word(presses + P_FIELD, &ok), bits = word(presses + P_BITS, &ok);
        int steps = (int)((count - last_count) & 0xff);
        last_count = count;
        /* acts when pressed down, or on a let go when the press itself was missed */
        if (state == 1 || steps >= 2) {
            if (field == FIELD_KNOB && (bits & 1)) *pressed = 1;
            if (field == 0 && (bits & KEY_BACK)) *back = 1;
            if (field == 0 && (bits & ~KEY_BACK)) other_key = bits;
        }
    }
    return ok ? 0 : -1;
}
