// Windows: the mouse, for everything a hand does with it beside a plain click, and keys that are held. Every input carries the
// mark that tells it from the person's own.
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <stdlib.h>
#include <math.h>
#include "control.h"

static bool put(INPUT *in, UINT n) { return SendInput(n, in, sizeof *in) == n; }

bool hands_move(POINT at) {
    int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN), wide = GetSystemMetrics(SM_CXVIRTUALSCREEN), high = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (wide < 2 || high < 2) return false;
    // Windows counts in 65536ths of all screens together. Half a pixel more, or rounding would end up one beside it.
    INPUT in = { .type = INPUT_MOUSE, .mi = { .dx = (LONG)(((LONGLONG)(at.x - left) * 65536 + 32768) / wide), .dy = (LONG)(((LONGLONG)(at.y - top) * 65536 + 32768) / high),
        .dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK, .dwExtraInfo = DESK_OURS } };
    return put(&in, 1);
}

bool hands_turn(int dx, int dy) {
    INPUT in = { .type = INPUT_MOUSE, .mi = { .dx = dx, .dy = dy, .dwFlags = MOUSEEVENTF_MOVE, .dwExtraInfo = DESK_OURS } };
    return put(&in, 1);
}

bool hands_button(int which, bool down) {
    static const DWORD DOWN[] = { MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN }, UP[] = { MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP };
    if (GetSystemMetrics(SM_SWAPBUTTON) && which < 2) which = 1 - which; // for people who use the mouse with the left hand
    INPUT in = { .type = INPUT_MOUSE, .mi = { .dwFlags = down ? DOWN[which] : UP[which], .dwExtraInfo = DESK_OURS } };
    return put(&in, 1);
}

bool hands_wheel(int notches) {
    INPUT in = { .type = INPUT_MOUSE, .mi = { .mouseData = (DWORD)(notches * WHEEL_DELTA), .dwFlags = MOUSEEVENTF_WHEEL, .dwExtraInfo = DESK_OURS } };
    return put(&in, 1);
}

// "Hold the mouse" keeps the button down until they say "let go", anything is stopped, or this program ends.
static volatile LONG g_holds;
void hands_let_go(void) { if (InterlockedExchange(&g_holds, 0)) hands_button(0, false); }

// Move on the worker, never the UI thread. Follow elapsed time so a slow frame never extends the trip.
bool hands_glide(POINT to) {
    POINT from;
    if (!GetCursorPos(&from)) return false;
    HWND front = GetForegroundWindow();
    double dx = to.x - from.x, dy = to.y - from.y, distance = sqrt(dx * dx + dy * dy);
    DWORD ms = distance < 2 ? 0 : 180 + (DWORD)min(270.0, distance * 0.18);
    ULONGLONG started = GetTickCount64();
    for (;;) {
        ULONGLONG elapsed = GetTickCount64() - started;
        if (person_ago() <= elapsed || GetForegroundWindow() != front || !desk_rest(0)) return false;
        if (elapsed >= ms) break;
        double t = (double)elapsed / ms, part = t * t * (3.0 - 2.0 * t);
        POINT at = { from.x + (LONG)lround(dx * part), from.y + (LONG)lround(dy * part) };
        if (!hands_move(at) || !desk_rest(8)) return false;
    }
    POINT actual;
    return hands_move(to) && desk_rest(1) && person_ago() > GetTickCount64() - started && GetForegroundWindow() == front
        && GetCursorPos(&actual) && actual.x == to.x && actual.y == to.y;
}

static bool drag(POINT from, POINT to) {
    if (!hands_glide(from) || !hands_button(0, true)) return false;
    bool ok = desk_rest(40) && hands_glide(to) && desk_rest(45);
    return hands_button(0, false) && ok;
}

uint32_t hands_grip(int32_t how, POINT at, POINT to, int32_t much) {
    bool ok = true;
    if (how == CTL_GRIP_DRAG) return drag(at, to) ? CTL_OK : CTL_FAILED;
    if (!hands_glide(at)) return CTL_STOPPED;
    int which = how == CTL_GRIP_RIGHT ? 1 : how == CTL_GRIP_MIDDLE ? 2 : 0;
    switch (how) {
        case CTL_GRIP_HOVER: return CTL_OK; // what shows there is gone when the mouse leaves
        case CTL_GRIP_WHEEL: ok = hands_wheel(much); break;
        case CTL_GRIP_HOLD:
            ok = hands_button(0, true) && desk_rest((DWORD)max(50, min(much, 10000)));
            ok = hands_button(0, false) && ok;
            break;
        case CTL_GRIP_DOUBLE: ok = hands_button(0, true) && hands_button(0, false) && desk_rest(40); // and once more
        // fall through
        default: ok = ok && hands_button(which, true) && desk_rest(15); ok = hands_button(which, false) && ok;
    }
    return ok ? CTL_OK : CTL_FAILED;
}

uint32_t hands_here(int32_t how, int32_t much) {
    static const int BUTTONS[] = { 0, 0, 1, 2 };
    enum { DOWN_MS = 12, BETWEEN_MS = 45 };
    POINT at;
    if (!GetCursorPos(&at)) return CTL_FAILED;
    // Windows keeps such input from a program that runs as administrator, and says nothing.
    HWND under = GetAncestor(WindowFromPoint(at), GA_ROOT);
    if (how <= CTL_HAND_LET && under && desk_protected(under)) return CTL_PROTECTED;
    switch (how) {
        case CTL_HAND_CLICK: case CTL_HAND_DOUBLE: case CTL_HAND_RIGHT: case CTL_HAND_MIDDLE: {
            int times = max(1, min(much, 20)), clicks = how == CTL_HAND_DOUBLE ? 2 * times : times;
            // Single clicks asked for several times aren't double ones.
            DWORD apart = how == CTL_HAND_CLICK ? GetDoubleClickTime() + 30 : BETWEEN_MS;
            hands_let_go();
            desk_spot(at.x, at.y, CTL_SPOT_PRESS);
            for (int i = 0; i < clicks; i++) {
                DWORD wait = !i ? 0 : how == CTL_HAND_DOUBLE && i % 2 == 0 ? GetDoubleClickTime() + 30 : apart;
                if (wait && !desk_rest(wait)) return CTL_STOPPED;
                bool ok = hands_button(BUTTONS[how], true);
                desk_rest(DOWN_MS);
                if (!hands_button(BUTTONS[how], false) || !ok) return CTL_FAILED; // never leaves it down
            }
            return CTL_OK;
        }
        case CTL_HAND_HOLD:
            desk_spot(at.x, at.y, CTL_SPOT_PRESS);
            if (InterlockedExchange(&g_holds, 1)) return CTL_OK;
            if (hands_button(0, true)) return CTL_OK;
            InterlockedExchange(&g_holds, 0);
            return CTL_FAILED;
        case CTL_HAND_LET: hands_let_go(); return CTL_OK;
        case CTL_HAND_CENTER: {
            RECT r = { 0 };
            HWND w = GetForegroundWindow();
            if (!w || !GetWindowRect(w, &r) || r.right <= r.left) SetRect(&r, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
            return hands_glide((POINT){ (r.left + r.right) / 2, (r.top + r.bottom) / 2 }) ? CTL_OK : CTL_FAILED;
        }
        case CTL_HAND_UP: case CTL_HAND_DOWN: case CTL_HAND_LEFT: case CTL_HAND_RIGHTWARD: {
            int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN), way = max(1, min(much, 20000));
            POINT to = { at.x + (how == CTL_HAND_LEFT ? -way : how == CTL_HAND_RIGHTWARD ? way : 0), at.y + (how == CTL_HAND_UP ? -way : how == CTL_HAND_DOWN ? way : 0) };
            to.x = max(left, min(to.x, left + GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1));
            to.y = max(top, min(to.y, top + GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1));
            return hands_glide(to) ? CTL_OK : CTL_FAILED;
        }
        default: return CTL_FAILED;
    }
}
