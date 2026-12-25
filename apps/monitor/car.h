/* asks the car's modules through the CIC's own link to the car */
/* needs a LOG and given_up(), which is asked while waiting */
typedef unsigned char byte;
extern int usleep(unsigned);
extern int close(int);
extern int fcntl(int, int, ...);
extern int *__get_errno_ptr(void);
extern int socket(int, int, int);
extern int connect(int, const void *, unsigned);
extern int send(int, const void *, unsigned, int);
extern int recv(int, void *, unsigned, int);

#ifndef PORT
#define PORT 10200
#define NONBLOCK 0x80
#define TRY_AGAIN 11
#define TICK_US 10000
#endif
#define TICK 10 /* ms */
#define INTERNET 2
#define STREAM 1
#define TCP 6
#define SET_FLAGS 4

/* ms */
#define NETWORK_WAIT 20000
#define SETTLE 2000
#define FIND_WAIT 1500
#define PENDING_WAIT 5000
#define LONGEST_WAIT 15000
#define BUSY_PAUSE 300
#define BUSY_TRIES 4

#define GATEWAY 0x10
#define BODY 0x40

struct question { byte bytes[3]; int answer_starts; };
static const struct question who = { { 0x22, 0xF1, 0x50 }, 3 };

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
    int full = in[9] == 1, i = full ? 12 : 13, k, added;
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
    int waited, r;

    hang_up();
    got_offers = network_on = 0;
    if ((line = socket(INTERNET, STREAM, TCP)) < 0) { LOG("# no socket\n"); return 0; }
    if (connect(line, address, sizeof address) != 0) { LOG("# the service is not there\n"); hang_up(); return 0; }
    if (fcntl(line, SET_FLAGS, NONBLOCK) < 0 || !put(hello, sizeof hello) || !put(ready, sizeof ready)) {
        LOG("# the service does not talk\n"); hang_up(); return 0;
    }
    for (waited = 0; !(got_offers && network_on); waited += TICK) {
        if (given_up()) { hang_up(); return 0; }
        if ((r = next(TICK)) < 0) { LOG("# the service hung up\n"); hang_up(); return 0; }
        if (waited >= NETWORK_WAIT) {
            LOG("# network %s, tester list %s\n", network_on ? "on" : "off", got_offers ? "seen" : "missing");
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

/* size of the answer, 0 when none came, -1 connection lost */
static int ask(byte tester, byte module, const struct question *q, int ms)
{
    byte m[] = { 0, 17, 2, 0xDB, 0, 0, 6, tester, 0, 0x50, 0, 0, tester, module, q->bytes[0], q->bytes[1], q->bytes[2] };
    int waited = 0, total = 0, tries = 1, i, r, n;

    if (!put(m, sizeof m)) return -1;
    for (;;) {
        if ((r = next(TICK)) < 0 || !network_on) return -1;
        if (r == 0) {
            waited += TICK; total += TICK;
            if (waited >= ms || total >= LONGEST_WAIT) return 0;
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
                if (!put(m, sizeof m)) return -1;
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

static int is_offered(int t) { return offered[t >> 3] >> (t & 7) & 1; }

/* the address that gets an answer from the car */
static int find_tester(void)
{
    static const byte first[] = { 0xF7, 0xFA, 0xF4 };
    byte tries[40];
    int n = 0, i, t;

    if (!call()) return 0;
    LOG("# testers:");
    for (t = 0; t < 256; ++t) if (is_offered(t)) LOG(" %02X", t);
    LOG("\n");
    for (i = 0; i < 3; ++i) if (is_offered(first[i])) tries[n++] = first[i];
    for (t = 0xE0; t < 0xFF; ++t) {
        for (i = 0; i < 3 && t != first[i]; ++i) ;
        if (i == 3 && t != 0xF1 && is_offered(t)) tries[n++] = t; /* F1 belongs to a tester on the plug */
    }
    for (i = 0; i < n && !given_up(); ++i) {
        int r;
        if (!sign_on(tries[i])) { LOG("# tester %02X: refused\n", tries[i]); continue; }
        if ((r = ask(tries[i], GATEWAY, &who, FIND_WAIT)) == 0) r = ask(tries[i], BODY, &who, FIND_WAIT);
        LOG("# tester %02X: %s\n", tries[i], r > 0 ? "answered" : r ? "lost" : "no answer");
        if (r > 0) return tries[i];
    }
    return 0;
}
