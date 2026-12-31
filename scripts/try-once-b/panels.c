// For one run only: which windows are there while a panel of Windows is open.
#include <windows.h>
#include <dwmapi.h>
#include <stdio.h>
static void about(HWND w, const char *mark) {
    char class[128] = "", title[128] = "", path[MAX_PATH] = "";
    DWORD pid = 0, n = MAX_PATH, cloaked = 0;
    RECT r;
    GetClassNameA(w, class, 128); GetWindowTextA(w, title, 128); GetWindowThreadProcessId(w, &pid); GetWindowRect(w, &r);
    DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) { QueryFullProcessImageNameA(p, 0, path, &n); CloseHandle(p); }
    char *name = strrchr(path, '\\');
    printf("  %s %p [%s] '%s' %s cloaked %lu ex %lx  %ld,%ld %ldx%ld\n", mark, (void *)w, class, title, name ? name + 1 : "?", cloaked, (long)GetWindowLongPtrA(w, GWL_EXSTYLE), r.left, r.top, r.right - r.left, r.bottom - r.top);
}
static BOOL CALLBACK one(HWND w, LPARAM all) { DWORD c = 0; DwmGetWindowAttribute(w, DWMWA_CLOAKED, &c, sizeof c); char k[128]; GetClassNameA(w, k, 128); if (IsWindowVisible(w) && (!c || strstr(k, "Core"))) about(w, " "); return TRUE; }
static void tap(WORD a, WORD b) { if (a) keybd_event((BYTE)a, 0, 0, 0); if (b) keybd_event((BYTE)b, 0, 0, 0); if (b) keybd_event((BYTE)b, 0, KEYEVENTF_KEYUP, 0); if (a) keybd_event((BYTE)a, 0, KEYEVENTF_KEYUP, 0); }
static void shot(const char *file) {
    int w = GetSystemMetrics(0), h = GetSystemMetrics(1);
    HDC s = GetDC(NULL), d = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, w, h); SelectObject(d, b); BitBlt(d, 0, 0, w, h, s, 0, 0, SRCCOPY | CAPTUREBLT);
    BITMAPINFOHEADER i = { sizeof i, w, h, 1, 24, 0 }; int row = (w * 3 + 3) / 4 * 4; char *bits = malloc(row * h); GetDIBits(d, b, 0, h, bits, (BITMAPINFO *)&i, 0);
    BITMAPFILEHEADER f = { 0x4d42, sizeof f + sizeof i + row * h, 0, 0, sizeof f + sizeof i }; FILE *o = fopen(file, "wb"); fwrite(&f, sizeof f, 1, o); fwrite(&i, sizeof i, 1, o); fwrite(bits, row, h, o); fclose(o);
}
static void look(const char *what, const char *file, int ms) { Sleep(ms); printf("%s after %d ms, in front:\n", what, ms); about(GetForegroundWindow(), "*"); EnumWindows(one, 0); shot(file); fflush(stdout); }
int main(int n, char **a) {
    SetProcessDPIAware();
    if (n == 2) { look(a[1], a[1], 700); return 0; }
    tap(VK_LWIN, 0); look("start", "seen\\start.bmp", 200); look("start", "seen\\start2.bmp", 1500);
    keybd_event('N', 0, 0, 0); keybd_event('N', 0, KEYEVENTF_KEYUP, 0); look("start and a letter", "seen\\start-n.bmp", 1500); tap(VK_ESCAPE, 0); Sleep(300); tap(VK_ESCAPE, 0); Sleep(500);
    tap(VK_LWIN, 'S'); look("search", "seen\\search.bmp", 1500); tap(VK_ESCAPE, 0); Sleep(500);
    tap(VK_LWIN, 'A'); look("quick settings", "seen\\quick.bmp", 1500); tap(VK_ESCAPE, 0); Sleep(500);
    tap(VK_LWIN, 'N'); look("notifications", "seen\\notes.bmp", 1500); tap(VK_ESCAPE, 0); Sleep(500);
    tap(VK_LWIN, VK_TAB); look("all windows", "seen\\all.bmp", 1500); tap(VK_ESCAPE, 0); Sleep(500);
    tap(VK_LWIN, 'V'); look("clipboard", "seen\\clip.bmp", 1500); tap(VK_ESCAPE, 0); Sleep(500);
}
