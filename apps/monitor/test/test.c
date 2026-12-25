/* monitor on the Mac, waits ten times as fast: monitor_test OUT WANT LOG ID PORT, ROWS and TABLE from the environment */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
static int port;
#define PORT port
#define NONBLOCK O_NONBLOCK
#define TRY_AGAIN EAGAIN
#define TICK_US 1000
#define WRITE_NEW (O_WRONLY | O_CREAT | O_TRUNC)
#define ADD_TO (O_WRONLY | O_CREAT | O_APPEND)
#define STEADY_CLOCK 6
#define MAX_LOG (getenv("SMALL") ? 300 : 2000000)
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
int mac_clock(int which, struct moment *to) { return clock_gettime(which, to); }
int main(int argc, char **argv)
{
    char *a[] = { argv[0], argv[1], argv[2], argv[3], argv[4], getenv("ROWS"), getenv("TABLE"), getenv("SUMMARY") ? getenv("SUMMARY") : "", getenv("CLOCK") ? getenv("CLOCK") : "", 0 };
    port = atoi(argv[5]);
    if (!a[5]) a[5] = "abcdefghijklm";
    return monitor_main(a[6] ? 9 : 6, a);
}
