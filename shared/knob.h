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
#define C_SENDER 0x34u /* points to where the knob's turns and presses arrive. That moves when the iDrive connects to the knob again */
#define S_TURNS 0x754u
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

static struct { char hmi[24]; unsigned ctl, turns, copy_at; } knob; /* hmi: /proc/ and the number of HmiMain, turns: where they arrive now */
static int as = -1; /* the memory of HmiMain, only to read */
static int writer = -1; /* the same to write. Only one program of the whole CIC can have that, so only while we hold the knob */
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
    if (lseek64(writer, (long long)at, 0) != (long long)at) return -1;
    return write(writer, from, n) == (int)n ? 0 : -1;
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

static int open_hmi(const char *proc) /* 1 = this is HmiMain */
{
    int i;
    if ((as = open_program(proc, "HmiMain", H_CODE, H_DATA, 0)) < 0) return 0;
    for (i = 0; i < (int)sizeof knob.hmi - 1 && proc[i]; ++i) knob.hmi[i] = proc[i];
    knob.hmi[i] = 0;
    return 1;
}

static int get_writer(void) /* 0 = done, -1 = another program has it */
{
    char path[32];
    sprintf(path, "%s/as", knob.hmi);
    if (writer < 0) writer = open64(path, 2);
    return writer < 0 ? -1 : 0;
}

static void drop_writer(void)
{
    if (writer >= 0) close(writer);
    writer = -1;
}

static unsigned char sent[PAIR + P_BITS + 4] __attribute__((aligned(8))); /* the last turn and the last press */

/* reads what the knob has sent, returns where that is. 0 = the iDrive is not connected to its knob right now */
static unsigned look_at_knob(void)
{
    int ok = 1;
    unsigned at = word(knob.ctl + C_SENDER, &ok) + S_TURNS;
    if (!ok || at <= S_TURNS || (at & 3) || peek(at, sent, sizeof sent) != 0) return 0;
    return le32(sent) == TURNS && le32(sent + PAIR) == PRESSES ? at : 0;
}

static int knob_is_there(void)
{
    int ok = 1;
    return knob.ctl && word(knob.ctl, &ok) == CONTROLLER && ok;
}

static void show_progress(int pct);

#define NEAR_FROM 0x9600000u /* it was between 0x963c4d0 and 0x9652828 on every start so far */
#define NEAR_TO 0x9680000u

/* finds the controller. Stray copies of its first word exist, only the real one leads to the turns and presses */
static void search_knob(unsigned from, unsigned to)
{
    unsigned total = 0, all = 0;
    int n = 0, i, pass;
    if (devctl(as, DCMD_MAPINFO, maps, sizeof maps, &n) != 0 || n <= 0) { LOG("memory list failed\n"); return; }
    if (n > MAXMAP) n = MAXMAP;
    for (pass = 0; pass < 2; ++pass)
    for (i = 0, total = 0; i < n && !stopping; ++i) {
        const unsigned char *m = maps + i * 48;
        unsigned at = le32(m), size = le32(m + 8), flags = le32(m + 16), o;
        if (le32(m + 4) || le32(m + 12) || size > 0x8000000u || (at & 3)) continue;
        /* private, not a device, read + write, not a stack */
        if ((flags & 3) != 2 || (flags & 0x10000) || (flags & 0x300) != 0x300 || (flags & 0x1000)) continue;
        if (at >= to || at + size <= from) continue;
        if (at < from) { size -= from - at; at = from; }
        if (size > to - at) size = to - at;
        if (total + size > 0x8000000u) continue;
        total += size;
        if (pass == 0) { all = total; continue; } /* the first pass only adds up the sizes, for the progress bar */
        for (o = 0; o < size && !stopping; o += sizeof chunk) {
            unsigned want = size - o > sizeof chunk ? sizeof chunk : size - o, k;
            if ((o & 0x7ffff) == 0) show_progress(10 + (int)(85 * ((total - size + o) >> 10) / ((all >> 10) + 1)));
            if (peek(at + o, chunk, want) != 0) continue;
            for (k = 0; k + 4 <= want; k += 4) {
                if (*(const unsigned *)(const void *)(chunk + k) != CONTROLLER) continue;
                knob.ctl = at + o + k;
                knob.turns = look_at_knob();
                LOG("controller 0x%x, turns 0x%x\n", knob.ctl, knob.turns);
                if (knob.turns) return;
                knob.ctl = 0;
            }
            usleep(1000); /* go easy on the CIC */
        }
    }
    LOG("searched %u KB, not found\n", total >> 10);
}

/* where it was last time, if it still is there */
static int recall_knob(void)
{
    char hmi[sizeof knob.hmi];
    int i, fd = open64(KNOB_FILE, 0), n;
    if (fd < 0) return 0;
    for (i = 0; i < (int)sizeof hmi; ++i) hmi[i] = knob.hmi[i];
    n = read(fd, &knob, sizeof knob);
    close(fd);
    for (i = 0; i < (int)sizeof hmi && n == sizeof knob && knob.hmi[i] == hmi[i]; ++i) ;
    if (i == sizeof hmi && knob_is_there() && (knob.turns = look_at_knob()) != 0) {
        LOG("knob: still at 0x%x\n", knob.ctl);
        return 1;
    }
    memset(&knob, 0, sizeof knob);
    for (i = 0; i < (int)sizeof hmi; ++i) knob.hmi[i] = hmi[i];
    return 0;
}

static void find_knob(int everywhere) /* knob.ctl is 0 when it is not found, then it may be there a little later */
{
    int fd;
    if (recall_knob()) return;
    search_knob(NEAR_FROM, NEAR_TO);
    if (!knob.ctl && everywhere) search_knob(0, 0xffffffffu);
    if (!knob.ctl || (fd = open64(KNOB_FILE, 0x301, 0644)) < 0) return; /* write only, create, truncate */
    write(fd, &knob, sizeof knob);
    close(fd);
}

static void start_from(unsigned at) /* only what comes after this counts */
{
    knob.turns = at;
    last_pos = le32(sent + T_POS) >> 16;
    last_count = le32(sent + PAIR + P_COUNT) & 0xff;
}

static int take_knob(void)
{
    static unsigned refused = ~0u;
    int ok = 1;
    unsigned now = word(knob.ctl + C_MODE, &ok), at = look_at_knob(), copy;
    if (!ok || now < 3 || now > 5 || !at) {
        if (now != refused) LOG("knob: power mode %u, turns 0x%x, not taken\n", now, at);
        refused = now;
        return -1;
    }
    if (get_writer() != 0) {
        if (refused != HELD_MODE) LOG("knob: another program can write to HmiMain, not taken\n");
        refused = HELD_MODE;
        return -1;
    }
    mode = now;
    start_from(at);
    copy = word(knob.ctl + C_COPY, &ok) + COPY_POS;
    if ((copy & 1) || word(copy - 2, &ok) >> 16 != last_pos) copy = 0; /* the knob works without it, it may only jump once it is given back */
    knob.copy_at = ok ? copy : 0;
    if (poke(knob.ctl + C_MODE, &held_mode, 4) != 0) { LOG("knob: could not take it\n"); drop_writer(); return -1; }
    held = 1;
    refused = ~0u;
    LOG("knob: taken from power mode %u at position %u\n", mode, last_pos);
    return 0;
}

/* so HmiMain never sees half a press */
static void wait_for_let_go(void)
{
    int i;
    for (i = 0; i < 50 && held; ++i) {
        if (!look_at_knob() || le32(sent + PAIR + P_STATE) == 0) return;
        usleep(30000);
    }
}

static void put_knob_back(void)
{
    int ok = 1, rc, i;
    unsigned now;
    unsigned short pos;
    for (i = 0; i < 40 && get_writer() != 0; ++i) usleep(50000); /* only after a crash it is not ours already */
    if (!knob_is_there()) { LOG("knob: no longer there, nothing to give back\n"); return; }
    now = word(knob.ctl + C_MODE, &ok);
    if (!ok || now != HELD_MODE) { LOG("knob: HmiMain set power mode %u itself, left as it is\n", now); return; }
    if (knob.copy_at && look_at_knob()) {
        pos = (unsigned short)(le32(sent + T_POS) >> 16);
        poke(knob.copy_at, &pos, 2);
    }
    rc = poke(knob.ctl + C_MODE, &mode, 4);
    LOG("knob: given back, power mode %u, rc=%d\n", mode, rc);
}

static void give_knob_back(void)
{
    if (held) put_knob_back();
    held = 0;
    drop_writer();
}

/* turns since the last call, and whether the knob or BACK was pressed; -1 = the knob is no longer ours */
static int read_knob(int *turned, int *pressed, int *back)
{
    int ok = 1;
    unsigned at, pos, count, now;
    *turned = *pressed = *back = 0;
    other_key = 0;
    if (!knob_is_there()) return -1;
    now = word(knob.ctl + C_MODE, &ok);
    if (!ok) return -1;
    if (now != HELD_MODE) {
        if (now < 3 || now > 5) { LOG("knob: HmiMain went to power mode %u\n", now); held = 0; drop_writer(); return -1; }
        mode = now; /* HmiMain changed modes while awake: keep holding */
        poke(knob.ctl + C_MODE, &held_mode, 4);
    }
    if (!(at = look_at_knob())) return 0; /* it comes back when the iDrive has connected again */
    if (at != knob.turns) { LOG("knob: turns moved from 0x%x to 0x%x\n", knob.turns, at); start_from(at); return 0; }
    pos = le32(sent + T_POS) >> 16;
    *turned = (short)(unsigned short)(pos - last_pos);
    last_pos = pos;
    count = le32(sent + PAIR + P_COUNT) & 0xff;
    if (count != last_count) {
        unsigned state = le32(sent + PAIR + P_STATE), field = le32(sent + PAIR + P_FIELD), bits = le32(sent + PAIR + P_BITS);
        int steps = (int)((count - last_count) & 0xff);
        last_count = count;
        /* acts when pressed down, or on a let go when the press itself was missed */
        if (state == 1 || steps >= 2) {
            if (field == FIELD_KNOB && (bits & 1)) *pressed = 1;
            if (field == 0 && (bits & KEY_BACK)) *back = 1;
            if (field == 0 && (bits & ~KEY_BACK)) other_key = bits;
        }
    }
    return 0;
}
