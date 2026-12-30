// For one run only: how long after a switch of a tab or window the new content is in the list.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../control/platform/native/control.h"
void blood_win_wake_ui(void) {}
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
double g_trace_from;
static char g_buf[131072];
static void sight(void) { size_t n = ctl_sight((uint8_t *)g_buf, sizeof g_buf - 1); g_buf[n < sizeof g_buf ? n : 0] = 0; }
static int things(void) { int n = 0; for (char *c = g_buf; *c; c++) n += *c == '\n'; return n; }
static const wchar_t *g_part; static HWND g_hit;
static BOOL CALLBACK find(HWND w, LPARAM a) { (void)a; wchar_t t[256] = L""; if (IsWindowVisible(w) && GetWindowTextW(w, t, 256) && wcsstr(t, g_part)) { g_hit = w; return FALSE; } return TRUE; }
static HWND window(const wchar_t *part) { g_part = part; g_hit = NULL; EnumWindows(find, 0); return g_hit; }
static void press(WORD a, WORD b, WORD c) { WORD k[3] = { a, b, c }; INPUT in[6]; int n = 0; for (int i = 0; i < 3; i++) if (k[i]) in[n++] = (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wVk = k[i] } }; for (int i = 2; i >= 0; i--) if (k[i]) in[n++] = (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wVk = k[i], .dwFlags = KEYEVENTF_KEYUP } }; SendInput((UINT)n, in, sizeof *in); }
static void front(HWND w) { press(VK_F22, 0, 0); DWORD me = GetCurrentThreadId(), it = GetWindowThreadProcessId(GetForegroundWindow(), NULL); AttachThreadInput(me, it, TRUE); SetForegroundWindow(w); AttachThreadInput(me, it, FALSE); }
static double g_all[64]; static int g_n;
// Waits for the list to have `mark` in it.
static void until(const char *what, double t, const char *mark) {
    int32_t x, y, z; uint8_t text[256]; double first = 0, there = 0, last = 0, title = 0; int many = 0, end = 0;
    while (ms() - t < (there ? there + 1500 : 5000)) {
        uint32_t kind = ctl_event(&x, &y, &z, text, sizeof text);
        if (!kind) { Sleep(1); continue; }
        if (kind != CTL_EV_SEEN && kind != CTL_EV_DONE) continue;
        double now = ms() - t; many++; sight(); last = now; end = things();
        if (!first) first = now;
        char *line = strchr(g_buf, '\n'); (void)line;
        if (!there && strstr(g_buf, mark)) there = now;
        (void)title;
    }
    printf("%-34s first news %6.0f  there %6.0f  last %6.0f ms, %d news, %d lines  %.40s\n", what, first, there, last, many, end, g_buf);
    if (there) g_all[g_n++] = there; else printf("      NOT THERE: %s\n", mark);
}
static void summary(const char *what) { for (int i = 0; i < g_n; i++) for (int k = i + 1; k < g_n; k++) if (g_all[k] < g_all[i]) { double x = g_all[i]; g_all[i] = g_all[k]; g_all[k] = x; } if (g_n) printf("== %s: middle %.0f, best %.0f, worst %.0f ms of %d\n", what, g_all[g_n / 2], g_all[0], g_all[g_n - 1], g_n); g_n = 0; }
int main(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, NULL, _IONBF, 0);
    ctl_start(); ctl_watch(2); Sleep(1500);
    HWND edge = window(L"page"), note = window(L"Notepad"), calc = window(L"Calculator"), files = window(L"seen");
    printf("edge %p notepad %p calculator %p explorer %p\n", (void *)edge, (void *)note, (void *)calc, (void *)files);
    front(edge); Sleep(3000);
    static const char *TABS[] = { "Alpha first", "Bravo first", "Charlie first", "Delta first" };
    static const WORD NUMBER[] = { '1', '2', '3', '4' };
    for (int round = 0; round < 3; round++) for (int i = 0; i < 4; i++) { char what[64]; snprintf(what, 64, "tab %.5s", TABS[(i + 1) % 4]); double t = ms(); g_trace_from = t; press(VK_CONTROL, NUMBER[(i + 1) % 4], 0); until(what, t, TABS[(i + 1) % 4]); }
    summary("tabs");
    struct { const char *what; HWND w; const char *mark; } W[] = { { "window Notepad", note, "Notepad\t0" }, { "window Calculator", calc, "Calculator\t0" }, { "window Explorer", files, "seen - " }, { "window Edge", edge, " first" } };
    for (int round = 0; round < 3; round++) for (int i = 0; i < 4; i++) if (W[i].w) { double t = ms(); g_trace_from = t; front(W[i].w); until(W[i].what, t, W[i].mark); }
    summary("windows");
    front(edge); Sleep(2500);
    { RECT r; GetWindowRect(edge, &r); SetCursorPos((r.left + r.right) / 2, r.bottom - 120); INPUT c[2] = { { .type = INPUT_MOUSE, .mi = { .dwFlags = MOUSEEVENTF_LEFTDOWN } }, { .type = INPUT_MOUSE, .mi = { .dwFlags = MOUSEEVENTF_LEFTUP } } }; SendInput(2, c, sizeof *c); press(VK_CONTROL, '3', 0); Sleep(2500); while (ctl_event(&(int32_t){0}, &(int32_t){0}, &(int32_t){0}, (uint8_t[256]){0}, 256)) {} }
    for (int i = 0; i < 4; i++) { double t = ms(); g_trace_from = t; press(i & 1 ? VK_PRIOR : VK_NEXT, 0, 0); until("a page down or up", t, "button"); }
    summary("scrolling");
    ctl_quit();
    return 0;
}
