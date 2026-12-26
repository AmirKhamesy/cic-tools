/* how much of the CIC's processor this program uses, and a limit it keeps by itself. Needs ms() */
/* only reads two clocks of the system. When the CIC does not have them all stays 0 and nothing is slowed down */
extern int ClockId(int, int); /* process, thread. 0 = us, all threads */
extern int ClockTime(int, const unsigned long long *, unsigned long long *); /* ns that it has run */
extern int stat(const char *, void *);
extern int sprintf(char *, const char *, ...);

#define LOAD_EVERY 5000 /* ms */
/* all in thousandths of the processor */
#define TOO_MUCH 40 /* for this program alone */
#define LITTLE 15
#define CIC_FULL 900 /* everything on the CIC together */
#define CIC_FINE 750
#define SLOWEST 2
#define CALM 6 /* so many times in a row before it goes faster again */

/* slow: 0 normal, 1 half as often, 2 a quarter */
static struct { unsigned long long own, idle; long at; int mine, all, most_mine, most_all, slow, calm; char says[120]; } load;

static unsigned long long run_time(int process, int thread)
{
    unsigned long long ns = 0;
    ClockTime(ClockId(process, thread), 0, &ns);
    return ns;
}

/* call it often, it measures now and then. 1 = load.slow has changed */
static int watch_load(void)
{
    unsigned long long own, idle;
    long passed = ms() - load.at;
    int was = load.slow;

    if (load.at && passed < LOAD_EVERY) return 0;
    own = run_time(0, 0);
    idle = run_time(1, 1); /* this one runs when nothing else wants to */
    if (load.at) { /* ns / 1024 / ms is a thousandth, 2 % too low */
        load.mine = (int)((unsigned)((own - load.own) >> 10) / (unsigned)passed);
        load.all = idle > load.idle ? 1000 - (int)((unsigned)((idle - load.idle) >> 10) / (unsigned)passed) : 0;
        if (load.mine > load.most_mine) load.most_mine = load.mine;
        if (load.all > load.most_all) load.most_all = load.all;
        if (load.mine > TOO_MUCH || load.all > CIC_FULL) { load.calm = 0; if (load.slow < SLOWEST) ++load.slow; }
        else if (load.mine > LITTLE || load.all > CIC_FINE || !load.slow) load.calm = 0;
        else if (++load.calm >= CALM) { load.calm = 0; --load.slow; }
    }
    load.own = own;
    load.idle = idle;
    load.at = ms();
    return load.slow != was;
}

static int free_kb(void) /* memory of the whole CIC, the size of /proc */
{
    unsigned s[64] = { 0 };
    return stat("/proc", s) == 0 ? (int)(s[2] >> 10) : -1; /* its number has 8 bytes, then comes the size */
}

/* once a minute, for the log */
static const char *say_load(void)
{
    sprintf(load.says, "CPU of 1000: us %d, at most %d, all programs %d, at most %d, pace %d, %d KB free",
        load.mine, load.most_mine, load.all, load.most_all, load.slow, free_kb());
    load.most_mine = load.most_all = 0;
    return load.says;
}
