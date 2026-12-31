// For one run only: which way of asking a page for its list is the quickest.
#define UNICODE
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <objbase.h>
#include <initguid.h>
#include <uiautomation.h>
#include <stdio.h>
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
static HWND g_hit; static const wchar_t *g_part;
static BOOL CALLBACK find(HWND w, LPARAM a) { (void)a; wchar_t t[256] = L""; if (IsWindowVisible(w) && GetWindowTextW(w, t, 256) && wcsstr(t, g_part)) { g_hit = w; return FALSE; } return TRUE; }
static IUIAutomation *ui;
static const int KINDS[] = { 50000, 50005, 50004, 50030, 50003, 50002, 50013, 50019, 50007, 50024, 50029, 50011, 50031, 50015, 50020 };
static const int WHAT[] = { 30005, 30003, 30001, 30010, 30008, 30009, 30019, 30045, 30046, 30086, 30079, 30013 };
static IUIAutomationCondition *g_seen_c; static IUIAutomationCacheRequest *g_all_r; static int g_calls, g_things;
static void down(IUIAutomationElement *e, int levels) {
    IUIAutomationElementArray *a = NULL; int n = 0; g_calls++;
    IUIAutomationElement_FindAllBuildCache(e, levels ? TreeScope_Children : TreeScope_Descendants, g_seen_c, g_all_r, &a);
    if (a) IUIAutomationElementArray_get_Length(a, &n);
    g_things += n;
    for (int i = 0; levels && i < n; i++) { IUIAutomationElement *k = NULL; IUIAutomationElementArray_GetElement(a, i, &k); if (k) { int t = 0; IUIAutomationElement_get_CachedControlType(k, &t); if (t != 50000 && t != 50020 && t != 50004) down(k, levels - 1); IUIAutomationElement_Release(k); } }
    if (a) IUIAutomationElementArray_Release(a);
}
int main(int c, char **v) {
    setvbuf(stdout, NULL, _IONBF, 0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(NULL, COINIT_MULTITHREADED); CoCreateInstance(&CLSID_CUIAutomation8, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation, (void **)&ui);
    wchar_t part[64]; swprintf(part, 64, L"%hs", c > 1 ? v[1] : "Delta page"); g_part = part; EnumWindows(find, 0); if (!g_hit) { printf("no page\n"); return 1; }
    IUIAutomationCondition *k[15], *any, *seen, *ab, *ba, *raw, *control;
    for (int i = 0; i < 15; i++) { VARIANT v = { .vt = VT_I4, .lVal = KINDS[i] }; IUIAutomation_CreatePropertyCondition(ui, 30003, v, &k[i]); }
    IUIAutomation_CreateOrConditionFromNativeArray(ui, k, 15, &any);
    VARIANT no = { .vt = VT_BOOL, .boolVal = VARIANT_FALSE }; IUIAutomation_CreatePropertyCondition(ui, 30022, no, &seen);
    IUIAutomation_CreateAndCondition(ui, seen, any, &ab); IUIAutomation_CreateAndCondition(ui, any, seen, &ba);
    IUIAutomation_get_RawViewCondition(ui, &raw); IUIAutomation_get_ControlViewCondition(ui, &control);
    IUIAutomationCacheRequest *all, *few, *bare, *all_raw, *none;
    IUIAutomationCacheRequest **R[] = { &all, &few, &bare, &all_raw, &none }; int N[] = { 12, 4, 1, 12, 12 };
    for (int i = 0; i < 5; i++) { IUIAutomation_CreateCacheRequest(ui, R[i]); for (int j = 0; j < N[i]; j++) IUIAutomationCacheRequest_AddProperty(*R[i], WHAT[j]); }
    IUIAutomationCacheRequest_put_TreeFilter(all_raw, raw);
    IUIAutomationCacheRequest_put_AutomationElementMode(none, AutomationElementMode_None);
    IUIAutomationElement *top; IUIAutomation_ElementFromHandle(ui, g_hit, &top);
    struct { const char *what; IUIAutomationCondition *c; IUIAutomationCacheRequest *r; } T[] = { { "as now", ab, all }, { "kind first", ba, all }, { "kind first, four properties", ba, few }, { "kind first, one property", ba, bare }, { "kind first, raw view", ba, all_raw }, { "kind first, no references", ba, none }, { "kind only", any, all }, { "seen only, one property", seen, bare }, { "seen only", seen, all } };
    for (int round = 0; round < 3; round++) for (int i = 0; i < 9; i += 8) {
        IUIAutomationElementArray *a = NULL; int n = 0; double t = ms(); HRESULT h = IUIAutomationElement_FindAllBuildCache(top, TreeScope_Descendants, T[i].c, T[i].r, &a);
        double took = ms() - t; if (a) IUIAutomationElementArray_get_Length(a, &n); if (round) printf("find %-30s %6.1f ms, %4d things %lx\n", T[i].what, took, n, (unsigned long)h); if (a) IUIAutomationElementArray_Release(a);
    }
    g_seen_c = seen; g_all_r = all;
    static const int L[] = { 12, 13, 14, 15, 16, 40 }; for (int q = 0; q < 6; q++) for (int k = 0; k < 2; k++) { g_calls = g_things = 0; int levels = L[q]; double t = ms(); down(top, levels); printf("down %d levels: %.1f ms, %d things in %d calls\n", levels, ms() - t, g_things, g_calls); }
}
