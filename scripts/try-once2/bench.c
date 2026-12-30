// For one run only: ways to ask for what is in a window, timed.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define UNICODE
#include <windows.h>
#include <ole2.h>
#include <stdio.h>
#include "../../control/platform/native/uia.h"
static const GUID MAKE = { 0xe22ad333, 0xb25f, 0x460c, { 0x83, 0xd0, 0x05, 0x81, 0x10, 0x73, 0x95, 0xc9 } };
static const GUID IS = { 0x34723aff, 0x0c9d, 0x49d0, { 0x98, 0x96, 0x7a, 0xb5, 0x2d, 0xf8, 0xcd, 0x8a } };
static double ms(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1e3 * (double)c.QuadPart / (double)f.QuadPart; }
static IUIAutomation2 *ui;
static const wchar_t *g_part; static HWND g_hit;
static BOOL CALLBACK find(HWND w, LPARAM a) { (void)a; wchar_t t[256] = L""; if (IsWindowVisible(w) && GetWindowTextW(w, t, 256) && wcsstr(t, g_part)) { g_hit = w; return FALSE; } return TRUE; }
static HWND window(const wchar_t *part) { g_part = part; g_hit = NULL; EnumWindows(find, 0); return g_hit; }
static const PROPERTYID WHAT[] = { UIA_NamePropertyId, UIA_ControlTypePropertyId, UIA_BoundingRectanglePropertyId, UIA_IsEnabledPropertyId, UIA_HasKeyboardFocusPropertyId, UIA_IsPasswordPropertyId, UIA_ValueValuePropertyId, UIA_ValueIsReadOnlyPropertyId, UIA_ToggleToggleStatePropertyId, UIA_SelectionItemIsSelectedPropertyId, UIA_HelpTextPropertyId, UIA_IsKeyboardFocusablePropertyId };
static IUIAutomationCacheRequest *request(int props, int mode) { IUIAutomationCacheRequest *r; IUIAutomation2_CreateCacheRequest(ui, &r); for (int i = 0; i < props; i++) IUIAutomationCacheRequest_AddProperty(r, WHAT[i]); IUIAutomationCacheRequest_put_AutomationElementMode(r, mode ? AutomationElementMode_Full : AutomationElementMode_None); return r; }
static IUIAutomationCondition *cond(int how) {
    static const int T[] = { UIA_ButtonControlTypeId, UIA_HyperlinkControlTypeId, UIA_EditControlTypeId, UIA_DocumentControlTypeId, UIA_ComboBoxControlTypeId, UIA_CheckBoxControlTypeId, UIA_RadioButtonControlTypeId, UIA_TabItemControlTypeId, UIA_ListItemControlTypeId, UIA_TreeItemControlTypeId, UIA_DataItemControlTypeId, UIA_MenuItemControlTypeId, UIA_SplitButtonControlTypeId, UIA_SliderControlTypeId, UIA_TextControlTypeId };
    IUIAutomationCondition *k[15], *any, *seen, *both; VARIANT v = { .vt = VT_I4 }, no = { .vt = VT_BOOL, .boolVal = VARIANT_FALSE };
    int n = how == 2 ? 14 : 15;
    for (int i = 0; i < n; i++) { v.lVal = T[i]; IUIAutomation2_CreatePropertyCondition(ui, UIA_ControlTypePropertyId, v, &k[i]); }
    IUIAutomation2_CreateOrConditionFromNativeArray(ui, k, n, &any); IUIAutomation2_CreatePropertyCondition(ui, UIA_IsOffscreenPropertyId, no, &seen);
    if (how == 3) return seen;
    if (how == 4) return any;
    if (how) IUIAutomation2_CreateAndCondition(ui, any, seen, &both); else IUIAutomation2_CreateAndCondition(ui, seen, any, &both);
    return both;
}
static void time_it(const char *what, HWND w, IUIAutomationCondition *c, IUIAutomationCacheRequest *r, bool page) {
    double best = 1e9, sum = 0; int n = 0;
    for (int i = 0; i < 6; i++) {
        IUIAutomationElement *top = NULL; IUIAutomationElementArray *all = NULL;
        double t = ms(); IUIAutomation2_ElementFromHandle(ui, w, &top); double t1 = ms();
        if (page) { HWND in = FindWindowExW(w, NULL, L"Chrome_RenderWidgetHostHWND", NULL); if (in) { IUIAutomationElement_Release(top); IUIAutomation2_ElementFromHandle(ui, in, &top); } }
        if (top) IUIAutomationElement_FindAllBuildCache(top, TreeScope_Descendants, c, r, &all);
        double d = ms() - t; n = 0; if (all) IUIAutomationElementArray_get_Length(all, &n);
        if (all) IUIAutomationElementArray_Release(all);
        if (top) IUIAutomationElement_Release(top);
        if (d < best) best = d;
        sum += d; (void)t1;
    }
    printf("  %-34s best %6.1f mean %6.1f ms, %d things\n", what, best, sum / 6, n);
}
int main(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); setvbuf(stdout, NULL, _IONBF, 0);
    OleInitialize(NULL); CoCreateInstance(&MAKE, NULL, CLSCTX_INPROC_SERVER, &IS, (void **)&ui);
    const wchar_t *W[] = { L"page", L"Notepad", L"Calculator", L"seen -" };
    for (int i = 0; i < 4; i++) {
        HWND w = window(W[i]); if (!w) continue; SetForegroundWindow(w); Sleep(1200);
        wchar_t t[128]; GetWindowTextW(w, t, 128); printf("bench %ls\n", t);
        time_it("as it is", w, cond(0), request(12, 1), false);
        time_it("kind before place", w, cond(1), request(12, 1), false);
        time_it("no live things", w, cond(1), request(12, 0), false);
        time_it("no text", w, cond(2), request(12, 1), false);
        time_it("no text, not live", w, cond(2), request(12, 0), false);
        time_it("name, kind, place only", w, cond(1), request(3, 1), false);
        time_it("same, not live", w, cond(1), request(3, 0), false);
        time_it("all kinds, not live", w, cond(3), request(3, 0), false);
        time_it("off the screen too", w, cond(4), request(3, 0), false);
        if (!i) time_it("the page alone, not live", w, cond(1), request(12, 0), true);
    }
    return 0;
}
