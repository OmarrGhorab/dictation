// Windows: pictures of a window for the language model to look at, when what somebody means has no name. A picture stays in
// memory and only goes to the model that the person chose: the one on this computer, or one in their ChatGPT account (small.c).
// The next one takes its place.
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"

#ifndef PW_RENDERFULLCONTENT // MinGW's header doesn't have it
#define PW_RENDERFULLCONTENT 2
#endif

enum { LARGEST = 1280 * 720 /* what the model needs to find things, in pixels */, LARGEST_WHOLE = 1536 * 864, HEAD = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) };

static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION g_lock;
static uint8_t *g_file; // guarded by g_lock
static size_t g_size;
static HWND g_window;
static bool g_whole; // it shows the whole screen that window is on
static RECT g_room;

static BOOL CALLBACK make_lock(PINIT_ONCE once, PVOID p, PVOID *q) { (void)once, (void)p, (void)q; InitializeCriticalSection(&g_lock); return TRUE; }
static void lock(void) { InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL); EnterCriticalSection(&g_lock); }

typedef struct { HDC dc; HBITMAP map; HGDIOBJ was; void *pixels; } Sheet;

// Four bytes for each pixel, and the first line is the top one.
static bool begin(Sheet *s, HDC like, int w, int h) {
    BITMAPINFO i = { .bmiHeader = { .biSize = sizeof i.bmiHeader, .biWidth = w, .biHeight = -h, .biPlanes = 1, .biBitCount = 32 } };
    *s = (Sheet){ .dc = CreateCompatibleDC(like) };
    if (s->dc) s->map = CreateDIBSection(s->dc, &i, DIB_RGB_COLORS, &s->pixels, NULL, 0);
    if (s->map) s->was = SelectObject(s->dc, s->map);
    return s->map != NULL;
}

static void end(Sheet *s) {
    if (s->map) { SelectObject(s->dc, s->was); DeleteObject(s->map); }
    if (s->dc) DeleteDC(s->dc);
}

typedef struct { HWND of; RECT room, of_room; HDC to, screen; Sheet own; bool tried, got; } Clean;

// This program's bar, pointer and window can lie over the other one. There the picture shows what is under them.
static BOOL CALLBACK take_away(HWND w, LPARAM arg) {
    Clean *c = (Clean *)arg;
    DWORD pid = 0;
    RECT r, part;
    if (w == c->of) return FALSE; // from front to back: what comes now is behind it
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || !GetWindowRect(w, &r) || !IntersectRect(&r, &r, &c->room) || !IntersectRect(&part, &r, &c->of_room)) return TRUE;
    if (!c->tried) {
        c->tried = true;
        c->got = begin(&c->own, c->screen, c->of_room.right - c->of_room.left, c->of_room.bottom - c->of_room.top) && PrintWindow(c->of, c->own.dc, PW_RENDERFULLCONTENT);
    }
    if (!c->got) return FALSE;
    BitBlt(c->to, part.left - c->room.left, part.top - c->room.top, part.right - part.left, part.bottom - part.top, c->own.dc, part.left - c->of_room.left, part.top - c->of_room.top, SRCCOPY);
    return TRUE;
}

// Whether two pictures of one size show the same. A blinking cursor or a clock makes no difference.
static bool alike(const uint8_t *a, const uint8_t *b, size_t bytes) {
    size_t other = 0, seen = 0;
    for (size_t i = 0; i + 2 < bytes; i += 12, seen++) other += abs(a[i] - b[i]) > 20 || abs(a[i + 1] - b[i + 1]) > 20 || abs(a[i + 2] - b[i + 2]) > 20;
    return other * 2000 < seen;
}

static bool copy(HWND w, RECT r, HDC screen, Sheet *all) {
    int wide = r.right - r.left, high = r.bottom - r.top;
    if (!screen || !begin(all, screen, wide, high)) return false;
    if (!live_copy(r, all->pixels, 0, NULL) && !BitBlt(all->dc, 0, 0, wide, high, screen, r.left, r.top, SRCCOPY)) return false;
    Clean c = { .of = w, .room = r, .to = all->dc, .screen = screen };
    if (GetWindowRect(w, &c.of_room)) EnumWindows(take_away, (LPARAM)&c);
    end(&c.own);
    GdiFlush();
    return true;
}

// Makes a picture smaller, by the average of what falls into each pixel. Lines go from the lowest to the top one, as in a file.
static bool shrink(const uint8_t *from, int wide, int high, uint8_t *to, int little_wide, int little_high) {
    size_t line = (size_t)((little_wide * 3 + 3) & ~3);
    struct Part { int at, n; uint32_t first, last; } *across = malloc((size_t)(little_wide + little_high) * sizeof *across), *down = across + little_wide;
    uint32_t *sums = across ? malloc((size_t)little_wide * 3 * sizeof *sums) : NULL;
    if (!sums) { free(across); return false; }
    for (int k = 0; k < 2; k++) { // which pixels fall into one, and how much of the first and of the last, in 64ths
        int big = k ? high : wide, small_one = k ? little_high : little_wide;
        for (int i = 0; i < small_one; i++) {
            int64_t a = (int64_t)i * big * 64 / small_one, b = (int64_t)(i + 1) * big * 64 / small_one;
            struct Part p = { .at = (int)(a >> 6), .n = (int)((b + 63) >> 6) - (int)(a >> 6), .first = 64 - (uint32_t)(a & 63), .last = b & 63 ? (uint32_t)(b & 63) : 64 };
            if (p.n == 1) p.first = p.last = (uint32_t)max(1, b - a);
            (k ? down : across)[i] = p;
        }
    }
    for (int y = 0; y < little_high; y++) {
        uint8_t *out = to + (size_t)(little_high - 1 - y) * line;
        uint32_t tall = 0;
        memset(sums, 0, (size_t)little_wide * 3 * sizeof *sums);
        for (int v = 0; v < down[y].n; v++) {
            uint32_t much = v == 0 ? down[y].first : v == down[y].n - 1 ? down[y].last : 64;
            const uint8_t *row = from + (size_t)(down[y].at + v) * (size_t)wide * 4;
            tall += much;
            for (int x = 0; x < little_wide; x++) {
                const uint8_t *p = row + (size_t)across[x].at * 4;
                uint32_t b = p[0] * across[x].first, g = p[1] * across[x].first, r = p[2] * across[x].first;
                for (int h = 1; h < across[x].n; h++) {
                    uint32_t part = h == across[x].n - 1 ? across[x].last : 64;
                    b += p[h * 4] * part, g += p[h * 4 + 1] * part, r += p[h * 4 + 2] * part;
                }
                sums[x * 3] += b * much, sums[x * 3 + 1] += g * much, sums[x * 3 + 2] += r * much;
            }
        }
        for (int x = 0; x < little_wide; x++) {
            uint32_t all = tall * (across[x].n == 1 ? across[x].first : across[x].first + across[x].last + 64 * (uint32_t)(across[x].n - 2));
            for (int c = 0; c < 3; c++) out[x * 3 + c] = (uint8_t)((sums[x * 3 + c] + all / 2) / all);
        }
    }
    free(sums);
    free(across);
    return true;
}

bool picture_shot(HWND w, Shot *s) {
    *s = (Shot){ 0 };
    if (!GetWindowRect(w, &s->room) || s->room.right - s->room.left < 8 || s->room.bottom - s->room.top < 8) return false;
    HDC screen = GetDC(NULL);
    Sheet *all = calloc(1, sizeof *all);
    bool ok = all && copy(w, s->room, screen, all);
    if (screen) ReleaseDC(NULL, screen);
    s->sheet = all;
    if (!ok) { picture_drop(s); return false; }
    s->pixels = all->pixels;
    s->wide = s->room.right - s->room.left;
    s->high = s->room.bottom - s->room.top;
    return true;
}

void picture_drop(Shot *s) {
    if (s->sheet) end(s->sheet);
    free(s->sheet);
    *s = (Shot){ 0 };
}

uint32_t picture_take(HWND w, bool may_keep, bool whole) {
    RECT r;
    MONITORINFO screen_of = { .cbSize = sizeof screen_of };
    if (whole) {
        if (!GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), &screen_of)) return CTL_FAILED;
        r = screen_of.rcMonitor;
    } else if (!GetWindowRect(w, &r)) return CTL_FAILED;
    int wide = r.right - r.left, high = r.bottom - r.top;
    if (wide < 8 || high < 8) return CTL_FAILED;
    double by = min(1.0, sqrt((double)(whole ? LARGEST_WHOLE : LARGEST) / ((double)wide * high)));
    int little_wide = max(8, (int)(wide * by)), little_high = max(8, (int)(high * by));
    size_t bytes = (size_t)((little_wide * 3 + 3) & ~3) * (size_t)little_high;
    HDC screen = GetDC(NULL);
    Sheet all = { 0 };
    uint8_t *file = NULL;
    bool same = false;
    if (copy(w, r, screen, &all)) file = malloc(HEAD + bytes);
    if (file && !shrink(all.pixels, wide, high, file + HEAD, little_wide, little_high)) { free(file); file = NULL; }
    if (file) {
        BITMAPFILEHEADER f = { .bfType = 0x4d42, .bfSize = (DWORD)(HEAD + bytes), .bfOffBits = HEAD };
        BITMAPINFOHEADER i = { .biSize = sizeof i, .biWidth = little_wide, .biHeight = little_high, .biPlanes = 1, .biBitCount = 24, .biSizeImage = (DWORD)bytes };
        memcpy(file, &f, sizeof f);
        memcpy(file + sizeof f, &i, sizeof i);
        lock();
        same = may_keep && g_file && g_window == w && g_whole == whole && g_size == HEAD + bytes && !memcmp(g_file, file, HEAD) && alike(g_file + HEAD, file + HEAD, bytes);
        free(same ? file : g_file);
        if (!same) g_file = file;
        g_size = HEAD + bytes;
        g_window = w;
        g_whole = whole;
        g_room = r;
        LeaveCriticalSection(&g_lock);
    }
    end(&all);
    if (screen) ReleaseDC(NULL, screen);
    return same ? CTL_SAME : file ? CTL_OK : CTL_FAILED;
}

HWND picture_of(bool *whole) { *whole = g_whole; return g_window; }

// The window may have moved since.
POINT picture_spot(int32_t spot) {
    RECT r = g_room, now;
    if (!g_whole && GetWindowRect(g_window, &now) && now.right - now.left == r.right - r.left && now.bottom - now.top == r.bottom - r.top) r = now;
    return (POINT){ r.left + MulDiv(r.right - r.left, spot >> 10, 1000), r.top + MulDiv(r.bottom - r.top, spot & 1023, 1000) };
}

uint8_t *ctl_picture(size_t *size) {
    lock();
    uint8_t *copy = g_file ? malloc(g_size) : NULL;
    if (copy) memcpy(copy, g_file, g_size);
    *size = copy ? g_size : 0;
    LeaveCriticalSection(&g_lock);
    return copy;
}

uint32_t ctl_picture_size(void) {
    BITMAPINFOHEADER i = { 0 };
    lock();
    if (g_file) memcpy(&i, g_file + sizeof(BITMAPFILEHEADER), sizeof i);
    LeaveCriticalSection(&g_lock);
    return (uint32_t)i.biWidth << 16 | (uint32_t)i.biHeight;
}
