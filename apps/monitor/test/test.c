/* monitor on the Mac, waits ten times as fast: monitor_test OUT WANT LISTS LOG ID PORT, TABLE, NUMBER, ROOM and CLOCK from the environment */
/* monitor_test formulas: reads lines with a key, x and y and prints the value in steps of its last decimal */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
static int port;
#define PORT port
#define NONBLOCK O_NONBLOCK
#define TRY_AGAIN EAGAIN
#ifndef TICK_US
#define TICK_US 1000
#endif
#define WRITE_NEW (O_WRONLY | O_CREAT | O_TRUNC)
#define ADD_TO (O_WRONLY | O_CREAT | O_APPEND)
#define STEADY_CLOCK 6
#define MAX_LOG (getenv("SMALL") ? 300 : 8000000)
#define PAGE_GONE 6
#define SESSION_LIMIT (getenv("SHORT") ? 2 : 7200)
#define ENGINE_OFF_LIMIT (getenv("OFF_LIMIT") ? 3 : 600)
#define __get_errno_ptr __error
int setprio(int who, int to) { return 0; }
#define main monitor_main
#define clock_gettime mac_clock
#include "../main.c"
#undef clock_gettime
#undef main
extern int clock_gettime(int, struct moment *);
extern int scanf(const char *, ...);
extern int printf(const char *, ...);
int mac_clock(int which, struct moment *to) { return clock_gettime(which, to); }

/* the processor: LOAD thousandths of it are ours, the rest is free */
int ClockId(int process, int thread) { return process; }
int ClockTime(int id, const unsigned long long *set, unsigned long long *ns)
{
    unsigned long long own = getenv("LOAD") ? atoi(getenv("LOAD")) : 10;
    struct moment t;
    clock_gettime(STEADY_CLOCK, &t);
    *ns = (t.s * 1000ull + t.ns / 1000000) * 1000 * (id ? 1000 - own : own);
    return 0;
}

static int formulas(void)
{
    char key[32];
    int v, x, y, n;

    prepare_readings();
    while (scanf("%31s %d %d", key, &x, &y) == 3) {
        v = find_value(key);
        if (second[v]) { second[v]->raw = y; second[v]->state = GOOD; second[v]->at = ms(); }
        first[v]->raw = x;
        first[v]->state = GOOD;
        first[v]->at = ms();
        if (number(v, &n) == GOOD) printf("%d\n", n); else printf("-\n");
    }
    return 0;
}

static char *or(char *name, char *other) { return getenv(name) ? getenv(name) : other; }

int main(int argc, char **argv)
{
    if (argc < 7) return formulas();
    char *a[] = { argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], or("TABLE", ""), or("NUMBER", "1"), or("ROOM", "0"), or("CLOCK", ""), 0 };
    port = atoi(argv[6]);
    return monitor_main(10, a);
}
