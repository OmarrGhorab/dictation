// Windows: pictures of a window for the language model to look at, when what somebody means has no name. A picture stays in
// memory and only goes to the model's server on this computer. The next one takes its place.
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

enum { LARGEST = 1280 * 720 /* what the model needs to find things, in pixels */, HEAD = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) };

static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION g_lock;
static uint8_t *g_file; // guarded by g_lock
static size_t g_size;
static HWND g_window;
static RECT g_room;

static BOOL CALLBACK make_lock(PINIT_ONCE once, PVOID p, PVOID *q) { (void)once, (void)p, (void)q; InitializeCriticalSection(&g_lock); return TRUE; }
static void lock(void) { InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL); EnterCriticalSection(&g_lock); }

typedef struct { HDC dc; HBITMAP map; HGDIOBJ was; void *pixels; } Sheet;

static bool begin(Sheet *s, HDC like, int w, int h) {
    BITMAPINFO i = { .bmiHeader = { .biSize = sizeof i.bmiHeader, .biWidth = w, .biHeight = h, .biPlanes = 1, .biBitCount = 24 } };
    *s = (Sheet){ .dc = CreateCompatibleDC(like) };
    if (s->dc) s->map = CreateDIBSection(s->dc, &i, DIB_RGB_COLORS, &s->pixels, NULL, 0);
    if (s->map) s->was = SelectObject(s->dc, s->map);
    return s->map != NULL;
}

static void end(Sheet *s) {
    if (s->map) { SelectObject(s->dc, s->was); DeleteObject(s->map); }
    if (s->dc) DeleteDC(s->dc);
}

typedef struct { HWND of; RECT room; HDC to, screen; Sheet own; bool tried, got; } Clean;

// This program's bar, pointer and window can lie over the other one. There the picture shows what is under them.
static BOOL CALLBACK take_away(HWND w, LPARAM arg) {
    Clean *c = (Clean *)arg;
    DWORD pid = 0;
    RECT r, part;
    if (w == c->of) return FALSE; // from front to back: what comes now is behind it
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || !GetWindowRect(w, &r) || !IntersectRect(&part, &r, &c->room)) return TRUE;
    if (!c->tried) {
        c->tried = true;
        c->got = begin(&c->own, c->screen, c->room.right - c->room.left, c->room.bottom - c->room.top) && PrintWindow(c->of, c->own.dc, PW_RENDERFULLCONTENT);
    }
    if (!c->got) return FALSE;
    int x = part.left - c->room.left, y = part.top - c->room.top;
    BitBlt(c->to, x, y, part.right - part.left, part.bottom - part.top, c->own.dc, x, y, SRCCOPY);
    return TRUE;
}

bool picture_take(HWND w) {
    RECT r;
    if (!GetWindowRect(w, &r)) return false;
    int wide = r.right - r.left, high = r.bottom - r.top;
    if (wide < 8 || high < 8) return false;
    double by = min(1.0, sqrt((double)LARGEST / ((double)wide * high)));
    int little_wide = max(8, (int)(wide * by)), little_high = max(8, (int)(high * by));
    size_t bytes = (size_t)((little_wide * 3 + 3) & ~3) * (size_t)little_high;
    HDC screen = GetDC(NULL);
    Sheet all = { 0 }, little = { 0 };
    uint8_t *file = NULL;
    if (screen && begin(&all, screen, wide, high) && begin(&little, screen, little_wide, little_high) && BitBlt(all.dc, 0, 0, wide, high, screen, r.left, r.top, SRCCOPY)) {
        Clean c = { .of = w, .room = r, .to = all.dc, .screen = screen };
        EnumWindows(take_away, (LPARAM)&c);
        end(&c.own);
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
        free(g_file);
        g_file = file;
        g_size = HEAD + bytes;
        g_window = w;
        g_room = r;
        LeaveCriticalSection(&g_lock);
    }
    end(&little);
    end(&all);
    if (screen) ReleaseDC(NULL, screen);
    return file != NULL;
}

HWND picture_of(void) { return g_window; }

// The window may have moved since.
POINT picture_spot(int32_t spot) {
    RECT r = g_room, now;
    if (GetWindowRect(g_window, &now) && now.right - now.left == r.right - r.left && now.bottom - now.top == r.bottom - r.top) r = now;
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
