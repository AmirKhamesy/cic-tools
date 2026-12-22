/* fake /proc for the vercheck Mac test: DIR/as is the address space, DIR/name the program name */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static char last[256];
int open64(const char *p, int f, ...) { snprintf(last, sizeof last, "%s", p); return open(p, f); }
long long lseek64(int fd, long long o, int w) { return lseek(fd, o, w); }
int devctl(int fd, int c, void *b, unsigned n, int *got)
{
    char p[300];
    FILE *f;
    (void)fd; (void)got;
    if (c != 0x40100803) return 22;
    snprintf(p, sizeof p, "%.*s/name", (int)(strlen(last) - 3), last);
    if (!(f = fopen(p, "r"))) return 3;
    if (!fgets((char *)b + 8, (int)n - 8, f)) { fclose(f); return 3; }
    fclose(f);
    ((char *)b)[8 + strcspn((char *)b + 8, "\n")] = 0;
    return 0;
}
