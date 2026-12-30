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

// With 32 bits the first line is the top one. With 24 it is the lowest, as in a file.
static bool begin(Sheet *s, HDC like, int w, int h, WORD bits) {
    BITMAPINFO i = { .bmiHeader = { .biSize = sizeof i.bmiHeader, .biWidth = w, .biHeight = bits == 32 ? -h : h, .biPlanes = 1, .biBitCount = bits } };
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
        c->got = begin(&c->own, c->screen, c->of_room.right - c->of_room.left, c->of_room.bottom - c->of_room.top, 32) && PrintWindow(c->of, c->own.dc, PW_RENDERFULLCONTENT);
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
    if (!screen || !begin(all, screen, wide, high, 32) || !BitBlt(all->dc, 0, 0, wide, high, screen, r.left, r.top, SRCCOPY)) return false;
    Clean c = { .of = w, .room = r, .to = all->dc, .screen = screen };
    if (GetWindowRect(w, &c.of_room)) EnumWindows(take_away, (LPARAM)&c);
    end(&c.own);
    GdiFlush();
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
    Sheet all = { 0 }, little = { 0 };
    uint8_t *file = NULL;
    bool same = false;
    if (copy(w, r, screen, &all) && begin(&little, screen, little_wide, little_high, 24)) {
        SetStretchBltMode(little.dc, HALFTONE);
        SetBrushOrgEx(little.dc, 0, 0, NULL);
        if (StretchBlt(little.dc, 0, 0, little_wide, little_high, all.dc, 0, 0, wide, high, SRCCOPY)) file = malloc(HEAD + bytes);
    }
    if (file) {
        BITMAPFILEHEADER f = { .bfType = 0x4d42, .bfSize = (DWORD)(HEAD + bytes), .bfOffBits = HEAD };
        BITMAPINFOHEADER i = { .biSize = sizeof i, .biWidth = little_wide, .biHeight = little_high, .biPlanes = 1, .biBitCount = 24, .biSizeImage = (DWORD)bytes };
        GdiFlush();
        memcpy(file, &f, sizeof f);
        memcpy(file + sizeof f, &i, sizeof i);
        memcpy(file + HEAD, little.pixels, bytes);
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
    end(&little);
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
