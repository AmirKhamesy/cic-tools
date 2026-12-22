/* vercheck: exit 0 when BMW's main program of the known version runs, 1 another version, 2 not found */
/* usage: vercheck /proc/<pid>... */
extern int sprintf(char *, const char *, ...);
extern void *memset(void *, int, unsigned long);
extern int open64(const char *, int, ...);
extern int close(int);
extern int read(int, void *, unsigned);
extern long long lseek64(int, long long, int);
extern int devctl(int, int, void *, unsigned, int *);

#define KNOWN 0
#define OTHER 1
#define NOT_FOUND 2
#define HEADER 0x8040000u /* where the program's ELF header is mapped */
#define HEADER_SIZE 0xa0
#define ELF_MAGIC 0x464c457fu
#define CODE_SIZE 0x466444u /* at +0x84 */
#define DATA_START 0x84a7444u /* at +0x9c */
#define DCMD_NAME 0x40100803
#define NAME_AT 8
#define MAIN_NAME "Root"
#define MAX_PATH 48

static unsigned le32(const unsigned char *p) { return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }

static int ends_with(const char *s, const char *e)
{
    int n = 0, m = 0;
    while (s[n]) ++n;
    while (e[m]) ++m;
    if (m > n) return 0;
    for (s += n - m; *e; ++s, ++e) if (*s != *e) return 0;
    return 1;
}

static int short_enough(const char *s)
{
    int n = 0;
    while (s[n]) if (++n > MAX_PATH) return 0;
    return 1;
}

static int check(const char *proc)
{
    static unsigned char name[520] __attribute__((aligned(8)));
    static unsigned char head[HEADER_SIZE] __attribute__((aligned(8)));
    char path[MAX_PATH + 8];
    int fd, named, ok;
    if (!short_enough(proc)) return NOT_FOUND;
    sprintf(path, "%s/as", proc);
    if ((fd = open64(path, 0)) < 0) return NOT_FOUND;
    memset(name, 0, sizeof name);
    named = devctl(fd, DCMD_NAME, name, 513, 0) == 0 && name[NAME_AT];
    if (named && !ends_with((const char *)name + NAME_AT, MAIN_NAME)) { close(fd); return NOT_FOUND; }
    ok = lseek64(fd, (long long)HEADER, 0) == (long long)HEADER && read(fd, head, HEADER_SIZE) == HEADER_SIZE;
    close(fd);
    if (!ok || le32(head) != ELF_MAGIC) return NOT_FOUND;
    if (le32(head + 0x84) == CODE_SIZE && le32(head + 0x9c) == DATA_START) return KNOWN;
    return named ? OTHER : NOT_FOUND;
}

int main(int argc, char **argv)
{
    int i, rc, best = NOT_FOUND;
    for (i = 1; i < argc && best != KNOWN; ++i) if ((rc = check(argv[i])) < best) best = rc;
    return best;
}
