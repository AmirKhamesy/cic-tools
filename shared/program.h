/* what every program with a screen starts with: the system's calls, the log and the time. It sets lg to its log */
typedef struct FILE FILE;
extern FILE *fopen(const char *, const char *);
extern int fprintf(FILE *, const char *, ...);
extern int fflush(FILE *);
extern int fclose(FILE *);
extern int unlink(const char *);
extern int rename(const char *, const char *);
extern int getppid(void);
extern unsigned alarm(unsigned);
extern void (*signal(int, void (*)(int)))(int);
struct moment { long s, ns; };
extern int clock_gettime(int, struct moment *);
extern int setprio(int, int);
extern int gf_dev_select_zone(void *, int);

static FILE *lg;
static int loglines;
#define LOG(...) do { if (lg && loglines < 3000) { ++loglines; fprintf(lg, __VA_ARGS__); fflush(lg); } } while (0)
#define NOTE(what, ...) LOG("%ld.%02ld s " what "\n", ms() / 1000, ms() % 1000 / 10, ##__VA_ARGS__)

static volatile int stopping;
static void on_signal(int s) { stopping = s; }

#ifndef STEADY_CLOCK
#define STEADY_CLOCK 2 /* does not jump when the car sets the time */
#endif

static long ms(void) /* since the start */
{
    static struct moment first;
    struct moment t;
    if (clock_gettime(STEADY_CLOCK, &t) != 0) clock_gettime(0, &t);
    if (!first.s) first = t;
    return (t.s - first.s) * 1000 + (t.ns - first.ns) / 1000000;
}

#include "load.h"

static int due(long *at, int every) /* 1 = it is time again */
{
    if (ms() < *at) return 0;
    *at = ms() + every;
    return 1;
}
