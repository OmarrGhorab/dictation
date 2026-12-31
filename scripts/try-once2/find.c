// For one run only: which way of asking a page for its list is the quickest.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <initguid.h>
#include <uiautomation.h>
#include <stdio.h>
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
static HWND g_hit; static const wchar_t *g_part;
static BOOL CALLBACK find(HWND w, LPARAM a) { (void)a; wchar_t t[256] = L""; if (IsWindowVisible(w) && GetWindowTextW(w, t, 256) && wcsstr(t, g_part)) { g_hit = w; return FALSE; } return TRUE; }
static IUIAutomation *ui;
static const int KINDS[] = { 50000, 50005, 50004, 50030, 50003, 50002, 50013, 50019, 50007, 50024, 50029, 50011, 50031, 50015, 50020 };
static const int WHAT[] = { 30005, 30003, 30001, 30010, 30008, 30009, 30019, 30045, 30046, 30086, 30079, 30013 };
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(NULL, COINIT_MULTITHREADED); CoCreateInstance(&CLSID_CUIAutomation8, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation, (void **)&ui);
    g_part = L"Delta page"; EnumWindows(find, 0); if (!g_hit) { printf("no page\n"); return 1; }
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
    struct { const char *what; IUIAutomationCondition *c; IUIAutomationCacheRequest *r; } T[] = { { "as now", ab, all }, { "kind first", ba, all }, { "kind first, four properties", ba, few }, { "kind first, one property", ba, bare }, { "kind first, raw view", ba, all_raw }, { "kind first, no references", ba, none }, { "kind only", any, all }, { "seen only, one property", seen, bare } };
    for (int round = 0; round < 4; round++) for (int i = 0; i < 8; i++) {
        IUIAutomationElementArray *a = NULL; int n = 0; double t = ms(); HRESULT h = IUIAutomationElement_FindAllBuildCache(top, TreeScope_Descendants, T[i].c, T[i].r, &a);
        double took = ms() - t; if (a) IUIAutomationElementArray_get_Length(a, &n); if (round) printf("find %-30s %6.1f ms, %4d things %lx\n", T[i].what, took, n, (unsigned long)h); if (a) IUIAutomationElementArray_Release(a);
    }
}
