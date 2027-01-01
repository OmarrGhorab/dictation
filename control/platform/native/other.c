// macOS and Linux: nothing on the computer can be worked yet. ctl_works says so, and so does every job.
#include "control.h"
#include <pthread.h>
#include <string.h>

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

void ctl_tell(uint32_t kind, int32_t a) { tell(kind, a, 0); }
void ctl_wake(void) {} // the interface looks for news by itself here
uint32_t ctl_works(void) { return 0; }
uint32_t ctl_start(void) { return 0; }
void ctl_quit(void) {}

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

uint8_t *ctl_picture(size_t *size) { *size = 0; return NULL; }
uint8_t *ctl_picture_small(size_t *size) { *size = 0; return NULL; }
uint64_t ctl_picture_copy(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
uint32_t ctl_picture_room(int32_t place[4]) { (void)place; return 0; }
uint64_t ctl_windows(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
uint32_t ctl_picture_size(void) { return 0; }
void ctl_room_ask(uint32_t at, int32_t x, int32_t y) { (void)at, (void)x, (void)y; }
uint32_t ctl_room(int32_t place[4], uint8_t *cells, size_t cap) { (void)place, (void)cells, (void)cap; return 2; }
void ctl_words_over(uint32_t some) { (void)some; }
uint32_t ctl_picture_place(int32_t place[4]) { (void)place; return 0; }
void ctl_get(const uint8_t *folder, size_t len) { (void)folder, (void)len; tell(CTL_EV_GOT, CTL_GOT_FAILED, 0); }
void ctl_get_stop(void) {}
uint64_t ctl_got(const uint8_t *folder, size_t len) { (void)folder, (void)len; return 0; }
void ctl_halt(void) {}
uint64_t ctl_apps(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
void ctl_arrival(int32_t x, int32_t y, uint32_t ms) { (void)x; (void)y; (void)ms; }
uint32_t ctl_person(uint32_t follow) { (void)follow; return 0x7fffffff; }
void ctl_watch(uint32_t how) { (void)how; }
uint64_t ctl_numbers(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
uint64_t ctl_sight(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
void ctl_back(void) {}
uint64_t ctl_front(uint8_t *out, size_t cap) { (void)out, (void)cap; return 0; }
