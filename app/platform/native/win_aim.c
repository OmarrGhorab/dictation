// Windows: getting words into the text box where dictation started, wherever the person has gone since.
// Windows types into whatever has the focus, so a box in the background gets it back for a moment.
// It all happens on a thread of its own, because asking other apps about their text boxes takes a while.
#include "win.h"
#include <uiautomation.h>
#include <stdlib.h>
#include <string.h>

// The Windows SDK names these but has no library that holds them for C.
static const GUID MAKE_AUTOMATION = { 0xe22ad333, 0xb25f, 0x460c, { 0x83, 0xd0, 0x05, 0x81, 0x10, 0x73, 0x95, 0xc9 } }; // CLSID_CUIAutomation8
static const GUID IS_AUTOMATION = { 0x34723aff, 0x0c9d, 0x49d0, { 0x98, 0x96, 0x7a, 0xb5, 0x2d, 0xf8, 0xcd, 0x8a } }; // IID_IUIAutomation2
static const GUID IS_VALUE = { 0xa94cd8b1, 0x0844, 0x4cd6, { 0x9d, 0x2d, 0x64, 0x05, 0x37, 0xab, 0x39, 0xe9 } }; // IID_IUIAutomationValuePattern
static const GUID IS_TEXT = { 0x32eba289, 0x3583, 0x42c9, { 0x9c, 0x59, 0x3b, 0x6d, 0x9a, 0x1e, 0x9b, 0x6a } }; // IID_IUIAutomationTextPattern
static const GUID IS_CHOICE = { 0xa8efa66a, 0x0fda, 0x421a, { 0x91, 0x94, 0x38, 0x02, 0x1f, 0x35, 0x78, 0xea } }; // IID_IUIAutomationSelectionItemPattern

typedef IUIAutomationElement Element;

// A text box, and what it takes to find it again.
typedef struct {
    HWND root, inner;              // its window, and the part of that window with the focus
    Element *box, *tab, *bar;      // the browser's tab and address bar too. NULL: the app doesn't say
    IUIAutomationTextRange *caret; // where the cursor was last seen in it
    CONTROLTYPEID type;
    BSTR page, name;               // on a web page: its address and what the box is called
    RECT at;
    bool left;                     // the person has been somewhere else since
} Aim;

// How long to look for the open tab. A browser that has just opened on a busy computer is slow to answer, and without
// its tab a box can't be found again. A large window that isn't a browser's is not worth as much.
enum { BROWSER_MS = 3000, OTHER_MS = 300 };

typedef struct Job { struct Job *next; enum { WARM, AIM, DROP, INSERT, STOP } kind; size_t len; uint8_t text[]; } Job;

static HANDLE g_worker, g_work;
static CRITICAL_SECTION g_jobs_lock;
static Job *g_jobs;
static wchar_t g_aim_app[256];      // guarded by g_jobs_lock
static volatile LONG g_away;

// The rest belongs to the worker's thread.
static IUIAutomation2 *g_ui;
static IUIAutomationTreeWalker *g_tree;
static Aim g_aim;
static bool g_aiming;

#define DROP_REF(kind, p) do { if (p) kind##_Release(p); (p) = NULL; } while (0)

// ---- Asking about one element ----

static void *pattern(Element *el, PATTERNID id, const GUID *as) {
    void *p = NULL;
    return el && SUCCEEDED(IUIAutomationElement_GetCurrentPatternAs(el, id, as, &p)) ? p : NULL;
}

static CONTROLTYPEID type_of(Element *el) {
    CONTROLTYPEID t = 0;
    return el && SUCCEEDED(IUIAutomationElement_get_CurrentControlType(el, &t)) ? t : 0;
}

// Web pages say exactly which of their parts take text. That goes for apps made of web pages too.
static bool is_web(Element *el) {
    BSTR kit = NULL;
    bool web = SUCCEEDED(IUIAutomationElement_get_CurrentFrameworkId(el, &kit)) && kit && (!wcscmp(kit, L"Chrome") || !wcscmp(kit, L"Gecko"));
    SysFreeString(kit);
    return web;
}

static BSTR value_of(Element *el, BOOL *fixed) {
    IUIAutomationValuePattern *v = pattern(el, UIA_ValuePatternId, &IS_VALUE);
    BSTR s = NULL;
    if (fixed) *fixed = TRUE;
    if (!v) return NULL;
    IUIAutomationValuePattern_get_CurrentValue(v, &s);
    if (fixed) IUIAutomationValuePattern_get_CurrentIsReadOnly(v, fixed);
    IUIAutomationValuePattern_Release(v);
    return s;
}

// Whether the text around the cursor can be changed. The plainest editors on web pages say it only there.
static bool is_open(IUIAutomationTextPattern *text) {
    IUIAutomationTextRangeArray *all = NULL;
    IUIAutomationTextRange *at = NULL;
    VARIANT fixed;
    VariantInit(&fixed);
    if (FAILED(IUIAutomationTextPattern_GetSelection(text, &all)) || !all || FAILED(IUIAutomationTextRangeArray_GetElement(all, 0, &at)) || !at)
        IUIAutomationTextPattern_get_DocumentRange(text, &at);
    if (at) IUIAutomationTextRange_GetAttributeValue(at, UIA_IsReadOnlyAttributeId, &fixed);
    bool open = fixed.vt == VT_BOOL && !fixed.boolVal;
    VariantClear(&fixed);
    DROP_REF(IUIAutomationTextRange, at);
    DROP_REF(IUIAutomationTextRangeArray, all);
    return open;
}

static enum { NO_TEXT, MAY_TAKE_TEXT, TAKES_TEXT } takes_text(Element *el) {
    CONTROLTYPEID type = type_of(el);
    BOOL fixed = TRUE;
    BSTR value = value_of(el, &fixed);
    IUIAutomationTextPattern *text = pattern(el, UIA_TextPatternId, &IS_TEXT);
    bool has_value = value != NULL, has_text = text != NULL, web = is_web(el), open = web && text && is_open(text);
    SysFreeString(value);
    DROP_REF(IUIAutomationTextPattern, text);
    if (has_value && !fixed && (has_text || type == UIA_EditControlTypeId)) return TAKES_TEXT;
    if (web) return open ? TAKES_TEXT : NO_TEXT;
    if (type == UIA_EditControlTypeId) return has_value ? NO_TEXT : TAKES_TEXT;
    switch (type) {
        case UIA_ButtonControlTypeId: case UIA_ImageControlTypeId: case UIA_CheckBoxControlTypeId: case UIA_RadioButtonControlTypeId:
        case UIA_MenuItemControlTypeId: case UIA_MenuControlTypeId: case UIA_ListControlTypeId: case UIA_ListItemControlTypeId:
        case UIA_TreeItemControlTypeId: case UIA_TabItemControlTypeId: case UIA_HyperlinkControlTypeId: case UIA_SliderControlTypeId:
            return has_value && !fixed ? TAKES_TEXT : NO_TEXT; // some editors call their text a list or a button
        default: return MAY_TAKE_TEXT;                         // the benefit of the doubt
    }
}

static Element *focused(void) {
    Element *el = NULL;
    return SUCCEEDED(IUIAutomation2_GetFocusedElement(g_ui, &el)) ? el : NULL;
}

// The address of the page an element is on: what the address bar says. An app without one says it in the outermost
// document around the element, but browsers are slow to correct that.
static BSTR page_of(Element *el, Element *bar) {
    BSTR page = bar ? value_of(bar, NULL) : NULL;
    if (!page) {
        IUIAutomationElement_AddRef(el);
        for (int up = 0; el && up < 200; up++) {
            if (type_of(el) == UIA_DocumentControlTypeId) {
                BSTR at = value_of(el, NULL);
                if (at) { SysFreeString(page); page = at; }
            }
            Element *next = NULL;
            if (FAILED(IUIAutomationTreeWalker_GetParentElement(g_tree, el, &next))) next = NULL;
            IUIAutomationElement_Release(el);
            el = next;
        }
        DROP_REF(IUIAutomationElement, el);
    }
    // Mail opens and closes under a letter that is being written, and only the end of the address changes.
    if (page && wcsstr(page, L"mail.google.com/")) { wchar_t *end = wcschr(page, L'#'); if (end) *end = 0; }
    return page;
}

static bool is_chosen(Element *tab) {
    IUIAutomationSelectionItemPattern *c = pattern(tab, UIA_SelectionItemPatternId, &IS_CHOICE);
    BOOL on = FALSE;
    if (!c) return false;
    IUIAutomationSelectionItemPattern_get_CurrentIsSelected(c, &on);
    IUIAutomationSelectionItemPattern_Release(c);
    return on;
}

static void choose(Element *tab) {
    IUIAutomationSelectionItemPattern *c = pattern(tab, UIA_SelectionItemPatternId, &IS_CHOICE);
    if (!c) return;
    IUIAutomationSelectionItemPattern_Select(c);
    IUIAutomationSelectionItemPattern_Release(c);
}

static bool is_address_bar(Element *el) {
    BSTR cls = NULL, id = NULL;
    IUIAutomationElement_get_CurrentClassName(el, &cls);
    IUIAutomationElement_get_CurrentAutomationId(el, &id);
    bool yes = (cls && wcsstr(cls, L"Omnibox")) || (id && !wcscmp(id, L"urlbar-input"));
    SysFreeString(cls);
    SysFreeString(id);
    return yes;
}

// The tab a browser's window shows now, and its address bar if `bar` is given.
// Looks at the window's own parts, level by level, and never inside a page.
static Element *open_tab(HWND root, Element **bar, int ms) {
    enum { MOST = 400 };
    Element *line[MOST], *found = NULL;
    int from = 0, to = 0;
    ULONGLONG end = GetTickCount64() + (ULONGLONG)ms;
    if (SUCCEEDED(IUIAutomation2_ElementFromHandle(g_ui, root, &line[0])) && line[0]) to = 1;
    for (; from < to && (!found || (bar && !*bar)) && GetTickCount64() < end; from++) {
        Element *kid = NULL;
        IUIAutomationTreeWalker_GetFirstChildElement(g_tree, line[from], &kid);
        while (kid) {
            CONTROLTYPEID type = type_of(kid);
            Element *next = NULL;
            if (type == UIA_TabItemControlTypeId && !found && is_chosen(kid)) { found = kid; IUIAutomationElement_AddRef(found); }
            if (type == UIA_EditControlTypeId && bar && !*bar && is_address_bar(kid)) { *bar = kid; IUIAutomationElement_AddRef(kid); }
            if (IUIAutomationTreeWalker_GetNextSiblingElement(g_tree, kid, &next) != S_OK) next = NULL;
            if (to < MOST && type != UIA_DocumentControlTypeId && type != UIA_TabItemControlTypeId && type != UIA_ButtonControlTypeId) line[to++] = kid;
            else IUIAutomationElement_Release(kid);
            kid = next;
        }
    }
    for (int i = 0; i < to; i++) IUIAutomationElement_Release(line[i]);
    return found;
}

// ---- Remembering a box ----

static void forget(Aim *a) {
    DROP_REF(IUIAutomationElement, a->box);
    DROP_REF(IUIAutomationElement, a->tab);
    DROP_REF(IUIAutomationElement, a->bar);
    DROP_REF(IUIAutomationTextRange, a->caret);
    SysFreeString(a->page);
    SysFreeString(a->name);
    memset(a, 0, sizeof *a);
}

static HWND inner_of(HWND root) {
    GUITHREADINFO g = { .cbSize = sizeof g };
    return GetGUIThreadInfo(GetWindowThreadProcessId(root, NULL), &g) ? g.hwndFocus : NULL;
}

static bool is_ours_or_empty(HWND w) {
    DWORD pid = 0;
    wchar_t cls[64] = L"";
    if (!w) return true;
    GetWindowThreadProcessId(w, &pid);
    GetClassNameW(w, cls, 64);
    return pid == GetCurrentProcessId() || !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd");
}

static void see_caret(Aim *a) {
    IUIAutomationTextPattern *t = pattern(a->box, UIA_TextPatternId, &IS_TEXT);
    IUIAutomationTextRangeArray *all = NULL;
    IUIAutomationTextRange *at = NULL;
    if (t && SUCCEEDED(IUIAutomationTextPattern_GetSelection(t, &all)) && all && SUCCEEDED(IUIAutomationTextRangeArray_GetElement(all, 0, &at)) && at) {
        DROP_REF(IUIAutomationTextRange, a->caret);
        a->caret = at;
    }
    DROP_REF(IUIAutomationTextRangeArray, all);
    DROP_REF(IUIAutomationTextPattern, t);
}

// Remembers the text box that has the focus now. False when nothing that takes text has it.
static bool look(Aim *a) {
    HWND root = GetForegroundWindow();
    forget(a);
    if (is_ours_or_empty(root)) return false;
    a->box = focused();
    if (a->box && takes_text(a->box) == NO_TEXT) { forget(a); return false; }
    a->root = root;
    a->inner = inner_of(root);
    a->tab = open_tab(root, &a->bar, a->box && is_web(a->box) ? BROWSER_MS : OTHER_MS);
    if (!a->box) return true;
    a->type = type_of(a->box);
    IUIAutomationElement_get_CurrentBoundingRectangle(a->box, &a->at);
    if (is_web(a->box)) {
        a->page = page_of(a->box, a->bar);
        IUIAutomationElement_get_CurrentName(a->box, &a->name);
    }
    see_caret(a);
    return true;
}

static bool same_text(BSTR a, BSTR b) { return (!a || !*a) ? (!b || !*b) : b && !wcscmp(a, b); }

// Pages that redraw themselves replace a box with one just like it. Without an address to tell that it is still
// the same page, that only counts for a person who has been there all the time.
static bool is_twin(const Aim *a, Element *el) {
    CONTROLTYPEID alive = 0;
    BSTR name = NULL;
    RECT at = { 0 };
    if (!a->page || (a->left && !a->bar) || SUCCEEDED(IUIAutomationElement_get_CurrentControlType(a->box, &alive)) || type_of(el) != a->type) return false;
    IUIAutomationElement_get_CurrentName(el, &name);
    IUIAutomationElement_get_CurrentBoundingRectangle(el, &at);
    bool twin = same_text(name, a->name) && abs(at.left - a->at.left) < 40 && abs(at.right - a->at.right) < 40;
    SysFreeString(name);
    return twin;
}

// Whether the box has the focus.
static bool there(Aim *a) {
    if (GetForegroundWindow() != a->root) return false;
    if (!a->box) return (!a->inner || inner_of(a->root) == a->inner) && (!a->tab || is_chosen(a->tab));
    Element *now = focused();
    BOOL same = FALSE;
    if (!now) return false;
    IUIAutomation2_CompareElements(g_ui, now, a->box, &same);
    if (!same && is_twin(a, now)) {
        IUIAutomationElement_Release(a->box);
        a->box = now;
        return true;
    }
    IUIAutomationElement_Release(now);
    return same;
}

static bool wait_there(Aim *a, int ms) {
    ULONGLONG end = GetTickCount64() + (ULONGLONG)ms;
    do { if (there(a)) return true; Sleep(8); } while (GetTickCount64() < end);
    return false;
}

// Chat apps show another conversation in the same box. The page's address or the box's name tells.
static bool same_page(const Aim *a) {
    if (!a->page) return true;
    BSTR page = page_of(a->box, a->bar), name = NULL;
    IUIAutomationElement_get_CurrentName(a->box, &name);
    bool same = same_text(page, a->page) && same_text(name, a->name);
    SysFreeString(page);
    SysFreeString(name);
    return same;
}

// ---- Writing into it ----

static bool bring_front(HWND w) {
    if (GetForegroundWindow() == w) return true;
    // Windows only lets the program that made the last input choose the window in front.
    INPUT nothing = { .type = INPUT_MOUSE };
    SendInput(1, &nothing, sizeof nothing);
    if (!SetForegroundWindow(w)) {
        DWORD me = GetCurrentThreadId(), them = GetWindowThreadProcessId(GetForegroundWindow(), NULL);
        if (them && them != me && AttachThreadInput(me, them, TRUE)) {
            BringWindowToTop(w);
            SetForegroundWindow(w);
            AttachThreadInput(me, them, FALSE);
        }
    }
    for (int i = 0; i < 60 && GetForegroundWindow() != w; i++) Sleep(5);
    return GetForegroundWindow() == w;
}

static bool paste(const uint8_t *text, size_t len) {
    dict_copy(text, len);
    INPUT in[4] = { 0 };
    for (int i = 0; i < 4; i++) {
        in[i].type = INPUT_KEYBOARD;
        in[i].ki.wVk = i == 0 || i == 3 ? VK_CONTROL : 'V';
        in[i].ki.dwFlags = i > 1 ? KEYEVENTF_KEYUP : 0;
        in[i].ki.dwExtraInfo = OURS;
    }
    return SendInput(4, in, sizeof in[0]) == 4;
}

// Types in one go, so nothing the person does gets in between.
static bool type(const uint8_t *text, size_t len) {
    // Several lines go in as a paste, because Enter would send a half-written message in a chat.
    if (memchr(text, '\n', len)) return paste(text, len);
    wchar_t *w = malloc((len + 1) * sizeof *w);
    if (!w) return false;
    int n = wide(text, len, w, (int)len + 1);
    INPUT *in = calloc((size_t)n * 2 + 1, sizeof *in);
    for (int i = 0; in && i < n * 2; i++) {
        in[i].type = INPUT_KEYBOARD;
        in[i].ki.wScan = w[i / 2];
        in[i].ki.dwFlags = KEYEVENTF_UNICODE | (i % 2 ? KEYEVENTF_KEYUP : 0);
        in[i].ki.dwExtraInfo = OURS;
    }
    bool ok = in && SendInput((UINT)n * 2, in, sizeof *in) == (UINT)n * 2;
    free(in);
    free(w);
    return ok;
}

// Waits until the words are in the box. Leaving earlier would take the last of them along.
static void wait_landed(const Aim *a, const uint8_t *text, size_t len) {
    wchar_t *w = malloc((len + 1) * sizeof *w);
    if (!w) return;
    int n = wide(text, len, w, (int)len + 1);
    const wchar_t *tail = w + (n > 12 ? n - 12 : 0);
    ULONGLONG end = GetTickCount64() + 400 + (ULONGLONG)n * 4;
    BOOL fixed;
    BSTR value = value_of(a->box, &fixed);
    if (value && !wcschr(w, L'\n')) {
        while (!(value && wcsstr(value, tail)) && GetTickCount64() < end) {
            Sleep(10);
            SysFreeString(value);
            value = value_of(a->box, &fixed);
        }
    } else Sleep(120 + (DWORD)n);
    SysFreeString(value);
    free(w);
}

// The classic Windows text boxes take text without having the focus.
static bool write_behind(const Aim *a, const uint8_t *text, size_t len) {
    wchar_t cls[64] = L"";
    if (!a->inner || !IsWindow(a->inner)) return false;
    GetClassNameW(a->inner, cls, 64);
    bool plain = !_wcsicmp(cls, L"Edit"), rich = !_wcsnicmp(cls, L"RichEdit", 8);
    if ((!plain && !rich) || (GetWindowLongW(a->inner, GWL_STYLE) & ES_READONLY) || !IsWindowEnabled(a->inner)) return false;
    wchar_t *w = malloc((len * 2 + 1) * sizeof *w);
    if (!w) return false;
    int n = wide(text, len, w, (int)len + 1);
    if (plain) { // it ends its lines the old way
        int extra = 0;
        for (int i = 0; i < n; i++) extra += w[i] == L'\n';
        w[n + extra] = 0;
        for (int i = n - 1, to = n + extra - 1; i >= 0; i--) { w[to--] = w[i]; if (w[i] == L'\n') w[to--] = L'\r'; }
    }
    DWORD_PTR before = 0, after = 0, done = 0;
    SendMessageTimeoutW(a->inner, WM_GETTEXTLENGTH, 0, 0, SMTO_ABORTIFHUNG, 500, &before);
    SendMessageTimeoutW(a->inner, EM_REPLACESEL, TRUE, (LPARAM)w, SMTO_ABORTIFHUNG, 1000, &done);
    SendMessageTimeoutW(a->inner, WM_GETTEXTLENGTH, 0, 0, SMTO_ABORTIFHUNG, 500, &after);
    free(w);
    return after != before;
}

// Some boxes put the cursor at their start when they get the focus back. It belongs where it was.
static void fix_caret(Aim *a) {
    IUIAutomationTextRange *was = a->caret;
    a->caret = NULL;
    see_caret(a);
    int moved = 0;
    if (was && a->caret && SUCCEEDED(IUIAutomationTextRange_CompareEndpoints(a->caret, TextPatternRangeEndpoint_Start, was, TextPatternRangeEndpoint_Start, &moved)) && moved < 0)
        IUIAutomationTextRange_Select(was);
    DROP_REF(IUIAutomationTextRange, was);
}

// Gives the focus back to the person's box, and waits until it is there. A busy browser takes its time, and the
// person's next key goes to whatever has the focus by then.
static void focus_back(Element *box) {
    ULONGLONG end = GetTickCount64() + 500;
    BOOL there_now = FALSE;
    IUIAutomationElement_SetFocus(box);
    while (!there_now && GetTickCount64() < end) {
        Element *now = focused();
        if (now) { IUIAutomation2_CompareElements(g_ui, now, box, &there_now); IUIAutomationElement_Release(now); }
        if (!there_now) Sleep(8);
    }
}

// Goes to the box, writes, and brings the person back to where they were.
static int visit(Aim *a, const uint8_t *text, size_t len) {
    HWND was = GetForegroundWindow();
    Element *was_box = was == a->root ? focused() : NULL, *was_tab = NULL;
    bool folded = IsIconic(a->root), typed = false, moved = false;
    let_go_of_keys();
    keep_keys_back(true);
    if (folded) ShowWindow(a->root, SW_RESTORE);
    bool ok = bring_front(a->root);
    if (ok && a->page && a->tab && !is_chosen(a->tab)) { was_tab = open_tab(a->root, NULL, BROWSER_MS); choose(a->tab); }
    if (ok && !wait_there(a, was_tab ? 250 : 40)) {
        if (a->box) { IUIAutomationElement_SetFocus(a->box); moved = true; }
        ok = wait_there(a, 500);
        if (!ok && !was_tab && a->tab && !is_chosen(a->tab)) {
            was_tab = open_tab(a->root, NULL, BROWSER_MS);
            choose(a->tab);
            if (!wait_there(a, 250) && a->box) IUIAutomationElement_SetFocus(a->box);
            ok = wait_there(a, 500);
        }
    }
    if (ok && same_page(a)) {
        fix_caret(a);
        typed = type(text, len);
        if (typed) wait_landed(a, text, len);
    }
    if (was_tab) choose(was_tab);
    if (was_box && (typed || was_tab || moved)) focus_back(was_box);
    if (folded) ShowWindow(a->root, SW_SHOWMINNOACTIVE);
    if (was && was != a->root) bring_front(was);
    keep_keys_back(false);
    DROP_REF(IUIAutomationElement, was_box);
    DROP_REF(IUIAutomationElement, was_tab);
    return typed ? DICT_TYPED : DICT_BOX_GONE;
}

static int insert(const uint8_t *text, size_t len) {
    if (!g_aim.root && !look(&g_aim)) return DICT_NO_BOX;
    if (there(&g_aim) && same_page(&g_aim)) {
        let_go_of_keys();
        return type(text, len) ? DICT_TYPED : DICT_NO_BOX;
    }
    if (!IsWindow(g_aim.root)) return DICT_BOX_GONE;
    if (write_behind(&g_aim, text, len)) return DICT_TYPED;
    return visit(&g_aim, text, len);
}

// ---- The worker ----

// Says which app the box is in, or that there is none yet.
static void tell_app(HWND root) {
    wchar_t name[256] = L"";
    if (root) app_name(root, name, 256);
    EnterCriticalSection(&g_jobs_lock);
    wcscpy_s(g_aim_app, 256, name);
    LeaveCriticalSection(&g_jobs_lock);
    InterlockedExchange(&g_away, 0);
}

static void drop(void) { g_aiming = false; forget(&g_aim); }

static void follow(void) {
    if (!g_aim.root) { if (look(&g_aim)) tell_app(g_aim.root); return; }
    bool here = there(&g_aim);
    InterlockedExchange(&g_away, !here);
    if (!here) g_aim.left = true;
    if (here && g_aim.box) see_caret(&g_aim);
}

static DWORD WINAPI worker(void *arg) {
    (void)arg;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(&MAKE_AUTOMATION, NULL, CLSCTX_INPROC_SERVER, &IS_AUTOMATION, (void **)&g_ui))) return 1;
    IUIAutomation2_put_ConnectionTimeout(g_ui, 800);
    IUIAutomation2_put_TransactionTimeout(g_ui, 1500);
    IUIAutomation2_get_ControlViewWalker(g_ui, &g_tree);
    for (bool on = true; on;) {
        EnterCriticalSection(&g_jobs_lock);
        Job *job = g_jobs;
        if (job) g_jobs = job->next;
        LeaveCriticalSection(&g_jobs_lock);
        if (!job) {
            if (WaitForSingleObject(g_work, g_aiming ? 150 : INFINITE) == WAIT_TIMEOUT) follow();
            continue;
        }
        switch (job->kind) {
            case WARM: { Element *el = focused(); DROP_REF(IUIAutomationElement, el); break; }
            case AIM: drop(); tell_app(NULL); g_aiming = true; follow(); break;
            case DROP: drop(); tell_app(NULL); break;
            case INSERT: {
                int how = insert(job->text, job->len);
                if (how != DICT_TYPED) dict_copy(job->text, job->len);
                tell_app(how == DICT_TYPED ? g_aim.root : NULL);
                drop();
                dict_post(DICT_EV_TYPED, how, 0);
                break;
            }
            case STOP: on = false; break;
        }
        free(job);
    }
    drop();
    DROP_REF(IUIAutomationTreeWalker, g_tree);
    DROP_REF(IUIAutomation2, g_ui);
    CoUninitialize();
    return 0;
}

static void ask(int kind, const uint8_t *text, size_t len) {
    Job *job = malloc(sizeof *job + len);
    if (!job) return;
    job->next = NULL;
    job->kind = kind;
    job->len = len;
    if (len) memcpy(job->text, text, len);
    EnterCriticalSection(&g_jobs_lock);
    Job **end = &g_jobs;
    while (*end) end = &(*end)->next;
    *end = job;
    LeaveCriticalSection(&g_jobs_lock);
    SetEvent(g_work);
}

bool aim_start(void) {
    InitializeCriticalSection(&g_jobs_lock);
    g_work = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_worker = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    return g_worker != NULL;
}

void aim_stop(void) {
    if (!g_worker) return;
    ask(STOP, NULL, 0);
    WaitForSingleObject(g_worker, 3000);
}

// Browsers begin to describe their pages only when somebody asks, and take a second to do it.
void aim_warm(void) { ask(WARM, NULL, 0); }

void dict_aim(void) { ask(AIM, NULL, 0); }
void dict_aim_drop(void) { ask(DROP, NULL, 0); }
void dict_insert(const uint8_t *text, size_t len) { if (len) ask(INSERT, text, len); }
uint32_t dict_aim_away(void) { return (uint32_t)g_away; }

uint64_t dict_aim_app(uint8_t *out, size_t cap) {
    EnterCriticalSection(&g_jobs_lock);
    uint64_t n = narrow(g_aim_app, out, cap);
    LeaveCriticalSection(&g_jobs_lock);
    return n;
}
