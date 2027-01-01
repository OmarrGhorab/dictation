// Windows: plays in the window that was in the last picture. What to do is in control/play/game.blood. This is its eyes and hands, on a thread of
// its own, so that it answers what it sees while a model still thinks about the picture before.
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <dwmapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"
#include "play.h"

enum { FRAME_MS = 8, IDLE_MS = 20000, STILL_MS = 60, SETTLES_MS = 1000, RULES_MS = 1200, SAME_MS = 100, HEAD = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) };

static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION g_lock; // guards all of the following
static HANDLE g_thread, g_wake;
static uint64_t g_game;       // from game_new
static HWND g_window;
static bool g_plays, g_lost;    // `g_lost`: another window came to the front
static ULONGLONG g_told_at, g_showed_at;
static volatile LONG g_hid;     // what this program draws is kept out of pictures now
static RECT g_room;
static BOOL CALLBACK make_lock(PINIT_ONCE once, PVOID p, PVOID *q) { (void)once, (void)p, (void)q; InitializeCriticalSection(&g_lock); g_wake = CreateEventW(NULL, FALSE, FALSE, NULL); g_game = game_new(); return TRUE; }
static void lock(void) { InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL); EnterCriticalSection(&g_lock); }

// Games look at where a key is on the keyboard and not only at what it is called.
static void send_key(const uint8_t *name, bool down) {
    wchar_t wide[12];
    size_t n = 0;
    for (; name[n] && n + 1 < sizeof wide / sizeof *wide; n++) wide[n] = name[n];
    wide[n] = 0;
    WORD vk = desk_key(wide);
    UINT scan = vk ? MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) : 0;
    // Without this the arrows would be those of the number pad.
    bool more = (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT;
    if (!scan) return;
    INPUT in = { .type = INPUT_KEYBOARD, .ki = { .wScan = (WORD)(scan & 255), .dwExtraInfo = DESK_OURS, .dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP) | (more ? KEYEVENTF_EXTENDEDKEY : 0) } };
    SendInput(1, &in, sizeof in);
}

static void send_button(int32_t which, bool down) {
    POINT at;
    hands_button(which, down);
    if (!down || GetTickCount64() - g_showed_at < 200 || !GetCursorPos(&at)) return;
    g_showed_at = GetTickCount64();
    desk_spot(at.x, at.y, CTL_SPOT_PRESS);
}

static void send_move(int32_t x, int32_t y) { hands_move((POINT){ g_room.left + x, g_room.top + y }); }
static void send_turn(int32_t dx, int32_t dy) { hands_turn(dx, dy); }
static void send_wheel(int32_t notches) { hands_wheel(notches); }
static const Hands *hands(void) {
    static Hands all;
    all = (Hands){ (uintptr_t)send_key, (uintptr_t)send_button, (uintptr_t)send_move, (uintptr_t)send_turn, (uintptr_t)send_wheel };
    return &all;
}

// Whether the game's window, or another one of the same program, is in front.
static bool in_front(void) {
    DWORD theirs = 0, front = 0;
    HWND w = GetForegroundWindow();
    if (w == g_window) return true;
    GetWindowThreadProcessId(g_window, &theirs);
    GetWindowThreadProcessId(w, &front);
    return theirs && theirs == front;
}

static bool copy_slowly(RECT r, uint8_t *to) {
    int wide = r.right - r.left, high = r.bottom - r.top;
    BITMAPINFO about = { .bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biWidth = wide, .biHeight = -high, .biPlanes = 1, .biBitCount = 32 } };
    void *pixels = NULL;
    HDC screen = GetDC(NULL), here = CreateCompatibleDC(screen);
    HBITMAP sheet = CreateDIBSection(screen, &about, DIB_RGB_COLORS, &pixels, NULL, 0);
    HGDIOBJ before = sheet ? SelectObject(here, sheet) : NULL;
    bool ok = sheet && BitBlt(here, 0, 0, wide, high, screen, r.left, r.top, SRCCOPY);
    if (ok) { GdiFlush(); memcpy(to, pixels, (size_t)wide * (size_t)high * 4); }
    if (before) SelectObject(here, before);
    if (sheet) DeleteObject(sheet);
    if (here) DeleteDC(here);
    if (screen) ReleaseDC(NULL, screen);
    return ok;
}

static DWORD WINAPI plays(void *arg) {
    (void)arg;
    uint8_t *pixels = NULL;
    size_t room_for = 0;
    uint32_t count = 0, seen = 0;
    ULONGLONG fed = 0;
    HANDLE clock = CreateWaitableTimerExW(NULL, NULL, 2 /* one that is exact */, TIMER_ALL_ACCESS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    for (;;) {
        lock();
        if (g_plays && GetTickCount64() - g_told_at > IDLE_MS) { game_drop(g_game, hands()); g_plays = false; } // whoever wrote the rules is gone
        int32_t moves = 0, rules = 0;
        game_has(g_game, &moves, &rules);
        bool on = g_plays, all_done = !rules && !game_moves(g_game, (uint32_t)GetTickCount64());
        Box part = { 0 };
        bool looks = on && game_watches(g_game, &part);
        RECT r = { g_room.left + part.x, g_room.top + part.y, g_room.left + part.x + part.w, g_room.top + part.y + part.h };
        LeaveCriticalSection(&g_lock);
        if (!on || all_done) { WaitForSingleObject(g_wake, on ? 1000 : INFINITE); continue; }
        bool fresh = false;
        if (looks) {
            size_t size = (size_t)part.w * (size_t)part.h * 4;
            if (size > room_for) { free(pixels); pixels = malloc(size); room_for = pixels ? size : 0; }
            bool live = pixels && live_copy(r, pixels, FRAME_MS, &count), slow = pixels && !live && copy_slowly(r, pixels);
            // The same picture says nothing new. Now and then it is looked at all the same, for what has to be done again.
            if (slow || (live && (count != seen || GetTickCount64() - fed > SAME_MS))) { fresh = true; seen = count; fed = GetTickCount64(); }
            if (!live) looks = false;
        }
        if (!looks) {
            LARGE_INTEGER due = { .QuadPart = -40000 };
            if (clock && SetWaitableTimer(clock, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(clock, 20); else Sleep(4);
        }
        lock();
        if (g_plays) {
            g_lost = !in_front();
            if (g_lost || person_ago() < 900) game_let_go(g_game, hands()); // it goes on when they let go of the mouse
            else game_step(g_game, fresh ? pixels : NULL, fresh ? (size_t)part.w * (size_t)part.h * 4 : 0, &part, (uint32_t)GetTickCount64(), hands());
        }
        LeaveCriticalSection(&g_lock);
    }
    return 0;
}

static uint8_t *look(RECT r) {
    uint8_t *to = malloc((size_t)(r.right - r.left) * (size_t)(r.bottom - r.top) * 4);
    if (to && !live_copy(r, to, 0, NULL) && !copy_slowly(r, to)) { free(to); return NULL; }
    return to;
}

// How many in ten thousand of the pixels are others.
static size_t other(const uint8_t *a, const uint8_t *b, RECT r) {
    size_t size = (size_t)(r.right - r.left) * (size_t)(r.bottom - r.top) * 4, others = 0, all = 0;
    for (size_t i = 0; i + 2 < size; i += 28, all++) others += abs(a[i] - b[i]) + abs(a[i + 1] - b[i + 1]) + abs(a[i + 2] - b[i + 2]) > 40;
    return all ? others * 10000 / all : 0;
}

// Waits until what was done shows and nothing moves any more, for at most `ms`.
static bool stands_still(RECT r, DWORD ms) {
    ULONGLONG end = GetTickCount64() + ms;
    uint8_t *before = NULL;
    int same = 0;
    bool ok = desk_rest(STILL_MS);
    while (ok && same < 3 && GetTickCount64() < end) {
        uint8_t *now = look(r);
        if (!now) { ok = desk_rest(300); break; }
        same = before && other(now, before, r) < 10 ? same + 1 : 0;
        free(before);
        before = now;
        ok = desk_rest(STILL_MS);
    }
    free(before);
    return ok;
}

// While it thinks or its hand is on the way, time stands still for the game: nothing is late because of that.
static uint32_t g_slept;
static bool g_calm;
static uint32_t milliseconds(void) { return (uint32_t)GetTickCount64() - g_slept; }

// Waits before a move. False when it was stopped, or when the person took the mouse or changed windows, which the loop sees next.
static bool thinks_for(uint32_t ms) {
    ULONGLONG from = GetTickCount64();
    bool ok = true;
    while (ok && GetTickCount64() - from < ms) ok = desk_rest(10) && person_ago() >= 900 && in_front();
    g_slept += (uint32_t)(GetTickCount64() - from);
    return ok;
}

// To a place in the window: at once, or on a slightly bent way that begins and ends slowly.
static bool glide(int x, int y) {
    POINT from;
    if (!g_calm || !GetCursorPos(&from)) { send_move(x, y); return true; }
    float dx = (float)(g_room.left + x - from.x), dy = (float)(g_room.top + y - from.y), far_off = sqrtf(dx * dx + dy * dy);
    if (far_off < 3) { send_move(x, y); return true; }
    ULONGLONG begun = GetTickCount64();
    float ms = fminf(620, 170 + far_off * 0.55f), bend = (from.x + from.y) % 2 ? 0.06f : -0.06f;
    bool ok = true;
    for (float at = 0; ok && at < 1;) {
        at = fminf(1, (float)(GetTickCount64() - begun) / ms);
        float s = at * at * at * (10 + at * (6 * at - 15)), side = bend * 4 * s * (1 - s);
        send_move((int)lroundf((float)(from.x - g_room.left) + dx * s - dy * side), (int)lroundf((float)(from.y - g_room.top) + dy * s + dx * side));
        ok = desk_rest(6) && person_ago() >= 900;
    }
    g_slept += (uint32_t)(GetTickCount64() - begun);
    return ok;
}

static bool click_there(int x, int y) {
    if (!glide(x, y)) return false;
    if (!desk_rest(12)) return false;
    send_button(0, true);
    bool ok = desk_rest(12);
    send_button(0, false);
    return ok && desk_rest(12);
}

static bool key_there(int key) {
    static const char *const NAMES[4] = { "left", "right", "up", "down" };
    send_key((const uint8_t *)NAMES[key - 1], true);
    bool ok = desk_rest(15);
    send_key((const uint8_t *)NAMES[key - 1], false);
    return ok;
}

static bool drag_there(const TableMove *m) {
    enum { STEPS = 8 };
    if (!glide(m->x, m->y)) return false;
    if (!desk_rest(15)) return false;
    send_button(0, true);
    bool ok = desk_rest(30);
    if (g_calm) ok = ok && glide(m->to_x, m->to_y) && desk_rest(20); else for (int i = 1; ok && i <= STEPS; i++) { send_move(m->x + (m->to_x - m->x) * i / STEPS, m->y + (m->to_y - m->y) * i / STEPS); ok = desk_rest(10); }
    send_button(0, false);
    return ok;
}

// Whether nearly all of the window below its top has one colour, as before a page has come.
static bool is_blank(const uint8_t *pixels, int wide, int high) {
    int same = 0, all = 0;
    const uint8_t *first = pixels + ((size_t)(high / 2) * (size_t)wide + (size_t)(wide / 2)) * 4;
    for (int y = high / 4; y < high * 9 / 10; y += 16) for (int x = 16; x < wide - 16; x += 16, all++) {
        const uint8_t *p = pixels + ((size_t)y * (size_t)wide + (size_t)x) * 4;
        same += abs(p[0] - first[0]) + abs(p[1] - first[1]) + abs(p[2] - first[2]) < 24;
    }
    return same * 100 > all * 97;
}

// Plays a board game to its end, on the thread of the jobs: nothing else has to be done meanwhile, and stopping ends it.
static uint32_t play_table(const char *what, char *told, size_t cap) {
    size_t size = (size_t)(g_room.right - g_room.left) * (size_t)(g_room.bottom - g_room.top) * 4;
    uint8_t *pixels = malloc(size);
    uint32_t ok = pixels ? CTL_OK : CTL_FAILED;
    g_slept = 0;
    uint64_t table = table_begin((const uint8_t *)what, strlen(what), milliseconds());
    if (!table) ok = CTL_FAILED;
    TableState t = { 0 };
    if (table) t = table_state(table);
    g_calm = t.calm;
    uint32_t came = 0; // when there was something on the page
    int lower = 0, edge = 0;
    // Around a window is a frame that can't be seen, and through which what lies below it shows. A board that reaches into it is cut off.
    RECT seen;
    if (SUCCEEDED(DwmGetWindowAttribute(g_window, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof seen)) && seen.bottom < g_room.bottom && g_room.bottom - seen.bottom < 40) edge = g_room.bottom - seen.bottom + 1;
    for (; ok == CTL_OK && !t.over; t = table_state(table)) {
        if (!desk_rest(10)) { ok = CTL_STOPPED; break; }
        RECT now;
        if (picture_window(&now) != g_window || now.right - now.left != g_room.right - g_room.left || now.bottom - now.top != g_room.bottom - g_room.top) { ok = CTL_GONE; break; }
        g_room = now;
        if (!in_front()) { ok = CTL_GONE; break; }
        if (person_ago() < 900) { table_rests(table, milliseconds()); continue; } // it goes on when they let go of the mouse
        // On a small screen the page may begin above the board and end below it. It has had time to appear by now.
        // The pieces may come later than the board, so when there is none farther down either, it goes back up and begins again.
        if (!t.found && !t.bare && came && milliseconds() - came > 1300u * (uint32_t)(lower + 1) && desk_browser(g_window)) {
            send_move((g_room.right - g_room.left) / 2, (g_room.bottom - g_room.top) * 2 / 3);
            send_wheel(lower < 2 ? -2 : 4);
            if (!desk_rest(350)) { ok = CTL_STOPPED; break; }
            if (++lower > 2) { lower = 0; came = milliseconds(); }
        }
        TableMove m = { 0 };
        if (!live_copy(g_room, pixels, 10, NULL) && !copy_slowly(g_room, pixels)) { ok = CTL_FAILED; break; }
        if (!came && !is_blank(pixels, g_room.right - g_room.left, g_room.bottom - g_room.top)) came = milliseconds();
        if (!table_step(table, pixels, size, g_room.right - g_room.left, g_room.bottom - g_room.top - edge, (uintptr_t)milliseconds, &m)) continue;
        if (m.pause && !thinks_for(m.pause)) { table_waits(table); continue; }
        bool done = m.key ? key_there(m.key) : m.away ? click_there(m.x, m.y) && glide(m.to_x, m.to_y) : m.drag ? drag_there(&m) : click_there(m.x, m.y) && (m.x == m.to_x && m.y == m.to_y ? true : click_there(m.to_x, m.to_y));
        // A hand on the mouse is no wish to stop.
        if (!done && (person_ago() >= 900 || !desk_rest(1))) ok = CTL_STOPPED;
    }
    free(pixels);
    told[0] = 0;
    if (table) table_end(table, (uint8_t *)told, cap);
    return ok;
}

uint32_t play_go(const wchar_t *what, int32_t ms, wchar_t *report, int cap) {
    char text[4096], told[160];
    size_t size = 0;
    RECT r;
    HWND w = picture_window(&r);
    if (!w || !IsWindow(w)) return CTL_NO_WINDOW;
    if (desk_protected(w)) return CTL_PROTECTED;
    if (g_window != w || !g_plays) if (!desk_front(w) || !desk_hands_off()) return CTL_FAILED;
    desk_narrow(what, text, sizeof text);
    uint8_t *file = ctl_picture(&size);
    BITMAPINFOHEADER about = { 0 };
    if (file) memcpy(&about, file + sizeof(BITMAPFILEHEADER), sizeof about);
    InterlockedExchange(&g_hid, 1);
    picture_hide_ours(true);
    uint8_t *before = look(r), *after = NULL;
    lock();
    g_window = w;
    g_room = r;
    g_plays = true;
    g_lost = false;
    g_told_at = GetTickCount64();
    game_read(g_game, (const uint8_t *)text, strlen(text), g_room.right - g_room.left, g_room.bottom - g_room.top, file ? file + HEAD : NULL, file ? size - HEAD : 0, about.biWidth, about.biHeight, (uint32_t)g_told_at, hands());
    int32_t had = 0, ruled = 0;
    game_has(g_game, &had, &ruled);
    bool rules = ruled > 0, moves = true, moved = had > 0;
    if (!g_thread) g_thread = CreateThread(NULL, 0, plays, NULL, 0, NULL);
    LeaveCriticalSection(&g_lock);
    free(file);
    const char *table = NULL;
    for (const char *l = text; l && !table; l = strchr(l, '\n')) { l += *l == '\n'; if (table_named((const uint8_t *)l, strlen(l))) table = l; }
    if (table) {
        SetEvent(g_wake); // the moves before it start the game
        while (moves) {
            if (!desk_rest(4)) { free(before); return CTL_STOPPED; }
            lock();
            moves = g_plays && !g_lost && game_moves(g_game, (uint32_t)GetTickCount64());
            LeaveCriticalSection(&g_lock);
        }
        free(before);
        char line[160] = "";
        snprintf(line, sizeof line, "%.*s", (int)strcspn(table, "\n"), table);
        uint32_t went = play_table(line, told, sizeof told);
        play_stop(); // it's over, whatever came of it
        MultiByteToWideChar(CP_UTF8, 0, told, -1, report, cap);
        return went;
    }
    SetEvent(g_wake);
    while (moves) {
        if (!desk_rest(4)) { free(before); return CTL_STOPPED; }
        lock();
        moves = g_plays && !g_lost && game_moves(g_game, (uint32_t)GetTickCount64());
        LeaveCriticalSection(&g_lock);
    }
    bool ok = true;
    if (ms > 0) ok = desk_rest((DWORD)min(ms, 10000)); else ok = rules ? desk_rest(RULES_MS) : stands_still(r, SETTLES_MS);
    // A model doesn't see by itself that its moves did nothing, and makes them again and again.
    if (ok && moved && ms != 1 && before) after = look(r);
    bool nothing = after && other(before, after, r) < 2;
    free(before);
    free(after);
    lock();
    size_t n = nothing ? (size_t)snprintf(told, sizeof told, "%s", "Your moves changed nothing. Make other ones") : 0;
    if (n) n += (size_t)snprintf(told + n, sizeof told - n, ". ");
    game_report(g_game, (uint8_t *)told + n, sizeof told - n);
    bool lost = g_lost;
    LeaveCriticalSection(&g_lock);
    MultiByteToWideChar(CP_UTF8, 0, told, -1, report, cap);
    return !ok ? CTL_STOPPED : lost ? CTL_GONE : CTL_OK;
}

void play_stop(void) {
    lock();
    if (g_plays) game_drop(g_game, hands());
    g_plays = false;
    LeaveCriticalSection(&g_lock);
    if (InterlockedExchange(&g_hid, 0)) picture_hide_ours(false);
}
