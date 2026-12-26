/* the CIC's calls, as mock.c has them for the Mac */
#define open mock_open
#define open64 mock_open
#define read mock_read
#define write mock_write
#define lseek64 mock_seek
#define clock_gettime mock_clock
#define alarm mock_alarm
#define KNOB_FILE in_root("/tmp/cictools-knob")
#define PAGE_FILE in_root("/tmp/cictools-screen.page")
#define MENU_PID in_root("/tmp/cictools-menu.pid")
extern const char *in_root(const char *);
