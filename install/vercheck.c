/* vercheck: exit 0 when BMW's main program of the known version runs, 1 another version, 2 not found */
/* usage: vercheck /proc/<pid>... */
/* or: vercheck sums LIST DIR, exit 0 when every file in LIST is whole, 3 and the damaged names when not */
extern int sprintf(char *, const char *, ...);
extern void *memset(void *, int, unsigned long);
extern int open64(const char *, int, ...);
extern int close(int);
extern int read(int, void *, unsigned);
extern long long lseek64(int, long long, int);
extern int devctl(int, int, void *, unsigned, int *);
extern int write(int, const void *, unsigned);

#define KNOWN 0
#define OTHER 1
#define NOT_FOUND 2
#define DAMAGED 3
#define HEADER 0x8040000u /* where the program's ELF header is mapped */
#define HEADER_SIZE 0xa0
#define ELF_MAGIC 0x464c457fu
#define CODE_SIZE 0x466444u /* at +0x84 */
#define DATA_START 0x84a7444u /* at +0x9c */
#define DCMD_NAME 0x40100803
#define NAME_AT 8
#define MAIN_NAME "Root"
#define MAX_PATH 48
#define SUMS_MAX 8192
#define NAME_MAX 96
#define FNV_START 0x811c9dc5u
#define FNV_PRIME 0x01000193u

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

static int file_sum(const char *path, unsigned *sum) /* FNV-1a over the whole file */
{
    static unsigned char buf[4096];
    unsigned h = FNV_START;
    int fd, n, i;
    if ((fd = open64(path, 0)) < 0) return -1;
    while ((n = read(fd, buf, sizeof buf)) > 0) for (i = 0; i < n; ++i) h = (h ^ buf[i]) * FNV_PRIME;
    close(fd);
    if (n < 0) return -1;
    *sum = h;
    return 0;
}

static int hex_digit(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

static void say_damaged(const char *name, int len)
{
    write(1, name, (unsigned)len);
    write(1, "\n", 1);
}

/* LIST holds lines "8 hex digits, a space, a name under DIR"; a list that cannot be read counts as damaged too */
static int check_sums(const char *list, const char *dir)
{
    static char text[SUMS_MAX + 1];
    char path[MAX_PATH * 4 + NAME_MAX + 2];
    int fd, n = 0, r, bad = 0, files = 0, d, k, len;
    char *line = text;
    if ((fd = open64(list, 0)) < 0) return DAMAGED;
    while (n < SUMS_MAX && (r = read(fd, text + n, SUMS_MAX - n)) > 0) n += r;
    close(fd);
    if (n <= 0 || n >= SUMS_MAX) return DAMAGED;
    text[n] = 0;
    for (d = 0; dir[d]; ++d) if (d >= MAX_PATH * 4) return DAMAGED;
    while (*line) {
        unsigned want = 0, got;
        char *name = line + 9;
        for (k = 0; k < 8 && (r = hex_digit(line[k])) >= 0; ++k) want = want << 4 | (unsigned)r;
        for (len = 0; k == 8 && line[8] == ' ' && name[len] && name[len] != '\n'; ++len) ;
        if (k != 8 || line[8] != ' ' || len == 0 || len > NAME_MAX) return DAMAGED;
        sprintf(path, "%s/%.*s", dir, len, name);
        ++files;
        if (file_sum(path, &got) != 0 || got != want) { say_damaged(name, len); bad = 1; }
        line = name + len;
        if (*line == '\n') ++line;
    }
    return bad || !files ? DAMAGED : KNOWN;
}

int main(int argc, char **argv)
{
    int i, rc, best = NOT_FOUND;
    if (argc == 4 && argv[1][0] == 's' && argv[1][1] == 'u' && argv[1][2] == 'm' && argv[1][3] == 's' && !argv[1][4]) return check_sums(argv[2], argv[3]);
    for (i = 1; i < argc && best != KNOWN; ++i) if ((rc = check(argv[i])) < best) best = rc;
    return best;
}
