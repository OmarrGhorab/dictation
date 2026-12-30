// For one run only: what is found on a page that says nothing about itself, and what a hand does to it.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../control/platform/native/control.h"
void blood_win_wake_ui(void) {}
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
static int does(const char *what, uint32_t job, int32_t n, const char *a, const char *b) {
    static uint32_t number;
    int32_t x, y, z; uint8_t text[256], front[2048] = { 0 };
    double t = ms(); uint32_t me = ++number, kind;
    ctl_do(me, job, n, (const uint8_t *)a, strlen(a), (const uint8_t *)b, strlen(b));
    for (;;) {
        kind = ctl_event(&x, &y, &z, text, sizeof text);
        if (kind == CTL_EV_DONE && (uint32_t)x == me) break;
        if (!kind) Sleep(1);
        if (ms() - t > 15000) { printf("%-34s NEVER ENDED\n", what); return -1; }
    }
    double took = ms() - t;
    Sleep(250);
    front[ctl_front(front, sizeof front - 1)] = 0;
    char *title = strchr((char *)front, '\n');
    printf("%-34s answer %d %7.1f ms  text '%s'  title '%s'\n", what, y, took, text, title ? title + 1 : "");
    return y;
}
int main(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, NULL, _IONBF, 0);
    ctl_start(); ctl_watch(1);
    Sleep(1500);
    does("look", CTL_LOOK, 0, "", "");
    static uint8_t buf[65536];
    size_t n = ctl_sight(buf, sizeof buf - 1); buf[n] = 0; printf("%.300s\n", buf);
    for (int i = 0; i < 3; i++) does("numbers", CTL_NUMBERS, 0, "", "");
    n = ctl_numbers(buf, sizeof buf - 1); buf[n] = 0; printf("%s", buf);
    FILE *f = fopen("numbers.txt", "wb"); fwrite(buf, 1, n, f); fclose(f);
    does("picture", CTL_PICTURE, 2, "", "");
    size_t size; uint8_t *jpg = ctl_picture_small(&size); f = fopen("page.jpg", "wb"); fwrite(jpg, 1, size, f); fclose(f);
    // Where the canvas is: the first of the numbers that has no name and is about 24 wide is the star at 60, 60.
    int ox = 0, oy = 0, star = -1, i = 0;
    for (char *l = strtok((char *)buf, "\n"); l; l = strtok(NULL, "\n"), i++) {
        int x, y, w, h, used = 0; sscanf(l, "%d\t%d\t%d\t%d\t%n", &x, &y, &w, &h, &used);
        if (star < 0 && used && !l[used] && w > 18 && w < 30 && h > 18 && h < 30 && y > 90) { star = i; ox = x + w / 2 - 60; oy = y + h / 2 - 60; }
    }
    printf("the star is number %d, the canvas is at %d, %d\n", star + 1, ox, oy);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
#define SPOT(x, y) (((ox + (x)) * 1000 / sw) * 1024 + (oy + (y)) * 1000 / sh)
    char b[100];
    sprintf(b, "%d %d 0 0", CTL_GRIP_PRESS, 1000 + star); does("press the star by its number", CTL_GRIP, 0, "", b);
    does("press 14 px beside the cross", CTL_TOUCH, SPOT(160 + 17, 60 + 10), "the cross", "");
    does("press 12 px beside the red dot", CTL_TOUCH, SPOT(460 - 15, 60 - 6), "the dot", "");
    does("press on the empty canvas", CTL_TOUCH, SPOT(300, 300), "nothing", "");
    sprintf(b, "%d %d 0 0", CTL_GRIP_RIGHT, -1 - SPOT(260, 60)); does("right click play", CTL_GRIP, 0, "", b);
    sprintf(b, "%d %d 0 0", CTL_GRIP_DOUBLE, -1 - SPOT(360, 60)); does("double click grey", CTL_GRIP, 0, "", b);
    sprintf(b, "%d %d 0 700", CTL_GRIP_HOLD, -1 - SPOT(700, 200)); does("hold big for 700", CTL_GRIP, 0, "", b);
    sprintf(b, "%d %d %d 0", CTL_GRIP_DRAG, -1 - SPOT(100, 300), -1 - SPOT(500, 450)); does("drag 100,300 to 500,450", CTL_GRIP, 0, "", b);
    sprintf(b, "%d %d 0 0", CTL_GRIP_HOVER, -1 - SPOT(690, 190)); does("hover big", CTL_GRIP, 0, "", b);
    sprintf(b, "%d %d 0 -5", CTL_GRIP_WHEEL, -1 - SPOT(300, 300)); does("wheel down", CTL_GRIP, 0, "", b);
    does("key w 500", CTL_KEYS, 0, "w 500", "");
    does("key right 300", CTL_KEYS, 0, "right 300", "");
    ctl_quit();
    return 0;
}
