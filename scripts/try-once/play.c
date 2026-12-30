// For one run only: plays made-up games on a page the way a model would, and prints what the page counted.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../control/platform/native/control.h"
void blood_win_wake_ui(void) {}
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
static void title(void) { uint8_t front[2048] = { 0 }; front[ctl_front(front, sizeof front - 1)] = 0; char *t = strchr((char *)front, '\n'); printf("    page: %s\n", t ? t + 1 : ""); }
static int does(const char *what, uint32_t job, int32_t n, const char *a) {
    static uint32_t number;
    int32_t x, y, z; uint8_t text[256];
    double t = ms(); uint32_t me = ++number, kind;
    ctl_do(me, job, n, (const uint8_t *)a, strlen(a), NULL, 0);
    for (;;) {
        kind = ctl_event(&x, &y, &z, text, sizeof text);
        if (kind == CTL_EV_DONE && (uint32_t)x == me) break;
        if (!kind) Sleep(1);
        if (ms() - t > 30000) { printf("%-30s NEVER ENDED\n", what); return -1; }
    }
    printf("%-30s answer %d %7.1f ms  text '%s'\n", what, y, ms() - t, text);
    return y;
}
static void game(const char *what, const char *start, const char *rules, int turns) {
    does("picture", CTL_PICTURE, 0, "");
    does("start", CTL_PLAY, 150, start);
    does("picture", CTL_PICTURE, 0, "");
    does(what, CTL_PLAY, 5000, rules);
    title();
    for (int i = 1; i < turns; i++) { does("picture meanwhile", CTL_PICTURE, 0, ""); Sleep(1500); does("the same rules again", CTL_PLAY, 3000, rules); title(); }
}
int main(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, NULL, _IONBF, 0);
    ctl_start(); ctl_person(1);
    Sleep(1500);
    does("picture", CTL_PICTURE, 0, "");
    uint32_t size = ctl_picture_size(); size_t bytes; uint8_t *jpg = ctl_picture_small(&bytes); FILE *f = fopen("page.jpg", "wb"); fwrite(jpg, 1, bytes, f); fclose(f);
    printf("picture %u by %u, %zu bytes\n", size >> 16, size & 65535, bytes);
#define P "picture 960 700\n"
    // The canvas begins at 8, 31 of the window.
    does("keys", CTL_PLAY, 0, P "click 400 500\nkey left x3\nkey w+space 200\nkey alt+f4\nkey up\ndown shift\nkey a\nup shift"); title();
    game("pong", P "key 3", P "steer like 458 638 in 8 632 940 11 to #f0f0f0 in 8 31 940 595 with left right", 6);
    // A red layer of our own over the game must be in no picture of it.
    HWND l = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"Voice control layer", WS_POPUP, 100, 200, 300, 300, NULL, NULL, NULL, NULL);
    SetLayeredWindowAttributes(l, 0, 255, LWA_ALPHA);
    ShowWindow(l, SW_SHOWNOACTIVATE); UpdateWindow(l);
    HDC dc = GetDC(l); RECT all = { 0, 0, 300, 300 }; HBRUSH red = CreateSolidBrush(RGB(255, 0, 0)); FillRect(dc, &all, red); GdiFlush();
    for (int i = 0; i < 40; i++) { MSG m; while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(10); }
    FillRect(dc, &all, red); Sleep(100);
    does("picture under a layer", CTL_PICTURE, 0, "");
    jpg = ctl_picture_small(&bytes); f = fopen("layer.jpg", "wb"); fwrite(jpg, 1, bytes, f); fclose(f);
    DWORD hidden = 0; GetWindowDisplayAffinity(l, &hidden); printf("the layer is kept out: %lu\n", hidden);
    does("start aim", CTL_PLAY, 150, P "key 4");
    does("picture", CTL_PICTURE, 0, "");
    does("no red but the game's", CTL_PLAY, 3000, P "when #ff0000 in 60 160 330 330 then key x\nwhen #e03030 in 8 31 940 650 then click it"); title();
    ctl_halt(); Sleep(200); title(); Sleep(1000); printf("a second after stop\n"); title();
    printf("the person moved the mouse %u ms ago\n", ctl_person(1));
    ctl_quit();
    return 0;
}
