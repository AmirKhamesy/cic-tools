/* small files. The program that includes this has MAX_PATH */
#define WRITE_NEW 0x301 /* write only, create, truncate */
#define WRITE_OVER 0x101 /* write only, create */

static const char *path(const char *folder, const char *name)
{
    static char to[MAX_PATH + 20];
    add(add(to, folder), name);
    return to;
}

static int read_file(const char *name, char *to, int most) /* as a text, returns its length */
{
    int fd = open(name, 0), n = 0;
    if (fd >= 0) { n = read(fd, to, most - 1); close(fd); }
    to[n > 0 ? n : 0] = 0;
    return n > 0 ? n : 0;
}

static int write_file(const char *name, int how, const void *from, int n)
{
    int fd = open(name, how, 0644), done;
    if (fd < 0) return -1;
    done = write(fd, from, n);
    close(fd);
    return done == n ? 0 : -1;
}

static int whole(const char *s, int *to) /* 1 = it is a number */
{
    int minus = *s == '-', v = 0;
    if (minus) ++s;
    if (!(*s >= '0' && *s <= '9')) return 0;
    for (; (*s >= '0' && *s <= '9'); ++s) v = v * 10 + *s - '0';
    *to = minus ? -v : v;
    return 1;
}
