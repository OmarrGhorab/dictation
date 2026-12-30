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
#include <audioclient.h>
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
#include "hear.h"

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
static const GUID IS_AUDIO = { 0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 } }; // IID_IAudioClient
static const GUID IS_CAPTURE = { 0xc8adbd64, 0xe71e, 0x48a0, { 0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17 } }; // IID_IAudioCaptureClient
static const GUID MAKE_AUTOMATION = { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } }; // CLSID_CUIAutomation
static const GUID IS_AUTOMATION = { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } }; // IID_IUIAutomation
static const GUID IS_VALUE = { 0xa94cd8b1, 0x0844, 0x4cd6, { 0x9d, 0x2d, 0x64, 0x05, 0x37, 0xab, 0x39, 0xe9 } }; // IID_IUIAutomationValuePattern
static const GUID IS_ASYNC = { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } }; // IID_IAsyncInfo
static const GUID IS_MEDIA = { 0x2050c4ee, 0x11a0, 0x57de, { 0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45 } }; // IGlobalSystemMediaTransportControlsSessionManagerStatics
static const PROPERTYKEY KEY_APP_ID = { { 0x9f4c2855, 0x9f79, 0x4b39, { 0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3 } }, 5 }; // PKEY_AppUserModel_ID
static const PROPERTYKEY KEY_TARGET = { { 0xb9b4b3fc, 0x2b51, 0x4a42, { 0xb5, 0xd8, 0x32, 0x41, 0x46, 0xaf, 0xcf, 0x25 } }, 2 }; // PKEY_Link_TargetParsingPath

// Blood's window code, in this same program: it ends the interface's wait, and lets a program draw its own title bar.
void blood_win_wake_ui(void);
uint32_t blood_win_set_titlebar(void *hwnd, float height_pt, uint32_t flags, const float *client_rects_xywh, uint32_t rect_count);

enum { OURS = 0x4354524c, TEXT = 2048, EVENTS = 64, JOBS = 32 };

typedef struct { uint32_t number, job; int32_t n; ULONGLONG asked; wchar_t a[TEXT], b[256]; } Job;
typedef struct { uint32_t kind; int32_t a, b, c; char text[256]; } Event;
typedef struct { wchar_t name[128], id[320], target[MAX_PATH]; } App;

static CRITICAL_SECTION g_lock;
static HANDLE g_work, g_ready, g_show, g_quit, g_once, g_mic_on, g_mic_off, g_threads[3];
static Event g_events[EVENTS];
static uint32_t g_event_first, g_event_count;
static Job g_jobs[JOBS];
static uint32_t g_job_first, g_job_count;
static App *g_apps;
static size_t g_app_count;
static volatile LONG g_halts, g_busy;
static HWND volatile g_last; // the window that was in front before this program's own
static HHOOK g_hook;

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
    EnterCriticalSection(&g_lock);
    if (g_event_count < EVENTS) {
        Event *e = &g_events[(g_event_first + g_event_count++) % EVENTS];
        *e = (Event){ .kind = kind, .a = a, .b = b, .c = c };
        if (text) narrow(text, e->text, sizeof e->text);
    }
    LeaveCriticalSection(&g_lock);
    blood_win_wake_ui();
}

uint32_t ctl_event(int32_t *a, int32_t *b, int32_t *c, uint8_t *text, size_t cap) {
    EnterCriticalSection(&g_lock);
    Event e = { 0 };
    if (g_event_count) {
        e = g_events[g_event_first];
        g_event_first = (g_event_first + 1) % EVENTS;
        g_event_count--;
    }
    LeaveCriticalSection(&g_lock);
    *a = e.a;
    *b = e.b;
    *c = e.c;
    if (cap) snprintf((char *)text, cap, "%s", e.text);
    return e.kind;
}

void tell_plain(uint32_t kind, int32_t a) { tell(kind, a, 0, 0, NULL); }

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

// The window a command is for: the one in front, or the one that was in front before the person came to ours.
static HWND place(void) {
    HWND w = GetForegroundWindow();
    if (is_place(w)) return w;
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

static LONG g_job_halts; // how often Esc had been pressed when the job began

static bool stopped(void) { return g_halts != g_job_halts; }

// Waits without letting this thread's windows and COM calls get stuck. False when Esc was pressed.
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
    if (GetForegroundWindow() == w) return true;
    if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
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
        { L"printscreen", VK_SNAPSHOT },
    };
    if (s[0] && !s[1]) return (s[0] >= L'a' && s[0] <= L'z') ? (WORD)(s[0] - 32) : (s[0] >= L'0' && s[0] <= L'9') ? (WORD)s[0] : 0;
    int f = s[0] == L'f' ? _wtoi(s + 1) : 0;
    if (f >= 1 && f <= 12) return (WORD)(VK_F1 + f - 1);
    for (size_t i = 0; i < sizeof NAMES / sizeof *NAMES; i++) if (!wcscmp(s, NAMES[i].say)) return NAMES[i].vk;
    return 0;
}

static uint32_t press_named(const wchar_t *keys) {
    WORD vk[4];
    UINT n = 0;
    wchar_t text[64], *next = NULL;
    wcsncpy_s(text, 64, keys, _TRUNCATE);
    CharLowerW(text);
    for (wchar_t *one = wcstok_s(text, L"+", &next); one; one = wcstok_s(NULL, L"+", &next)) {
        WORD k = key_named(one);
        if (!k || n == 4) return CTL_NOT_FOUND;
        vk[n++] = k;
    }
    return n && desk_press(vk, n) ? CTL_OK : CTL_FAILED;
}

// Turns the wheel over a window. The pointer stays where it is: when it's somewhere else, the window gets the message itself.
static bool turn_wheel(HWND w, int notches) {
    int delta = notches * WHEEL_DELTA;
    POINT p;
    GetCursorPos(&p);
    if (GetAncestor(WindowFromPoint(p), GA_ROOT) == w) {
        INPUT in = { .type = INPUT_MOUSE, .mi = { .mouseData = (DWORD)delta, .dwFlags = MOUSEEVENTF_WHEEL, .dwExtraInfo = OURS } };
        return SendInput(1, &in, sizeof in) == 1;
    }
    RECT r;
    GetWindowRect(w, &r);
    POINT middle = { (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
    HWND to = w;
    for (;;) {
        POINT at = middle;
        ScreenToClient(to, &at);
        HWND in = ChildWindowFromPointEx(to, at, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!in || in == to) break;
        to = in;
    }
    int step = notches > 0 ? WHEEL_DELTA * 6 : -WHEEL_DELTA * 6; // what fits into a message
    for (int left = delta; left; left -= step) {
        if (abs(left) < abs(step)) step = left;
        if (!PostMessageW(to, WM_MOUSEWHEEL, MAKEWPARAM(0, step), MAKELPARAM(middle.x, middle.y))) return false;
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
    EnterCriticalSection(&g_lock);
    free(g_apps);
    g_apps = apps;
    g_app_count = apps ? n : 0;
    LeaveCriticalSection(&g_lock);
    tell(CTL_EV_APPS, (int32_t)n, 0, 0, NULL);
}

uint64_t ctl_apps(uint8_t *out, size_t cap) {
    size_t used = 0;
    EnterCriticalSection(&g_lock);
    for (size_t i = 0; i < g_app_count; i++) {
        char name[400];
        narrow(g_apps[i].name, name, sizeof name);
        size_t n = strlen(name);
        if (used + n + 1 <= cap) { memcpy(out + used, name, n); out[used + n] = '\n'; }
        used += n + 1;
    }
    LeaveCriticalSection(&g_lock);
    return used;
}

// The program with this name, or the shortest name that starts with it: "Word" finds "Word 2021".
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
    wchar_t scheme[64];
    wcsncpy_s(scheme, 64, run, _TRUNCATE);
    wchar_t *colon = wcschr(scheme, L':');
    if (!colon) return true;
    *colon = 0;
    return RegGetValueW(HKEY_CLASSES_ROOT, scheme, L"URL Protocol", RRF_RT_ANY, NULL, NULL, NULL) == ERROR_SUCCESS;
}

// Waits until a window that wasn't in front is. It may take a program long to show one, and then it's still a success.
static void wait_for_window(HWND was, bool browser, DWORD ms) {
    for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) {
        HWND w = GetForegroundWindow();
        if (is_place(w) && (w != was || (browser && is_browser(w)))) return;
        if (!rest(15)) return;
    }
}

static uint32_t open_app(const Job *j) {
    const App *app = find_app(j->a);
    HWND was = GetForegroundWindow();
    if (app) {
        Search s = { .app = app };
        EnumWindows(window_of, (LPARAM)&s);
        if (s.found && bring_front(s.found)) return CTL_OK;
        wchar_t what[400];
        swprintf_s(what, 400, L"shell:AppsFolder\\%s", app->id);
        if (!start(what)) return CTL_FAILED;
    } else if (!can_start(j->b) || !start(j->b)) return CTL_NOT_FOUND;
    wait_for_window(was, false, 8000);
    return CTL_OK;
}

static uint32_t open_page(const wchar_t *address) {
    if (!start(address)) return CTL_FAILED;
    wait_for_window(GetForegroundWindow(), true, 6000);
    return CTL_OK;
}

static bool title_has(HWND w, const wchar_t *what) {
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
    if (what >= 2) {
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
    if (volume) IAudioEndpointVolume_Release(volume);
    if (speakers) IMMDevice_Release(speakers);
    if (all) IMMDeviceEnumerator_Release(all);
    if (!got) return CTL_FAILED;
    // The key, and not the setting, so that Windows shows what happened.
    return muted == (what == 0) || press(VK_VOLUME_MUTE, 0, 0) ? CTL_OK : CTL_FAILED;
}

// ---- What see.c needs ----

HWND desk_place(void) { return place(); }
bool desk_is_place(HWND w) { return is_place(w); }
bool desk_front(HWND w) { return bring_front(w); }
bool desk_rest(DWORD ms) { return rest(ms); }
bool desk_hands_off(void) { return hands_off(); }
bool desk_write(const wchar_t *text) { return write_text(text); }
bool desk_protected(HWND w) { return is_protected(w); }
void desk_narrow(const wchar_t *s, char *out, int cap) { narrow(s, out, cap); }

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

static uint32_t work_window(const Job *j, HWND w) {
    bool tabs = j->job >= CTL_NEXT_TAB && j->job <= CTL_CLOSE_TAB, pages = j->job >= CTL_BACK && j->job <= CTL_REFRESH;
    if (!w) return CTL_NO_WINDOW;
    if ((tabs && !has_tabs(w)) || (pages && !has_pages(w))) return CTL_NOT_THERE;
    if (is_protected(w)) return CTL_PROTECTED;
    if (j->job == CTL_SCROLL) return turn_wheel(w, j->n == 1 ? -6 : j->n == -1 ? 6 : j->n == 2 ? -240 : 240) ? CTL_OK : CTL_FAILED;
    if (j->job == CTL_FULL_SCREEN && fills_screen(w) == (j->n == 1)) return CTL_OK;
    if (!bring_front(w) || !hands_off()) return stopped() ? CTL_STOPPED : CTL_FAILED;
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
        case CTL_KEYS: return press_named(j->a);
    }
    return ok ? CTL_OK : stopped() ? CTL_STOPPED : CTL_FAILED;
}

static void run(const Job *j) {
    wchar_t name[128] = L"";
    HWND from = GetForegroundWindow(), w = place();
    uint32_t answer;
    switch (j->job) {
        case CTL_APP: answer = open_app(j); break;
        case CTL_PAGE: answer = open_page(j->a); break;
        case CTL_REPLACE: answer = replace_page(j); break;
        case CTL_MEDIA: answer = media(j->n); break;
        case CTL_SOUND: answer = sound(j->n); break;
        case CTL_LOOK: answer = see_look(j->n); break;
        case CTL_PRESS: answer = see_press(j->n, j->a); break;
        case CTL_FILL: answer = see_fill(j->n, j->a); break;
        default:
            if (w) app_name(w, name);
            answer = work_window(j, w);
    }
    if (stopped()) answer = CTL_STOPPED;
    int32_t took = (int32_t)(GetTickCount64() - j->asked);
    // Somebody who typed the command wants to type the next one.
    // Keys that a program hasn't read yet are lost when its window leaves the front, so it gets time to read them.
    HWND to = GetForegroundWindow();
    if (from && ours(from) && to != from && j->job < CTL_LOOK) {
        DWORD_PTR got;
        rest(j->job == CTL_TYPE ? min(60 + 3 * (DWORD)wcslen(j->a), 1500) : 60);
        SendMessageTimeoutW(to, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &got);
        bring_front(from);
    }
    tell(CTL_EV_DONE, (int32_t)j->number, (int32_t)answer, took, name);
}

static DWORD WINAPI work_thread(void *arg) {
    (void)arg;
    OleInitialize(NULL);
    read_apps();
    HANDLE wake[2] = { g_quit, g_work };
    while (WaitForSingleObject(g_quit, 0) != WAIT_OBJECT_0) {
        static Job j;
        EnterCriticalSection(&g_lock);
        bool some = g_job_count > 0;
        if (some) {
            j = g_jobs[g_job_first];
            g_job_first = (g_job_first + 1) % JOBS;
            g_job_count--;
            g_job_halts = g_halts;
        }
        LeaveCriticalSection(&g_lock);
        if (some) { run(&j); continue; }
        MsgWaitForMultipleObjects(2, wake, FALSE, INFINITE, QS_ALLINPUT);
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    see_quit();
    OleUninitialize();
    return 0;
}

void ctl_do(uint32_t number, uint32_t job, int32_t n, const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len) {
    EnterCriticalSection(&g_lock);
    if (g_job_count < JOBS) {
        Job *j = &g_jobs[(g_job_first + g_job_count++) % JOBS];
        *j = (Job){ .number = number, .job = job, .n = n, .asked = GetTickCount64() };
        wide(a, a_len, j->a, TEXT);
        wide(b, b_len, j->b, 256);
    }
    LeaveCriticalSection(&g_lock);
    SetEvent(g_work);
}

void ctl_halt(void) {
    EnterCriticalSection(&g_lock);
    g_job_count = 0;
    g_halts++;
    LeaveCriticalSection(&g_lock);
}

void ctl_busy(uint32_t on) { g_busy = on != 0; }

uint64_t ctl_front(uint8_t *out, size_t cap) {
    HWND w = place();
    if (!w) return 0;
    wchar_t name[128] = L"", title[512] = L"";
    char text[2048], first[512];
    app_name(w, name);
    GetWindowTextW(w, title, 512);
    narrow(name, first, sizeof first);
    size_t n = (size_t)snprintf(text, sizeof text, "%s\n", first);
    narrow(title, text + n, (int)(sizeof text - n));
    n = strlen(text);
    if (n <= cap) memcpy(out, text, n);
    return n;
}

// ---- The program's own window ----

static float screen_scale(void) { return (float)GetDpiForSystem() / 96.0f; }

void ctl_window(uint64_t handle, uint32_t action) {
    HWND w = (HWND)(uintptr_t)handle;
    if (!IsWindow(w)) return;
    switch (action) {
        case CTL_WIN_DRESS:
            blood_win_set_titlebar(w, 44.0f, 1u, NULL, 0); // 1: the program draws the buttons
            SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            break;
        case CTL_WIN_MINIMIZE: ShowWindow(w, SW_MINIMIZE); break;
        case CTL_WIN_MAXIMIZE: ShowWindow(w, IsZoomed(w) ? SW_RESTORE : SW_MAXIMIZE); break;
        case CTL_WIN_FRONT:
            if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
            SetForegroundWindow(w);
            break;
        case CTL_WIN_DRAG:
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            break;
    }
}

void ctl_screen(int32_t *w, int32_t *h) {
    RECT r = { 0 };
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    *w = (int32_t)((float)r.right / screen_scale());
    *h = (int32_t)((float)r.bottom / screen_scale());
}

uint64_t ctl_program(uint8_t *out, size_t cap) {
    wchar_t path[MAX_PATH];
    char text[MAX_PATH * 3];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) *slash = 0;
    for (wchar_t *c = path; *c; c++) if (*c == L'\\') *c = L'/';
    narrow(path, text, sizeof text);
    size_t n = strlen(text);
    if (n <= cap) memcpy(out, text, n);
    return n;
}

// ---- Microphone ----

void mic_open(void) { ResetEvent(g_mic_off); SetEvent(g_mic_on); }
void mic_close(void) { SetEvent(g_mic_off); }

// Takes in sound until the key is let go. The microphone is closed the rest of the time.
static void listen_loop(IMMDeviceEnumerator *devices, HANDLE filled) {
    static const float quiet[HEAR_RATE / 10];
    IMMDevice *mic = NULL;
    IAudioClient *client = NULL;
    IAudioCaptureClient *sound = NULL;
    WAVEFORMATEX f = { .wFormatTag = WAVE_FORMAT_IEEE_FLOAT, .nChannels = 1, .nSamplesPerSec = HEAR_RATE, .wBitsPerSample = 32, .nBlockAlign = 4, .nAvgBytesPerSec = HEAR_RATE * 4 };
    HRESULT hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices, eCapture, eConsole, &mic);
    if (SUCCEEDED(hr)) hr = IMMDevice_Activate(mic, &IS_AUDIO, CLSCTX_ALL, NULL, (void **)&client);
    if (SUCCEEDED(hr))
        hr = IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, &f, NULL);
    if (SUCCEEDED(hr)) hr = IAudioClient_SetEventHandle(client, filled);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetService(client, &IS_CAPTURE, (void **)&sound);
    if (SUCCEEDED(hr)) hr = IAudioClient_Start(client);
    HANDLE wait[2] = { g_mic_off, filled };
    ULONGLONG last = GetTickCount64();
    while (SUCCEEDED(hr) && WaitForMultipleObjects(2, wait, FALSE, 500) != WAIT_OBJECT_0) {
        UINT32 n = 0;
        while (SUCCEEDED(hr = IAudioCaptureClient_GetNextPacketSize(sound, &n)) && n) {
            BYTE *data;
            DWORD flags;
            if (FAILED(hr = IAudioCaptureClient_GetBuffer(sound, &data, &n, &flags, NULL, NULL))) break;
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) for (UINT32 at = 0; at < n; at += HEAR_RATE / 10) hear_sound(quiet, min(n - at, HEAR_RATE / 10));
            else hear_sound((const float *)data, n);
            IAudioCaptureClient_ReleaseBuffer(sound, n);
            last = GetTickCount64();
        }
        if (SUCCEEDED(hr) && GetTickCount64() - last > 2000) hr = AUDCLNT_E_DEVICE_INVALIDATED; // open, but no sound comes
    }
    if (FAILED(hr)) hear_lost(hr == E_ACCESSDENIED ? CTL_MIC_BLOCKED : CTL_MIC_NONE);
    if (client) IAudioClient_Stop(client);
    if (sound) IAudioCaptureClient_Release(sound);
    if (client) IAudioClient_Release(client);
    if (mic) IMMDevice_Release(mic);
}

static DWORD WINAPI mic_thread(void *arg) {
    (void)arg;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    IMMDeviceEnumerator *devices = NULL;
    HRESULT hr = CoCreateInstance(&MAKE_DEVICES, NULL, CLSCTX_ALL, &IS_DEVICES, (void **)&devices);
    HANDLE filled = CreateEventW(NULL, FALSE, FALSE, NULL), wake[2] = { g_quit, g_mic_on };
    while (WaitForMultipleObjects(2, wake, FALSE, INFINITE) != WAIT_OBJECT_0) {
        if (SUCCEEDED(hr)) listen_loop(devices, filled); else hear_lost(CTL_MIC_NONE);
    }
    if (devices) IMMDeviceEnumerator_Release(devices);
    CloseHandle(filled);
    CoUninitialize();
    return 0;
}

// ---- The thread that listens to the keyboard ----

// Right Ctrl is the key to talk with. It never reaches other programs while it is held alone, so that it can't mix with
// the keys pressed for a command. Together with another key it is an ordinary Ctrl again.
static bool talk_key(const KBDLLHOOKSTRUCT *k, bool pressed) {
    static enum { UP, TALKING, ORDINARY } state;
    if (k->vkCode == VK_RCONTROL) {
        if (pressed && state == UP) { state = TALKING; hear_talk(CTL_TALK); }
        else if (!pressed && state == TALKING) { state = UP; hear_talk(CTL_TALK_OVER); }
        else if (!pressed) { bool swallow = state == UP; state = UP; return swallow; }
        return state != ORDINARY;
    }
    if (pressed && state == TALKING && k->vkCode != VK_ESCAPE) {
        // The other key has to come after Ctrl, so both are sent again, in that order.
        state = ORDINARY;
        hear_talk(CTL_TALK_DROP);
        INPUT in[2] = { 0 };
        key(&in[0], VK_RCONTROL, false);
        in[1] = (INPUT){ .type = INPUT_KEYBOARD, .ki = { .wVk = (WORD)k->vkCode, .wScan = (WORD)k->scanCode, .dwExtraInfo = OURS, .dwFlags = k->flags & LLKHF_EXTENDED ? KEYEVENTF_EXTENDEDKEY : 0 } };
        return SendInput(2, in, sizeof *in) == 2;
    }
    return false;
}

static LRESULT CALLBACK on_key(int code, WPARAM wp, LPARAM lp) {
    static bool swallow;
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    if (code != HC_ACTION || k->dwExtraInfo == OURS) return CallNextHookEx(NULL, code, wp, lp);
    bool pressed = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    if (talk_key(k, pressed)) return 1;
    if (k->vkCode != VK_ESCAPE) return CallNextHookEx(NULL, code, wp, lp);
    if (pressed && g_busy) {
        if (!swallow) { ctl_halt(); hear_talk(CTL_TALK_DROP); tell(CTL_EV_STOP, 0, 0, 0, NULL); }
        swallow = true;
        return 1;
    }
    if (!pressed && swallow) { swallow = false; return 1; }
    return CallNextHookEx(NULL, code, wp, lp);
}

static DWORD WINAPI key_thread(void *arg) {
    (void)arg;
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(NULL), 0);
    HWINEVENTHOOK front = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, on_front, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_last = place();
    SetEvent(g_ready);
    HANDLE wake[2] = { g_quit, g_show };
    for (;;) {
        DWORD what = MsgWaitForMultipleObjects(2, wake, FALSE, INFINITE, QS_ALLINPUT);
        if (what == WAIT_OBJECT_0) break;
        if (what == WAIT_OBJECT_0 + 1) tell(CTL_EV_SHOW, 0, 0, 0, NULL);
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    if (front) UnhookWinEvent(front);
    if (g_hook) UnhookWindowsHookEx(g_hook);
    return 0;
}

uint32_t ctl_start(void) {
    g_show = CreateEventW(NULL, FALSE, FALSE, L"Local\\DictationControlShow");
    g_once = CreateMutexW(NULL, FALSE, L"Local\\DictationControlOneCopy");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        AllowSetForegroundWindow(ASFW_ANY);
        SetEvent(g_show);
        return 1;
    }
    InitializeCriticalSection(&g_lock);
    g_quit = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_work = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_mic_on = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_mic_off = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!hear_start()) return 2;
    g_threads[0] = CreateThread(NULL, 0, key_thread, NULL, 0, NULL);
    g_threads[1] = CreateThread(NULL, 0, work_thread, NULL, 0, NULL);
    g_threads[2] = CreateThread(NULL, 0, mic_thread, NULL, 0, NULL);
    if (!g_threads[0] || !g_threads[1] || !g_threads[2]) return 2;
    WaitForSingleObject(g_ready, 3000);
    return 0;
}

void ctl_quit(void) {
    ctl_halt();
    hear_talk(CTL_TALK_DROP);
    SetEvent(g_quit);
    WaitForMultipleObjects(3, g_threads, TRUE, 2000);
    hear_quit();
}
