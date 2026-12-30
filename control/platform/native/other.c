// macOS and Linux: the window opens and commands are read, and a recording can be listened to, but nothing on the computer can be
// worked yet and the microphone isn't used. Every job says so.
#include "control.h"
#include "hear.h"
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

enum { WAITING = 64 };
static struct { uint32_t kind; int32_t a, b; } g_events[WAITING];
static uint32_t g_first, g_count;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static void tell(uint32_t kind, int32_t a, int32_t b) {
    pthread_mutex_lock(&g_lock);
    if (g_count < WAITING) {
        uint32_t at = (g_first + g_count++) % WAITING;
        g_events[at].kind = kind;
        g_events[at].a = a;
        g_events[at].b = b;
    }
    pthread_mutex_unlock(&g_lock);
}

void tell_plain(uint32_t kind, int32_t a) { tell(kind, a, 0); }
void mic_open(void) { tell(CTL_EV_MIC, CTL_MIC_UNSUPPORTED, 0); }
void mic_close(void) {}

uint32_t ctl_start(void) { return hear_start() ? 0 : 2; }
void ctl_quit(void) { hear_quit(); }

uint32_t ctl_event(int32_t *a, int32_t *b, int32_t *c, uint8_t *text, size_t cap) {
    uint32_t kind = CTL_EV_NONE;
    pthread_mutex_lock(&g_lock);
    if (g_count) {
        kind = g_events[g_first].kind;
        *a = g_events[g_first].a;
        *b = g_events[g_first].b;
        *c = 0;
        g_first = (g_first + 1) % WAITING;
        g_count--;
    }
    pthread_mutex_unlock(&g_lock);
    if (cap) text[0] = 0;
    return kind;
}

void ctl_do(uint32_t number, uint32_t job, int32_t n, const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len) {
    (void)job, (void)n, (void)a, (void)a_len, (void)b, (void)b_len;
    tell(CTL_EV_DONE, (int32_t)number, CTL_UNSUPPORTED);
}

void ctl_halt(void) {}
void ctl_busy(uint32_t on) { (void)on; }
uint64_t ctl_apps(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
uint64_t ctl_sight(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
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
