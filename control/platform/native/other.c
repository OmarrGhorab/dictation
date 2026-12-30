// macOS and Linux: the window opens and commands are read, but nothing on the computer can be worked yet. Every job says so.
#include "control.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

enum { WAITING = 64 };
static int32_t g_done[WAITING];
static uint32_t g_first, g_count;

uint32_t ctl_start(void) { return 0; }
void ctl_quit(void) {}

uint32_t ctl_event(int32_t *a, int32_t *b, int32_t *c, uint8_t *text, size_t cap) {
    if (!g_count) return CTL_EV_NONE;
    *a = g_done[g_first];
    *b = CTL_UNSUPPORTED;
    *c = 0;
    if (cap) text[0] = 0;
    g_first = (g_first + 1) % WAITING;
    g_count--;
    return CTL_EV_DONE;
}

void ctl_do(uint32_t number, uint32_t job, int32_t n, const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len) {
    (void)job, (void)n, (void)a, (void)a_len, (void)b, (void)b_len;
    if (g_count == WAITING) return;
    g_done[(g_first + g_count++) % WAITING] = (int32_t)number;
}

void ctl_halt(void) { g_count = 0; }
void ctl_busy(uint32_t on) { (void)on; }
uint64_t ctl_apps(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
uint64_t ctl_front(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
void ctl_window(uint64_t handle, uint32_t action) { (void)handle, (void)action; }
void ctl_screen(int32_t *w, int32_t *h) { *w = *h = 0; } // unknown: the caller has a size for that

uint64_t ctl_program(uint8_t *out, size_t cap) {
    char path[PATH_MAX] = "";
#ifdef __APPLE__
    uint32_t room = sizeof path;
    if (_NSGetExecutablePath(path, &room)) return 0;
#else
    ssize_t got = readlink("/proc/self/exe", path, sizeof path - 1);
    if (got < 0) return 0;
    path[got] = 0;
#endif
    char *slash = strrchr(path, '/');
    size_t n = slash ? (size_t)(slash - path) : 0;
    if (n <= cap) memcpy(out, path, n);
    return n;
}
