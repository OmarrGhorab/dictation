// Windows: whether the person works the mouse themselves. Windows hands the mouse's own reports to a window that nobody sees.
// A hook would tell the same, but the mouse waits for every hook.
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <stdlib.h>
#include "control.h"

enum { WAY = 14, SOON_MS = 250 }; // this many steps of the mouse within that time are no trembling hand
static const ULONGLONG LONG_AGO = 0x7fffffff;
static HANDLE g_follows;
static DWORD g_thread_id;
static volatile LONG64 g_moved_at;

static void take_report(HRAWINPUT from) {
    static LONG way;
    static ULONGLONG since;
    static POINT last;
    RAWINPUT in;
    UINT size = sizeof in;
    if (GetRawInputData(from, RID_INPUT, &in, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1 || in.header.dwType != RIM_TYPEMOUSE) return;
    const RAWMOUSE *m = &in.data.mouse;
    if (m->ulExtraInformation == DESK_OURS) return;
    ULONGLONG now = GetTickCount64();
    if (now - since > SOON_MS) { since = now; way = 0; }
    if (m->usFlags & MOUSE_MOVE_ABSOLUTE) { // a pen, or a screen that is watched from afar
        if (last.x || last.y) way += (labs(m->lLastX - last.x) + labs(m->lLastY - last.y)) / 32;
        last = (POINT){ m->lLastX, m->lLastY };
    } else way += labs(m->lLastX) + labs(m->lLastY);
    if (way > WAY || (m->usButtonFlags & ~RI_MOUSE_WHEEL)) InterlockedExchange64(&g_moved_at, (LONG64)now);
}

static LRESULT CALLBACK hears(HWND w, UINT what, WPARAM wp, LPARAM lp) {
    if (what == WM_INPUT) take_report((HRAWINPUT)lp);
    return DefWindowProcW(w, what, wp, lp);
}

static DWORD WINAPI follow_mouse(void *arg) {
    (void)arg;
    WNDCLASSW c = { .lpfnWndProc = hears, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"DictationPerson" };
    RegisterClassW(&c);
    HWND w = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, c.hInstance, NULL);
    RAWINPUTDEVICE mouse = { .usUsagePage = 1, .usUsage = 2, .dwFlags = RIDEV_INPUTSINK, .hwndTarget = w };
    MSG m;
    if (w && RegisterRawInputDevices(&mouse, 1, sizeof mouse)) while (GetMessageW(&m, NULL, 0, 0) > 0) DispatchMessageW(&m);
    mouse.dwFlags = RIDEV_REMOVE;
    mouse.hwndTarget = NULL;
    RegisterRawInputDevices(&mouse, 1, sizeof mouse);
    if (w) DestroyWindow(w);
    return 0;
}

uint32_t person_ago(void) {
    ULONGLONG at = (ULONGLONG)InterlockedCompareExchange64(&g_moved_at, 0, 0), now = GetTickCount64();
    return (uint32_t)(!at || now - at > LONG_AGO ? LONG_AGO : now - at);
}

uint32_t ctl_person(uint32_t follow) {
    if (follow && !g_follows) {
        InterlockedExchange64(&g_moved_at, 0);
        g_follows = CreateThread(NULL, 0, follow_mouse, NULL, 0, &g_thread_id);
    } else if (!follow && g_follows) {
        // A thread that has no queue yet can't be told to end. It is asked again the next time.
        if (!PostThreadMessageW(g_thread_id, WM_QUIT, 0, 0)) return (uint32_t)LONG_AGO;
        WaitForSingleObject(g_follows, 200); // or its goodbye to the mouse would end the next one too
        CloseHandle(g_follows);
        g_follows = NULL;
    }
    return follow ? person_ago() : (uint32_t)LONG_AGO;
}
