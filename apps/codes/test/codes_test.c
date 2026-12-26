/* codes on the Mac, ten times as fast: codes_test PORT OUT LIST find|read|clear .. */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
static int port;
#define PORT port
#define NONBLOCK O_NONBLOCK
#define TRY_AGAIN EAGAIN
#define TICK_US 1000
#define ADD_TO (O_WRONLY | O_CREAT | O_APPEND)
#define __get_errno_ptr __error
#define main codes_main
#include "../main.c"
#undef main
int main(int argc, char **argv) { port = atoi(argv[1]); return codes_main(argc - 1, argv + 1); }
