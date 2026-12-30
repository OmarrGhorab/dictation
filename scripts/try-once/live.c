// For one run only: how long a picture of the screen takes, the new way and the old one.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include "../../control/platform/native/desk.h"
#include <stdio.h>
#include <stdlib.h>
#include "../../control/platform/native/control.h"
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
#define TIME(what, code) do { double t = ms(); code; printf("%-40s %7.2f ms\n", what, ms() - t); } while (0)
static void save(const char *name, const void *p, size_t n) { FILE *f = fopen(name, "wb"); if (f) { fwrite(p, 1, n, f); fclose(f); } }
int main(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    printf("screen %d x %d\n", w, h);
    HWND front = GetForegroundWindow();
    if (!front) front = GetDesktopWindow();
    uint8_t *p = calloc(1, (size_t)w * h * 4);
    RECT all = { 0, 0, w, h }, part = { 100, 100, 300, 200 };
    uint32_t n = 0;
    bool ok;
    TIME("getting ready", live_warm(front));
    for (int i = 0; i < 4; i++) { TIME("whole screen, new way", ok = live_copy(all, p, 0, &n)); printf("  ok %d, picture %u\n", ok, n); }
    for (int i = 0; i < 4; i++) { TIME("200 x 100 of it", ok = live_copy(part, p, 0, &n)); printf("  ok %d, picture %u\n", ok, n); }
    for (int i = 0; i < 5; i++) TIME("the next one, wait up to 100 ms", live_copy(part, p, 100, &n));
    HDC s = GetDC(NULL), d = CreateCompatibleDC(s);
    BITMAPINFO bi = { .bmiHeader = { sizeof bi.bmiHeader, w, -h, 1, 32 } };
    void *px;
    HBITMAP m = CreateDIBSection(d, &bi, 0, &px, NULL, 0);
    SelectObject(d, m);
    for (int i = 0; i < 4; i++) TIME("whole screen, old way", BitBlt(d, 0, 0, w, h, s, 0, 0, SRCCOPY));
    live_copy(all, p, 0, &n);
    size_t other = 0; for (size_t i = 0; i < (size_t)w * h * 4; i++) other += (i & 3) != 3 && abs(p[i] - ((uint8_t *)px)[i]) > 8;
    printf("bytes that differ between both: %zu of %zu\n", other, (size_t)w * h * 4);
    for (int i = 0; i < 4; i++) TIME("picture for the model", printf("  answer %u ", picture_take(front, false, true)));
    size_t size; uint8_t *small_one = NULL;
    for (int i = 0; i < 4; i++) { free(small_one); TIME("as JPEG", small_one = ctl_picture_small(&size)); }
    printf("%zu bytes, %u x %u\n", size, ctl_picture_size() >> 16, ctl_picture_size() & 65535);
    if (small_one) save("picture.jpg", small_one, size);
    live_quit();
    return 0;
}
