// Windows: opens programs and pages, and works the window in front with the same keys and wheel a person would use.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <propsys.h>
#include <dwmapi.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include "uia.h"
#include <roapi.h>
#include <winstring.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"
#include "desk.h"

// The Windows SDK names these but has no library that holds them for C.
static const GUID APPS_FOLDER = { 0x1e87508d, 0x89c2, 0x42f0, { 0x8a, 0x7e, 0x64, 0x5a, 0x0f, 0x50, 0xca, 0x58 } }; // FOLDERID_AppsFolder
static const GUID LIST_ITEMS = { 0x94f60519, 0x2850, 0x4924, { 0xaa, 0x5a, 0xd1, 0x5e, 0x84, 0x86, 0x80, 0x39 } }; // BHID_EnumItems
static const GUID IS_ITEMS = { 0x70629033, 0xe363, 0x4a28, { 0xa5, 0x67, 0x0d, 0xb7, 0x80, 0x06, 0xe6, 0xd7 } }; // IID_IEnumShellItems
static const GUID IS_ITEM = { 0x43826d1e, 0xe718, 0x42ee, { 0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe } }; // IID_IShellItem
static const GUID IS_ITEM2 = { 0x7e9fb0d3, 0x919f, 0x4307, { 0xab, 0x2e, 0x9b, 0x18, 0x60, 0x31, 0x0c, 0x93 } }; // IID_IShellItem2
static const GUID IS_STORE = { 0x886d8eeb, 0x8cf2, 0x4446, { 0x8d, 0x02, 0xcd, 0xba, 0x1d, 0xbd, 0xcf, 0x99 } }; // IID_IPropertyStore
static const GUID MAKE_DEVICES = { 0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e } }; // CLSID_MMDeviceEnumerator
static const GUID IS_DEVICES = { 0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 } }; // IID_IMMDeviceEnumerator
static const GUID IS_VOLUME = { 0x5cdf2c82, 0x841e, 0x4546, { 0x97, 0x22, 0x0c, 0xf7, 0x40, 0x78, 0x22, 0x9a } }; // IID_IAudioEndpointVolume
static const GUID MAKE_AUTOMATION = { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } }; // CLSID_CUIAutomation
static const GUID IS_AUTOMATION = { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } }; // IID_IUIAutomation
static const GUID IS_VALUE = { 0xa94cd8b1, 0x0844, 0x4cd6, { 0x9d, 0x2d, 0x64, 0x05, 0x37, 0xab, 0x39, 0xe9 } }; // IID_IUIAutomationValuePattern
static const GUID IS_ASYNC = { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } }; // IID_IAsyncInfo
static const GUID IS_MEDIA = { 0x2050c4ee, 0x11a0, 0x57de, { 0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45 } }; // IGlobalSystemMediaTransportControlsSessionManagerStatics
static const PROPERTYKEY KEY_APP_ID = { { 0x9f4c2855, 0x9f79, 0x4b39, { 0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3 } }, 5 }; // PKEY_AppUserModel_ID
static const PROPERTYKEY KEY_TARGET = { { 0xb9b4b3fc, 0x2b51, 0x4a42, { 0xb5, 0xd8, 0x32, 0x41, 0x46, 0xaf, 0xcf, 0x25 } }, 2 }; // PKEY_Link_TargetParsingPath

// Blood's window code: it ends the interface's wait. A program without an interface has none, and then nothing is woken.
void blood_win_wake_ui(void);
void ctl_wake_nothing(void) {}
#ifdef __clang__
#pragma comment(linker, "/alternatename:blood_win_wake_ui=ctl_wake_nothing")
#endif

enum { OURS = DESK_OURS, TEXT = 2048, EVENTS = 64, JOBS = 32 };

typedef struct { uint32_t number, job; int32_t n; bool back; ULONGLONG asked; wchar_t a[TEXT], b[256]; } Job;
typedef struct { uint32_t kind; int32_t a, b, c; char text[256]; } Event;
typedef struct { wchar_t name[128], id[320], target[MAX_PATH]; } App;

static CRITICAL_SECTION g_lock;
static HANDLE g_work, g_quit, g_thread;
static Event g_events[EVENTS];
static uint32_t g_event_first, g_event_count;
static Job g_jobs[JOBS];
static uint32_t g_job_first, g_job_count;
static App *g_apps;
static size_t g_app_count;
static volatile LONG g_halts;
static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static HWND volatile g_last; // the window that was in front before this program's own

// The app asks for news also while voice control is off, so the lock can't wait for ctl_start.
static BOOL CALLBACK make_lock(PINIT_ONCE once, PVOID p, PVOID *q) { (void)once, (void)p, (void)q; InitializeCriticalSection(&g_lock); return TRUE; }
static void hold(void) { InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL); EnterCriticalSection(&g_lock); }
static void release(void) { LeaveCriticalSection(&g_lock); }

// ---- Text and events ----

static int wide(const uint8_t *s, size_t n, wchar_t *out, int cap) {
    int w = n ? MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, out, cap - 1) : 0;
    out[w] = 0;
    return w;
}

static void narrow(const wchar_t *s, char *out, int cap) {
    if (!WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cap, NULL, NULL)) out[0] = 0;
}

static void tell(uint32_t kind, int32_t a, int32_t b, int32_t c, const wchar_t *text) {
    hold();
    if (g_event_count < EVENTS) {
        Event *e = &g_events[(g_event_first + g_event_count++) % EVENTS];
        *e = (Event){ .kind = kind, .a = a, .b = b, .c = c };
        if (text) narrow(text, e->text, sizeof e->text);
    }
    release();
    blood_win_wake_ui();
}

uint32_t ctl_event(int32_t *a, int32_t *b, int32_t *c, uint8_t *text, size_t cap) {
    hold();
    Event e = { 0 };
    if (g_event_count) {
        e = g_events[g_event_first];
        g_event_first = (g_event_first + 1) % EVENTS;
        g_event_count--;
    }
    release();
    *a = e.a;
    *b = e.b;
    *c = e.c;
    if (cap) snprintf((char *)text, cap, "%s", e.text);
    return e.kind;
}

void ctl_tell(uint32_t kind, int32_t a) { tell(kind, a, 0, 0, NULL); }

// ---- Windows ----

static bool ours(HWND w) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

static bool hidden_by_system(HWND w) { // an app that sleeps, or a window on another desktop
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked;
}

// A window somebody works in: not the desktop, the taskbar, a tooltip or one of ours.
static bool is_place(HWND w) {
    static const wchar_t *const SHELL[] = {
        L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"Windows.UI.Core.CoreWindow", L"XamlExplorerHostIslandWindow",
        L"ForegroundStaging", L"MultitaskingViewFrame", L"TopLevelWindowForOverflowXamlIsland",
    };
    if (!w || !IsWindow(w) || !IsWindowVisible(w) || ours(w) || hidden_by_system(w)) return false;
    if (GetWindowLongPtrW(w, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) return false;
    wchar_t class[128] = L"";
    GetClassNameW(w, class, 128);
    for (size_t i = 0; i < sizeof SHELL / sizeof *SHELL; i++) if (!wcscmp(class, SHELL[i])) return false;
    return true;
}

static BOOL CALLBACK first_place(HWND w, LPARAM out) {
    if (!is_place(w) || IsIconic(w) || !GetWindowTextLengthW(w)) return TRUE;
    *(HWND *)out = w;
    return FALSE;
}

static bool one_of(HWND w, const wchar_t *const *names, size_t n);

// The Start menu, the search, the quick settings or the overview of all windows. They count only while they are in front.
static bool is_panel(HWND w) {
    static const wchar_t *const KINDS[] = { L"Windows.UI.Core.CoreWindow", L"XamlExplorerHostIslandWindow", L"MultitaskingViewFrame", L"ControlCenterWindow" };
    static const wchar_t *const NAMES[] = { L"startmenuexperiencehost", L"searchhost", L"searchapp", L"shellexperiencehost", L"shellhost", L"explorer" };
    wchar_t class[128] = L"";
    if (!w || !IsWindowVisible(w) || hidden_by_system(w) || !GetClassNameW(w, class, 128)) return false;
    for (size_t i = 0; i < sizeof KINDS / sizeof *KINDS; i++) if (!wcscmp(class, KINDS[i])) return one_of(w, NAMES, sizeof NAMES / sizeof *NAMES);
    return false;
}

// The Start menu lies above the search, which has the keyboard meanwhile.
static HWND seen_panel(HWND w) {
    RECT r;
    if (!GetWindowRect(w, &r)) return w;
    HWND above = GetAncestor(WindowFromPoint((POINT){ (r.left + r.right) / 2, (r.top + r.bottom) / 2 }), GA_ROOT);
    return above != w && is_panel(above) ? above : w;
}

// The window a command is for: the one in front, or the one that was in front before the person came to ours.
static HWND place(void) {
    HWND w = GetForegroundWindow();
    if (is_place(w)) return w;
    if (is_panel(w)) return seen_panel(w);
    w = g_last;
    if (is_place(w) && !IsIconic(w)) return w;
    w = NULL;
    EnumWindows(first_place, (LPARAM)&w); // from front to back
    return w;
}

static void CALLBACK on_front(HWINEVENTHOOK h, DWORD event, HWND w, LONG object, LONG child, DWORD thread, DWORD time) {
    (void)h, (void)event, (void)object, (void)child, (void)thread, (void)time;
    if (is_place(w)) g_last = w;
}

static void program_of(HWND w, wchar_t out[MAX_PATH]) {
    DWORD pid = 0, n = MAX_PATH;
    out[0] = 0;
    GetWindowThreadProcessId(w, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return;
    if (!QueryFullProcessImageNameW(p, 0, out, &n)) out[0] = 0;
    CloseHandle(p);
}

// "chrome" for C:\...\chrome.exe
static void short_name(const wchar_t *path, wchar_t out[64]) {
    const wchar_t *slash = wcsrchr(path, L'\\');
    wcsncpy_s(out, 64, slash ? slash + 1 : path, _TRUNCATE);
    wchar_t *dot = wcsrchr(out, L'.');
    if (dot) *dot = 0;
    CharLowerW(out);
}

// The name people know an app by, as its maker wrote it into the program.
static void app_name(HWND w, wchar_t out[128]) {
    wchar_t path[MAX_PATH];
    program_of(w, path);
    short_name(path, out);
    if (!wcscmp(out, L"applicationframehost")) { GetWindowTextW(w, out, 128); return; }
    DWORD zero, n = GetFileVersionInfoSizeW(path, &zero);
    void *info = n ? malloc(n) : NULL;
    if (info && GetFileVersionInfoW(path, 0, n, info)) {
        struct { WORD language, page; } *lang;
        UINT size;
        if (VerQueryValueW(info, L"\\VarFileInfo\\Translation", (void **)&lang, &size) && size >= sizeof *lang) {
            wchar_t key[80], *name;
            swprintf_s(key, 80, L"\\StringFileInfo\\%04x%04x\\FileDescription", lang->language, lang->page);
            if (VerQueryValueW(info, key, (void **)&name, &size) && size > 1) wcsncpy_s(out, 128, name, _TRUNCATE);
        }
    }
    free(info);
}

static bool one_of(HWND w, const wchar_t *const *names, size_t n) {
    wchar_t path[MAX_PATH], name[64];
    program_of(w, path);
    short_name(path, name);
    for (size_t i = 0; i < n; i++) if (!wcscmp(name, names[i])) return true;
    return false;
}

static bool is_browser(HWND w) {
    static const wchar_t *const NAMES[] = { L"chrome", L"msedge", L"firefox", L"brave", L"opera", L"vivaldi", L"arc", L"chromium", L"librewolf", L"zen" };
    return w && one_of(w, NAMES, sizeof NAMES / sizeof *NAMES);
}

static bool has_pages(HWND w) {
    static const wchar_t *const NAMES[] = { L"explorer" };
    return is_browser(w) || one_of(w, NAMES, 1);
}

static bool has_tabs(HWND w) {
    static const wchar_t *const NAMES[] = { L"notepad", L"notepad++", L"windowsterminal", L"code", L"cursor", L"devenv" };
    return has_pages(w) || one_of(w, NAMES, sizeof NAMES / sizeof *NAMES);
}

// Windows drops key presses for programs that run as administrator, without a word.
static bool is_protected(HWND w) {
    DWORD pid = 0, n;
    GetWindowThreadProcessId(w, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid), t = NULL, mine = NULL;
    TOKEN_ELEVATION theirs = { 0 }, own = { 0 };
    if (p && OpenProcessToken(p, TOKEN_QUERY, &t)) GetTokenInformation(t, TokenElevation, &theirs, sizeof theirs, &n);
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &mine)) GetTokenInformation(mine, TokenElevation, &own, sizeof own, &n);
    if (t) CloseHandle(t);
    if (mine) CloseHandle(mine);
    if (p) CloseHandle(p);
    return theirs.TokenIsElevated && !own.TokenIsElevated;
}

// ---- Waiting ----

static LONG g_job_halts, g_beside_halts; // g_halts when the job began
static DWORD g_beside_id;

// A page can take seconds to say what is on it, and a step that doesn't need to know that shouldn't have to wait. While one thread
// reads, such a step is done on another one. Never two steps at once: what comes after it waits until it's over.
static volatile LONG g_reads, g_plays_on; // and while it plays a game, only what somebody says about the sound
static HANDLE g_beside, g_beside_go;
static Job g_beside_job;
static bool g_beside_on; // guarded by g_lock
static volatile LONG g_let_go;
bool desk_let_go(void) { return g_let_go != 0; }
static void reads(bool on) { hold(); g_reads = on; g_let_go = 0; release(); }

static bool stopped(void) { return g_halts != (GetCurrentThreadId() == g_beside_id ? g_beside_halts : g_job_halts); }

// Whether a step can be done without the list of what is on the screen, or the thread that reads it.
static bool can_beside(const Job *j) {
    switch (j->job) {
        case CTL_APP: case CTL_PAGE: case CTL_MEDIA: case CTL_SOUND: case CTL_SCROLL: case CTL_BACK: case CTL_FORWARD: case CTL_REFRESH: case CTL_FULL_SCREEN:
        case CTL_NEW_TAB: case CTL_CLOSE_TAB: case CTL_NEXT_TAB: case CTL_PREVIOUS_TAB: case CTL_REPLACE: case CTL_KEYS: case CTL_TYPE: case CTL_HAND: return true;
        default: return false;
    }
}

// Waits without letting this thread's windows and COM calls get stuck. False when the job was stopped.
static bool rest(DWORD ms) {
    ULONGLONG end = GetTickCount64() + ms;
    for (;;) {
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (stopped()) return false;
        ULONGLONG now = GetTickCount64();
        if (now >= end) return true;
        DWORD left = (DWORD)(end - now);
        MsgWaitForMultipleObjects(0, NULL, FALSE, left > 10 ? 10 : left, QS_ALLINPUT);
    }
}

static bool bring_front(HWND w) {
    if (GetForegroundWindow() == w || is_panel(w)) return true; // the Start menu is there without being the window in front
    if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
    // Windows only lets the program that made the last input choose the window in front.
    INPUT nothing = { .type = INPUT_MOUSE, .mi = { .dwExtraInfo = OURS } };
    SendInput(1, &nothing, sizeof nothing);
    if (!SetForegroundWindow(w)) {
        DWORD me = GetCurrentThreadId(), them = GetWindowThreadProcessId(GetForegroundWindow(), NULL);
        if (them && them != me && AttachThreadInput(me, them, TRUE)) {
            BringWindowToTop(w);
            SetForegroundWindow(w);
            AttachThreadInput(me, them, FALSE);
        }
    }
    for (int i = 0; i < 100 && GetForegroundWindow() != w; i++) if (!rest(5)) return false;
    return GetForegroundWindow() == w;
}

// ---- Keys and wheel ----

static void key(INPUT *in, WORD vk, bool up) {
    bool more = vk == VK_RCONTROL || vk == VK_LWIN || vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR || vk == VK_NEXT || vk == VK_INSERT || vk == VK_LEFT || vk == VK_RIGHT || vk == VK_DELETE || vk == VK_HOME || vk == VK_END || (vk >= VK_VOLUME_MUTE && vk <= VK_MEDIA_PLAY_PAUSE);
    *in = (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wVk = vk, .wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC), .dwExtraInfo = OURS,
        .dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (more ? KEYEVENTF_EXTENDEDKEY : 0) } };
}

// Presses keys together, the way fingers do: down in order, up in reverse.
static bool press(WORD a, WORD b, WORD c) {
    WORD keys[3] = { a, b, c };
    INPUT in[6];
    UINT n = 0;
    for (int i = 0; i < 3; i++) if (keys[i]) key(&in[n++], keys[i], false);
    for (int i = 2; i >= 0; i--) if (keys[i]) key(&in[n++], keys[i], true);
    return SendInput(n, in, sizeof *in) == n;
}

// Keys the person still holds would turn "t" into another shortcut.
static bool hands_off(void) {
    static const int KEYS[] = { VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN };
    for (int i = 0; i < 200; i++) {
        bool held = false;
        for (size_t k = 0; k < sizeof KEYS / sizeof *KEYS; k++) if (GetAsyncKeyState(KEYS[k]) & 0x8000) held = true;
        if (!held) return true;
        if (!rest(10)) return false;
    }
    return false;
}

static bool write_text(const wchar_t *s) {
    enum { PART = 24 };
    INPUT in[PART * 2];
    for (size_t i = 0, n = wcslen(s); i < n;) {
        if (s[i] == L'\n') { // Enter alone could send a message
            if (!press(VK_SHIFT, VK_RETURN, 0) || !rest(5)) return false;
            i++;
            continue;
        }
        UINT k = 0;
        for (; i < n && k < PART * 2 && s[i] != L'\n'; i++) {
            wchar_t c = s[i] < 32 ? L' ' : s[i];
            for (int up = 0; up < 2; up++)
                in[k++] = (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wScan = c, .dwExtraInfo = OURS, .dwFlags = KEYEVENTF_UNICODE | (up ? KEYEVENTF_KEYUP : 0) } };
        }
        if (SendInput(k, in, sizeof *in) != k || !rest(1)) return false;
    }
    return true;
}

// The keys people name, beside letters and digits.
static WORD key_named(const wchar_t *s) {
    static const struct { const wchar_t *say; WORD vk; } NAMES[] = {
        { L"ctrl", VK_CONTROL }, { L"control", VK_CONTROL }, { L"alt", VK_MENU }, { L"shift", VK_SHIFT }, { L"win", VK_LWIN }, { L"windows", VK_LWIN }, { L"enter", VK_RETURN },
        { L"return", VK_RETURN }, { L"esc", VK_ESCAPE }, { L"escape", VK_ESCAPE }, { L"tab", VK_TAB }, { L"space", VK_SPACE }, { L"backspace", VK_BACK }, { L"delete", VK_DELETE },
        { L"del", VK_DELETE }, { L"insert", VK_INSERT }, { L"home", VK_HOME }, { L"end", VK_END }, { L"pageup", VK_PRIOR }, { L"pagedown", VK_NEXT }, { L"up", VK_UP }, { L"down", VK_DOWN },
        { L"left", VK_LEFT }, { L"right", VK_RIGHT }, { L"plus", VK_OEM_PLUS }, { L"minus", VK_OEM_MINUS }, { L"volumeup", VK_VOLUME_UP }, { L"volumedown", VK_VOLUME_DOWN },
        { L"volumemute", VK_VOLUME_MUTE }, { L"mute", VK_VOLUME_MUTE }, { L"playpause", VK_MEDIA_PLAY_PAUSE }, { L"nexttrack", VK_MEDIA_NEXT_TRACK }, { L"prevtrack", VK_MEDIA_PREV_TRACK },
        { L"printscreen", VK_SNAPSHOT }, { L"dot", VK_OEM_PERIOD }, { L"comma", VK_OEM_COMMA },
    };
    if (s[0] && !s[1]) return (s[0] >= L'a' && s[0] <= L'z') ? (WORD)(s[0] - 32) : (s[0] >= L'0' && s[0] <= L'9') ? (WORD)s[0] : 0;
    int f = s[0] == L'f' ? _wtoi(s + 1) : 0;
    if (f >= 1 && f <= 12) return (WORD)(VK_F1 + f - 1);
    for (size_t i = 0; i < sizeof NAMES / sizeof *NAMES; i++) if (!wcscmp(s, NAMES[i].say)) return NAMES[i].vk;
    return 0;
}

// Waits for the empty window that a browser opens for these keys, and for the cursor in its address bar.
static bool await_browser(const WORD *vk, UINT n, HWND from) {
    // A new folder, and a file that gets another name: the field for it comes a moment later.
    static const wchar_t *const FOLDERS[] = { L"explorer" };
    if (((n == 3 && vk[0] == VK_CONTROL && vk[1] == VK_SHIFT && vk[2] == 'N') || (n == 1 && vk[0] == VK_F2)) && one_of(from, FOLDERS, 1)) {
        for (int i = 0; i < 200 && !see_writes(); i++) if (!rest(10)) return false;
        return see_writes(); // a name typed into the list would choose another file, and Enter would open it
    }
    if (n < 2 || n > 3 || vk[0] != VK_CONTROL || vk[n - 1] != 'N' || (n == 3 && vk[1] != VK_SHIFT) || !is_browser(from)) return true;
    HWND w = from;
    for (int i = 0; i < 300 && (w == from || !is_browser(w)); i++, w = GetForegroundWindow()) if (!rest(10)) return false;
    for (int i = 0; w != from && i < 60 && !see_writes(); i++) if (!rest(10)) return false;
    return true;
}

// Waits for what these keys open. What is written next would go to the window before it otherwise.
static bool await_opened(const WORD *vk, UINT n, HWND from) {
    enum { FRONT_MS = 1500, AGAIN_MS = 300, FIELD_MS = 600, EACH_MS = 10 };
    WORD k = n == 2 ? vk[1] : 0;
    bool field = k == 'S' || k == 'Q' || k == 'R';
    if (!n || vk[0] != VK_LWIN || n > 2 || (k && !field && k != 'A' && k != 'N' && k != 'X' && k != 'I' && k != 'E' && k != VK_TAB)) return true;
    HWND w = from;
    int most = is_panel(from) ? AGAIN_MS : FRONT_MS; // from the Start menu to the search the window in front may stay the same
    for (int i = 0; i < most / EACH_MS && (w == from || !(is_panel(w) || is_place(w))); i++, w = GetForegroundWindow()) if (!rest(EACH_MS)) return false;
    for (int i = 0; field && i < FIELD_MS / EACH_MS && !see_writes(); i++) if (!rest(EACH_MS)) return false;
    return true;
}

static uint32_t press_named(const wchar_t *keys) {
    HWND from = GetForegroundWindow();
    WORD vk[4];
    UINT n = 0;
    wchar_t text[64], *next = NULL;
    wcsncpy_s(text, 64, keys, _TRUNCATE);
    CharLowerW(text);
    wchar_t *space = wcschr(text, L' ');
    int hold_ms = space ? min(_wtoi(space + 1), 10000) : 0;
    if (space) *space = 0;
    for (wchar_t *one = wcstok_s(text, L"+", &next); one; one = wcstok_s(NULL, L"+", &next)) {
        WORD k = key_named(one);
        if (!k || n == 4) return CTL_NOT_FOUND;
        vk[n++] = k;
    }
    if (n && hold_ms > 0) {
        INPUT in[4];
        for (UINT i = 0; i < n; i++) key(&in[i], vk[i], false);
        bool ok = SendInput(n, in, sizeof *in) == n && rest((DWORD)hold_ms);
        for (UINT i = 0; i < n; i++) key(&in[i], vk[n - 1 - i], true); // also when it was stopped
        return SendInput(n, in, sizeof *in) == n && ok ? CTL_OK : CTL_FAILED;
    }
    return n && desk_press(vk, n) && await_opened(vk, n, from) && await_browser(vk, n, from) ? CTL_OK : CTL_FAILED;
}

// A place in the window that no other one covers, as near to its middle as there is. When all of it is covered, the middle.
static POINT open_spot(HWND w) {
    static const int STEPS[] = { 0, -1, 1, -2, 2, -3, 3 };
    enum { N = sizeof STEPS / sizeof *STEPS };
    RECT r = { 0 };
    GetWindowRect(w, &r);
    LONG x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2, along = (r.right - r.left) / 8, down = (r.bottom - r.top) / 8;
    for (int i = 0; i < N * N; i++) {
        POINT at = { x + STEPS[i % N] * along, y + STEPS[i / N] * down };
        if (GetAncestor(WindowFromPoint(at), GA_ROOT) == w) return at;
    }
    return (POINT){ x, y };
}

static BOOL CALLBACK largest_page(HWND w, LPARAM out) {
    wchar_t name[64];
    RECT r, *best = (RECT *)out;
    if (!IsWindowVisible(w) || !GetClassNameW(w, name, 64) || wcscmp(name, L"Chrome_RenderWidgetHostHWND") || !GetWindowRect(w, &r)) return TRUE;
    if ((r.right - r.left) * (r.bottom - r.top) > (best->right - best->left) * (best->bottom - best->top)) *best = r;
    return TRUE;
}

// Where the things are that can be scrolled: the page of a browser without its tabs and its bar, or all that is inside the frame.
static RECT page_of(HWND w) {
    RECT r = { 0 };
    EnumChildWindows(w, largest_page, (LPARAM)&r);
    if (r.right > r.left) return r;
    GetClientRect(w, &r);
    MapWindowPoints(w, NULL, (POINT *)&r, 2);
    return r;
}

// Turns the wheel over a window. The pointer stays where it is: when it's somewhere else, the window gets the message itself.
// `percent`: 100 is one notch, up or to the right. `some`: as far as there is still something of what was there before, also in a small window.
static bool turn_wheel(HWND w, int percent, bool some, bool across) {
    RECT page = page_of(w);
    int most = across ? 6 : (page.bottom - page.top) / 140;
    if (some && most < 6) percent = percent * (most < 2 ? 2 : most) / 6;
    int delta = MulDiv(percent, WHEEL_DELTA, 100);
    POINT p;
    GetCursorPos(&p);
    // Over the tabs or the frame a wheel turns something else, or nothing.
    if (GetAncestor(WindowFromPoint(p), GA_ROOT) == w && PtInRect(&page, p)) {
        INPUT in = { .type = INPUT_MOUSE, .mi = { .mouseData = (DWORD)delta, .dwFlags = across ? MOUSEEVENTF_HWHEEL : MOUSEEVENTF_WHEEL, .dwExtraInfo = OURS } };
        return SendInput(1, &in, sizeof in) == 1;
    }
    POINT middle = open_spot(w); // browsers pass a wheel on to whatever covers the place it's for
    HWND to = w;
    for (;;) {
        POINT at = middle;
        ScreenToClient(to, &at);
        HWND in = ChildWindowFromPointEx(to, at, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!in || in == to) break;
        to = in;
    }
    int step = delta > 0 ? WHEEL_DELTA * 6 : -WHEEL_DELTA * 6; // what fits into a message
    for (int left = delta; left; left -= step) {
        if (abs(left) < abs(step)) step = left;
        if (!PostMessageW(to, across ? WM_MOUSEHWHEEL : WM_MOUSEWHEEL, MAKEWPARAM(0, step), MAKELPARAM(middle.x, middle.y))) return false;
    }
    return true;
}

// ---- Programs and pages ----

static bool leftover(const wchar_t *name) { // what installers put beside a program
    static const wchar_t *const WORDS[] = { L"uninstall", L"readme", L"read me", L"release notes", L"documentation", L"manual", L"website", L"license", L"faq" };
    wchar_t low[128];
    wcsncpy_s(low, 128, name, _TRUNCATE);
    CharLowerW(low);
    for (size_t i = 0; i < sizeof WORDS / sizeof *WORDS; i++) if (wcsstr(low, WORDS[i])) return true;
    return false;
}

static void read_apps(void) {
    IShellItem *folder = NULL;
    IEnumShellItems *all = NULL;
    size_t cap = 256, n = 0;
    App *apps = malloc(cap * sizeof *apps);
    if (apps && SUCCEEDED(SHGetKnownFolderItem(&APPS_FOLDER, KF_FLAG_DEFAULT, NULL, &IS_ITEM, (void **)&folder)) &&
        SUCCEEDED(IShellItem_BindToHandler(folder, NULL, &LIST_ITEMS, &IS_ITEMS, (void **)&all))) {
        IShellItem *one;
        while (IEnumShellItems_Next(all, 1, &one, NULL) == S_OK) {
            if (n == cap) {
                App *more = realloc(apps, (cap *= 2) * sizeof *apps);
                if (!more) { IShellItem_Release(one); break; }
                apps = more;
            }
            App *app = &apps[n];
            *app = (App){ 0 };
            wchar_t *name = NULL, *id = NULL, *target = NULL;
            IShellItem2 *full = NULL;
            if (SUCCEEDED(IShellItem_GetDisplayName(one, SIGDN_NORMALDISPLAY, &name)) && SUCCEEDED(IShellItem_GetDisplayName(one, SIGDN_PARENTRELATIVEPARSING, &id))) {
                wcsncpy_s(app->name, 128, name, _TRUNCATE);
                wcsncpy_s(app->id, 320, id, _TRUNCATE);
                if (SUCCEEDED(IShellItem_QueryInterface(one, &IS_ITEM2, (void **)&full)) && SUCCEEDED(IShellItem2_GetString(full, &KEY_TARGET, &target)))
                    wcsncpy_s(app->target, MAX_PATH, target, _TRUNCATE);
                if (!leftover(app->name)) n++;
            }
            if (full) IShellItem2_Release(full);
            CoTaskMemFree(name);
            CoTaskMemFree(id);
            CoTaskMemFree(target);
            IShellItem_Release(one);
        }
    }
    if (all) IEnumShellItems_Release(all);
    if (folder) IShellItem_Release(folder);
    hold();
    free(g_apps);
    g_apps = apps;
    g_app_count = apps ? n : 0;
    release();
    tell(CTL_EV_APPS, (int32_t)n, 0, 0, NULL);
}

uint64_t ctl_apps(uint8_t *out, size_t cap) {
    size_t used = 0;
    hold();
    for (size_t i = 0; i < g_app_count; i++) {
        char name[400];
        narrow(g_apps[i].name, name, sizeof name);
        size_t n = strlen(name);
        if (used + n + 1 <= cap) { memcpy(out + used, name, n); out[used + n] = '\n'; }
        used += n + 1;
    }
    release();
    return used;
}

// The program with this name, or the shortest name that starts with it: "Word" finds "Word 2021".
// People say "Claude desktop" or "the Spotify app" for what the Start menu calls "Claude" and "Spotify".
static bool cut_kind(wchar_t *name) {
    static const wchar_t *const KINDS[] = { L" desktop", L" app", L" application", L" program", L" for windows" };
    size_t n = wcslen(name);
    for (size_t i = 0; i < sizeof KINDS / sizeof *KINDS; i++) {
        size_t k = wcslen(KINDS[i]);
        if (n > k && !_wcsicmp(name + n - k, KINDS[i])) { name[n - k] = 0; return true; }
    }
    return false;
}

static const App *find_app(const wchar_t *name) {
    const App *best = NULL;
    size_t n = wcslen(name);
    for (size_t i = 0; i < g_app_count; i++) { // only this thread changes the list
        const App *a = &g_apps[i];
        if (!_wcsicmp(a->name, name)) return a;
        if (!_wcsnicmp(a->name, name, n) && a->name[n] == L' ' && (!best || wcslen(a->name) < wcslen(best->name))) best = a;
    }
    return best;
}

typedef struct { const App *app; HWND found; } Search;

static BOOL CALLBACK window_of(HWND w, LPARAM arg) {
    Search *s = (Search *)arg;
    if (!is_place(w) || GetWindow(w, GW_OWNER) || !GetWindowTextLengthW(w)) return TRUE;
    IPropertyStore *store = NULL;
    bool same = false;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(w, &IS_STORE, (void **)&store))) {
        PROPVARIANT v = { 0 };
        if (SUCCEEDED(IPropertyStore_GetValue(store, &KEY_APP_ID, &v)) && v.vt == VT_LPWSTR) same = !_wcsicmp(v.pwszVal, s->app->id);
        PropVariantClear(&v);
        IPropertyStore_Release(store);
    }
    if (!same && s->app->target[0]) {
        wchar_t path[MAX_PATH];
        program_of(w, path);
        same = !_wcsicmp(path, s->app->target);
    }
    if (!same) return TRUE;
    s->found = w;
    return FALSE;
}

static bool start(const wchar_t *what) {
    SHELLEXECUTEINFOW x = { .cbSize = sizeof x, .fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC, .lpVerb = L"open", .lpFile = what, .nShow = SW_SHOWNORMAL };
    AllowSetForegroundWindow(ASFW_ANY);
    return ShellExecuteExW(&x);
}

// Whether something is there to open "spotify:". Windows would show a box about it otherwise.
static bool can_start(const wchar_t *run) {
    if (!run[0]) return false;
    if (!wcsncmp(run, L"shell:", 6)) return true; // Windows' own folders, such as Downloads
    if (run[1] == L':' && run[2] == L'\\') return GetDriveTypeW((wchar_t[]){ run[0], L':', L'\\', 0 }) > DRIVE_NO_ROOT_DIR; // a whole drive, or a file on it
    wchar_t scheme[64];
    wcsncpy_s(scheme, 64, run, _TRUNCATE);
    wchar_t *colon = wcschr(scheme, L':');
    if (!colon) return true;
    *colon = 0;
    return RegGetValueW(HKEY_CLASSES_ROOT, scheme, L"URL Protocol", RRF_RT_ANY, NULL, NULL, NULL) == ERROR_SUCCESS;
}

typedef struct { HWND all[256], fresh, browser; int count; bool first; } Before;

static BOOL CALLBACK note_window(HWND w, LPARAM arg) {
    Before *b = (Before *)arg;
    if (!is_place(w) || GetWindow(w, GW_OWNER) || !GetWindowTextLengthW(w)) return TRUE;
    if (b->first) { if (b->count < 256) b->all[b->count++] = w; return TRUE; }
    if (!b->browser && is_browser(w)) b->browser = w;
    for (int i = 0; i < b->count; i++) if (b->all[i] == w) return TRUE;
    if (!b->fresh) b->fresh = w;
    return TRUE;
}

static void note_windows(Before *b) {
    *b = (Before){ .first = true };
    EnumWindows(note_window, (LPARAM)b);
    b->first = false;
}

// Waits until a window that wasn't in front is. Windows leaves some behind the others, and those are brought to the front.
// Never release a dependent typing step on a timeout.
static bool wait_for_window(HWND was, bool browser, DWORD ms, Before *b) {
    ULONGLONG begin = GetTickCount64();
    wchar_t name[256] = L"", now[256] = L"";
    GetWindowTextW(was, name, 256);
    while (GetTickCount64() - begin < ms) {
        HWND w = GetForegroundWindow();
        // The Explorer may open a folder as another tab of the window that is in front already.
        if (w == was && !browser && is_place(w) && GetWindowTextW(w, now, 256) && wcscmp(name, now) && has_pages(w)) return true;
        // When the overview or the Start menu was in front, the window before it comes back first, and isn't what was opened.
        bool early = !is_place(was) && !browser && GetTickCount64() - begin < 700, old = false;
        for (int i = 0; early && i < b->count; i++) old = old || b->all[i] == w;
        if (old) w = NULL;
        if (is_place(w) && (browser ? is_browser(w) : w != was)) return true;
        if (!rest(15)) return false;
        if (GetTickCount64() - begin < 500) continue; // most come to the front by themselves
        b->fresh = b->browser = NULL;
        EnumWindows(note_window, (LPARAM)b);
        HWND behind = b->fresh ? b->fresh : browser && GetTickCount64() - begin > 1500 ? b->browser : NULL;
        if (behind && (!browser || is_browser(behind)) && bring_front(behind)) return true;
    }
    return false;
}

// ---- Files and folders ----

// Small letters, digits and single spaces.
static void plain_name(const wchar_t *from, wchar_t *to, int cap) {
    int n = 0;
    for (; *from && n < cap - 2; from++) {
        if (IsCharAlphaNumericW(*from)) to[n++] = *from;
        else if (n && to[n - 1] != L' ') to[n++] = L' ';
    }
    while (n && to[n - 1] == L' ') n--;
    to[n] = 0;
    CharLowerW(to);
}

// Programs and scripts are never started by a name that only sounds like theirs.
static bool runs_code(const wchar_t *file) {
    static const wchar_t *const KINDS[] = { L"exe", L"bat", L"cmd", L"com", L"msi", L"ps1", L"vbs", L"vbe", L"js", L"jse", L"wsf", L"scr", L"hta", L"reg", L"dll", L"jar", L"pif", L"msc", L"cpl", L"sh", L"py" };
    const wchar_t *dot = wcsrchr(file, L'.');
    if (!dot) return false;
    for (size_t i = 0; i < sizeof KINDS / sizeof *KINDS; i++) if (!_wcsicmp(dot + 1, KINDS[i])) return true;
    return false;
}

typedef struct { wchar_t want[128], path[1024]; int score; } Hunt;

static void hunt(Hunt *h, const wchar_t *folder, int deeper) {
    wchar_t path[1024], name[256];
    WIN32_FIND_DATAW d;
    if (swprintf_s(path, 1024, L"%s\\*", folder) < 0) return;
    HANDLE all = FindFirstFileExW(path, FindExInfoBasic, &d, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
    if (all == INVALID_HANDLE_VALUE) return;
    for (int i = 0; i < 4000; i++) {
        bool inside = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
        if (d.cFileName[0] != L'.' && !(d.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) && (inside || !runs_code(d.cFileName))) {
            wchar_t bare[256];
            wcscpy_s(bare, 256, d.cFileName);
            wchar_t *dot = inside ? NULL : wcsrchr(bare, L'.');
            if (dot) *dot = 0;
            plain_name(bare, name, 256);
            size_t n = wcslen(h->want);
            int score = !wcscmp(name, h->want) ? 6 : !wcsncmp(name, h->want, n) && name[n] == L' ' ? 4 : n > 3 && wcsstr(name, h->want) ? 2 : 0;
            if (score && deeper) score++; // what lies nearer comes first
            if (score > h->score && swprintf_s(h->path, 1024, L"%s\\%s", folder, d.cFileName) > 0) h->score = score;
            if (inside && deeper && h->score < 7 && swprintf_s(path, 1024, L"%s\\%s", folder, d.cFileName) > 0) hunt(h, path, deeper - 1);
        }
        if (!FindNextFileW(all, &d)) break;
    }
    FindClose(all);
}

// Something of theirs with this name: on the desktop, in Downloads, Documents and so on, or one folder further down.
static bool find_file(const wchar_t *name, wchar_t out[1024]) {
    static const GUID PLACES[] = {
        { 0xb4bfcc3a, 0xdb2c, 0x424c, { 0xb0, 0x29, 0x7f, 0xe9, 0x9a, 0x87, 0xc6, 0x41 } }, // the desktop
        { 0xc4aa340d, 0xf20f, 0x4863, { 0xaf, 0xef, 0xf8, 0x7e, 0xf2, 0xe6, 0xba, 0x25 } }, // the one everybody shares
        { 0xfdd39ad0, 0x238f, 0x46af, { 0xad, 0xb4, 0x6c, 0x85, 0x48, 0x03, 0x69, 0xc7 } }, // Documents
        { 0x374de290, 0x123f, 0x4565, { 0x91, 0x64, 0x39, 0xc4, 0x92, 0x5e, 0x46, 0x7b } }, // Downloads
        { 0x33e28130, 0x4e1e, 0x4676, { 0x83, 0x5a, 0x98, 0x39, 0x5c, 0x3b, 0xc3, 0xbb } }, // Pictures
        { 0x18989b1d, 0x99b5, 0x455b, { 0x84, 0x1c, 0xab, 0x7c, 0x74, 0xe4, 0xdd, 0xfc } }, // Videos
        { 0x4bd8d571, 0x6d19, 0x48d3, { 0xbe, 0x97, 0x42, 0x22, 0x20, 0x08, 0x0e, 0x43 } }, // Music
    };
    static const wchar_t *const KINDS[] = { L" folder", L" file", L" document", L" sheet", L" spreadsheet", L" picture", L" photo" };
    static Hunt h;
    h = (Hunt){ 0 };
    plain_name(name, h.want, 128);
    for (int round = 0; round < 2 && h.score == 0 && h.want[0]; round++) {
        for (size_t i = 0; i < sizeof PLACES / sizeof *PLACES && h.score < 7; i++) {
            wchar_t *place = NULL;
            if (SUCCEEDED(SHGetKnownFolderPath(&PLACES[i], 0, NULL, &place))) hunt(&h, place, 1);
            CoTaskMemFree(place);
        }
        // "Budget sheet" may only be called "budget".
        for (size_t i = 0; i < sizeof KINDS / sizeof *KINDS && h.score == 0; i++) {
            size_t n = wcslen(h.want), k = wcslen(KINDS[i]);
            if (n > k && !wcscmp(h.want + n - k, KINDS[i])) { h.want[n - k] = 0; break; }
        }
    }
    wcscpy_s(out, 1024, h.path);
    return h.score > 0;
}

static bool g_same;
bool desk_same(void) { return g_same; }

// ---- Windows' own switches ----

enum { SOUND_TO = 100 }; // from here on it is how loud it should be, in percent
static uint32_t sound(int32_t what);

// Every window hears of it. Some take their time to answer, which nobody has to wait for.
static DWORD WINAPI tell_all(void *what) {
    DWORD_PTR got;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)what, SMTO_ABORTIFHUNG, 100, &got);
    return 0;
}

static uint32_t shade(bool light) { // the dark or the light look, for programs and for the taskbar
    static const wchar_t *const WHERE = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    DWORD on = light;
    if (RegSetKeyValueW(HKEY_CURRENT_USER, WHERE, L"AppsUseLightTheme", REG_DWORD, &on, sizeof on) != ERROR_SUCCESS) return CTL_FAILED;
    RegSetKeyValueW(HKEY_CURRENT_USER, WHERE, L"SystemUsesLightTheme", REG_DWORD, &on, sizeof on);
    QueueUserWorkItem(tell_all, (void *)L"ImmersiveColorSet", WT_EXECUTELONGFUNCTION);
    return CTL_OK;
}

static uint32_t power(const wchar_t *how) { // programs with unsaved work still ask
    if (!wcscmp(how, L"sleep")) {
        HMODULE lib = LoadLibraryExW(L"powrprof.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        BOOLEAN (WINAPI *sleep)(BOOLEAN, BOOLEAN, BOOLEAN) = lib ? (BOOLEAN (WINAPI *)(BOOLEAN, BOOLEAN, BOOLEAN))(void *)GetProcAddress(lib, "SetSuspendState") : NULL;
        return sleep && sleep(FALSE, FALSE, FALSE) ? CTL_OK : CTL_FAILED;
    }
    UINT what = !wcscmp(how, L"off") ? EWX_POWEROFF | EWX_HYBRID_SHUTDOWN : !wcscmp(how, L"restart") ? EWX_REBOOT : EWX_LOGOFF;
    HANDLE mine = NULL;
    TOKEN_PRIVILEGES may = { .PrivilegeCount = 1, .Privileges = { { .Attributes = SE_PRIVILEGE_ENABLED } } };
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &mine)) {
        if (LookupPrivilegeValueW(NULL, L"SeShutdownPrivilege", &may.Privileges[0].Luid)) AdjustTokenPrivileges(mine, FALSE, &may, 0, NULL, NULL);
        CloseHandle(mine);
    }
    return ExitWindowsEx(what, SHTDN_REASON_FLAG_PLANNED) ? CTL_OK : CTL_FAILED;
}

static uint32_t open_page(const wchar_t *address) {
    static Before before;
    note_windows(&before);
    if (!start(address)) return CTL_FAILED;
    return wait_for_window(GetForegroundWindow(), true, 6000, &before) ? CTL_OK : CTL_FAILED;
}

static BOOL CALLBACK any_browser(HWND w, LPARAM out) {
    if (!is_place(w) || !is_browser(w) || GetWindow(w, GW_OWNER) || !GetWindowTextLengthW(w)) return TRUE;
    *(HWND *)out = w;
    return FALSE;
}

// Closes the window of a program, wherever that is. It comes to the front when it asks what to do with something that isn't saved.
static uint32_t close_app(const App *app) {
    Search s = { .app = app };
    if (app) EnumWindows(window_of, (LPARAM)&s);
    if (!s.found) return CTL_NOT_THERE;
    if (is_protected(s.found)) return CTL_PROTECTED;
    if (!PostMessageW(s.found, WM_CLOSE, 0, 0)) return CTL_FAILED;
    for (int i = 0; i < 25; i++) {
        if (!IsWindow(s.found) || !IsWindowVisible(s.found) || hidden_by_system(s.found)) return CTL_OK;
        if (!rest(20)) return CTL_STOPPED;
    }
    bring_front(s.found);
    return CTL_OK;
}

static uint32_t open_app(const Job *j) {
    static wchar_t file[1024];
    static Before before;
    if (!wcscmp(j->b, L"lock:")) return LockWorkStation() ? CTL_OK : CTL_FAILED;
    if (!wcsncmp(j->b, L"volume:", 7)) return sound(SOUND_TO + _wtoi(j->b + 7));
    if (!wcsncmp(j->b, L"theme:", 6)) return shade(!wcscmp(j->b + 6, L"light"));
    if (!wcsncmp(j->b, L"power:", 6)) return power(j->b + 6);
    if (!wcscmp(j->b, L"browser:")) { // the one they used last, or whichever Windows opens pages with
        HWND w = NULL;
        EnumWindows(any_browser, (LPARAM)&w);
        return w && bring_front(w) ? CTL_OK : open_page(L"https://www.google.com/");
    }
    const App *app = j->a[0] ? find_app(j->a) : NULL;
    if (!app && j->a[0]) {
        wchar_t name[128];
        wcsncpy_s(name, 128, j->a, _TRUNCATE);
        while (!app && cut_kind(name)) app = find_app(name);
    }
    if (!wcscmp(j->b, L"close:")) return close_app(app);
    HWND was = GetForegroundWindow();
    note_windows(&before);
    // The settings have one window, which only turns to another page when it is open already.
    if (!app && !wcsncmp(j->b, L"ms-settings:", 12)) {
        Search s = { .app = find_app(L"Settings") };
        if (s.app) EnumWindows(window_of, (LPARAM)&s);
        if (s.found) {
            if (!start(j->b)) return CTL_NOT_FOUND;
            bring_front(s.found);
            return rest(120) ? CTL_OK : CTL_STOPPED;
        }
    }
    if (app) {
        Search s = { .app = app };
        EnumWindows(window_of, (LPARAM)&s);
        if (s.found && bring_front(s.found)) { g_same = s.found == was; return CTL_OK; }
        wchar_t what[400];
        swprintf_s(what, 400, L"shell:AppsFolder\\%s", app->id);
        if (!start(what)) return CTL_FAILED;
    } else if (can_start(j->b)) {
        if (!start(j->b)) return CTL_NOT_FOUND;
    } else if (!find_file(j->a, file) || !start(file)) return CTL_NOT_FOUND;
    if (!wait_for_window(was, false, 8000, &before)) return CTL_FAILED;
    if (app) {
        Search opened = { .app = app };
        // A splash screen or another program may have taken focus first.
        ULONGLONG since = GetTickCount64();
        do {
            window_of(GetForegroundWindow(), (LPARAM)&opened);
            if (opened.found) return CTL_OK;
            if (!rest(25)) return CTL_STOPPED;
        } while (GetTickCount64() - since < 1800);
        return CTL_FAILED;
    }
    return CTL_OK;
}

static bool title_has(HWND w, const wchar_t *what) { // "*" for any page
    if (!wcscmp(what, L"*")) return true;
    wchar_t title[512] = L"";
    GetWindowTextW(w, title, 512);
    return what[0] && wcsstr(title, what);
}

// Whether the text cursor is in the browser's own address bar and not in a page. Without this, Enter could send a message.
// Puts `address` there too, when it is given and the browser lets it: `*put` says whether it did.
static bool in_address_bar(const wchar_t *address, bool *put) {
    IUIAutomation *ui = NULL;
    IUIAutomationElement *field = NULL, *at = NULL;
    IUIAutomationTreeWalker *walk = NULL;
    bool yes = false;
    if (SUCCEEDED(CoCreateInstance(&MAKE_AUTOMATION, NULL, CLSCTX_INPROC_SERVER, &IS_AUTOMATION, (void **)&ui)) &&
        SUCCEEDED(IUIAutomation_get_ControlViewWalker(ui, &walk)) && SUCCEEDED(IUIAutomation_GetFocusedElement(ui, &field)) && field) {
        CONTROLTYPEID type = 0;
        IUIAutomationElement_get_CurrentControlType(field, &type);
        yes = type == UIA_EditControlTypeId || type == UIA_ComboBoxControlTypeId;
        at = field;
        IUIAutomationElement_AddRef(at);
        for (int i = 0; yes && at && i < 24; i++) {
            IUIAutomationElement *up = NULL;
            if (FAILED(IUIAutomationTreeWalker_GetParentElement(walk, at, &up))) up = NULL;
            IUIAutomationElement_Release(at);
            at = up;
            if (at && SUCCEEDED(IUIAutomationElement_get_CurrentControlType(at, &type)) && type == UIA_DocumentControlTypeId) yes = false;
        }
        IUnknown *some = NULL;
        IUIAutomationValuePattern *value = NULL;
        if (yes && address && SUCCEEDED(IUIAutomationElement_GetCurrentPattern(field, UIA_ValuePatternId, &some)) && some &&
            SUCCEEDED(IUnknown_QueryInterface(some, &IS_VALUE, (void **)&value))) {
            BSTR text = SysAllocString(address);
            *put = SUCCEEDED(IUIAutomationValuePattern_SetValue(value, text));
            SysFreeString(text);
            IUIAutomationValuePattern_Release(value);
        }
        if (some) IUnknown_Release(some);
    }
    if (at) IUIAutomationElement_Release(at);
    if (field) IUIAutomationElement_Release(field);
    if (walk) IUIAutomationTreeWalker_Release(walk);
    if (ui) IUIAutomation_Release(ui);
    return yes;
}

// Goes to another page in the tab in front, when that tab shows the site already.
static uint32_t replace_page(const Job *j) {
    HWND w = place();
    // A page that was opened a moment ago has no name yet.
    for (int i = 0; i < 60 && !(is_browser(w) && title_has(w, j->b)); i++) {
        if (j->n == 0) break;
        if (!rest(50)) return CTL_STOPPED;
        w = place();
    }
    if (!is_browser(w) || !title_has(w, j->b) || is_protected(w) || !bring_front(w) || !hands_off()) return stopped() ? CTL_STOPPED : open_page(j->a);
    press(VK_CONTROL, 'L', 0);
    bool there = false, put = false;
    for (int i = 0; i < 12 && !there; i++) {
        if (!rest(25)) return CTL_STOPPED;
        there = in_address_bar(j->a, &put);
    }
    if (!there) return open_page(j->a);
    if (!put && !write_text(j->a)) return stopped() ? CTL_STOPPED : CTL_FAILED;
    press(VK_DELETE, 0, 0); // what the browser added from its history
    if (GetForegroundWindow() != w || !press(VK_RETURN, 0, 0)) return CTL_FAILED;
    // The browser goes to the page once it has read all keys, and puts the text cursor there.
    for (int i = 0; i < 60; i++) {
        if (!rest(25)) return CTL_STOPPED;
        if (!in_address_bar(NULL, NULL)) return CTL_OK;
    }
    return CTL_FAILED;
}

// ---- Music, videos and sound ----

// Calls a method that only gives something back. `slot` is its place in the object's list, as in the Windows SDK's header.
static HRESULT ask(void *object, int slot, void *out) {
    return ((HRESULT(STDMETHODCALLTYPE *)(void *, void *))(*(void ***)object)[slot])(object, out);
}

static void let_go(void *object) { if (object) IUnknown_Release((IUnknown *)object); }

// Waits for something Windows does in the background, and gives back its result.
static bool finished(void *task, void *out) {
    IUnknown *info = NULL;
    int status = 0;
    if (FAILED(IUnknown_QueryInterface((IUnknown *)task, &IS_ASYNC, (void **)&info))) return false;
    for (int i = 0; i < 200 && status == 0; i++) {
        if (FAILED(ask(info, 7, &status))) break; // IAsyncInfo.Status
        if (status == 0 && !rest(5)) break;
    }
    let_go(info);
    return status == 1 && SUCCEEDED(ask(task, 8, out)); // IAsyncOperation.GetResults
}

enum { PLAYING = 4, SESSION_NOW = 6, SESSION_ALL = 7, SESSION_INFO = 9, SESSION_PLAY = 10, SESSION_PAUSE = 11, SESSION_NEXT = 16, SESSION_PREVIOUS = 17 };

static bool is_playing(void *session) {
    void *info = NULL;
    int status = 0;
    if (FAILED(ask(session, SESSION_INFO, &info)) || !info) return false;
    ask(info, 7, &status);
    let_go(info);
    return status == PLAYING;
}

static bool tell_player(void *session, int slot) {
    void *task = NULL;
    unsigned char ok = 0;
    if (FAILED(ask(session, slot, &task)) || !task) return false;
    bool done = finished(task, &ok);
    let_go(task);
    return done && ok;
}

// Windows knows every player that shows up beside its volume control. Asking it is exact, where the play key only ever swaps.
static uint32_t media(int32_t what) {
    static const wchar_t NAME[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
    HSTRING_HEADER header;
    HSTRING name;
    void *factory = NULL, *task = NULL, *manager = NULL, *list = NULL, *now = NULL;
    uint32_t answer = CTL_NOTHING_ON;
    if (FAILED(WindowsCreateStringReference(NAME, sizeof NAME / sizeof *NAME - 1, &header, &name)) || FAILED(RoGetActivationFactory(name, &IS_MEDIA, &factory))) return CTL_FAILED;
    if (SUCCEEDED(ask(factory, 6, &task)) && task && finished(task, &manager) && manager) {
        if (what == 0) {
            unsigned count = 0;
            if (SUCCEEDED(ask(manager, SESSION_ALL, &list)) && list) ask(list, 7, &count);
            for (unsigned i = 0; i < count; i++) {
                void *one = NULL;
                if (FAILED(((HRESULT(STDMETHODCALLTYPE *)(void *, unsigned, void **))(*(void ***)list)[6])(list, i, &one)) || !one) continue;
                if (is_playing(one) && tell_player(one, SESSION_PAUSE)) answer = CTL_OK;
                let_go(one);
            }
        } else if (SUCCEEDED(ask(manager, SESSION_NOW, &now)) && now) {
            bool playing = is_playing(now);
            if (what == 1) answer = playing || tell_player(now, SESSION_PLAY) ? CTL_OK : CTL_NOTHING_ON;
            else answer = tell_player(now, what == 2 ? SESSION_NEXT : SESSION_PREVIOUS) ? CTL_OK : CTL_NOTHING_ON;
        }
    }
    let_go(now);
    let_go(list);
    let_go(manager);
    let_go(task);
    let_go(factory);
    return answer;
}

static uint32_t sound(int32_t what) {
    if (what >= 2 && what < SOUND_TO) {
        for (int i = 0; i < 5; i++) if (!press(what == 2 ? VK_VOLUME_UP : VK_VOLUME_DOWN, 0, 0)) return CTL_FAILED; // 2 % each
        return CTL_OK;
    }
    IMMDeviceEnumerator *all = NULL;
    IMMDevice *speakers = NULL;
    IAudioEndpointVolume *volume = NULL;
    BOOL muted = what == 1;
    if (SUCCEEDED(CoCreateInstance(&MAKE_DEVICES, NULL, CLSCTX_ALL, &IS_DEVICES, (void **)&all)) &&
        SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(all, eRender, eMultimedia, &speakers)) &&
        SUCCEEDED(IMMDevice_Activate(speakers, &IS_VOLUME, CLSCTX_ALL, NULL, (void **)&volume)))
        IAudioEndpointVolume_GetMute(volume, &muted);
    bool got = volume != NULL;
    if (got && what >= SOUND_TO) {
        got = SUCCEEDED(IAudioEndpointVolume_SetMasterVolumeLevelScalar(volume, (float)(what - SOUND_TO) / 100.0f, NULL));
        if (what > SOUND_TO) IAudioEndpointVolume_SetMute(volume, FALSE, NULL);
    }
    if (volume) IAudioEndpointVolume_Release(volume);
    if (speakers) IMMDevice_Release(speakers);
    if (all) IMMDeviceEnumerator_Release(all);
    if (!got || what >= SOUND_TO) return got ? CTL_OK : CTL_FAILED;
    // The key, and not the setting, so that Windows shows what happened.
    return muted == (what == 0) || press(VK_VOLUME_MUTE, 0, 0) ? CTL_OK : CTL_FAILED;
}

// ---- What see.c needs ----

HWND desk_place(void) { return place(); }
bool desk_is_place(HWND w) { return is_place(w); }
WORD desk_key(const wchar_t *name) { return key_named(name); }
bool desk_front(HWND w) { return bring_front(w); }
bool desk_rest(DWORD ms) { return rest(ms); }
bool desk_hands_off(void) { return hands_off(); }
bool desk_write(const wchar_t *text) { return write_text(text); }
bool desk_protected(HWND w) { return is_protected(w); }
bool desk_browser(HWND w) { return is_browser(w); }
void desk_narrow(const wchar_t *s, char *out, int cap) { narrow(s, out, cap); }
void desk_program(HWND w, wchar_t out[64]) { wchar_t path[MAX_PATH]; program_of(w, path); short_name(path, out); }
void desk_spot(int32_t x, int32_t y, int32_t how) { tell(CTL_EV_SPOT, x, y, how, NULL); }

// The place of a job that is for the whole window: its middle, or where the keyboard writes.
static void window_spot(HWND w, bool writes) {
    POINT at;
    if (writes && see_caret(&at)) { desk_spot(at.x, at.y, CTL_SPOT_WRITE); return; }
    at = open_spot(w);
    desk_spot(at.x, at.y, CTL_SPOT_WINDOW);
}

bool desk_press(const WORD *keys, UINT n) {
    INPUT in[8];
    UINT k = 0;
    if (n > 4) return false;
    for (UINT i = 0; i < n; i++) key(&in[k++], keys[i], false);
    for (UINT i = n; i--;) key(&in[k++], keys[i], true);
    return SendInput(k, in, sizeof *in) == k;
}

// ---- One job after another ----

static bool fills_screen(HWND w) {
    MONITORINFO m = { .cbSize = sizeof m };
    RECT r;
    GetWindowRect(w, &r);
    return GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m) && r.left <= m.rcMonitor.left && r.top <= m.rcMonitor.top &&
           r.right >= m.rcMonitor.right && r.bottom >= m.rcMonitor.bottom && !(GetWindowLongPtrW(w, GWL_STYLE) & WS_CAPTION);
}

static bool is_terminal(HWND w) {
    wchar_t name[64];
    return GetClassNameW(w, name, 64) && (!wcscmp(name, L"ConsoleWindowClass") || !wcscmp(name, L"CASCADIA_HOSTING_WINDOW_CLASS") || !wcscmp(name, L"mintty"));
}

// A question of the browser, such as whether a page may know where they are, keeps the keys from the address. Escape leaves it open.
static bool past_bubble(HWND w) {
    HWND front = GetForegroundWindow();
    if (front == w || GetAncestor(front, GA_ROOTOWNER) != w) return true;
    if (!press(VK_ESCAPE, 0, 0)) return false;
    for (int i = 0; i < 40 && IsWindowVisible(front); i++) if (!rest(5)) return false;
    return true;
}

// Whatever comes next may be about to paste it, and a busy program takes a while to copy.
static uint32_t press_copies(const wchar_t *keys) {
    bool copies = !_wcsicmp(keys, L"ctrl+c") || !_wcsicmp(keys, L"ctrl+x");
    DWORD before = GetClipboardSequenceNumber();
    uint32_t went = press_named(keys);
    if (!copies || went != CTL_OK) return went;
    // In a terminal these keys end what is running there. Anywhere else a second time does no harm when the first copied nothing.
    bool terminal = is_terminal(GetForegroundWindow()), again = terminal || !!_wcsicmp(keys, L"ctrl+c");
    ULONGLONG from = GetTickCount64();
    while (GetClipboardSequenceNumber() == before) {
        ULONGLONG took = GetTickCount64() - from;
        if (took > 1500) return terminal ? CTL_OK : CTL_NOT_THERE;
        if (took > 500 && !again) { again = true; press_named(keys); }
        if (!rest(5)) return CTL_STOPPED;
    }
    for (int i = 0; i < 20 && GetOpenClipboardWindow(); i++) if (!rest(5)) return CTL_STOPPED;
    return CTL_OK;
}

// Goes to the browser's address bar. A page that is busy keeps these keys for a while and gets the next ones too, so those wait
// until the text cursor is there.
static uint32_t to_address_bar(void) {
    for (int turn = 0; turn < 2; turn++) {
        if (press_named(L"ctrl+l") != CTL_OK) return stopped() ? CTL_STOPPED : CTL_FAILED;
        for (int i = 0; i < 30; i++) {
            if (in_address_bar(NULL, NULL)) return CTL_OK;
            if (!rest(20)) return CTL_STOPPED;
        }
    }
    return CTL_OK; // a browser that doesn't say where the cursor is
}

// "Show the desktop" and "show my windows again". Windows' own key for it forgets what it hid as soon as another window appears, and
// ours may, so this remembers them: from front to back, and which of them filled the screen.
typedef struct { HWND w; bool full; } Hid;
static Hid g_hid[64];
static int g_hid_count;

static BOOL CALLBACK hide_one(HWND w, LPARAM out) {
    (void)out;
    // The window of this app goes too, but not its bar.
    bool own = ours(w) && IsWindowVisible(w) && !(GetWindowLongPtrW(w, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST));
    if (!(own || is_place(w)) || IsIconic(w) || !GetWindowTextLengthW(w) || !(GetWindowLongPtrW(w, GWL_STYLE) & WS_MINIMIZEBOX) || is_protected(w)) return TRUE;
    if (g_hid_count == sizeof g_hid / sizeof *g_hid) return FALSE;
    g_hid[g_hid_count++] = (Hid){ w, IsZoomed(w) != 0 };
    return TRUE;
}

static uint32_t show_desk(void) {
    Hid before[64];
    int many = g_hid_count;
    memcpy(before, g_hid, sizeof before);
    g_hid_count = 0;
    EnumWindows(hide_one, 0);
    if (!g_hid_count) { memcpy(g_hid, before, sizeof before); g_hid_count = many; } // they are hidden already
    SetForegroundWindow(GetShellWindow());
    for (int i = 0; i < g_hid_count; i++) if (!IsIconic(g_hid[i].w)) ShowWindowAsync(g_hid[i].w, SW_SHOWMINNOACTIVE);
    return CTL_OK;
}

static uint32_t show_again(void) {
    HWND first = NULL;
    for (int i = g_hid_count - 1; i >= 0; i--) {
        HWND w = g_hid[i].w;
        if (!IsWindow(w) || !IsIconic(w)) continue;
        ShowWindowAsync(w, g_hid[i].full ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE);
        first = w;
    }
    g_hid_count = 0;
    if (!first) { // somebody else hid them, with one of two keys, and each has another one that brings them back
        if (!hands_off() || press_named(L"win+shift+m") != CTL_OK) return stopped() ? CTL_STOPPED : CTL_FAILED;
        for (int i = 0; i < 20; i++) {
            wchar_t kind[64] = L"";
            GetClassNameW(GetForegroundWindow(), kind, 64);
            if (wcscmp(kind, L"Progman") && wcscmp(kind, L"WorkerW")) return CTL_OK;
            if (!rest(20)) return CTL_STOPPED;
        }
        return press_named(L"win+d");
    }
    for (int i = 0; i < 40 && IsIconic(first); i++) if (!rest(10)) return CTL_STOPPED;
    // The others come after it, and one of them may take the front.
    for (int i = 0, stays = 0; i < 40 && stays < 8 && IsWindow(first); i++) {
        if (GetForegroundWindow() == first) stays++;
        else stays = 0, bring_front(first);
        if (!rest(15)) return CTL_STOPPED;
    }
    return CTL_OK;
}

// A page that was asked for a moment ago has to come before it can be scrolled. Its name shows when it does.
static ULONGLONG g_page_at;
static wchar_t g_page_was[256];
static bool page_came(HWND w, DWORD more) {
    enum { COMES_MS = 3000 };
    while (GetTickCount64() - g_page_at < COMES_MS && is_browser(w)) {
        wchar_t name[256] = L"";
        GetWindowTextW(w, name, 256);
        if (wcscmp(name, g_page_was) && wcsncmp(name, L"Untitled", 8) && _wcsnicmp(name, L"New tab", 7)) {
            g_page_at = 0;
            return rest(more); // the first of it is there, and grows
        }
        if (!rest(25)) return false;
        w = place();
    }
    return true;
}

// A new window for a note. Older Notepads take a moment to open it, and what is typed meanwhile would go into the old one.
static uint32_t press_new_note(HWND w) {
    wchar_t name[64] = L"";
    GetWindowTextW(w, name, 64);
    if (!wcscmp(name, L"Untitled - Notepad")) return rest(80) ? CTL_OK : CTL_STOPPED; // it was just opened, and is empty
    if (press_named(L"ctrl+shift+n") != CTL_OK) return stopped() ? CTL_STOPPED : CTL_FAILED;
    for (int i = 0; i < 100; i++) {
        HWND now = GetForegroundWindow();
        if (now != w && is_place(now) && one_of(now, (const wchar_t *const[]){ L"notepad" }, 1)) return rest(80) ? CTL_OK : CTL_STOPPED;
        if (!rest(20)) return CTL_STOPPED;
    }
    return CTL_FAILED;
}

// The key for the full screen does nothing while the player of a video that was just chosen is still coming.
static uint32_t press_full(HWND w) {
    bool was = fills_screen(w);
    for (int turn = 0; turn < 3; turn++) {
        if (press_named(L"f") != CTL_OK) return stopped() ? CTL_STOPPED : CTL_FAILED;
        for (int i = 0; i < 36; i++) {
            if (fills_screen(w) != was) return CTL_OK;
            if (!rest(25)) return CTL_STOPPED;
        }
    }
    return CTL_OK;
}

static uint32_t work_window(const Job *j, HWND w) {
    bool tabs = j->job >= CTL_NEXT_TAB && j->job <= CTL_CLOSE_TAB, pages = j->job >= CTL_BACK && j->job <= CTL_REFRESH;
    if (j->job == CTL_KEYS && (!_wcsicmp(j->a, L"win+d") || !_wcsicmp(j->a, L"win+m"))) return show_desk();
    if (j->job == CTL_KEYS && !_wcsicmp(j->a, L"win+shift+m")) return show_again();
    // Windows' own keys need no window: "close this desktop" is asked for in front of an empty one.
    if (!w && j->job == CTL_KEYS && !_wcsnicmp(j->a, L"win", 3)) return hands_off() ? press_named(j->a) : CTL_FAILED;
    if (!w) return CTL_NO_WINDOW;
    if ((tabs && !has_tabs(w)) || (pages && !has_pages(w))) return CTL_NOT_THERE;
    if (is_protected(w)) return CTL_PROTECTED;
    // Windows' own key puts a window that stands on one side into the corner above, and shows all the others beside it.
    if (j->job == CTL_KEYS && !_wcsicmp(j->a, L"win+up") && !IsZoomed(w) && (GetWindowLongPtrW(w, GWL_STYLE) & WS_MAXIMIZEBOX)) return ShowWindowAsync(w, SW_MAXIMIZE) ? CTL_OK : CTL_FAILED;
    if (j->job == CTL_SCROLL && !page_came(w, 250)) return CTL_STOPPED;
    // A key of the video that was just chosen, such as the one for the full screen, does nothing before that one is there.
    bool new_video = j->job == CTL_KEYS && !_wcsicmp(j->a, L"f") && GetTickCount64() - g_page_at < 3000 && title_has(w, L"YouTube");
    if (j->job == CTL_KEYS && !j->a[1] && !page_came(w, 700)) return CTL_STOPPED;
    if (j->job == CTL_SCROLL) window_spot(w, false);
    if (j->job == CTL_SCROLL && abs(j->n) > 2) { // a little, at the pace of somebody who reads
        if (!turn_wheel(w, j->n > 0 ? -100 : 100, false, false)) return CTL_FAILED;
        for (ULONGLONG until = GetTickCount64() + (abs(j->n) == 3 ? 650 : 1500); GetTickCount64() < until; Sleep(10)) if (stopped()) return CTL_STOPPED;
        return CTL_OK;
    }
    int far_as = j->job == CTL_SCROLL && j->a[0] ? max(10, min(_wtoi(j->a), 500)) : 100; // percent
    if (j->job == CTL_SCROLL) return turn_wheel(w, j->n == 1 ? -6 * far_as : j->n == -1 ? 6 * far_as : j->n == 2 ? -24000 : 24000, abs(j->n) == 1, false) ? CTL_OK : CTL_FAILED;
    if (j->job == CTL_HAND) return turn_wheel(w, (j->n == CTL_HAND_TURN_LEFT ? -1 : 1) * max(10, min(_wtoi(j->a), 20000)), false, true) ? CTL_OK : CTL_FAILED;
    if (j->job == CTL_FULL_SCREEN && j->n == 2) return ShowWindowAsync(w, SW_MINIMIZE) ? CTL_OK : CTL_FAILED;
    if (j->job == CTL_FULL_SCREEN && fills_screen(w) == (j->n == 1)) return CTL_OK;
    if (j->job == CTL_KEYS && !_wcsicmp(j->a, L"ctrl+l") && !(hands_off() && past_bubble(w))) return stopped() ? CTL_STOPPED : CTL_FAILED;
    if (!bring_front(w) || !hands_off()) return stopped() ? CTL_STOPPED : CTL_FAILED;
    for (int i = 1; j->job == CTL_KEYS && i < min(j->n, 20); i++) if (press_named(j->a) != CTL_OK || !rest(35)) return stopped() ? CTL_STOPPED : CTL_FAILED;
    window_spot(w, j->job == CTL_TYPE && GetCurrentThreadId() != g_beside_id); // where the text cursor is, only the other thread can ask
    bool ok = false;
    switch (j->job) {
        case CTL_BACK: ok = press(VK_MENU, VK_LEFT, 0); break;
        case CTL_FORWARD: ok = press(VK_MENU, VK_RIGHT, 0); break;
        case CTL_REFRESH: ok = press(VK_F5, 0, 0); break;
        case CTL_NEXT_TAB: ok = press(VK_CONTROL, VK_TAB, 0); break;
        case CTL_PREVIOUS_TAB: ok = press(VK_CONTROL, VK_SHIFT, VK_TAB); break;
        case CTL_NEW_TAB: ok = press(VK_CONTROL, 'T', 0); break;
        case CTL_CLOSE_TAB: ok = press(VK_CONTROL, 'W', 0); break;
        case CTL_FULL_SCREEN: ok = press(VK_F11, 0, 0); break;
        case CTL_TYPE: ok = write_text(j->a); break;
        case CTL_KEYS: return new_video ? press_full(w) : !_wcsicmp(j->a, L"ctrl+shift+n") && one_of(w, (const wchar_t *const[]){ L"notepad" }, 1) ? press_new_note(w) : is_browser(w) && !_wcsicmp(j->a, L"ctrl+l") ? to_address_bar() : press_copies(j->a);
    }
    return ok ? CTL_OK : stopped() ? CTL_STOPPED : CTL_FAILED;
}

static uint32_t raise_window(const wchar_t *number) {
    HWND w = (HWND)(uintptr_t)_wcstoui64(number, NULL, 10);
    if (!is_place(w)) return CTL_NO_WINDOW;
    if (is_protected(w)) return CTL_PROTECTED;
    if (!bring_front(w)) return CTL_FAILED;
    return rest(60) ? CTL_OK : CTL_STOPPED;
}

static ULONGLONG g_job_end; // when the last job was done

static void run(const Job *j) {
    wchar_t name[128] = L"";
    HWND from = GetForegroundWindow(), w = place();
    uint32_t answer;
    bool aside = g_plays_on && GetCurrentThreadId() == g_beside_id; // the game goes on
    if (j->job != CTL_PLAY && j->job != CTL_PICTURE && j->job != CTL_AT && j->job != CTL_LEARN && !aside) play_stop(); // the hands are needed for something else
    if (j->job != CTL_LOOK) g_same = false;
    bool step = j->job != CTL_LOOK && j->job != CTL_PICTURE && j->job != CTL_AT && j->job != CTL_LEARN && j->job != CTL_NUMBERS;
    if (step) see_step();
    bool comes = j->job == CTL_PAGE || j->job == CTL_REPLACE || (j->job == CTL_PRESS && is_browser(w) && title_has(w, L"YouTube"));
    if (comes) {
        g_page_was[0] = 0;
        if (w && is_browser(w)) GetWindowTextW(w, g_page_was, 256);
    }
    switch (j->job) {
        case CTL_APP: answer = open_app(j); break;
        case CTL_PAGE: answer = open_page(j->a); break;
        case CTL_RAISE: answer = raise_window(j->a); break;
        case CTL_REPLACE: answer = replace_page(j); break;
        case CTL_MEDIA: answer = media(j->n); break;
        case CTL_SOUND: answer = sound(j->n); break;
        case CTL_LOOK: answer = see_look(j->n, j->a, j->b[0] != 0); break;
        case CTL_PRESS: answer = see_press(j->n, j->a); break;
        case CTL_FILL: answer = see_fill(j->n, j->a); break;
        case CTL_PICTURE: answer = see_picture(j->n); break;
        case CTL_AT: answer = see_at(j->n, name, 128); break;
        case CTL_TOUCH: answer = see_touch(j->n, j->a); break;
        case CTL_NUMBERS: answer = see_numbers(); break;
        case CTL_GRIP: answer = see_grip(j->a, j->b); break;
        case CTL_HAND:
            if (w) app_name(w, name);
            answer = j->n >= CTL_HAND_TURN_LEFT ? work_window(j, w) : hands_here(j->n, _wtoi(j->a));
            break;
        case CTL_PLAY: answer = !page_came(w, 1000) ? CTL_STOPPED : play_go(j->a, j->n, name, 128); break;
        case CTL_LEARN: answer = CTL_OK; if (j->n == CTL_LEARN_FILE) icons_file(j->a); else icons_proved(j->n); break;
        default:
            // A new tab is asked for in front of any window, and only a browser has them.
            if (j->job == CTL_NEW_TAB && !(w && has_tabs(w))) {
                HWND b = NULL;
                EnumWindows(any_browser, (LPARAM)&b);
                if (!b) { answer = open_page(L"https://www.google.com/"); break; }
                w = b;
            }
            if (w) app_name(w, name);
            answer = work_window(j, w);
    }
    if (step) see_stepped();
    if (comes) g_page_at = GetTickCount64();
    g_job_end = GetTickCount64();
    if (stopped()) answer = CTL_STOPPED;
    int32_t took = (int32_t)(GetTickCount64() - j->asked);
    // Somebody who typed the command wants to type the next one. After a spoken one, what was asked for stays in front.
    // Keys that a program hasn't read yet are lost when its window leaves the front, so it gets time to read them.
    HWND to = GetForegroundWindow();
    if (j->back && from && ours(from) && to != from && !IsIconic(from)) {
        DWORD_PTR got;
        rest(j->job == CTL_TYPE ? min(60 + 3 * (DWORD)wcslen(j->a), 1500) : 60);
        SendMessageTimeoutW(to, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &got);
        bring_front(from);
    }
    if (GetCurrentThreadId() == g_beside_id) { hold(); g_beside_on = false; release(); SetEvent(g_work); } // the next one may come as soon as this is told
    tell(CTL_EV_DONE, (int32_t)j->number, (int32_t)answer, took, name);
}

// ---- Keeping up with the screen ----

// What changes in a window is read once it has stood still for QUIET_MS, or after AT_MOST_MS when it never does. Another window or
// tab is read at once, and again and again for FRESH_MS while the rest of it comes. Between two looks there is as long as OFTEN
// times what the last one took, so that keeping up never takes more than a part of one core. For STEP_MS after a job nothing is read, because the next one mostly comes at once and would have to wait.
enum { QUIET_MS = 50, AT_MOST_MS = 200, BETWEEN_MS = 60, OFTEN = 3, FRESH_MS = 1500, FRESH_BETWEEN_MS = 15, GLANCE_MS = 50, PARTS = 4, STEP_MS = 40, HEAVY_MS = 100 };
static volatile LONG g_watch, g_say_anyway;
static ULONGLONG g_look_took, g_look_end, g_fresh; // `g_fresh`: when another window or tab came to the front, or 0 once it is read
static ULONGLONG g_glance;   // when to glance at the picture next
static bool g_only_drawn; // Windows said nothing, only the picture is another
static int g_useless;     // how many looks in a row found nothing new after that. There are fewer and fewer of them then
static HWINEVENTHOOK g_changes;
static HWND g_changes_in;           // the window whose changes are reported
static ULONGLONG g_changed, g_first_change; // the last change, and the first one since the last look

// Whether this is something that changes again and again, such as the time in a video that plays. Waiting for that to stand still
// would take for ever, and it is no news. What comes, goes or moves to another place in the window always is.
static bool restless(DWORD event, HWND w, LONG object, LONG child) {
    enum { OFTEN = 3, SOON_MS = 3000 };
    static struct { HWND w; LONG object, child; int times; ULONGLONG at; } all[24];
    enum { N = sizeof all / sizeof *all };
    if (event < EVENT_OBJECT_STATECHANGE || event > EVENT_OBJECT_VALUECHANGE) return false;
    ULONGLONG now = GetTickCount64();
    int oldest = 0;
    for (int i = 0; i < N; i++) {
        if (all[i].w == w && all[i].object == object && all[i].child == child) {
            all[i].times = now - all[i].at < SOON_MS ? all[i].times + 1 : 1;
            all[i].at = now;
            return all[i].times > OFTEN;
        }
        if (all[i].at < all[oldest].at) oldest = i;
    }
    all[oldest].w = w;
    all[oldest].object = object;
    all[oldest].child = child;
    all[oldest].times = 1;
    all[oldest].at = now;
    return false;
}

static void CALLBACK on_change(HWINEVENTHOOK h, DWORD event, HWND w, LONG object, LONG child, DWORD thread, DWORD time) {
    (void)h, (void)thread, (void)time;
    if (object == OBJID_CURSOR || object == OBJID_CARET || object == OBJID_ALERT) return;
    if (w && GetAncestor(w, GA_ROOT) != g_changes_in && GetWindow(GetAncestor(w, GA_ROOT), GW_OWNER) != g_changes_in) return;
    if (w && restless(event, w, object, child)) return;
    g_changed = GetTickCount64();
    if (!g_first_change) g_first_change = g_changed;
    g_only_drawn = false;
    if (event == EVENT_OBJECT_NAMECHANGE && object == OBJID_WINDOW && w == g_changes_in) g_fresh = g_changed; // another tab or page
}

static BOOL CALLBACK by_another(HWND w, LPARAM arg) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == *(DWORD *)arg) return TRUE;
    *(DWORD *)arg = 0;
    return FALSE;
}

// Windows reports what changes in the window in front. It is asked about that program only, because all of them together say
// something all the time. Some windows show what another program draws, such as Settings, and then all have to be asked.
static void follow_changes(void) {
    HWND w = g_watch ? place() : NULL;
    if (w == g_changes_in) return;
    if (g_changes) UnhookWinEvent(g_changes);
    g_changes = NULL;
    g_changes_in = w;
    if (!w) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    EnumChildWindows(w, by_another, (LPARAM)&pid);
    g_changes = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_VALUECHANGE, NULL, on_change, pid, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    on_change(NULL, 0, NULL, 0, 0, 0, 0);
    g_fresh = g_changed;
}

bool desk_known(HWND w) { follow_changes(); return g_changes && w == g_changes_in && !g_first_change; }
void desk_looked(void) { g_first_change = 0; }
void desk_again(void) { g_changed = GetTickCount64(); if (!g_first_change) g_first_change = g_changed; }

void desk_seen(bool other) { tell(CTL_EV_SEEN, other, 0, 0, NULL); }
bool desk_waits(void) { hold(); bool some = g_job_count > 0 || g_beside_on; release(); return some; }

// Looks again when something has changed. Says after how many milliseconds it has to be asked again.
static DWORD keep_up(void) {
    follow_changes();
    if (g_beside_on) return INFINITE; // its end wakes this
    if (!g_watch) return INFINITE;
    ULONGLONG now = GetTickCount64();
    HWND w = place();
    if (!w || fills_screen(w)) return INFINITE; // a film or a game
    // Not everything that changes is reported: scrolling often isn't, and what a program draws by itself never is.
    DWORD glance = g_watch < 2 ? INFINITE : GLANCE_MS;
    if (g_watch == 2 && !g_first_change && now >= max(g_glance, g_job_end + STEP_MS)) {
        reads(true);
        int parts = live_news(w);
        reads(false);
        ULONGLONG then = GetTickCount64();
        g_glance = then + max(GLANCE_MS, OFTEN * (then - now)); // without a graphics card a glance takes long
        now = then;
        if (parts >= PARTS) { g_changed = g_first_change = now; g_only_drawn = true; }
    }
    if (!g_first_change) return glance;
    bool fresh = g_fresh && now - g_fresh < FRESH_MS;
    if (!fresh && g_watch < 2) return INFINITE;
    if (!g_only_drawn) g_useless = 0;
    ULONGLONG due = fresh ? g_first_change : min(g_changed + QUIET_MS, g_first_change + AT_MOST_MS);
    due = max(due, g_look_end + (fresh ? max(FRESH_BETWEEN_MS, g_look_took < HEAVY_MS ? g_look_took / 2 : g_look_took * 2) : max(BETWEEN_MS, OFTEN * g_look_took) << g_useless));
    due = max(due, g_job_end + STEP_MS);
    if (now < due) return min(glance, (DWORD)(due - now));
    bool drawn = g_only_drawn;
    g_only_drawn = false;
    reads(true);
    g_useless = see_again(InterlockedExchange(&g_say_anyway, 0)) || !drawn ? 0 : min(g_useless + 1, 5);
    reads(false);
    g_look_end = GetTickCount64();
    g_look_took = g_look_end - now;
    return 0;
}

bool desk_reports(void) { return g_changes != NULL; }

bool desk_changed(void) { follow_changes(); return !g_changes || g_first_change; }

bool desk_settle(void) { return desk_calm(300, 150); }

bool desk_calm(DWORD starts, DWORD still) {
    enum { LONGEST_MS = 1200 };
    for (ULONGLONG from = GetTickCount64();;) {
        follow_changes(); // another window may have come
        if (!g_changes) return rest(max(starts, 300));
        ULONGLONG now = GetTickCount64();
        if (g_first_change ? now - g_changed >= still : now - from >= starts) return true;
        if (now - from >= LONGEST_MS) return true; // a video never stands still
        if (!rest(min(20, still / 3))) return false;
    }
}

void ctl_watch(uint32_t how) {
    g_watch = (LONG)how;
    if (how == 2) g_say_anyway = 1;
    if (g_work) SetEvent(g_work);
}

static DWORD WINAPI beside_thread(void *arg) {
    (void)arg;
    g_beside_id = GetCurrentThreadId();
    OleInitialize(NULL);
    HANDLE wake[2] = { g_quit, g_beside_go };
    static Job j;
    for (DWORD what; (what = MsgWaitForMultipleObjects(2, wake, FALSE, INFINITE, QS_ALLINPUT)) != WAIT_OBJECT_0;) {
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (what != WAIT_OBJECT_0 + 1) continue;
        hold();
        j = g_beside_job;
        bool off = stopped(); // before it began
        if (off) g_beside_on = false;
        release();
        if (off) SetEvent(g_work); else run(&j);
    }
    OleUninitialize();
    return 0;
}

static DWORD WINAPI work_thread(void *arg) {
    (void)arg;
    OleInitialize(NULL);
    HWINEVENTHOOK front = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, on_front, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_last = place();
    read_apps();
    HANDLE wake[2] = { g_quit, g_work };
    while (WaitForSingleObject(g_quit, 0) != WAIT_OBJECT_0) {
        static Job j;
        hold();
        bool some = g_job_count > 0 && !g_beside_on;
        if (some) {
            j = g_jobs[g_job_first];
            g_job_first = (g_job_first + 1) % JOBS;
            g_job_count--;
            g_job_halts = g_halts;
            g_reads = j.job == CTL_LOOK || j.job == CTL_PICTURE;
            g_plays_on = j.job == CTL_PLAY;
            g_let_go = 0;
        }
        release();
        if (some) {
            run(&j);
            g_plays_on = 0;
            reads(false);
            if (j.job == CTL_LOOK) live_warm(place()); // a picture may be next
            continue;
        }
        MsgWaitForMultipleObjects(2, wake, FALSE, keep_up(), QS_ALLINPUT);
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    if (front) UnhookWinEvent(front);
    if (g_changes) UnhookWinEvent(g_changes);
    see_quit();
    words_quit();
    live_quit();
    OleUninitialize();
    return 0;
}

void ctl_do(uint32_t number, uint32_t job, int32_t n, const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len) {
    hold();
    bool beside = false;
    if (g_job_count < JOBS) {
        Job *j = &g_jobs[(g_job_first + g_job_count) % JOBS];
        *j = (Job){ .number = number, .job = job & ~(uint32_t)CTL_COME_BACK, .n = n, .back = (job & CTL_COME_BACK) != 0, .asked = GetTickCount64() };
        wide(a, a_len, j->a, TEXT);
        wide(b, b_len, j->b, 256);
        beside = g_beside && (g_reads || (g_plays_on && (j->job == CTL_SOUND || j->job == CTL_MEDIA))) && !g_beside_on && can_beside(j);
        // Nothing that waits already may be overtaken, but for what only looks.
        for (uint32_t i = 0; i < g_job_count; i++) { uint32_t waits = g_jobs[(g_job_first + i) % JOBS].job; if (waits != CTL_LOOK && waits != CTL_LEARN && waits != CTL_PICTURE) beside = false; }
        if (g_reads && j->job != CTL_LOOK && j->job != CTL_LEARN && j->job != CTL_PICTURE) g_let_go = 1;
        if (beside) { g_beside_job = *j; g_beside_on = true; g_beside_halts = g_halts; } else g_job_count++;
    }
    release();
    SetEvent(beside ? g_beside_go : g_work);
}

void ctl_halt(void) {
    hold();
    g_job_count = 0;
    g_halts++;
    release();
    play_stop();
    hands_let_go();
}

void ctl_back(void) {
    if (!ours(GetForegroundWindow())) return; // the person went somewhere else already
    HWND w = place();
    if (w) SetForegroundWindow(w);
}

typedef struct { uint8_t *out; size_t cap, size; } Lines;

static BOOL CALLBACK add_window(HWND w, LPARAM arg) {
    Lines *l = (Lines *)arg;
    wchar_t name[128] = L"", title[512] = L"";
    char line[2400], first[512], second[1700];
    if (!is_place(w) || !GetWindowTextW(w, title, 512)) return TRUE;
    app_name(w, name);
    for (wchar_t *c = title; *c; c++) if (*c < 32) *c = L' ';
    for (wchar_t *c = name; *c; c++) if (*c < 32) *c = L' ';
    narrow(name, first, sizeof first);
    narrow(title, second, sizeof second);
    size_t n = (size_t)snprintf(line, sizeof line, "%llu\t%s\t%s\n", (unsigned long long)(uintptr_t)w, first, second);
    if (l->size + n <= l->cap) memcpy(l->out + l->size, line, n);
    l->size += n;
    return TRUE;
}

uint64_t ctl_windows(uint8_t *out, size_t cap) {
    Lines l = { .out = out, .cap = cap };
    EnumWindows(add_window, (LPARAM)&l);
    return l.size;
}

uint64_t ctl_front(uint8_t *out, size_t cap) {
    HWND w = place();
    if (!w) return 0;
    wchar_t name[128] = L"", title[512] = L"";
    char text[2048], first[512];
    app_name(w, name);
    GetWindowTextW(w, title, 512);
    narrow(name, first, sizeof first);
    size_t n = (size_t)snprintf(text, sizeof text, "%s\n", first);
    for (wchar_t *c = title; *c; c++) if (*c == L'\n' || *c == L'\r') *c = L' ';
    narrow(title, text + n, (int)(sizeof text - n - 24));
    n = strlen(text);
    n += (size_t)snprintf(text + n, sizeof text - n, "\n%llu", (unsigned long long)(uintptr_t)w);
    if (n <= cap) memcpy(out, text, n);
    return n;
}

// ---- Start and stop ----

void ctl_wake(void) { blood_win_wake_ui(); }

uint32_t ctl_works(void) { return 1; }

uint32_t ctl_start(void) {
    if (g_thread) return 0;
    // Places on the screen are pixels everywhere here. The app's own interface has said so already, and then this does nothing.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_quit = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_work = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_beside_go = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_beside = CreateThread(NULL, 0, beside_thread, NULL, 0, NULL);
    g_thread = CreateThread(NULL, 0, work_thread, NULL, 0, NULL);
    return g_thread ? 0 : 2;
}

void ctl_quit(void) {
    if (!g_thread) return;
    ctl_halt();
    SetEvent(g_quit);
    WaitForSingleObject(g_thread, 2000);
    if (g_beside) WaitForSingleObject(g_beside, 500);
}
