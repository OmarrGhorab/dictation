// For one run only: how long a job waits because the screen is just being read.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"
void blood_win_wake_ui(void) {}
double g_trace_from;
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
static const wchar_t *g_part; static HWND g_hit;
static BOOL CALLBACK find(HWND w, LPARAM a) { (void)a; wchar_t t[256] = L""; if (IsWindowVisible(w) && GetWindowTextW(w, t, 256) && wcsstr(t, g_part)) { g_hit = w; return FALSE; } return TRUE; }
static void press(WORD a, WORD b) { WORD k[2] = { a, b }; INPUT in[4]; int n = 0; for (int i = 0; i < 2; i++) if (k[i]) in[n++] = (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wVk = k[i] } }; for (int i = 1; i >= 0; i--) if (k[i]) in[n++] = (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wVk = k[i], .dwFlags = KEYEVENTF_KEYUP } }; SendInput((UINT)n, in, sizeof *in); }
static double done(uint32_t number) { int32_t x, y, z; uint8_t text[256]; double t = ms(); while (ms() - t < 8000) { uint32_t k = ctl_event(&x, &y, &z, text, 256); if (k == CTL_EV_DONE && x == (int32_t)number) break; if (!k) Sleep(1); } return ms() - t; }
static int by(const void *a, const void *b) { double d = *(const double *)a - *(const double *)b; return d < 0 ? -1 : d > 0; }
int main(int argc, char **argv) {
    (void)argc;
    setvbuf(stdout, NULL, _IONBF, 0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ctl_start(); ctl_watch(2); Sleep(1500);
    g_part = L"Edge"; EnumWindows(find, 0);
    press(VK_F22, 0); SetForegroundWindow(g_hit); Sleep(1500);
    static const int AFTER[] = { 0, 20, 45, 70, 100, 150, 250, 400, 700 };
    static const char *WHAT[] = { "another tab, then a step", "page loads again, then a step", "another tab, then a look", "a step that scrolls, then the next one" };
    uint32_t number = 10;
    for (int kind = 0; kind < 4; kind++) {
        double all[64], sum = 0; int n = 0;
        for (int round = 0; round < 3; round++) for (int i = 0; i < 9; i++) {
            if (kind != 1) press(VK_CONTROL, (WORD)('1' + (n % 5))); else { if (!i) press(VK_CONTROL, (WORD)('2' + round)), Sleep(900); press(VK_F5, 0); }
            if (kind == 3) { Sleep(900); ctl_do(++number, CTL_KEYS, 0, (const uint8_t *)"pagedown", 8, NULL, 0); done(number); }
            Sleep((DWORD)AFTER[i]);
            ctl_do(++number, kind == 2 ? CTL_LOOK : CTL_LEARN, 0, NULL, 0, NULL, 0);
            all[n] = done(number); sum += all[n++];
            Sleep(900);
        }
        qsort(all, (size_t)n, sizeof *all, by);
        printf("waits %s | %-40s | mean %4.0f, middle %4.0f, 9 of 10 below %4.0f, worst %4.0f ms\n", argv[0], WHAT[kind], sum / n, all[n / 2], all[n * 9 / 10], all[n - 1]);
    }
    ctl_quit();
}
