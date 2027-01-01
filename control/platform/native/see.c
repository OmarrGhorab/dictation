// Windows: what is on the screen, as a list of the things a person could press or fill in, and pressing and filling them.
// It comes from UI Automation, which screen readers use too. What it has no name for is found in a picture of the window.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <ole2.h>
#include "uia.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"
#include "play.h"

static const GUID MAKE_AUTOMATION = { 0xe22ad333, 0xb25f, 0x460c, { 0x83, 0xd0, 0x05, 0x81, 0x10, 0x73, 0x95, 0xc9 } }; // CLSID_CUIAutomation8
static const GUID IS_AUTOMATION = { 0x34723aff, 0x0c9d, 0x49d0, { 0x98, 0x96, 0x7a, 0xb5, 0x2d, 0xf8, 0xcd, 0x8a } }; // IID_IUIAutomation2
static const GUID IS_INVOKE = { 0xfb377fbe, 0x8ea6, 0x46d5, { 0x9c, 0x73, 0x64, 0x99, 0x64, 0x2d, 0x30, 0x59 } };
static const GUID IS_TOGGLE = { 0x94cf8058, 0x9b8d, 0x4ab9, { 0x8b, 0xfd, 0x4c, 0xd0, 0xa3, 0x3c, 0x8c, 0x70 } };
static const GUID IS_CHOICE = { 0xa8efa66a, 0x0fda, 0x421a, { 0x91, 0x94, 0x38, 0x02, 0x1f, 0x35, 0x78, 0xea } }; // SelectionItem
static const GUID IS_OPENING = { 0x619be086, 0x1f4e, 0x4ee4, { 0xba, 0xfa, 0x21, 0x01, 0x28, 0x73, 0x87, 0x30 } }; // ExpandCollapse
static const GUID IS_TEXT = { 0x32eba289, 0x3583, 0x42c9, { 0x9c, 0x59, 0x3b, 0x6d, 0x9a, 0x1e, 0x9b, 0x6a } }; // IID_IUIAutomationTextPattern

enum { SEEN = 200, ON_BAR = 40 /* of those, for the taskbar */, NAME = 100, WORDS = 48, TABS = 14, WINDOWS = 12, BARE = 40, DRAWN = 60, READ = 300, NUMBERS = 200, FIRST_NUMBER = 1000, CHOSEN = 4000, BAR_TEXT = 8192 };

typedef struct { IUIAutomationElement *at; CONTROLTYPEID type; RECT where; wchar_t name[NAME]; HWND in; /* only for the taskbar */ } Seen;

static IUIAutomation2 *g_ui;

// What one look saw. The lists of the windows and tabs that were used last are kept, so that one is there at once when somebody goes
// back to it, and is only looked at again to be sure.
typedef struct {
    HWND in;
    wchar_t title[256];
    ULONGLONG at;              // when it was last in front
    int in_window, seen_count; // how many of them the window in front has, and with the taskbar
    int bare_count, read_count;
    size_t text_size, bar_text; // `bar_text`: where the taskbar begins
    uint32_t windows;           // the titles of all windows, added up
    Seen seen[SEEN];
    RECT bare[BARE], read[READ]; // what can be used and has no name, and where text stands
    char text[32768];
} Scene;
enum { SCENES = 11 }; // eight to go back to, the one in front, the one that was handed out, and the one that is being written
static Scene g_scenes[SCENES];
// Only the thread that does the jobs writes one, and only while nobody has it. S is the one it works with.
static Scene *S = &g_scenes[0];
static Scene *g_shown = &g_scenes[0]; // the newest one. Guarded by g_text_lock, as is:
static Scene *g_told = &g_scenes[0];  // the one ctl_sight gave out last. The numbers in a job mean this one, whatever was seen since
#define g_seen (S->seen)
#define g_in_window (S->in_window)
#define g_seen_count (S->seen_count)
#define g_bare (S->bare)
#define g_read (S->read)
#define g_bare_count (S->bare_count)
#define g_read_count (S->read_count)
#define g_seen_in (S->in)
#define g_text (S->text)
#define g_text_size (S->text_size)

static struct { RECT where; wchar_t name[NAME]; int32_t colour; } g_numbers[NUMBERS];
static int g_numbers_count; // guarded by g_text_lock
static char g_chosen[CHOSEN * 3 + 1]; // the text that is selected where the keyboard is
static CRITICAL_SECTION g_text_lock;
static INIT_ONCE g_text_once = INIT_ONCE_STATIC_INIT;

static uint32_t sum(const char *s, size_t n) { // FNV-1a
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

static BOOL CALLBACK make_lock(PINIT_ONCE once, PVOID p, PVOID *q) { (void)once, (void)p, (void)q; InitializeCriticalSection(&g_text_lock); return TRUE; }
static void text_lock(void) { InitOnceExecuteOnce(&g_text_once, make_lock, NULL, NULL); EnterCriticalSection(&g_text_lock); }
static void text_free(void) { LeaveCriticalSection(&g_text_lock); }

// What the list calls each kind, and whether it's something to use. Text is only there to be read.
static const struct { CONTROLTYPEID type; const char *say; } KINDS[] = {
    { UIA_ButtonControlTypeId, "button" }, { UIA_HyperlinkControlTypeId, "link" }, { UIA_EditControlTypeId, "edit" }, { UIA_DocumentControlTypeId, "edit" },
    { UIA_ComboBoxControlTypeId, "combobox" }, { UIA_CheckBoxControlTypeId, "checkbox" }, { UIA_RadioButtonControlTypeId, "option" }, { UIA_TabItemControlTypeId, "tab" },
    { UIA_ListItemControlTypeId, "list item" }, { UIA_TreeItemControlTypeId, "tree item" }, { UIA_DataItemControlTypeId, "row" }, { UIA_MenuItemControlTypeId, "menu item" },
    { UIA_SplitButtonControlTypeId, "button" }, { UIA_SliderControlTypeId, "slider" }, { UIA_TextControlTypeId, "text" },
};

static const char *kind_of(CONTROLTYPEID type) {
    for (size_t i = 0; i < sizeof KINDS / sizeof *KINDS; i++) if (KINDS[i].type == type) return KINDS[i].say;
    return NULL;
}

static void forget(Scene *s) {
    for (int i = 0; i < s->seen_count; i++) if (s->seen[i].at) IUIAutomationElement_Release(s->seen[i].at);
    s->seen_count = 0;
    s->text_size = 0;
    s->in = NULL;
}

// The one that is written next: the one that was in front the longest ago, or shows the same window with the same title.
static Scene *spare(HWND w, const wchar_t *title) {
    Scene *old = NULL;
    text_lock();
    for (int i = 0; i < SCENES; i++) {
        Scene *s = &g_scenes[i];
        if (s == g_shown || s == g_told) continue;
        if (s->in == w && w && !wcscmp(s->title, title)) { old = s; break; }
        if (!old || (s->in ? s->at : 0) < (old->in ? old->at : 0)) old = s;
    }
    text_free();
    return old;
}

static void show(Scene *s) { s->at = GetTickCount64(); text_lock(); g_shown = s; text_free(); }

// The jobs that do something to a thing with a number mean the list that was read.
static void as_told(void) { text_lock(); S = g_told; text_free(); }
static void as_shown(void) { S = g_shown; } // only this thread changes it

static bool ready(void) {
    if (g_ui) return true;
    if (FAILED(CoCreateInstance(&MAKE_AUTOMATION, NULL, CLSCTX_INPROC_SERVER, &IS_AUTOMATION, (void **)&g_ui))) { g_ui = NULL; return false; }
    IUIAutomation2_put_ConnectionTimeout(g_ui, 2000); // a program that hangs must not take this one with it
    IUIAutomation2_put_TransactionTimeout(g_ui, 3000);
    IUIAutomation2_put_AutoSetFocus(g_ui, FALSE);
    return true;
}

void see_quit(void) {
    for (int i = 0; i < SCENES; i++) forget(&g_scenes[i]);
    if (g_ui) IUIAutomation2_Release(g_ui);
    g_ui = NULL;
}

// One line of plain words: no line breaks, no runs of spaces, none of the private characters that draw icons.
static void clean(const wchar_t *from, wchar_t *to, int cap) {
    int n = 0;
    bool gap = false;
    for (; from && *from && n < cap - 2; from++) {
        wchar_t c = *from;
        if (c <= 32 || c == 0xa0 || c == 0x200b || c == 0x200e || c == 0x200f || (c >= 0xe000 && c <= 0xf8ff) || c == 0xfffc) { gap = n > 0; continue; }
        if (gap) { to[n++] = L' '; gap = false; }
        to[n++] = c == L'"' ? L'\'' : c;
    }
    if (n && (to[n - 1] & 0xfc00) == 0xd800) n--; // half of a character
    to[n] = 0;
}

static void say(const char *text) {
    size_t n = strlen(text);
    if (g_text_size + n < sizeof g_text - BAR_TEXT) { memcpy(g_text + g_text_size, text, n + 1); g_text_size += n; }
}

static void say_wide(const wchar_t *text) {
    char out[NAME * 4];
    desk_narrow(text, out, sizeof out);
    say(out);
}

static int prop_int(IUIAutomationElement *e, PROPERTYID id, int other) {
    VARIANT v;
    VariantInit(&v);
    int n = other;
    if (SUCCEEDED(IUIAutomationElement_GetCachedPropertyValue(e, id, &v))) n = v.vt == VT_I4 ? v.lVal : v.vt == VT_BOOL ? v.boolVal != 0 : other;
    VariantClear(&v);
    return n;
}

static void prop_text(IUIAutomationElement *e, PROPERTYID id, wchar_t *out, int cap) {
    VARIANT v;
    VariantInit(&v);
    out[0] = 0;
    if (SUCCEEDED(IUIAutomationElement_GetCachedPropertyValue(e, id, &v)) && v.vt == VT_BSTR) clean(v.bstrVal, out, cap);
    VariantClear(&v);
}

static IUIAutomationCacheRequest *wanted(void) {
    static const PROPERTYID WHAT[] = {
        UIA_NamePropertyId, UIA_ControlTypePropertyId, UIA_BoundingRectanglePropertyId, UIA_IsEnabledPropertyId, UIA_HasKeyboardFocusPropertyId, UIA_IsKeyboardFocusablePropertyId,
        UIA_IsPasswordPropertyId, UIA_ValueValuePropertyId, UIA_ValueIsReadOnlyPropertyId, UIA_ToggleToggleStatePropertyId, UIA_SelectionItemIsSelectedPropertyId, UIA_HelpTextPropertyId,
    };
    IUIAutomationCacheRequest *r = NULL;
    if (FAILED(IUIAutomation2_CreateCacheRequest(g_ui, &r))) return NULL;
    for (size_t i = 0; i < sizeof WHAT / sizeof *WHAT; i++) IUIAutomationCacheRequest_AddProperty(r, WHAT[i]);
    return r;
}

// On the screen. Asking for the kinds above as well makes a long page a third slower than leaving out the others here.
static IUIAutomationCondition *useful(void) {
    IUIAutomationCondition *seen = NULL;
    VARIANT no = { .vt = VT_BOOL, .boolVal = VARIANT_FALSE };
    IUIAutomation2_CreatePropertyCondition(g_ui, UIA_IsOffscreenPropertyId, no, &seen);
    return seen;
}

// `page`: the largest document, such as the page in a browser. `line`: where the last line of text begins, and `text` where it
// stands on the screen, as long as nothing else came after it. `item`: where the last thing begins, and `holds` when it can hold others.
typedef struct { int words, tabs, nameless; RECT room, page, bare[BARE], text; size_t line, item; bool poor, holds; wchar_t last[NAME]; } Listing;

static LONG size_of(RECT r) { return (r.right - r.left) * (r.bottom - r.top); }

// Text comes in pieces, a new one for every link and every word in italics. What stands together is one line in the list.
static void list_text(Listing *l, const wchar_t *text, RECT r) {
    bool letters = false;
    for (const wchar_t *c = text; *c && !letters; c++) letters = IsCharAlphaNumericW(*c) || *c > 0x2100;
    bool joins = l->line && r.top <= l->text.bottom && r.bottom >= l->text.top && g_text_size - l->line < 160;
    if (joins) {
        g_text_size--; // the line goes on
        if (letters) say(" ");
        say_wide(text);
        say("\n");
        UnionRect(&l->text, &l->text, &r);
        return;
    }
    if (!letters || ++l->words > WORDS) return;
    l->line = g_text_size;
    l->text = r;
    say("text\t");
    say_wide(text);
    say("\n");
}

// Adds what one window holds to the list, in the order it's read.
static void list_window(HWND w, IUIAutomationCacheRequest *cache, IUIAutomationCondition *which, Listing *l) {
    IUIAutomationElement *top = NULL;
    IUIAutomationElementArray *all = NULL;
    int count = 0;
    GetWindowRect(w, &l->room);
    if (SUCCEEDED(IUIAutomation2_ElementFromHandle(g_ui, w, &top)) && top && SUCCEEDED(IUIAutomationElement_FindAllBuildCache(top, TreeScope_Descendants, which, cache, &all)) && all)
        IUIAutomationElementArray_get_Length(all, &count);
    for (int i = 0; i < count && g_seen_count < SEEN - ON_BAR; i++) {
        IUIAutomationElement *e = NULL;
        if (FAILED(IUIAutomationElementArray_GetElement(all, i, &e)) || !e) continue;
        CONTROLTYPEID type = prop_int(e, UIA_ControlTypePropertyId, 0);
        const char *kind = kind_of(type);
        if (!kind) { IUIAutomationElement_Release(e); continue; }
        RECT r = { 0 }, shown;
        IUIAutomationElement_get_CachedBoundingRectangle(e, &r);
        wchar_t name[NAME], value[NAME] = L"";
        prop_text(e, UIA_NamePropertyId, name, NAME);
        bool writes = type == UIA_EditControlTypeId || type == UIA_DocumentControlTypeId || type == UIA_ComboBoxControlTypeId, focus = prop_int(e, UIA_HasKeyboardFocusPropertyId, 0);
        bool keep = r.right - r.left > 3 && r.bottom - r.top > 3 && IntersectRect(&shown, &r, &l->room);
        // A page is a document too. Only one that can be written in is something to fill in.
        if (type == UIA_DocumentControlTypeId && prop_int(e, UIA_ValueIsReadOnlyPropertyId, 1)) {
            if (keep && size_of(shown) > size_of(l->page)) l->page = shown;
            keep = false;
        }
        if (type == UIA_TabItemControlTypeId && ++l->tabs > TABS && !prop_int(e, UIA_SelectionItemIsSelectedPropertyId, 0)) keep = false;
        if (keep && writes && !prop_int(e, UIA_IsPasswordPropertyId, 0)) prop_text(e, UIA_ValueValuePropertyId, value, NAME);
        if (keep && !name[0]) prop_text(e, UIA_HelpTextPropertyId, name, NAME);
        if (keep && !name[0] && !writes) {
            if (type != UIA_TextControlTypeId) { if (l->nameless < BARE) l->bare[l->nameless] = shown; l->nameless++; }
            keep = false;
        }
        size_t letters = wcslen(name);
        bool inner = l->holds && (type == UIA_HyperlinkControlTypeId || type == UIA_ButtonControlTypeId) && letters * 3 >= min(wcslen(l->last), 40) && !wcsncmp(name, l->last, min(letters, NAME - 4));
        if (keep && !inner && !wcscmp(name, l->last) && !writes) keep = false; // a picture and its title, one inside the other
        if (keep && type == UIA_TextControlTypeId) {
            if (g_read_count < READ) g_read[g_read_count++] = r;
            if (!wcsstr(l->last, name)) list_text(l, name, r);
            keep = false; // to be read, and not to be used
        }
        if (!keep) { IUIAutomationElement_Release(e); continue; }
        if (type == UIA_TabItemControlTypeId) { wchar_t *more = wcsstr(name, L" - Memory usage - "); if (!more) more = wcsstr(name, L" - High memory usage - "); if (more) *more = 0; } // Edge says it, and it changes all the time
        // The title of a link comes before it as a text of its own.
        if (l->line && name[0]) {
            char same[NAME * 4 + 8] = "text\t";
            desk_narrow(name, same + 5, sizeof same - 6);
            strcat(same, "\n");
            if (!strcmp(g_text + l->line, same)) { g_text_size = l->line; g_text[g_text_size] = 0; l->words--; }
        }
        l->line = 0;
        // An entry of a list on a page is often only the frame around a link. The link is what can be pressed.
        if (inner) {
            g_seen_count--;
            IUIAutomationElement_Release(g_seen[g_seen_count].at);
            g_text_size = l->item;
            g_text[g_text_size] = 0;
        }
        l->holds = type == UIA_ListItemControlTypeId || type == UIA_DataItemControlTypeId || type == UIA_TreeItemControlTypeId;
        l->item = g_text_size;
        wcscpy_s(l->last, NAME, name);
        Seen *s = &g_seen[g_seen_count++];
        *s = (Seen){ .at = e, .type = type, .where = r };
        wcscpy_s(s->name, NAME, name);
        say(kind);
        say("\t");
        say_wide(name);
        say("\t");
        say_wide(value);
        say("\t");
        int on = prop_int(e, UIA_ToggleToggleStatePropertyId, -1);
        if (type == UIA_CheckBoxControlTypeId || type == UIA_ButtonControlTypeId) { if (on == 1) say("on"); else if (on == 0) say("off"); }
        if (type == UIA_TabItemControlTypeId || type == UIA_RadioButtonControlTypeId || type == UIA_ListItemControlTypeId || type == UIA_TreeItemControlTypeId) if (prop_int(e, UIA_SelectionItemIsSelectedPropertyId, 0)) say("selected");
        if (!prop_int(e, UIA_IsEnabledPropertyId, 1)) say("greyed out");
        else if (focus && writes) say("cursor here");
        say("\n");
    }
    if (all) IUIAutomationElementArray_Release(all);
    if (top) IUIAutomationElement_Release(top);
}

// Something that only the picture shows. It has a place, and no more than that.
static void list_spot(const char *kind, const Words *what) {
    wchar_t name[NAME];
    clean(what->text, name, NAME);
    if (!name[0] || g_seen_count >= SEEN - ON_BAR) return;
    Seen *s = &g_seen[g_seen_count++];
    *s = (Seen){ .where = what->where };
    wcscpy_s(s->name, NAME, name);
    say(kind);
    say("\t");
    say_wide(name);
    say("\t\t\n");
}

// Whether the list has these words already, or they stand in a text somebody writes.
static bool listed(const Words *w, int count) {
    char text[NAME * 4];
    desk_narrow(w->text, text, sizeof text);
    if (strstr(g_text, text)) return true;
    for (int i = 0; i < count; i++) {
        const Seen *s = &g_seen[i];
        RECT part;
        if ((s->type == UIA_EditControlTypeId || s->type == UIA_DocumentControlTypeId) && IntersectRect(&part, &s->where, &w->where)) return true;
    }
    return false;
}

// What a window doesn't say about itself is read from a picture of it: words, and icons that were found there before. `shown`: the
// list is in use already.
static void list_drawn(HWND w, Listing *l, bool shown) {
    static Words found[DRAWN], read[DRAWN], bare[BARE];
    wchar_t app[64] = L"";
    desk_program(w, app);
    bool known = icons_any(app);
    Shot s;
    if ((!l->poor && !(known && l->nameless)) || IsIconic(w) || !picture_shot(w, &s)) return;
    int many = min(l->nameless, BARE), before = g_seen_count, named = 0;
    for (int i = 0; known && i < many; i++) {
        RECT r = l->bare[i];
        const wchar_t *name = icons_name(&s, app, (POINT){ (r.left + r.right) / 2, (r.top + r.bottom) / 2 });
        if (!name) continue;
        bare[named] = (Words){ .where = r };
        wcscpy_s(bare[named++].text, WORDS_LONG, name);
    }
    int icons = known ? icons_there(&s, app, found, DRAWN) : 0, words = l->poor ? words_read(&s, read, DRAWN) : 0;
    picture_drop(&s);
    if (shown) text_lock();
    for (int i = 0; i < named; i++) list_spot("icon", &bare[i]);
    l->nameless -= named;
    for (int i = 0; i < icons; i++) if (!listed(&found[i], before)) list_spot("icon", &found[i]);
    for (int i = 0; i < words; i++) if (wcslen(read[i].text) > 1 && !listed(&read[i], before)) list_spot("words", &read[i]);
    if (shown) text_free();
}

typedef struct { HWND main; DWORD thread; HWND found[4]; int count; } Popups;

// Menus and boxes that belong to the window, and are windows of their own.
static BOOL CALLBACK find_popup(HWND w, LPARAM arg) {
    Popups *p = (Popups *)arg;
    if (w == p->main) return FALSE; // from front to back: what comes now is behind it
    RECT r;
    wchar_t class[64] = L"";
    if (!IsWindowVisible(w) || GetWindowThreadProcessId(w, NULL) != p->thread || !GetWindowRect(w, &r) || r.right - r.left < 20 || r.bottom - r.top < 16) return TRUE;
    GetClassNameW(w, class, 64);
    if (GetWindow(w, GW_OWNER) != p->main && wcscmp(class, L"#32768") && !(GetWindowLongPtrW(w, GWL_STYLE) & WS_POPUP)) return TRUE;
    p->found[p->count++] = w;
    return p->count < 4;
}

typedef struct { int count; } Others;

static BOOL CALLBACK name_window(HWND w, LPARAM arg) {
    Others *o = (Others *)arg;
    wchar_t title[256] = L"", name[NAME];
    if (!desk_is_place(w) || GetWindow(w, GW_OWNER) || !GetWindowTextW(w, title, 256)) return TRUE;
    clean(title, name, NAME);
    if (!name[0]) return TRUE;
    if (o->count++) say("\t");
    say_wide(name);
    return o->count < WINDOWS;
}

static bool on_desktop(HWND w) {
    wchar_t class[64] = L"";
    GetClassNameW(w, class, 64);
    return !wcscmp(class, L"Progman") || !wcscmp(class, L"WorkerW");
}

static bool tells_time(const wchar_t *name) {
    for (const wchar_t *c = name; *c; c++) if (c > name && *c == L':' && c[-1] >= L'0' && c[-1] <= L'9' && c[1] >= L'0' && c[1] <= L'9') return true;
    return false;
}

// The programs and buttons on the taskbar, which belongs to no window. Its clock is left out, because it changes by itself. Reading
// it takes as long as reading a small window and it seldom changes, so what it had is kept.
static struct { Seen seen[ON_BAR]; int count; char text[BAR_TEXT]; size_t size; uint32_t windows; ULONGLONG at; } g_bar;

// True when it isn't what it was.
static bool read_taskbar(uint32_t windows) {
    static char text[sizeof g_bar.text];
    HWND bar = FindWindowW(L"Shell_TrayWnd", NULL);
    IUIAutomationCacheRequest *cache = bar && IsWindowVisible(bar) ? wanted() : NULL;
    IUIAutomationCondition *buttons = NULL;
    IUIAutomationElement *top = NULL;
    IUIAutomationElementArray *all = NULL;
    VARIANT v = { .vt = VT_I4, .lVal = UIA_ButtonControlTypeId };
    int count = 0;
    size_t size = 0;
    if (cache && SUCCEEDED(IUIAutomation2_CreatePropertyCondition(g_ui, UIA_ControlTypePropertyId, v, &buttons)) && SUCCEEDED(IUIAutomation2_ElementFromHandle(g_ui, bar, &top)) && top
        && SUCCEEDED(IUIAutomationElement_FindAllBuildCache(top, TreeScope_Descendants, buttons, cache, &all)) && all) IUIAutomationElementArray_get_Length(all, &count);
    for (int i = 0; i < g_bar.count; i++) IUIAutomationElement_Release(g_bar.seen[i].at);
    g_bar.count = 0;
    for (int i = 0; i < count && g_bar.count < ON_BAR; i++) {
        IUIAutomationElement *e = NULL;
        if (FAILED(IUIAutomationElementArray_GetElement(all, i, &e)) || !e) continue;
        wchar_t name[NAME];
        char line[NAME * 4 + 16] = "taskbar\t";
        RECT r = { 0 };
        prop_text(e, UIA_NamePropertyId, name, NAME);
        IUIAutomationElement_get_CachedBoundingRectangle(e, &r);
        if (!name[0] || tells_time(name) || r.right - r.left < 4 || r.bottom - r.top < 4) { IUIAutomationElement_Release(e); continue; }
        desk_narrow(name, line + 8, sizeof line - 12);
        strcat(line, "\t\t\n");
        size_t n = strlen(line);
        if (size + n >= sizeof text) { IUIAutomationElement_Release(e); break; }
        memcpy(text + size, line, n);
        size += n;
        Seen *s = &g_bar.seen[g_bar.count++];
        *s = (Seen){ .at = e, .type = UIA_ButtonControlTypeId, .where = r, .in = bar };
        wcscpy_s(s->name, NAME, name);
    }
    if (all) IUIAutomationElementArray_Release(all);
    if (top) IUIAutomationElement_Release(top);
    if (buttons) IUIAutomationCondition_Release(buttons);
    if (cache) IUIAutomationCacheRequest_Release(cache);
    bool other = size != g_bar.size || memcmp(text, g_bar.text, size);
    memcpy(g_bar.text, text, size);
    g_bar.size = size;
    g_bar.windows = windows;
    g_bar.at = GetTickCount64();
    return other;
}

// Letting go of a thing may ask the program it belongs to, and that one may be busy. So it's never done with the lock, for which the
// window of this app may be waiting.
static IUIAutomationElement *g_dropped[SEEN];
static int g_dropped_count;
static void drop_later(IUIAutomationElement *at) { if (at && g_dropped_count < SEEN) g_dropped[g_dropped_count++] = at; else if (at) IUIAutomationElement_Release(at); }
static void drop_now(void) { for (int i = 0; i < g_dropped_count; i++) IUIAutomationElement_Release(g_dropped[i]); g_dropped_count = 0; }

// Puts what the taskbar has behind what the window has, in place of what was there. With the lock when the list was shown already.
static void add_taskbar(void) {
    for (int i = g_in_window; i < g_seen_count; i++) drop_later(g_seen[i].at);
    g_seen_count = g_in_window;
    g_text_size = S->bar_text;
    g_text[g_text_size] = 0;
    if (g_bar.count && g_bar.seen[0].in == g_seen_in) return;
    for (int i = 0; i < g_bar.count && g_seen_count < SEEN; i++) {
        g_seen[g_seen_count] = g_bar.seen[i];
        IUIAutomationElement_AddRef(g_bar.seen[i].at);
        g_seen_count++;
    }
    memcpy(g_text + g_text_size, g_bar.text, g_bar.size);
    g_text_size += g_bar.size;
    g_text[g_text_size] = 0;
}

// First line: the title of the window in front, how many things in it have no name, and whether it says so little about itself
// that a picture is needed. Second: the titles of all open windows. Then what is in it, one per line.

// A reading that nobody asked for makes way as soon as there is something to do. The last whole list stays.
static bool g_own;
static bool makes_way(void) { return (g_own && desk_waits()) || desk_let_go(); }
static ULONGLONG g_read_from; // when the last whole reading began

// Only the menu that a right click opened is read, not the page behind it.
static bool g_only_menu;

// `early`: says so as soon as there is something to read, when the rest takes longer. False when it made way for a job.
static bool take_in(HWND w, bool early) {
    ULONGLONG from = GetTickCount64();
    wchar_t title[256] = L"", name[NAME];
    desk_looked();
    if (w) GetWindowTextW(w, title, 256);
    S = spare(w, title);
    forget(S);
    g_text[0] = 0;
    g_seen_in = w;
    wcscpy_s(S->title, 256, title);
    clean(on_desktop(w) ? L"Desktop" : title, name, NAME);
    say_wide(name);
    size_t count_at = g_text_size + 1;
    say("\t000\t0\n");
    size_t names_at = g_text_size;
    Others o = { 0 };
    EnumWindows(name_window, (LPARAM)&o);
    say("\n");
    uint32_t windows = sum(g_text + names_at, g_text_size - names_at);
    g_in_window = g_bare_count = g_read_count = 0;
    IUIAutomationCacheRequest *cache = w ? wanted() : NULL;
    IUIAutomationCondition *which = w ? useful() : NULL;
    if (cache && which) {
        Listing l = { 0 };
        Popups p = { .main = w, .thread = GetWindowThreadProcessId(w, NULL) };
        EnumWindows(find_popup, (LPARAM)&p);
        for (int i = 0; i < p.count && !makes_way(); i++) list_window(p.found[i], cache, which, &l);
        if (!g_only_menu && !makes_way()) list_window(w, cache, which, &l);
        if (makes_way()) {
            IUIAutomationCacheRequest_Release(cache);
            IUIAutomationCondition_Release(which);
            forget(S);
            as_shown();
            desk_again();
            return false;
        }
        // A browser has buttons of its own around a page that may say nothing. Every window has three to close it and the like.
        bool page = size_of(l.page) > size_of(l.room) / 4;
        int own = page ? 0 : max(0, g_seen_count - 3);
        for (int i = 0; page && i < g_seen_count; i++) {
            RECT r = g_seen[i].where;
            own += PtInRect(&l.page, (POINT){ (r.left + r.right) / 2, (r.top + r.bottom) / 2 });
        }
        g_bare_count = min(l.nameless, BARE);
        memcpy(g_bare, l.bare, sizeof g_bare);
        l.poor = !g_only_menu && ((own < 8 && l.words < 12) || l.nameless * 3 > own);
        if (l.poor) g_text[count_at + 4] = '1';
        for (int i = 2, n = min(l.nameless, 999); i >= 0; i--, n /= 10) g_text[count_at + (size_t)i] = (char)('0' + n % 10);
        if (early && l.poor && g_bar.at) {
            g_in_window = g_seen_count;
            S->bar_text = g_text_size;
            add_taskbar();
            show(S);
            desk_seen(true);
            text_lock(); // the words follow, and then the taskbar once more
            for (int i = g_in_window; i < g_seen_count; i++) drop_later(g_seen[i].at);
            g_seen_count = g_in_window;
            g_text_size = S->bar_text;
            g_text[g_text_size] = 0;
            text_free();
            drop_now();
        } else early = false;
        if (makes_way()) desk_again(); else if (!g_only_menu) list_drawn(w, &l, early);
        for (int i = 2, n = min(l.nameless, 999); i >= 0; i--, n /= 10) g_text[count_at + (size_t)i] = (char)('0' + n % 10);
    } else early = false;
    if (cache) IUIAutomationCacheRequest_Release(cache);
    if (which) IUIAutomationCondition_Release(which);
    if (!g_bar.at && !makes_way()) read_taskbar(windows);
    if (early) text_lock();
    g_in_window = g_seen_count;
    S->bar_text = g_text_size;
    add_taskbar();
    if (early) text_free();
    drop_now();
    S->windows = windows;
    show(S);
    g_read_from = from;
    return true;
}

// The taskbar changes when a window comes or goes, and now and then by itself.
static bool bar_old(void) { enum { BAR_MS = 3000 }; return S->windows != g_bar.windows || GetTickCount64() - g_bar.at > BAR_MS; }

static bool renew_taskbar(void) {
    bool other = read_taskbar(S->windows);
    if (other) { text_lock(); add_taskbar(); text_free(); drop_now(); }
    return other;
}

static void *pattern(IUIAutomationElement *e, PATTERNID id, const GUID *is);

// What is selected in the box or on the page that has the keyboard. Selecting something is no news of the screen, so this is asked
// for with every look, also when nothing else has to be read again. Line breaks are kept as 0x0b, because each thing has a line.
static void take_chosen(void) {
    static wchar_t text[CHOSEN + 1];
    static char out[sizeof g_chosen];
    IUIAutomationElement *e = NULL;
    IUIAutomationTextPattern *t = NULL;
    IUIAutomationTextRangeArray *all = NULL;
    IUIAutomationTextRange *one = NULL;
    BSTR got = NULL;
    BOOL secret = FALSE;
    int n = 0;
    if (SUCCEEDED(IUIAutomation2_GetFocusedElement(g_ui, &e)) && e) IUIAutomationElement_get_CurrentIsPassword(e, &secret);
    if (e && !secret) t = pattern(e, UIA_TextPatternId, &IS_TEXT);
    if (t && SUCCEEDED(IUIAutomationTextPattern_GetSelection(t, &all)) && all && SUCCEEDED(IUIAutomationTextRangeArray_GetElement(all, 0, &one)) && one) IUIAutomationTextRange_GetText(one, CHOSEN, &got);
    for (const wchar_t *c = got; c && *c && n < CHOSEN; c++) {
        if (*c == L'\r' && c[1] == L'\n') continue;
        text[n++] = *c == L'\r' || *c == L'\n' ? 0x0b : *c < 32 || *c == 0xfffc ? L' ' : *c;
    }
    if (n && (text[n - 1] & 0xfc00) == 0xd800) n--; // half of a character
    text[n] = 0;
    desk_narrow(text, out, sizeof out);
    text_lock();
    memcpy(g_chosen, out, sizeof out);
    text_free();
    if (got) SysFreeString(got);
    if (one) IUIAutomationTextRange_Release(one);
    if (all) IUIAutomationTextRangeArray_Release(all);
    if (t) IUIAutomationTextPattern_Release(t);
    if (e) IUIAutomationElement_Release(e);
}

static HWND looked_at(void) {
    HWND w = GetForegroundWindow();
    return w && on_desktop(w) ? w : desk_place();
}

// The list of this window from when it was in front the last time.
static Scene *kept(HWND w, const wchar_t *title) {
    Scene *best = NULL;
    for (int i = 0; i < SCENES; i++) {
        Scene *s = &g_scenes[i];
        if (s != g_shown && s->in == w && !wcscmp(s->title, title) && (!best || s->at > best->at)) best = s;
    }
    return best;
}

bool see_again(bool anyway) {
    wchar_t title[256] = L"";
    if (!ready()) return false;
    as_shown();
    HWND w = looked_at();
    if (w) GetWindowTextW(w, title, 256);
    bool other = g_seen_in != w || wcscmp(S->title, title);
    Scene *back = other && w ? kept(w, title) : NULL;
    if (back) {
        text_lock();
        S = back;
        add_taskbar();
        text_free();
        drop_now();
        show(S);
        desk_seen(true);
    }
    uint32_t before = sum(g_text, g_text_size);
    g_own = true;
    bool whole = take_in(w, other && !back);
    g_own = false;
    if (!whole) { if (anyway) desk_seen(false); return true; }
    bool news = sum(g_text, g_text_size) != before;
    if (news || anyway) desk_seen(other && !back);
    if (bar_old() && !desk_waits() && renew_taskbar()) { desk_seen(false); news = true; }
    return news;
}

static BOOL CALLBACK web_inside(HWND w, LPARAM arg) {
    wchar_t class[64] = L"";
    GetClassNameW(w, class, 64);
    if (wcsncmp(class, L"Chrome_", 7) && wcsncmp(class, L"Mozilla", 7)) return TRUE;
    *(bool *)arg = true;
    return FALSE;
}

// Whether a browser draws it, or a part of it.
static bool is_web(HWND w) {
    bool web = false;
    if (w && web_inside(w, (LPARAM)&web)) EnumChildWindows(w, web_inside, (LPARAM)&web);
    return web;
}

// What tells one page from another: the title, and unless `title` is all that counts, everything that can be pressed or written in.
// What is written there and plain text don't count, because a clock changes all the time and a form shows what was just typed.
static uint32_t page_sum(const Scene *of, bool title) {
    const char *line = of->text, *end = of->text + of->text_size;
    const char *tab = memchr(line, '\t', of->text_size);
    uint32_t h = sum(line, tab ? (size_t)(tab - line) : 0);
    for (int i = 0; !title && line < end; i++) {
        const char *stop = memchr(line, '\n', (size_t)(end - line));
        if (!stop) stop = end;
        const char *value = memchr(line, '\t', (size_t)(stop - line));
        value = value ? memchr(value + 1, '\t', (size_t)(stop - value - 1)) : NULL; // text has none
        const char *state = value ? memchr(value + 1, '\t', (size_t)(stop - value - 1)) : NULL;
        if (i > 1 && value && strncmp(line, "taskbar", 7)) {
            h = h * 31 + sum(line, (size_t)(value - line));
            if (state && state + 1 < stop && strncmp(state + 1, "cursor", 6)) h = h * 31 + sum(state, (size_t)(stop - state));
        }
        line = stop + 1;
    }
    return h;
}

// Whether a word goes on here. Curly quotes and dashes are three bytes that begin with these two.
static bool in_word(const char *s) {
    char c = *s, low = (char)(c | 32);
    return (c & 0x80) ? !((uint8_t)c == 0xe2 && (uint8_t)s[1] == 0x80) : (c >= '0' && c <= '9') || (low >= 'a' && low <= 'z');
}

// The next letter or number of a name in small letters, 1 for whatever stands between two words, 0 at the end.
static int letter_of(const char **s) {
    if (in_word(*s)) { char c = *(*s)++; return c >= 'A' && c <= 'Z' ? c | 32 : (uint8_t)c; }
    while (**s && **s != '\t' && **s != '\n' && !in_word(*s)) *s += (uint8_t)**s == 0xe2 ? 3 : 1;
    return in_word(*s) ? 1 : 0;
}

// Whether something in the list that can be used has these words in its name.
static bool lists(const wchar_t *next) {
    char want[NAME * 4];
    desk_narrow(next, want, sizeof want);
    const char *line = g_text;
    for (int i = 0; line && *line; i++) {
        const char *name = strchr(line, '\t'), *end = strchr(line, '\n');
        if (i > 1 && name && (!end || name < end) && strncmp(line, "text\t", 5)) {
            for (const char *at = ++name; *at && *at != '\t' && *at != '\n';) {
                const char *a = at, *b = want;
                int x, y;
                do { x = letter_of(&a); y = letter_of(&b); } while (y && x == y);
                if (!y && x <= 1) return true;
                while (letter_of(&at) > 1) {} // to the next word
            }
        }
        line = end ? end + 1 : NULL;
    }
    return false;
}

// How it looked before the last step, because by the time somebody asks for a look, the screen may have been read again already.
static uint32_t g_step_text, g_step_page[2];
static ULONGLONG g_step_end;
static bool g_stepped;

// From any thread. The list that is shown is never written to.
void see_step(void) {
    if (!g_ui) return;
    text_lock();
    g_step_text = sum(g_shown->text, g_shown->text_size);
    g_step_page[0] = page_sum(g_shown, false);
    g_step_page[1] = page_sum(g_shown, true);
    g_stepped = true;
    text_free();
}

void see_stepped(void) { g_step_end = GetTickCount64(); }

// Whether the list was read after the last step, and nothing has changed since.
static bool is_new(void) { return g_text_size && g_read_from > g_step_end && g_seen_in == looked_at() && desk_known(g_seen_in); }

static volatile bool g_menu_due; // the last thing done was a right click

// Waits for this in the menu that comes now. In a browser that is a window of its own with a few lines, while the page behind it may
// take a second to read, and nothing on that page changes.
static bool in_menu(const wchar_t *next, ULONGLONG begin) {
    enum { MENU_MS = 900 };
    bool there = false;
    while (!there && GetTickCount64() - begin < MENU_MS) {
        HWND w = looked_at();
        Popups p = { .main = w, .thread = GetWindowThreadProcessId(w, NULL) };
        EnumWindows(find_popup, (LPARAM)&p);
        if (p.count) {
            g_only_menu = true;
            take_in(w, false);
            g_only_menu = false;
            desk_again(); // the rest of the window isn't in it
            there = lists(next);
        }
        if (!there && !desk_rest(15)) break;
    }
    return there;
}

// Looks until the thing that is needed next is there. Nobody has to wait for the rest of a page.
static uint32_t see_until(const wchar_t *next, bool had, ULONGLONG begin) {
    enum { PAGE_MS = 1500, SHOWS_MS = 400, OFTEN_MS = 120 };
    // It was there before, so it says nothing about whether the step has been taken in.
    if (had) {
        if (is_web(looked_at())) return CTL_FAILED;
        if (!desk_calm(120, 50)) return CTL_STOPPED;
    }
    for (ULONGLONG last = 0, news = begin;;) {
        ULONGLONG now = GetTickCount64();
        if (desk_changed() || now - last >= OFTEN_MS) {
            if (desk_changed()) news = now;
            if (last || !is_new()) take_in(looked_at(), false);
            bool there = lists(next);
            if (there) return CTL_OK;
            last = GetTickCount64();
        }
        now = GetTickCount64();
        if (had || now - begin >= PAGE_MS || (now - news >= SHOWS_MS && !is_web(g_seen_in))) return CTL_FAILED;
        if (!desk_rest(15)) return CTL_STOPPED;
    }
}

static uint32_t look(int32_t how, const wchar_t *next, bool had) {
    static HWND bare; // there is little in this window, and it was waited for before
    enum { PAGE_MS = 1500, SHOWS_MS = 300 };
    bool after = how == 1 || how == 3 || how == 4, settle = after && !desk_reports(); // something was done
    if (!ready()) return CTL_FAILED;
    as_shown();
    if (how == 2 && g_text_size && g_seen_in == looked_at() && desk_known(g_seen_in)) return CTL_OK;
    ULONGLONG begin = GetTickCount64();
    uint32_t before = 0, last = sum(g_text, g_text_size), page = page_sum(S, how == 4);
    if (after && g_stepped) { last = g_step_text; page = g_step_page[how == 4]; }
    g_stepped = false;
    bool menu = after && g_menu_due;
    if (after) g_menu_due = false;
    if (menu && next[0] && is_web(looked_at()) && in_menu(next, begin)) return CTL_OK;
    if (after && next[0]) {
        uint32_t found = see_until(next, had, begin);
        if (found != CTL_FAILED) return found;
    }
    if (after && desk_same()) { take_in(looked_at(), false); return CTL_OK; }
    if (after && !desk_settle()) return CTL_STOPPED;
    if (!next[0]) begin = GetTickCount64();
    bool waited = false;
    for (int i = 0;; i++) {
        take_in(looked_at(), false);
        if (desk_let_go()) return CTL_STOPPED;
        if (bar_old()) renew_taskbar();
        uint32_t now = sum(g_text, g_text_size);
        int found = g_in_window;
        bool other = page_sum(S, how == 4) != page;
        ULONGLONG spent = GetTickCount64() - begin;
        // Browsers and the programs built from them only describe their pages once somebody asks, and need a moment for it.
        // Any other window may still be opening, and many just have little in them.
        bool little = found < 14 && g_seen_in != bare, web = (little || after) && is_web(g_seen_in), thin = little && spent < (web ? 1500 : 400);
        if (little && !thin && !web) bare = g_seen_in;
        // A page from the web takes a while to come, and until then the one before is still there. Other windows show at once what a
        // step does, so when nothing has changed after a moment nothing will.
        bool comes = web && how != 3, late = after && (comes ? !other && spent < PAGE_MS : now == last && spent < SHOWS_MS);
        if (late || (waited && comes && other)) { // once it is there, the rest of it follows
            waited = late;
            if (!desk_settle()) return CTL_STOPPED;
            continue;
        }
        if ((!settle && !thin) || (i && now == before && !thin) || spent > 4000) return CTL_OK;
        before = now;
        for (int k = 0; k < 9; k++) if (!desk_rest(20) || desk_let_go()) return CTL_STOPPED;
    }
}

uint32_t see_look(int32_t how, const wchar_t *next, bool had) {
    uint32_t went = look(how, next, had);
    if (went == CTL_OK && !next[0]) take_chosen();
    return went;
}

// The places come last, in a line of their own, so that a window that only moved still reads the same up to there.
uint64_t ctl_sight(uint8_t *out, size_t cap) {
    static char where[SEEN * 28 + 16];
    text_lock();
    const Scene *now = g_shown;
    int k = snprintf(where, sizeof where, "places");
    for (int i = 0; i < now->seen_count; i++) {
        RECT r = now->seen[i].where;
        k += snprintf(where + k, sizeof where - (size_t)k, "\t%ld %ld %ld %ld", (long)r.left, (long)r.top, (long)(r.right - r.left), (long)(r.bottom - r.top));
    }
    static const char CHOSE[] = "selected\t";
    size_t chosen = strlen(g_chosen), more = chosen ? chosen + sizeof CHOSE : 0, n = now->text_size + more + (size_t)k; // with a line break
    if (n <= cap) {
        memcpy(out, now->text, now->text_size);
        out += now->text_size;
        if (more) { memcpy(out, CHOSE, sizeof CHOSE - 1); memcpy(out + sizeof CHOSE - 1, g_chosen, chosen); out[more - 1] = '\n'; }
        memcpy(out + more, where, (size_t)k);
        g_told = g_shown;
    }
    text_free();
    return n;
}

static void *pattern(IUIAutomationElement *e, PATTERNID id, const GUID *is) {
    IUnknown *some = NULL;
    void *p = NULL;
    if (SUCCEEDED(IUIAutomationElement_GetCurrentPattern(e, id, &some)) && some) {
        if (FAILED(IUnknown_QueryInterface(some, is, &p))) p = NULL;
        IUnknown_Release(some);
    }
    return p;
}

static bool invoke(IUIAutomationElement *e) {
    IUIAutomationInvokePattern *p = pattern(e, UIA_InvokePatternId, &IS_INVOKE);
    bool ok = p && SUCCEEDED(IUIAutomationInvokePattern_Invoke(p));
    if (p) IUIAutomationInvokePattern_Release(p);
    return ok;
}

static bool toggle(IUIAutomationElement *e) {
    IUIAutomationTogglePattern *p = pattern(e, UIA_TogglePatternId, &IS_TOGGLE);
    bool ok = p && SUCCEEDED(IUIAutomationTogglePattern_Toggle(p));
    if (p) IUIAutomationTogglePattern_Release(p);
    return ok;
}

static bool choose(IUIAutomationElement *e) {
    IUIAutomationSelectionItemPattern *p = pattern(e, UIA_SelectionItemPatternId, &IS_CHOICE);
    bool ok = p && SUCCEEDED(IUIAutomationSelectionItemPattern_Select(p));
    if (p) IUIAutomationSelectionItemPattern_Release(p);
    return ok;
}

static bool open_up(IUIAutomationElement *e) {
    IUIAutomationExpandCollapsePattern *p = pattern(e, UIA_ExpandCollapsePatternId, &IS_OPENING);
    bool ok = p && SUCCEEDED(IUIAutomationExpandCollapsePattern_Expand(p));
    if (p) IUIAutomationExpandCollapsePattern_Release(p);
    return ok;
}

// Something else lies where the thing to click was.
static bool g_lost;

// The overlay reports its actual travel time. Headless tools get a bounded wait for the first frame.
static volatile LONG g_aim_x, g_aim_y, g_travel;
void ctl_arrival(int32_t x, int32_t y, uint32_t ms) {
    if (g_aim_x == x && g_aim_y == y) InterlockedCompareExchange(&g_travel, (LONG)min(ms, 450u), -1);
}

static bool show_press(POINT at) {
    HWND front = GetForegroundWindow();
    ULONGLONG started = GetTickCount64();
    InterlockedExchange(&g_aim_x, at.x);
    InterlockedExchange(&g_aim_y, at.y);
    InterlockedExchange(&g_travel, -1);
    desk_spot(at.x, at.y, CTL_SPOT_PRESS);
    while (g_travel < 0 && GetTickCount64() - started < 80) {
        if (!desk_rest(5)) return false;
    }
    LONG ms = InterlockedExchange(&g_travel, -2);
    ULONGLONG end = GetTickCount64() + (ms > 0 ? (DWORD)ms : 0);
    do {
        if (!desk_rest(5) || front != GetForegroundWindow() || person_ago() <= GetTickCount64() - started) return false;
    } while (GetTickCount64() < end);
    return true;
}

static bool lies_at(const Seen *s, POINT at);

// Validate again after the glide. Never restore an old mouse location over a user's own movement.
static bool click_spot(POINT at, HWND in_window, const Seen *item) {
    HWND front = GetForegroundWindow(), under = GetAncestor(WindowFromPoint(at), GA_ROOT);
    if (!under || GetWindowThreadProcessId(under, NULL) != GetWindowThreadProcessId(in_window, NULL)) return false;
    ULONGLONG began = GetTickCount64();
    if (!hands_glide(at)) return false;
    if (item && item->at && !item->in && !lies_at(item, at)) { g_lost = true; return false; }
    POINT actual;
    if (front != GetForegroundWindow() || under != GetAncestor(WindowFromPoint(at), GA_ROOT)
        || !GetCursorPos(&actual) || actual.x != at.x || actual.y != at.y
        || person_ago() <= GetTickCount64() - began || !desk_rest(0)) return false;
    if (!hands_button(0, true)) return false;
    bool ok = desk_rest(36);
    return hands_button(0, false) && ok;
}

// Whether one of these is in the other, as text is in a link and a link in a page.
static bool within(IUIAutomationTreeWalker *walk, IUIAutomationElement *what, IUIAutomationElement *of, int up) {
    IUIAutomationElement *at = what, *next;
    BOOL same = FALSE;
    IUIAutomationElement_AddRef(at);
    for (int i = 0; at && i < up; i++) {
        if (SUCCEEDED(IUIAutomation2_CompareElements(g_ui, at, of, &same)) && same) break;
        if (FAILED(IUIAutomationTreeWalker_GetParentElement(walk, at, &next))) next = NULL;
        IUIAutomationElement_Release(at);
        at = next;
    }
    if (at) IUIAutomationElement_Release(at);
    return same;
}

// Whether that thing is what lies at that spot. A page that has gone still says where its links were, and another page is there now.
static bool lies_at(const Seen *s, POINT at) {
    IUIAutomationTreeWalker *walk = NULL;
    IUIAutomationElement *e = NULL;
    BSTR name = NULL;
    wchar_t called[NAME] = L"";
    if (FAILED(IUIAutomation2_ElementFromPoint(g_ui, at, &e)) || !e) return true;
    if (SUCCEEDED(IUIAutomationElement_get_CurrentName(e, &name)) && name) clean(name, called, NAME);
    SysFreeString(name);
    bool there = (called[0] && !wcscmp(called, s->name)) || FAILED(IUIAutomation2_get_RawViewWalker(g_ui, &walk)) || !walk || within(walk, e, s->at, 8) || within(walk, s->at, e, 40);
    if (walk) IUIAutomationTreeWalker_Release(walk);
    IUIAutomationElement_Release(e);
    return there;
}

static bool click_at(const Seen *s) {
    RECT r = s->where;
    if (s->at) IUIAutomationElement_get_CurrentBoundingRectangle(s->at, &r);
    POINT at = { (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
    g_lost = r.right > r.left && s->at && !s->in && !lies_at(s, at);
    return r.right > r.left && !g_lost && click_spot(at, s->in ? s->in : g_seen_in, s);
}

// The thing with this number, if it's still the one that was seen.
static Seen *still(int32_t n, const wchar_t *name) {
    if (n < 1 || n > g_seen_count) return NULL;
    Seen *s = &g_seen[n - 1];
    CONTROLTYPEID type = 0;
    if (s->at && (FAILED(IUIAutomationElement_get_CurrentControlType(s->at, &type)) || type != s->type)) return NULL;
    return !name || !name[0] || !wcscmp(name, s->name) ? s : NULL;
}

static bool point_at(IUIAutomationElement *e) { // puts the keyboard there
    BOOL there = FALSE;
    if (FAILED(IUIAutomationElement_SetFocus(e))) return false;
    for (int i = 0; i < 20 && !there; i++) {
        if (!desk_rest(15)) return false;
        IUIAutomationElement_get_CurrentHasKeyboardFocus(e, &there);
    }
    return there;
}

// Where it is now, which isn't where it was seen when the page has moved since.
static RECT place_of(const Seen *s) {
    RECT r = s->where, now;
    if (s->at && SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(s->at, &now)) && now.right > now.left) r = now;
    return r;
}

// Where writing begins: at the left, in the middle of a field and at the top of a page.
static POINT begin_of(RECT r) {
    LONG tall = r.bottom - r.top;
    return (POINT){ r.left + min(24, (r.right - r.left) / 2), tall > 120 ? r.top + 28 : r.top + tall / 2 };
}

bool see_caret(POINT *at) {
    IUIAutomationElement *e = NULL;
    RECT r = { 0 };
    if (!ready() || FAILED(IUIAutomation2_GetFocusedElement(g_ui, &e)) || !e) return false;
    bool ok = SUCCEEDED(IUIAutomationElement_get_CurrentBoundingRectangle(e, &r)) && r.right > r.left && r.bottom > r.top;
    IUIAutomationElement_Release(e);
    *at = begin_of(r);
    return ok;
}

// Whether the keyboard is in something that is written in.
bool see_writes(void) {
    IUIAutomationElement *e = NULL;
    CONTROLTYPEID type = 0;
    if (!ready() || FAILED(IUIAutomation2_GetFocusedElement(g_ui, &e)) || !e) return false;
    IUIAutomationElement_get_CurrentControlType(e, &type);
    IUIAutomationElement_Release(e);
    return type == UIA_EditControlTypeId || type == UIA_DocumentControlTypeId || type == UIA_ComboBoxControlTypeId;
}

uint32_t see_press(int32_t n, const wchar_t *name) {
    as_told();
    Seen *s = still(n, name);
    if (!s) return CTL_GONE;
    if (s->in) { // on the taskbar, which is always in front
        desk_spot((s->where.left + s->where.right) / 2, (s->where.top + s->where.bottom) / 2, CTL_SPOT_PRESS);
        return click_at(s) ? CTL_OK : CTL_FAILED;
    }
    if (desk_protected(g_seen_in)) return CTL_PROTECTED;
    if (GetAncestor(g_seen_in, GA_ROOT) != GetForegroundWindow() && !on_desktop(g_seen_in) && !desk_front(g_seen_in)) return CTL_FAILED;
    RECT r = place_of(s);
    POINT center = { (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
    if (s->at) {
        if (!show_press(center)) return CTL_STOPPED;
        if (still(n, name) != s) return CTL_GONE;
        RECT now = place_of(s);
        if (!PtInRect(&now, center)) return CTL_GONE;
    } else desk_spot(center.x, center.y, CTL_SPOT_PRESS);
    bool ok = false;
    g_lost = false;
    if (!s->at) {
        wchar_t app[64] = L"";
        desk_program(g_seen_in, app);
        icons_used(app, s->name);
        return click_at(s) ? CTL_OK : CTL_FAILED;
    }
    switch (s->type) {
        case UIA_EditControlTypeId: case UIA_DocumentControlTypeId: ok = point_at(s->at) || click_at(s); break;
        case UIA_CheckBoxControlTypeId: ok = toggle(s->at) || invoke(s->at) || click_at(s); break;
        case UIA_TabItemControlTypeId: case UIA_RadioButtonControlTypeId: ok = choose(s->at) || invoke(s->at) || click_at(s); break;
        case UIA_ComboBoxControlTypeId: ok = open_up(s->at) || point_at(s->at) || click_at(s); break;
        default: ok = invoke(s->at) || toggle(s->at) || open_up(s->at) || choose(s->at) || click_at(s);
    }
    return ok ? CTL_OK : g_lost ? CTL_GONE : CTL_FAILED;
}

uint32_t see_fill(int32_t n, const wchar_t *text) {
    static const WORD ALL[] = { VK_CONTROL, 'A' };
    as_told();
    Seen *s = still(n, NULL);
    if (!s || !s->at || s->in) return CTL_GONE;
    if (desk_protected(g_seen_in)) return CTL_PROTECTED;
    if (!desk_front(g_seen_in) || !desk_hands_off()) return CTL_FAILED;
    POINT at = begin_of(place_of(s));
    desk_spot(at.x, at.y, CTL_SPOT_WRITE);
    if (!point_at(s->at)) { // some fields only take the keyboard after a click
        if (!click_at(s) || !desk_rest(80)) return CTL_FAILED;
    }
    if (!desk_press(ALL, 2) || !desk_rest(30) || !desk_write(text)) return CTL_FAILED;
    return CTL_OK;
}

uint32_t see_picture(int32_t how) {
    HWND w = looked_at();
    if (!w && how == 2) w = GetDesktopWindow();
    return w ? picture_take(w, how == 1, how == 2) : CTL_NO_WINDOW;
}

// ---- Numbers on everything ----

// Whether two boxes are the same thing to somebody who wants to press it: a button and the icon in it.
static bool same_place(RECT a, RECT b) {
    RECT part;
    LONG x = size_of(a), y = size_of(b);
    return IntersectRect(&part, &a, &b) && size_of(part) * 2 > min(x, y) && max(x, y) < 6 * min(x, y);
}

static void add_number(RECT r, const wchar_t *name) {
    if (g_numbers_count == NUMBERS || r.right - r.left < 4 || r.bottom - r.top < 4) return;
    for (int i = 0; i < g_numbers_count; i++) if (same_place(g_numbers[i].where, r)) return;
    g_numbers[g_numbers_count].where = r;
    wcscpy_s(g_numbers[g_numbers_count++].name, NAME, name);
}

// What only the picture shows. Where the window says much about itself only what looks like an icon counts, or every word would.
static void add_shapes(HWND w) {
    Shot s;
    Shape *all = malloc(NUMBERS * 4 * sizeof *all);
    if (!all || !picture_shot(w, &s)) { free(all); return; }
    int n = shapes_find(s.pixels, (size_t)s.wide * (size_t)s.high * 4, s.wide, s.high, false, all, NUMBERS * 4), named = g_numbers_count;
    for (int i = 0; i < n; i++) {
        RECT r = { s.room.left + all[i].left, s.room.top + all[i].top, s.room.left + all[i].right, s.room.top + all[i].bottom }, part;
        LONG wide = r.right - r.left, high = r.bottom - r.top;
        bool text = false, inside = false;
        if (max(wide, high) < 10 || (named > 12 && (max(wide, high) > 72 || wide > 3 * high || high > 3 * wide))) continue;
        for (int k = 0; k < g_read_count && !text; k++) text = IntersectRect(&part, &g_read[k], &r);
        // An icon in a button, and a letter in a word.
        for (int k = 0; k < g_numbers_count && !inside; k++) inside = IntersectRect(&part, &g_numbers[k].where, &r) && EqualRect(&part, &r) && size_of(g_numbers[k].where) < 20000;
        if (!text && !inside) add_number(r, L"");
    }
    picture_drop(&s);
    free(all);
}

static int in_order(const void *a, const void *b) { // line by line, as people read
    const RECT *x = a, *y = b; // the place comes first in each of them
    LONG up = (x->top + x->bottom) / 2 / 24, down = (y->top + y->bottom) / 2 / 24;
    return up != down ? (up > down) - (up < down) : (x->left > y->left) - (x->left < y->left);
}

uint32_t see_numbers(void) {
    if (!ready()) return CTL_FAILED;
    as_shown();
    HWND w = looked_at();
    if (!(g_text_size && g_seen_in == w && desk_known(w))) take_in(w, false);
    text_lock();
    g_numbers_count = 0;
    for (int i = 0; i < g_in_window; i++) add_number(g_seen[i].where, g_seen[i].name);
    for (int i = 0; i < g_bare_count; i++) add_number(g_bare[i], L"");
    if (w && !IsIconic(w)) add_shapes(w);
    int in_window = g_numbers_count;
    qsort(g_numbers, (size_t)in_window, sizeof *g_numbers, in_order);
    for (int i = g_in_window; i < g_seen_count; i++) add_number(g_seen[i].where, g_seen[i].name); // the taskbar comes last
    int found = g_numbers_count;
    Shot s;
    if (w && !IsIconic(w) && picture_shot(w, &s)) {
        for (int i = 0; i < found; i++) {
            RECT r = g_numbers[i].where;
            bool in = i < in_window && r.left >= s.room.left && r.top >= s.room.top && r.right <= s.room.right && r.bottom <= s.room.bottom;
            g_numbers[i].colour = in ? (int32_t)shapes_colour(s.pixels, (size_t)s.wide * (size_t)s.high * 4, s.wide, s.high, &(Shape){ r.left - s.room.left, r.top - s.room.top, r.right - s.room.left, r.bottom - s.room.top }) : -1;
        }
        picture_drop(&s);
    } else for (int i = 0; i < found; i++) g_numbers[i].colour = -1;
    text_free();
    return found ? CTL_OK : CTL_NOT_THERE;
}

uint64_t ctl_numbers(uint8_t *out, size_t cap) {
    uint64_t size = 0;
    text_lock();
    for (int i = 0; i < g_numbers_count; i++) {
        char line[NAME * 4 + 64], name[NAME * 4];
        RECT r = g_numbers[i].where;
        desk_narrow(g_numbers[i].name, name, sizeof name);
        size_t n = (size_t)snprintf(line, sizeof line, "%ld\t%ld\t%ld\t%ld\t%s\t%d\n", r.left, r.top, r.right - r.left, r.bottom - r.top, name, g_numbers[i].colour);
        if (size + n <= cap) memcpy(out + size, line, n);
        size += n;
    }
    text_free();
    return size;
}

static bool number_at(int32_t n, POINT *at) { // from 0
    if (n < 0 || n >= g_numbers_count) return false;
    RECT r = g_numbers[n].where;
    *at = (POINT){ (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
    return true;
}

// ---- What a picture showed ----

// A model that looks at a picture points beside small things now and then. When there is nothing where it points, and an icon or a
// button right beside it, that is what it meant.
static POINT aimed(POINT at) {
    enum { ROOM = 160, REACH = 20, LARGEST = 120 };
    RECT r = { at.x - ROOM, at.y - ROOM, at.x + ROOM, at.y + ROOM };
    MONITORINFO m = { .cbSize = sizeof m };
    if (!GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &m) || !IntersectRect(&r, &r, &m.rcMonitor)) return at;
    int wide = r.right - r.left, high = r.bottom - r.top, x = at.x - r.left, y = at.y - r.top;
    uint8_t *p = malloc((size_t)wide * (size_t)high * 4);
    if (p && live_copy(r, p, 0, NULL) && shapes_aim(p, (size_t)wide * (size_t)high * 4, wide, high, REACH, LARGEST, &x, &y)) at = (POINT){ r.left + x, r.top + y };
    free(p);
    return at;
}

uint32_t see_at(int32_t spot, wchar_t *name, int cap) {
    IUIAutomationElement *e = NULL;
    BSTR text = NULL;
    bool whole;
    POINT at;
    if (!ready() || (spot < 0 ? !number_at(-1 - spot, &at) : !picture_of(&whole))) return CTL_GONE;
    if (spot >= 0) at = aimed(picture_spot(spot));
    if (SUCCEEDED(IUIAutomation2_ElementFromPoint(g_ui, at, &e)) && e) {
        if (SUCCEEDED(IUIAutomationElement_get_CurrentName(e, &text)) && text) clean(text, name, cap);
        SysFreeString(text);
        IUIAutomationElement_Release(e);
    }
    return CTL_OK;
}

// The window a spot in the last picture belongs to, once it is in front. An answer other than CTL_OK when it can't be.
static uint32_t reach(POINT at, HWND *in_window) {
    bool whole;
    HWND w = picture_of(&whole);
    if (whole) { // it may be in any window, or on the taskbar
        HWND under = GetAncestor(WindowFromPoint(at), GA_ROOT);
        DWORD pid = 0;
        RECT r;
        if (under) GetWindowThreadProcessId(under, &pid);
        // This program's own windows aren't in the picture where they lie over the one in front.
        if (pid != GetCurrentProcessId()) w = under;
        else if (!GetWindowRect(w, &r) || !PtInRect(&r, at)) return CTL_GONE;
    }
    if (!w || !IsWindow(w)) return CTL_GONE;
    if (desk_protected(w)) return CTL_PROTECTED;
    *in_window = w;
    if (whole && !desk_is_place(w)) return CTL_OK; // the taskbar, the desktop or a menu: it has no window to bring to the front
    return on_desktop(w) || desk_front(w) ? CTL_OK : CTL_FAILED;
}

uint32_t see_touch(int32_t spot, const wchar_t *name) {
    POINT at = aimed(picture_spot(spot));
    HWND w = NULL;
    uint32_t ok = reach(at, &w);
    if (ok != CTL_OK) return ok;
    desk_spot(at.x, at.y, CTL_SPOT_PRESS);
    wchar_t app[64] = L"";
    Shot s;
    desk_program(w, app);
    if (desk_is_place(w) && picture_shot(w, &s)) { icons_learn(&s, app, at, name); picture_drop(&s); }
    return click_spot(at, w, NULL) ? CTL_OK : CTL_FAILED;
}

// Where one end of a grip is: something from the last look, or a spot in the last picture.
static uint32_t end_of(int32_t n, const wchar_t *name, POINT *at, HWND *in_window) {
    if (n < 0) { *at = picture_spot(-1 - n); return reach(*at, in_window); }
    if (n >= FIRST_NUMBER) {
        if (!number_at(n - FIRST_NUMBER, at)) return CTL_GONE;
        HWND w = GetAncestor(WindowFromPoint(*at), GA_ROOT);
        if (!w) return CTL_GONE;
        if (desk_protected(w)) return CTL_PROTECTED;
        *in_window = w;
        return !desk_is_place(w) || desk_front(w) ? CTL_OK : CTL_FAILED;
    }
    Seen *s = still(n, name);
    if (!s) return CTL_GONE;
    RECT r = place_of(s);
    *at = (POINT){ (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
    *in_window = s->in ? s->in : g_seen_in;
    if (s->in || on_desktop(g_seen_in)) return CTL_OK;
    if (desk_protected(g_seen_in)) return CTL_PROTECTED;
    return desk_front(g_seen_in) ? CTL_OK : CTL_FAILED;
}

uint32_t see_grip(const wchar_t *name, const wchar_t *what) {
    int32_t n[4] = { 0 };
    POINT at = { 0 }, to = { 0 };
    HWND w = NULL, other = NULL;
    wchar_t *next = (wchar_t *)what;
    as_told();
    for (int i = 0; i < 4; i++) n[i] = (int32_t)wcstol(next, &next, 10);
    uint32_t ok = end_of(n[1], name, &at, &w);
    if (ok == CTL_OK && n[0] == CTL_GRIP_DRAG) { ok = end_of(n[2], NULL, &to, &other); if (ok == CTL_OK && other != w && n[1] > 0) ok = end_of(n[1], name, &at, &w); }
    if (ok != CTL_OK) return ok;
    if (n[1] < 0 && (n[0] <= CTL_GRIP_MIDDLE || n[0] == CTL_GRIP_HOLD)) at = aimed(at);
    HWND under = GetAncestor(WindowFromPoint(at), GA_ROOT);
    if (!under || GetWindowThreadProcessId(under, NULL) != GetWindowThreadProcessId(w, NULL)) return CTL_GONE; // something lies over it
    if (!desk_hands_off()) return CTL_FAILED;
    desk_spot(at.x, at.y, CTL_SPOT_PRESS);
    if (n[0] == CTL_GRIP_RIGHT) g_menu_due = true;
    return hands_grip(n[0], at, to, n[3]);
}
