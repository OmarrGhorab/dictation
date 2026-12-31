// Windows: the mouse, for everything a hand does with it beside a plain click, and keys that are held. Every input carries the
// mark that tells it from the person's own.
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <stdlib.h>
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

// Programs look at where the mouse is while a button is held, so it has to travel.
static bool travel(POINT from, POINT to, DWORD ms) {
    enum { STEP_MS = 8 };
    int steps = max(4, (int)(ms / STEP_MS));
    for (int i = 1; i <= steps; i++) {
        POINT at = { from.x + MulDiv(to.x - from.x, i, steps), from.y + MulDiv(to.y - from.y, i, steps) };
        if (!hands_move(at) || !desk_rest(STEP_MS)) return false;
    }
    return true;
}

static bool drag(POINT from, POINT to) {
    LONG far_off = labs(to.x - from.x) + labs(to.y - from.y);
    if (!hands_move(from) || !desk_rest(30) || !hands_button(0, true)) return false;
    bool ok = desk_rest(40) && travel(from, to, (DWORD)min(400, 80 + far_off / 4)) && desk_rest(60);
    return hands_button(0, false) && ok; // never leaves the button down
}

uint32_t hands_grip(int32_t how, POINT at, POINT to, int32_t much) {
    POINT back;
    bool ok = true;
    GetCursorPos(&back);
    if (how == CTL_GRIP_DRAG) return drag(at, to) ? CTL_OK : CTL_FAILED;
    if (!hands_move(at) || !desk_rest(15)) return CTL_FAILED;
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
    desk_rest(40);
    // A menu opens where the mouse is, and going back over it would open what lies under it there.
    if (how != CTL_GRIP_RIGHT) hands_move(back);
    return ok ? CTL_OK : CTL_FAILED;
}
