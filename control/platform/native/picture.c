// Windows: pictures of a window for the language model to look at, when what somebody means has no name. A picture stays in
// memory and only goes to the model that the person chose: the one on this computer, or one in their ChatGPT account (small.c).
// The next one takes its place.
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include "play.h"
#include <dwmapi.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif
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

// What this program draws over the whole screen while it works, such as its pointer. Clicks go through it.
static bool is_layer(HWND w) {
    enum { THROUGH = WS_EX_LAYERED | WS_EX_TRANSPARENT };
    return (GetWindowLongPtrW(w, GWL_EXSTYLE) & THROUGH) == THROUGH;
}

typedef struct { DWORD how; bool some; } Hiding;

static BOOL CALLBACK hide_layer(HWND w, LPARAM arg) {
    Hiding *h = (Hiding *)arg;
    DWORD pid = 0, now = 0;
    GetWindowThreadProcessId(w, &pid);
    // What was left out comes back in any case: the bar may be hidden just then, or let clicks through only at times.
    bool meant = h->how == WDA_NONE || (IsWindowVisible(w) && is_layer(w));
    if (pid == GetCurrentProcessId() && meant && GetWindowDisplayAffinity(w, &now) && now != h->how && SetWindowDisplayAffinity(w, h->how)) h->some = true;
    return TRUE;
}

// Windows leaves the layer out of every picture of the screen once it is told to, which shows with the next one it draws. That is
// only worth it in a game: everywhere else people want to see it in their own recordings.
static LONG g_words_over, g_in_game, g_away;
void ctl_words_over(uint32_t some) { InterlockedExchange(&g_words_over, some != 0); }

void picture_hide_ours(bool hide) {
    InterlockedExchange(&g_in_game, hide);
    if (!hide && InterlockedCompareExchange(&g_away, 0, 0)) return; // whoever takes a picture right now brings it back
    Hiding h = { .how = hide ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE };
    EnumWindows(hide_layer, (LPARAM)&h);
    if (h.some && hide) { DwmFlush(); DwmFlush(); }
}

typedef struct { HWND of; RECT room, of_room; HDC to, screen; Sheet own; bool tried, got; } Clean;

// This program's bar, pointer and window can lie over the other one. There the picture shows what is under them.
static BOOL CALLBACK take_away(HWND w, LPARAM arg) {
    Clean *c = (Clean *)arg;
    DWORD pid = 0;
    RECT r, part;
    if (w == c->of) return FALSE; // from front to back: what comes now is behind it
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || is_layer(w) || !IsWindowVisible(w) || !GetWindowRect(w, &r) || !IntersectRect(&r, &r, &c->room) || !IntersectRect(&part, &r, &c->of_room)) return TRUE;
    if (!c->tried) {
        c->tried = true;
        c->got = begin(&c->own, c->screen, c->of_room.right - c->of_room.left, c->of_room.bottom - c->of_room.top) && PrintWindow(c->of, c->own.dc, PW_RENDERFULLCONTENT);
    }
    if (!c->got) return FALSE;
    BitBlt(c->to, part.left - c->room.left, part.top - c->room.top, part.right - part.left, part.bottom - part.top, c->own.dc, part.left - c->of_room.left, part.top - c->of_room.top, SRCCOPY);
    return TRUE;
}

// Words of ours on the screen mustn't be in a picture for a model, or in the way when room for more of them is looked for. The layer
// is only left out for that one picture. True when it has to be brought back.
static bool layer_away(void) {
    if (!InterlockedCompareExchange(&g_words_over, 0, 0)) return false;
    InterlockedIncrement(&g_away);
    Hiding h = { .how = WDA_EXCLUDEFROMCAPTURE };
    EnumWindows(hide_layer, (LPARAM)&h);
    DwmFlush();
    DwmFlush();
    return true;
}

static void layer_back(bool was) {
    if (!was || InterlockedDecrement(&g_away) || InterlockedCompareExchange(&g_in_game, 0, 0)) return;
    Hiding h = { .how = WDA_NONE };
    EnumWindows(hide_layer, (LPARAM)&h);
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
    // The newest picture that Windows keeps may still have the layer in it.
    bool away = layer_away(), got = (!away && live_copy(r, all->pixels, 0, NULL)) || BitBlt(all->dc, 0, 0, wide, high, screen, r.left, r.top, SRCCOPY);
    layer_back(away);
    if (!got) return false;
    Clean c = { .of = w, .room = r, .to = all->dc, .screen = screen };
    if (GetWindowRect(w, &c.of_room)) EnumWindows(take_away, (LPARAM)&c);
    end(&c.own);
    GdiFlush();
    return true;
}

// Which pixels of a line fall into one of a shorter line, and how much of the first and the last of them, in 64ths.
typedef struct { int at, n; uint32_t first, last, all; } Part;

static void parts(Part *out, int many, int of) {
    for (int i = 0; i < many; i++) {
        int64_t a = (int64_t)i * of * 64 / many, b = (int64_t)(i + 1) * of * 64 / many;
        Part p = { .at = (int)(a >> 6), .n = (int)((b + 63) >> 6) - (int)(a >> 6), .first = 64 - (uint32_t)(a & 63), .last = b & 63 ? (uint32_t)(b & 63) : 64, .all = (uint32_t)(b - a) };
        if (p.n == 1) p.first = p.last = p.all;
        out[i] = p;
    }
}

// Makes a picture smaller, by the average of what falls into each pixel. The first line that comes out is the lowest, as in a file.
static bool shrink(const uint8_t *restrict from, int wide, int high, uint8_t *restrict to, int little_wide, int little_high) {
    size_t line = (size_t)((little_wide * 3 + 3) & ~3), bytes = (size_t)wide * 4;
    Part *across = malloc((size_t)(little_wide + little_high) * sizeof *across), *down = across + little_wide;
    uint32_t *restrict sums = across ? malloc(bytes * sizeof *sums) : NULL;
    if (!sums) { free(across); return false; }
    parts(across, little_wide, wide);
    parts(down, little_high, high);
    for (int y = 0; y < little_high; y++) {
        uint8_t *out = to + (size_t)(little_high - 1 - y) * line;
        for (int v = 0; v < down[y].n; v++) { // whole lines first, because the processor adds many numbers at once
            uint32_t much = v == 0 ? down[y].first : v == down[y].n - 1 ? down[y].last : 64;
            const uint8_t *restrict row = from + (size_t)(down[y].at + v) * bytes;
            if (v == 0) for (size_t i = 0; i < bytes; i++) sums[i] = row[i] * much;
            else for (size_t i = 0; i < bytes; i++) sums[i] += row[i] * much;
        }
        for (int x = 0; x < little_wide; x++, out += 3) {
            const uint32_t *p = sums + (size_t)across[x].at * 4;
            uint32_t b = p[0] * across[x].first, g = p[1] * across[x].first, r = p[2] * across[x].first;
            for (int h = 1; h < across[x].n; h++) {
                uint32_t part = h == across[x].n - 1 ? across[x].last : 64;
                b += p[h * 4] * part, g += p[h * 4 + 1] * part, r += p[h * 4 + 2] * part;
            }
            float by = 1.0f / ((float)down[y].all * (float)across[x].all);
            out[0] = (uint8_t)((float)b * by + 0.5f), out[1] = (uint8_t)((float)g * by + 0.5f), out[2] = (uint8_t)((float)r * by + 0.5f);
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
HWND picture_window(RECT *room) {
    RECT r = g_room, now;
    if (!g_whole && GetWindowRect(g_window, &now) && now.right - now.left == r.right - r.left && now.bottom - now.top == r.bottom - r.top) r = now;
    *room = r;
    return g_window;
}

POINT picture_spot(int32_t spot) {
    RECT r;
    picture_window(&r);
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

uint32_t ctl_picture_place(int32_t place[4]) {
    lock();
    RECT r = g_room;
    bool there = g_whole;
    LeaveCriticalSection(&g_lock);
    if (!there) return 0;
    place[0] = r.left, place[1] = r.top, place[2] = r.right - r.left, place[3] = r.bottom - r.top;
    return 1;
}

uint32_t ctl_picture_room(int32_t place[4]) {
    lock();
    bool there = g_file;
    if (there) { place[0] = g_room.left; place[1] = g_room.top; place[2] = g_room.right - g_room.left; place[3] = g_room.bottom - g_room.top; }
    LeaveCriticalSection(&g_lock);
    return there;
}

uint32_t ctl_picture_size(void) {
    BITMAPINFOHEADER i = { 0 };
    lock();
    if (g_file) memcpy(&i, g_file + sizeof(BITMAPFILEHEADER), sizeof i);
    LeaveCriticalSection(&g_lock);
    return (uint32_t)i.biWidth << 16 | (uint32_t)i.biHeight;
}

// ---- Room for a few words ----

static struct { POINT at; RECT place; uint8_t cells[CTL_ROOM_COLS * CTL_ROOM_ROWS]; uint32_t state, asked; } g_empty; // under the lock

static void CALLBACK look_for_room(PTP_CALLBACK_INSTANCE i, void *p) {
    (void)i, (void)p;
    uint8_t cells[CTL_ROOM_COLS * CTL_ROOM_ROWS];
    MONITORINFO m = { .cbSize = sizeof m };
    Sheet all = { 0 };
    lock();
    uint32_t asked = g_empty.asked;
    POINT at = g_empty.at;
    LeaveCriticalSection(&g_lock);
    HDC screen = GetDC(NULL);
    bool ok = screen && GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &m);
    RECT r = m.rcMonitor;
    int wide = r.right - r.left, high = r.bottom - r.top;
    bool away = ok && layer_away();
    ok = ok && wide >= CTL_ROOM_COLS && high >= CTL_ROOM_ROWS && begin(&all, screen, wide, high) && BitBlt(all.dc, 0, 0, wide, high, screen, r.left, r.top, SRCCOPY);
    GdiFlush();
    layer_back(away);
    if (ok) shapes_drawn(all.pixels, (size_t)wide * (size_t)high * 4, wide, high, CTL_ROOM_COLS, CTL_ROOM_ROWS, cells, sizeof cells);
    end(&all);
    if (screen) ReleaseDC(NULL, screen);
    lock();
    if (asked == g_empty.asked) {
        if (ok) { memcpy(g_empty.cells, cells, sizeof cells); g_empty.place = r; }
        g_empty.state = ok ? 1 : 2;
    }
    LeaveCriticalSection(&g_lock);
    ctl_wake();
}

void ctl_room_ask(uint32_t at, int32_t x, int32_t y) {
    POINT p = { x, y };
    if (!at) GetCursorPos(&p);
    lock();
    g_empty.at = p;
    g_empty.state = 0;
    g_empty.asked++;
    LeaveCriticalSection(&g_lock);
    if (TrySubmitThreadpoolCallback(look_for_room, NULL, NULL)) return;
    lock();
    g_empty.state = 2;
    LeaveCriticalSection(&g_lock);
}

uint32_t ctl_room(int32_t place[4], uint8_t *cells, size_t cap) {
    lock();
    uint32_t state = cap < sizeof g_empty.cells ? 2 : g_empty.state;
    if (state == 1) {
        RECT r = g_empty.place;
        place[0] = r.left, place[1] = r.top, place[2] = r.right - r.left, place[3] = r.bottom - r.top;
        memcpy(cells, g_empty.cells, sizeof g_empty.cells);
    }
    LeaveCriticalSection(&g_lock);
    return state;
}
