/* starts a script that shares nothing with us: own process group, default signals, only /dev/null open */
#define SHELL "/bin/ksh"
#define NULL_DEVICE "/dev/null"
#define READABLE 4
#define READ_WRITE 2
#define STD_FDS 3
#define NEW_GROUP 0
#define SET_GROUP 0x1
#define SET_SIGMASK 0x2
#define SET_SIGDEF 0x4
#define NO_ZOMBIE 0x2000
#define INHERIT_BYTES 88

int access(const char *path, int mode);
int open(const char *path, int flags, ...);
int close(int fd);
int spawn(const char *path, int fd_count, const int fd_map[], const void *inherit, char *const argv[], char *const envp[]);
extern char **environ;

/* the CIC's struct inheritance */
struct inheritance {
    unsigned int flags;
    int pgroup;
    unsigned int sigmask[2];
    unsigned int sigdefault[2];
    unsigned char rest[INHERIT_BYTES - 24];
};

/* argv[1] is the script */
static void run_script(char *const argv[])
{
    struct inheritance how = { 0 };
    int fds[STD_FDS];
    int fd;

    if (access(argv[1], READABLE) != 0)
        return;
    fd = open(NULL_DEVICE, READ_WRITE);
    if (fd < 0)
        return;
    fds[0] = fds[1] = fds[2] = fd;
    how.flags = SET_GROUP | SET_SIGMASK | SET_SIGDEF | NO_ZOMBIE;
    how.pgroup = NEW_GROUP;
    how.sigdefault[0] = how.sigdefault[1] = ~0U;
    spawn(SHELL, STD_FDS, fds, &how, argv, environ);
    close(fd);
}
