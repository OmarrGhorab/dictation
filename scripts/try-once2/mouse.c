// Writes down the way of the mouse: how much of it was made in jumps, and when it was pressed.
#include <windows.h>
#include <stdio.h>
#include <math.h>
int main(int n, char **a) {
    POINT was, at; GetCursorPos(&was); timeBeginPeriod(1);
    double way = 0, jumped = 0; int steps = 0, presses = 0; ULONGLONG begun = GetTickCount64(), last = begun; bool down = false;
    FILE *f = fopen(a[1], "w");
    while (GetTickCount64() - begun < 120000) {
        Sleep(4); GetCursorPos(&at);
        double d = hypot(at.x - was.x, at.y - was.y); was = at;
        if (d > 0) steps++, way += d; if (d > 90) jumped += d;
        bool now = GetAsyncKeyState(VK_LBUTTON) < 0;
        if (now && !down) { presses++; fprintf(f, "press %d,%d after %llu ms, way %.0f px in %d steps, jumped %.0f\n", (int)at.x, (int)at.y, GetTickCount64() - last, way, steps, jumped); fflush(f); last = GetTickCount64(); way = jumped = steps = 0; }
        down = now;
    }
}
