// Windows: WASAPI for the microphone, a keyboard hook for keys held down, a tray icon. Typing is in win_aim.c.
#include "win.h"
#include <audioclient.h>
#include <dxgi.h>
#include <mmdeviceapi.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct dict_chord g_chords[DICT_KEYS];
volatile uint32_t g_keys_on = 1;

#define HIDDEN_CLASS L"DictationHidden"
#define APP_TITLE L"Dictation"
enum { TRAY_ID = 1, WM_TRAY = WM_APP + 1, WM_REOPEN = WM_APP + 2, WM_KEEP_KEYS = WM_APP + 3, WM_RECORD = WM_APP + 4 };

// The Windows SDK names these but has no library that holds them for C.
static const GUID MAKE_DEVICES = { 0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e } }; // CLSID_MMDeviceEnumerator
static const GUID FACTORY = { 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };      // IID_IDXGIFactory1
static const GUID IS_DEVICES = { 0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 } }; // IID_IMMDeviceEnumerator
static const GUID IS_AUDIO = { 0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 } }; // IID_IAudioClient
static const GUID IS_CAPTURE = { 0xc8adbd64, 0xe71e, 0x48a0, { 0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17 } }; // IID_IAudioCaptureClient
static const PROPERTYKEY KEY_FRIENDLY_NAME = { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 }; // PKEY_Device_FriendlyName

// Blood's window code, in this same program: it ends the interface's wait, and lets the app draw its own title bar.
void blood_win_wake_ui(void);
uint32_t blood_win_set_titlebar(void *hwnd, float height_pt, uint32_t flags, const float *client_rects_xywh, uint32_t rect_count);

static HANDLE g_thread, g_ready, g_mic_thread, g_mic_stop, g_once;
HWND g_hidden;
static HHOOK g_hook;
static HWINEVENTHOOK g_switch, g_front;
static UINT g_taskbar_made;
static char g_mic_name[256];
static bool g_mic_open;

int wide(const uint8_t *s, size_t n, wchar_t *out, int cap) {
    int w = n ? MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, out, cap - 1) : 0;
    out[w] = 0;
    return w;
}

uint64_t narrow(const wchar_t *s, uint8_t *out, size_t cap) {
    char b[1024];
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, b, sizeof b, NULL, NULL);
    if (n < 1) return 0;
    if ((size_t)(n - 1) <= cap) memcpy(out, b, (size_t)(n - 1));
    return (uint64_t)(n - 1);
}

// ---- Screens ----
// Blood counts a screen's points from that screen's own corner, which stays where it is in pixels.

typedef HRESULT(WINAPI *GetDpi)(HMONITOR, int, UINT *, UINT *);
typedef struct { MONITORINFO m; float k; } Screen;

static bool screen_of(HMONITOR at, Screen *s) {
    static GetDpi get;
    static bool looked;
    UINT dpi = 0, same = 0;
    s->m = (MONITORINFO){ .cbSize = sizeof s->m };
    if (!looked) {
        HMODULE lib = LoadLibraryExW(L"shcore.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (lib) get = (GetDpi)(void *)GetProcAddress(lib, "GetDpiForMonitor");
        looked = true;
    }
    if (!get || get(at, 0, &dpi, &same) != S_OK || !dpi) dpi = GetDpiForSystem();
    s->k = (float)dpi / 96.0f;
    return GetMonitorInfoW(at, &s->m);
}

static void to_points(POINT p, int32_t *x, int32_t *y) {
    Screen s;
    *x = p.x;
    *y = p.y;
    if (!screen_of(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &s)) return;
    *x = s.m.rcMonitor.left + (int32_t)((float)(p.x - s.m.rcMonitor.left) / s.k);
    *y = s.m.rcMonitor.top + (int32_t)((float)(p.y - s.m.rcMonitor.top) / s.k);
}

// ---- Keys ----

// The two of each kind stand side by side, in the order of DICT_CTRL, DICT_ALT, DICT_SHIFT and DICT_META.
static const WORD MODS[8] = { VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN };
enum { KEEP_MS = 2000 };

static int g_talk = -1;      // the shortcut that is held to talk
static int g_tap = -1;       // the one that counts if its modifiers go up again with nothing else pressed
static ULONGLONG g_since, g_tap_since; // since when they are down
static HHOOK g_mouse;        // watches for clicks that belong with those keys
static uint32_t g_quiet;     // modifiers held down that other apps were told went up: one bit for each of MODS
static uint32_t g_swallow;   // the key whose repeats and release must not reach other apps
static bool g_altgr;         // this key also presses a Ctrl that nobody touched

static bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static uint32_t mods_of(uint32_t bits) {
    uint32_t mods = 0;
    for (int i = 0; i < 8; i++) if (bits >> i & 1) mods |= 1u << (i / 2);
    return mods;
}

// The modifiers other apps know to be down.
static uint32_t mods_seen(void) {
    return (down(VK_CONTROL) && !g_altgr ? DICT_CTRL : 0) | (down(VK_MENU) ? DICT_ALT : 0) | (down(VK_SHIFT) ? DICT_SHIFT : 0) |
           (down(VK_LWIN) || down(VK_RWIN) ? DICT_META : 0);
}

static uint32_t mods_held(void) { return mods_seen() | mods_of(g_quiet); }
uint32_t dict_keys_down(void) { return mods_held(); }

static int mod_index(DWORD vk) {
    for (int i = 0; i < 8; i++) if (MODS[i] == vk) return i;
    return -1;
}

static void send_key(WORD vk, DWORD flags) {
    if (vk == VK_RCONTROL || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN) flags |= KEYEVENTF_EXTENDEDKEY;
    INPUT in = { .type = INPUT_KEYBOARD, .ki = { .wVk = vk, .dwFlags = flags, .dwExtraInfo = OURS } };
    SendInput(1, &in, sizeof in);
}

// Sends a key again just as it came. `ours` keeps the hook from looking at it twice.
static void resend(const KBDLLHOOKSTRUCT *k, bool ours) {
    INPUT in = { .type = INPUT_KEYBOARD, .ki = { .wVk = (WORD)k->vkCode, .wScan = (WORD)k->scanCode, .dwExtraInfo = ours ? OURS : 0 } };
    in.ki.dwFlags = (k->flags & LLKHF_EXTENDED ? KEYEVENTF_EXTENDEDKEY : 0) | (k->flags & LLKHF_UP ? KEYEVENTF_KEYUP : 0);
    SendInput(1, &in, sizeof in);
}

// Windows opens Start when its key goes up alone. A key that does nothing, pressed in between, prevents that.
static void keep_start_closed(void) { send_key(0xE8, 0); send_key(0xE8, KEYEVENTF_KEYUP); }

// While the keys to talk are held, other apps are told they went up. Otherwise every click would be a Ctrl+click,
// and every turn of the wheel would zoom. `now` is the modifier going down in this very moment, which no app has seen.
static void hush(int now) {
    uint32_t seen = 0;
    for (int i = 0; i < 8; i++) if (i != now && down(MODS[i])) seen |= 1u << i;
    if (mods_of(seen) & (DICT_ALT | DICT_META)) keep_start_closed();
    for (int i = 0; i < 8; i++) if (seen >> i & 1) send_key(MODS[i], KEYEVENTF_KEYUP);
    g_quiet |= seen | (now >= 0 ? 1u << now : 0);
}

static void unhush(void) {
    for (int i = 0; i < 8; i++) if (g_quiet >> i & 1) send_key(MODS[i], 0);
    g_quiet = 0;
}

static void let_talk_go(bool stolen) {
    if (g_talk < 0) return;
    dict_post(DICT_EV_KEY_UP, g_talk, stolen);
    g_talk = -1;
}

static bool within(ULONGLONG since, ULONGLONG ms) { return GetTickCount64() - since <= ms; }

// Ctrl and a click are not a tap on Ctrl, and not Ctrl held to talk either.
static LRESULT CALLBACK on_mouse(int code, WPARAM wp, LPARAM lp) {
    const MSLLHOOKSTRUCT *m = (const MSLLHOOKSTRUCT *)lp;
    if (code != HC_ACTION || wp == WM_MOUSEMOVE || m->dwExtraInfo == OURS) return CallNextHookEx(NULL, code, wp, lp);
    g_tap = -1;
    if (g_talk < 0 || !chord_is_one_mod(g_talk) || !within(g_since, SHORTCUT_MS)) return CallNextHookEx(NULL, code, wp, lp);
    DWORD again = wp == WM_LBUTTONDOWN ? MOUSEEVENTF_LEFTDOWN : wp == WM_RBUTTONDOWN ? MOUSEEVENTF_RIGHTDOWN : wp == WM_MBUTTONDOWN ? MOUSEEVENTF_MIDDLEDOWN : wp == WM_MOUSEWHEEL ? MOUSEEVENTF_WHEEL : 0;
    if (!again) return CallNextHookEx(NULL, code, wp, lp);
    let_talk_go(true);
    unhush();
    INPUT in = { .type = INPUT_MOUSE, .mi = { .dwFlags = again, .mouseData = again == MOUSEEVENTF_WHEEL ? (DWORD)(int)(SHORT)HIWORD(m->mouseData) : 0, .dwExtraInfo = OURS } };
    SendInput(1, &in, sizeof in);
    return 1;
}

static void watch_mouse(bool on) {
    if (on && !g_mouse) g_mouse = SetWindowsHookExW(WH_MOUSE_LL, on_mouse, GetModuleHandleW(NULL), 0);
    if (!on && g_mouse) { UnhookWindowsHookEx(g_mouse); g_mouse = NULL; }
}

// ---- Keys kept back while the words are being typed somewhere else ----

static KBDLLHOOKSTRUCT g_late[64];
static uint32_t g_late_n;
static ULONGLONG g_keep_from; // 0: not now

static void give_back(void) {
    g_keep_from = 0;
    for (uint32_t i = 0; i < g_late_n; i++) resend(&g_late[i], false);
    g_late_n = 0;
}

void keep_keys_back(bool on) { SendMessageTimeoutW(g_hidden, WM_KEEP_KEYS, on, 0, SMTO_ABORTIFHUNG, 1000, NULL); }

// ---- Recording a new shortcut ----

static bool g_record;
static uint32_t g_rec, g_rec_most; // modifiers pressed for it: held now, and the most at once

static void record_key(DWORD vk, bool press) {
    int m = mod_index(vk);
    if (m >= 0) {
        uint32_t bit = 1u << m;
        if (press) {
            if (g_rec & bit) return;
            g_rec |= bit;
            g_rec_most |= bit;
        } else {
            g_rec &= ~bit;
            g_quiet &= ~bit;
        }
        if (g_rec || !g_rec_most) { dict_post(DICT_EV_CHORD_PART, (int32_t)mods_of(g_rec | g_quiet), 0); return; }
        // Every key is up again, so the modifiers alone are the shortcut. One on the right can be one by itself.
        uint32_t most = g_rec_most;
        bool alone = most == 1u << m && m % 2;
        g_record = false;
        g_rec_most = 0;
        dict_post(DICT_EV_CHORD, alone ? 0 : (int32_t)mods_of(most), alone ? (int32_t)vk : 0);
        return;
    }
    if (!press) { if (g_swallow == vk) g_swallow = 0; return; }
    if (g_swallow == vk) return;
    dict_post(DICT_EV_CHORD, (int32_t)mods_of(g_rec | g_quiet), (int32_t)vk);
    g_swallow = vk;
    g_quiet |= g_rec; // these are still down, and their release is nobody else's business
    g_rec = g_rec_most = 0;
    g_record = false;
}

void dict_record(uint32_t on) { SendMessageTimeoutW(g_hidden, WM_RECORD, on, 0, SMTO_ABORTIFHUNG, 1000, NULL); }

// ---- The hook ----

static void talk(int which, int now) {
    let_talk_go(true);
    g_talk = which;
    g_since = GetTickCount64();
    hush(now);
    dict_post(DICT_EV_KEY_DOWN, which, 0);
}

// True when the key is for this app and must not go on to others.
static bool take_mod(int m, DWORD vk, bool press) {
    uint32_t bit = 1u << m, mod = 1u << (m / 2);
    if (press) {
        if (g_quiet & bit || down((int)vk)) return g_quiet & bit; // it repeats
        int which = chord_by_mod(mods_held(), mods_of(g_quiet), mod, m % 2 ? vk : 0);
        g_tap = which >= 0 && !chord_talks(which) ? which : -1;
        if (g_tap >= 0) g_tap_since = GetTickCount64();
        else if (which >= 0) talk(which, m);
        watch_mouse(g_tap >= 0 || (g_talk >= 0 && chord_is_one_mod(g_talk)));
        return which >= 0 && g_tap < 0;
    }
    bool quiet = g_quiet & bit;
    g_quiet &= ~bit;
    int tap = g_tap;
    g_tap = -1;
    watch_mouse(false);
    if (g_talk >= 0 && chord_ends(g_talk, mods_of(g_quiet) | (quiet ? mods_seen() : mods_seen() & ~mod), vk)) let_talk_go(false);
    if (tap < 0) return quiet;
    if (within(g_tap_since, TAP_MS)) dict_post(DICT_EV_KEY_DOWN, tap, 0);
    // Held longer it does nothing, and doesn't open Start or a menu either: the key belongs to this app now.
    if (quiet || !(chord_mods(tap) & (DICT_ALT | DICT_META))) return quiet;
    keep_start_closed();
    send_key((WORD)vk, KEYEVENTF_KEYUP);
    return true;
}

static bool take_key(const KBDLLHOOKSTRUCT *k, bool press) {
    DWORD vk = k->vkCode;
    if (!press) {
        if (g_swallow != vk) return false;
        g_swallow = 0;
        if (g_talk >= 0 && chord_ends(g_talk, ~0u, vk)) let_talk_go(false);
        return true;
    }
    if (g_swallow == vk) return true; // it repeats
    g_tap = -1;
    int which = chord_by_key(mods_held(), mods_of(g_quiet), vk);
    if (which >= 0) {
        g_swallow = vk;
        if (chord_talks(which)) { talk(which, -1); return true; }
        if (which != DICT_KEY_HANDS_FREE && which != DICT_KEY_CANCEL) let_talk_go(true);
        if (mods_seen() & (DICT_META | DICT_ALT)) keep_start_closed();
        dict_post(DICT_EV_KEY_DOWN, which, 0);
        return true;
    }
    // Pressed right after the keys to talk, it is another app's shortcut that starts with the same keys.
    // Pressed later, the person is typing while they talk.
    if (!g_quiet || (g_talk >= 0 && !(chord_is_mods(g_talk) && within(g_since, SHORTCUT_MS)))) return false;
    let_talk_go(true);
    unhush();
    resend(k, true);
    return true;
}

static LRESULT CALLBACK on_key(int code, WPARAM wp, LPARAM lp) {
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    if (code != HC_ACTION || k->dwExtraInfo == OURS) return CallNextHookEx(NULL, code, wp, lp);
    bool press = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    if (g_keep_from) {
        if (GetTickCount64() - g_keep_from < KEEP_MS && g_late_n < 64) { g_late[g_late_n++] = *k; return 1; }
        give_back();
    }
    if (k->vkCode == VK_LCONTROL && k->scanCode == 0x21D) { // comes with AltGr
        g_altgr = press;
        return g_record ? 1 : CallNextHookEx(NULL, code, wp, lp);
    }
    if (g_record) { record_key(k->vkCode, press); return 1; }
    int m = mod_index(k->vkCode);
    bool taken = m >= 0 ? take_mod(m, k->vkCode, press) : take_key(k, press);
    return taken ? 1 : CallNextHookEx(NULL, code, wp, lp);
}

// The lock screen and the permission screen take the keyboard, and this app never hears which keys went up there.
static void CALLBACK on_switch(HWINEVENTHOOK h, DWORD event, HWND w, LONG object, LONG child, DWORD thread, DWORD ms) {
    (void)h; (void)event; (void)w; (void)object; (void)child; (void)thread; (void)ms;
    g_quiet = g_swallow = g_rec = g_rec_most = 0;
    g_altgr = false;
    g_tap = -1;
    watch_mouse(false);
    let_talk_go(false);
}

static void CALLBACK on_front(HWINEVENTHOOK h, DWORD event, HWND w, LONG object, LONG child, DWORD thread, DWORD ms) {
    (void)h; (void)event; (void)w; (void)object; (void)child; (void)thread; (void)ms;
    aim_warm();
}

void sys_shortcuts(void) {} // the hook reads g_chords itself

// ---- Tray and second start ----

static void tray_add(void) {
    NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = g_hidden, .uID = TRAY_ID, .uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP, .uCallbackMessage = WM_TRAY };
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    HICON icon = NULL;
    ExtractIconExW(exe, 0, NULL, &icon, 1);
    n.hIcon = icon ? icon : LoadIconW(NULL, IDI_APPLICATION);
    wcscpy_s(n.szTip, 128, APP_TITLE);
    Shell_NotifyIconW(NIM_ADD, &n);
}

static LRESULT CALLBACK on_hidden(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_TRAY && (LOWORD(lp) == WM_LBUTTONUP || LOWORD(lp) == WM_RBUTTONUP)) {
        POINT p;
        GetCursorPos(&p);
        int32_t x, y;
        to_points(p, &x, &y);
        dict_post(DICT_EV_TRAY, x, y);
        return 0;
    }
    if (m == WM_REOPEN) { dict_post(DICT_EV_OPEN, 0, 0); return 0; }
    if (m == WM_KEEP_KEYS) { if (wp) g_keep_from = GetTickCount64(); else give_back(); return 0; }
    if (m == WM_RECORD) { g_record = wp != 0; g_rec = g_rec_most = 0; return 0; }
    if (m == g_taskbar_made && m) { tray_add(); return 0; } // Explorer restarted
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}

static DWORD WINAPI hidden_thread(void *arg) {
    (void)arg;
    HINSTANCE me = GetModuleHandleW(NULL);
    WNDCLASSW c = { .lpfnWndProc = on_hidden, .hInstance = me, .lpszClassName = HIDDEN_CLASS };
    RegisterClassW(&c);
    g_taskbar_made = RegisterWindowMessageW(L"TaskbarCreated");
    g_hidden = CreateWindowExW(WS_EX_TOOLWINDOW, HIDDEN_CLASS, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, me, NULL);
    tray_add();
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, me, 0);
    g_switch = SetWinEventHook(EVENT_SYSTEM_DESKTOPSWITCH, EVENT_SYSTEM_DESKTOPSWITCH, NULL, on_switch, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_front = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, on_front, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    SetEvent(g_ready);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    if (g_switch) UnhookWinEvent(g_switch);
    if (g_front) UnhookWinEvent(g_front);
    watch_mouse(false);
    if (g_hook) UnhookWindowsHookEx(g_hook);
    return 0;
}

// Whoever speaks waits for the words, also while a browser or a game takes all it can get. Listening needs little, but it needs it
// at once, and Windows slows programs down whose window can't be seen.
static void first_in_line(void) {
    PROCESS_POWER_THROTTLING_STATE slow = { PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED, 0 };
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &slow, sizeof slow);
}

bool sys_start(void) {
    g_once = CreateMutexW(NULL, FALSE, L"Local\\DictationOneCopy");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(HIDDEN_CLASS, NULL);
        DWORD pid = 0;
        GetWindowThreadProcessId(other, &pid);
        AllowSetForegroundWindow(pid);
        if (other) PostMessageW(other, WM_REOPEN, 0, 0);
        return false;
    }
    first_in_line();
    g_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_mic_stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!aim_start()) return false;
    g_thread = CreateThread(NULL, 0, hidden_thread, NULL, 0, NULL);
    WaitForSingleObject(g_ready, 3000);
    return true;
}

void sys_stop(void) {
    if (!g_thread) return;
    aim_stop();
    NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = g_hidden, .uID = TRAY_ID };
    Shell_NotifyIconW(NIM_DELETE, &n);
    PostMessageW(g_hidden, WM_CLOSE, 0, 0);
    WaitForSingleObject(g_thread, 2000);
}

void sys_wake(void) { blood_win_wake_ui(); }
int32_t dict_wake_fd(void) { return -1; }

// ---- Microphone ----

static bool device_name(IMMDevice *d, char *out, size_t cap) {
    IPropertyStore *ps = NULL;
    PROPVARIANT v;
    PropVariantInit(&v);
    out[0] = 0;
    if (SUCCEEDED(IMMDevice_OpenPropertyStore(d, STGM_READ, &ps)) && SUCCEEDED(IPropertyStore_GetValue(ps, &KEY_FRIENDLY_NAME, &v)) && v.vt == VT_LPWSTR)
        WideCharToMultiByte(CP_UTF8, 0, v.pwszVal, -1, out, (int)cap, NULL, NULL);
    PropVariantClear(&v);
    if (ps) IPropertyStore_Release(ps);
    return out[0] != 0;
}

static IMMDevice *find_device(IMMDeviceEnumerator *en, const char *name) {
    IMMDeviceCollection *all = NULL;
    IMMDevice *found = NULL;
    UINT n = 0;
    if (name[0] && SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(en, eCapture, DEVICE_STATE_ACTIVE, &all))) {
        IMMDeviceCollection_GetCount(all, &n);
        for (UINT i = 0; i < n && !found; i++) {
            IMMDevice *d = NULL;
            char label[256];
            if (FAILED(IMMDeviceCollection_Item(all, i, &d))) continue;
            if (device_name(d, label, sizeof label) && !strcmp(label, name)) found = d;
            else IMMDevice_Release(d);
        }
        IMMDeviceCollection_Release(all);
    }
    if (!found && !name[0]) IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eCapture, eConsole, &found);
    return found;
}

// Left on all the time, the microphone also hears what the computer plays, such as a video that talks. Windows takes that out for
// calls, so it is told that this is one. For a call it would also turn everything else down, and that it must not do: without a way to
// forbid it, which came with Windows 11, the microphone stays as it is. That way is declared here, because not every SDK has it.
typedef struct Ducking { const struct { void *f[2]; ULONG (STDMETHODCALLTYPE *Release)(struct Ducking *); HRESULT (STDMETHODCALLTYPE *SetDuckingOptionsForCurrentStream)(struct Ducking *, int); } *lpVtbl; } Ducking;
static const GUID IS_KINDS = { 0x726778cd, 0xf60a, 0x4eda, { 0x82, 0xde, 0xe4, 0x76, 0x10, 0xcd, 0x78, 0xaa } }; // IID_IAudioClient2
static const GUID IS_DUCKING = { 0xc789d381, 0xa28c, 0x4168, { 0xb2, 0x8f, 0xd3, 0xa8, 0x37, 0x92, 0x4d, 0xc3 } }; // IID_IAudioClientDuckingControl
enum { DUCK_NOTHING = 1 };

static HRESULT open_stream(IMMDevice *dev, const WAVEFORMATEX *f, bool call, IAudioClient **out) {
    IAudioClient *client = NULL;
    HRESULT hr = IMMDevice_Activate(dev, &IS_AUDIO, CLSCTX_ALL, NULL, (void **)&client);
    if (FAILED(hr)) return hr;
    if (call) {
        IAudioClient2 *kinds = NULL;
        AudioClientProperties kind = { .cbSize = sizeof kind, .eCategory = AudioCategory_Communications };
        call = SUCCEEDED(IAudioClient_QueryInterface(client, &IS_KINDS, (void **)&kinds)) && SUCCEEDED(IAudioClient2_SetClientProperties(kinds, &kind));
        if (kinds) IAudioClient2_Release(kinds);
    }
    hr = IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, f, NULL);
    if (call) {
        Ducking *d = NULL;
        bool calm = SUCCEEDED(hr) && SUCCEEDED(IAudioClient_GetService(client, &IS_DUCKING, (void **)&d)) && SUCCEEDED(d->lpVtbl->SetDuckingOptionsForCurrentStream(d, DUCK_NOTHING));
        if (d) d->lpVtbl->Release(d);
        if (!calm) { IAudioClient_Release(client); return open_stream(dev, f, false, out); }
    }
    if (FAILED(hr)) { IAudioClient_Release(client); return hr; }
    *out = client;
    return S_OK;
}

static DWORD WINAPI mic_thread(void *arg) {
    (void)arg;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMMDeviceEnumerator *en = NULL;
    IMMDevice *dev = NULL;
    IAudioClient *client = NULL;
    IAudioCaptureClient *cap = NULL;
    HANDLE filled = CreateEventW(NULL, FALSE, FALSE, NULL);
    WAVEFORMATEX f = { .wFormatTag = WAVE_FORMAT_IEEE_FLOAT, .nChannels = 1, .nSamplesPerSec = DICT_RATE, .wBitsPerSample = 32, .nBlockAlign = 4, .nAvgBytesPerSec = DICT_RATE * 4 };
    HRESULT hr = CoCreateInstance(&MAKE_DEVICES, NULL, CLSCTX_ALL, &IS_DEVICES, (void **)&en);
    if (SUCCEEDED(hr)) hr = (dev = find_device(en, g_mic_name)) ? S_OK : AUDCLNT_E_DEVICE_INVALIDATED;
    if (SUCCEEDED(hr)) hr = open_stream(dev, &f, g_mic_open, &client);
    if (SUCCEEDED(hr)) hr = IAudioClient_SetEventHandle(client, filled);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetService(client, &IS_CAPTURE, (void **)&cap);
    if (SUCCEEDED(hr)) hr = IAudioClient_Start(client);
    static const float quiet[4800];
    HANDLE wait[2] = { g_mic_stop, filled };
    while (SUCCEEDED(hr) && WaitForMultipleObjects(2, wait, FALSE, 1000) != WAIT_OBJECT_0) {
        UINT32 n = 0;
        while (SUCCEEDED(hr = IAudioCaptureClient_GetNextPacketSize(cap, &n)) && n) {
            BYTE *data;
            DWORD flags;
            if (FAILED(hr = IAudioCaptureClient_GetBuffer(cap, &data, &n, &flags, NULL, NULL))) break;
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) dict_audio(quiet, n < 4800 ? n : 4800);
            else dict_audio((const float *)data, n);
            IAudioCaptureClient_ReleaseBuffer(cap, n);
        }
    }
    if (FAILED(hr)) dict_post(hr == E_ACCESSDENIED ? DICT_EV_MIC_BLOCKED : DICT_EV_MIC_LOST, (int32_t)hr, 0);
    if (client) IAudioClient_Stop(client);
    if (cap) IAudioCaptureClient_Release(cap);
    if (client) IAudioClient_Release(client);
    if (dev) IMMDevice_Release(dev);
    if (en) IMMDeviceEnumerator_Release(en);
    CloseHandle(filled);
    CoUninitialize();
    return 0;
}

bool sys_mic_open(const char *name, bool open) {
    strcpy_s(g_mic_name, sizeof g_mic_name, name);
    g_mic_open = open;
    ResetEvent(g_mic_stop);
    g_mic_thread = CreateThread(NULL, 0, mic_thread, NULL, 0, NULL);
    if (g_mic_thread) SetThreadPriority(g_mic_thread, THREAD_PRIORITY_HIGHEST);
    return g_mic_thread != NULL;
}

void sys_mic_close(void) {
    if (!g_mic_thread) return;
    SetEvent(g_mic_stop);
    WaitForSingleObject(g_mic_thread, 2000);
    CloseHandle(g_mic_thread);
    g_mic_thread = NULL;
}

static uint32_t each_mic(uint32_t want, char *out, size_t cap) {
    IMMDeviceEnumerator *en = NULL;
    IMMDeviceCollection *all = NULL;
    UINT n = 0;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(CoCreateInstance(&MAKE_DEVICES, NULL, CLSCTX_ALL, &IS_DEVICES, (void **)&en)) &&
        SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(en, eCapture, DEVICE_STATE_ACTIVE, &all))) {
        IMMDeviceCollection_GetCount(all, &n);
        IMMDevice *d = NULL;
        if (out && want < n && SUCCEEDED(IMMDeviceCollection_Item(all, want, &d))) { device_name(d, out, cap); IMMDevice_Release(d); }
    }
    if (all) IMMDeviceCollection_Release(all);
    if (en) IMMDeviceEnumerator_Release(en);
    return n;
}

uint32_t dict_mic_count(void) { return each_mic(0, NULL, 0); }

uint64_t dict_mic_name(uint32_t i, uint8_t *out, size_t cap) {
    char name[256] = "";
    each_mic(i, name, sizeof name);
    size_t n = strlen(name);
    if (n <= cap) memcpy(out, name, n);
    return n;
}

// ---- Other apps ----

void dict_copy(const uint8_t *text, size_t len) {
    if (!OpenClipboard(g_hidden)) return;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * sizeof(wchar_t));
    if (h) {
        wide(text, len, GlobalLock(h), (int)len + 1);
        GlobalUnlock(h);
        EmptyClipboard();
        if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
    }
    CloseClipboard();
}

// Typing while a modifier is down would press shortcuts.
void let_go_of_keys(void) {
    for (int i = 0; i < 60 && mods_seen(); i++) Sleep(10);
    if (mods_seen() & (DICT_META | DICT_ALT)) keep_start_closed();
    for (size_t i = 0; i < 8; i++)
        if (down(MODS[i])) send_key(MODS[i], KEYEVENTF_KEYUP);
}

void app_name(HWND w, wchar_t *name, int cap) {
    DWORD pid = 0, size = MAX_PATH;
    wchar_t path[MAX_PATH] = L"";
    name[0] = 0;
    GetWindowThreadProcessId(w, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) { QueryFullProcessImageNameW(p, 0, path, &size); CloseHandle(p); }
    const wchar_t *file = wcsrchr(path, L'\\');
    if (file && !_wcsicmp(file + 1, L"ApplicationFrameHost.exe")) { // a Store app: its window has the name
        GetWindowTextW(w, name, cap);
        return;
    }
    DWORD n = GetFileVersionInfoSizeW(path, NULL);
    void *info = n ? malloc(n) : NULL;
    if (info && GetFileVersionInfoW(path, 0, n, info)) {
        struct { WORD lang, page; } *tr = NULL;
        UINT len = 0;
        wchar_t *text = NULL, query[64];
        if (VerQueryValueW(info, L"\\VarFileInfo\\Translation", (void **)&tr, &len) && len >= sizeof *tr) {
            swprintf_s(query, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->lang, tr->page);
            if (VerQueryValueW(info, query, (void **)&text, &len) && len) wcsncpy_s(name, (size_t)cap, text, _TRUNCATE);
        }
    }
    free(info);
    if (!name[0] && file) {
        wcsncpy_s(name, (size_t)cap, file + 1, _TRUNCATE);
        wchar_t *dot = wcsrchr(name, L'.');
        if (dot) *dot = 0;
    }
}

// ---- The app's own window ----

static BOOL CALLBACK pick_main(HWND w, LPARAM out) {
    wchar_t title[64] = L"";
    GetWindowTextW(w, title, 64);
    if (wcscmp(title, APP_TITLE) || (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
    *(HWND *)out = w;
    return FALSE;
}

static BOOL CALLBACK pick_write(HWND w, LPARAM out) {
    wchar_t title[64] = L"";
    GetWindowTextW(w, title, 64);
    if (wcscmp(title, L"Dictation request")) return TRUE;
    *(HWND *)out = w;
    return FALSE;
}

static void write_window(bool opens) {
    HWND w = NULL;
    EnumThreadWindows(GetCurrentThreadId(), pick_write, (LPARAM)&w);
    if (!w) return;
    if (!opens) { SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) | WS_EX_TRANSPARENT); return; }
    // Windows only lets the program that made the last input choose the window in front. That was the shortcut, which other
    // programs were kept from seeing, so it doesn't count.
    INPUT nothing = { .type = INPUT_MOUSE, .mi = { .dwExtraInfo = OURS } };
    if (GetForegroundWindow() == w) return;
    SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) & ~(LONG_PTR)WS_EX_NOACTIVATE);
    SendInput(1, &nothing, sizeof nothing);
    if (SetForegroundWindow(w)) return;
    DWORD me = GetCurrentThreadId(), them = GetWindowThreadProcessId(GetForegroundWindow(), NULL);
    if (!them || them == me || !AttachThreadInput(me, them, TRUE)) return;
    SetForegroundWindow(w);
    AttachThreadInput(me, them, FALSE);
}

void dict_window(uint32_t action) {
    if (action == DICT_WIN_WRITE || action == DICT_WIN_WRITTEN) { write_window(action == DICT_WIN_WRITE); return; }
    HWND w = NULL;
    EnumThreadWindows(GetCurrentThreadId(), pick_main, (LPARAM)&w);
    if (!w) return;
    switch (action) {
        case DICT_WIN_MINIMIZE: ShowWindow(w, SW_MINIMIZE); break;
        case DICT_WIN_MAXIMIZE: ShowWindow(w, IsZoomed(w) ? SW_RESTORE : SW_MAXIMIZE); break;
        case DICT_WIN_FRONT:
            if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
            SetForegroundWindow(w);
            break;
        case DICT_WIN_DRAG:
            ReleaseCapture();
            SendMessageW(w, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            break;
        case DICT_WIN_DRESS: blood_win_set_titlebar(w, 44.0f, 1u, NULL, 0); break; // 1: the app draws the buttons
        default: break;
    }
}

static BOOL CALLBACK pick_bar(HWND w, LPARAM out) {
    wchar_t title[64] = L"";
    GetWindowTextW(w, title, 64);
    if (wcscmp(title, L"Dictation bar")) return TRUE;
    *(HWND *)out = w;
    return FALSE;
}

void dict_bar(int32_t x, int32_t y, int32_t w, int32_t h) {
    HWND bar = NULL;
    RECT r;
    POINT p;
    if (dict_pressed()) return; // a press ends where it began: the bar is being carried, or something else goes over it
    EnumThreadWindows(GetCurrentThreadId(), pick_bar, (LPARAM)&bar);
    if (!bar || !GetWindowRect(bar, &r) || !GetCursorPos(&p)) return;
    float k = (float)GetDpiForWindow(bar) / 96.0f, px = (float)(p.x - r.left) / k, py = (float)(p.y - r.top) / k;
    bool on = px >= (float)x && px < (float)(x + w) && py >= (float)y && py < (float)(y + h);
    LONG_PTR was = GetWindowLongPtrW(bar, GWL_EXSTYLE);
    LONG_PTR now = on ? was & ~(LONG_PTR)WS_EX_TRANSPARENT : was | WS_EX_TRANSPARENT;
    if (now != was) SetWindowLongPtrW(bar, GWL_EXSTYLE, now);
}

typedef struct { int32_t x, y; bool whole; int64_t off; RECT found; } Nearest;

static BOOL CALLBACK pick_screen(HMONITOR at, HDC dc, RECT *r, LPARAM out) {
    (void)dc; (void)r;
    Nearest *n = (Nearest *)out;
    Screen s;
    if (!screen_of(at, &s)) return TRUE;
    RECT all = s.m.rcMonitor, use = s.m.rcWork;
#define POINTS(v, from) ((from) + (LONG)((float)((v) - (from)) / s.k))
    LONG right = POINTS(all.right, all.left), bottom = POINTS(all.bottom, all.top);
    int64_t dx = n->x < all.left ? all.left - n->x : n->x >= right ? n->x - right + 1 : 0;
    int64_t dy = n->y < all.top ? all.top - n->y : n->y >= bottom ? n->y - bottom + 1 : 0;
    if (dx * dx + dy * dy >= n->off) return TRUE;
    n->off = dx * dx + dy * dy;
    if (n->whole) use = all;
    n->found = (RECT){ POINTS(use.left, all.left), POINTS(use.top, all.top), POINTS(use.right, all.left), POINTS(use.bottom, all.top) };
#undef POINTS
    return TRUE;
}

static void nearest(bool whole, int32_t *x, int32_t *y, int32_t *w, int32_t *h) {
    Nearest n = { .x = *x, .y = *y, .whole = whole, .off = INT64_MAX };
    EnumDisplayMonitors(NULL, NULL, pick_screen, (LPARAM)&n);
    *x = n.found.left;
    *y = n.found.top;
    *w = n.found.right - n.found.left;
    *h = n.found.bottom - n.found.top;
}

void dict_screen(int32_t *x, int32_t *y, int32_t *w, int32_t *h) { nearest(false, x, y, w, h); }
void dict_monitor(int32_t *x, int32_t *y, int32_t *w, int32_t *h) { nearest(true, x, y, w, h); }

void dict_pointer(int32_t *x, int32_t *y) {
    POINT p = { 0 };
    GetCursorPos(&p);
    to_points(p, x, y);
}

void dict_points(int32_t *x, int32_t *y) { to_points((POINT){ *x, *y }, x, y); }
int32_t dict_origin(int32_t y, int32_t h) { (void)h; return y; }

uint32_t dict_pressed(void) { return down(VK_LBUTTON) || down(VK_RBUTTON); }

void dict_autostart(uint32_t on) {
    HKEY k;
    wchar_t exe[MAX_PATH], value[MAX_PATH + 16];
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &k)) return;
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    int n = swprintf_s(value, MAX_PATH + 16, L"\"%s\" --quiet", exe);
    if (on) RegSetValueExW(k, APP_TITLE, 0, REG_SZ, (const BYTE *)value, (DWORD)((n + 1) * (int)sizeof(wchar_t)));
    else RegDeleteValueW(k, APP_TITLE);
    RegCloseKey(k);
}

void dict_open_settings(uint32_t which) {
    ShellExecuteW(NULL, L"open", which ? L"ms-settings:easeofaccess-keyboard" : L"ms-settings:privacy-microphone", NULL, NULL, SW_SHOWNORMAL);
}

uint32_t dict_trusted(void) { return 1; }

// Without a graphics card, or without its driver, the processor draws every picture of a window by itself.
uint32_t dict_graphics(void) {
    HMODULE lib = LoadLibraryW(L"dxgi.dll");
    FARPROC make = lib ? GetProcAddress(lib, "CreateDXGIFactory1") : NULL;
    IDXGIFactory1 *all = NULL;
    uint32_t found = 0;
    if (!make || FAILED(((HRESULT(WINAPI *)(REFIID, void **))(void (*)(void))make)(&FACTORY, (void **)&all))) return 1;
    for (UINT i = 0; !found; i++) {
        IDXGIAdapter1 *one = NULL;
        DXGI_ADAPTER_DESC1 is;
        if (FAILED(IDXGIFactory1_EnumAdapters1(all, i, &one))) break;
        // 1414 and 8c is what Windows itself draws with.
        found = SUCCEEDED(IDXGIAdapter1_GetDesc1(one, &is)) && !(is.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && !(is.VendorId == 0x1414 && is.DeviceId == 0x8c);
        IDXGIAdapter1_Release(one);
    }
    IDXGIFactory1_Release(all);
    return found;
}

// When every window comes back at once, Windows tells more than one of them that it has the keyboard.
uint32_t dict_in_front(void) {
    HWND w = NULL;
    EnumThreadWindows(GetCurrentThreadId(), pick_main, (LPARAM)&w);
    return w && GetForegroundWindow() == w;
}

void dict_play(const uint8_t *path, size_t len) {
    wchar_t w[MAX_PATH];
    wide(path, len < MAX_PATH - 1 ? len : 0, w, MAX_PATH);
    PlaySoundW(w[0] ? w : NULL, NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

uint32_t dict_system(void) { return 2; }

uint64_t dict_data(uint8_t *out, size_t cap) {
    wchar_t dir[MAX_PATH], base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    if (!n || n > MAX_PATH - 12) return 0;
    swprintf_s(dir, MAX_PATH, L"%s\\Dictation", base);
    CreateDirectoryW(dir, NULL);
    for (wchar_t *c = dir; *c; c++) if (*c == L'\\') *c = L'/';
    return narrow(dir, out, cap);
}

uint64_t dict_program(uint8_t *out, size_t cap) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wchar_t *cut = wcsrchr(exe, L'\\');
    if (cut) *cut = 0;
    for (wchar_t *c = exe; *c; c++) if (*c == L'\\') *c = L'/';
    return narrow(exe, out, cap);
}

// ---- Downloads: Windows ships curl ----

static HANDLE g_fetch;

uint32_t dict_fetch(const uint8_t *url, size_t url_len, const uint8_t *path, size_t path_len) {
    wchar_t u[1024], p[MAX_PATH], sys[MAX_PATH], line[2600];
    dict_fetch_stop();
    if (url_len > 1000 || path_len >= MAX_PATH) return 0;
    wide(url, url_len, u, 1024);
    wide(path, path_len, p, MAX_PATH);
    GetSystemDirectoryW(sys, MAX_PATH);
    swprintf_s(line, 2600, L"\"%s\\curl.exe\" -fsSL --retry 3 --connect-timeout 20 --speed-limit 1 --speed-time 40 -C - -o \"%s\" \"%s\"", sys, p, u);
    STARTUPINFOW si = { .cb = sizeof si };
    PROCESS_INFORMATION pi = { 0 };
    if (!CreateProcessW(NULL, line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return 0;
    CloseHandle(pi.hThread);
    g_fetch = pi.hProcess;
    return 1;
}

uint32_t dict_fetch_state(void) {
    DWORD code = 0;
    if (!g_fetch) return 0;
    if (WaitForSingleObject(g_fetch, 0) == WAIT_TIMEOUT) return 1;
    GetExitCodeProcess(g_fetch, &code);
    CloseHandle(g_fetch);
    g_fetch = NULL;
    return code ? 3 : 2;
}

void dict_fetch_stop(void) {
    if (!g_fetch) return;
    TerminateProcess(g_fetch, 1);
    WaitForSingleObject(g_fetch, 1000);
    CloseHandle(g_fetch);
    g_fetch = NULL;
}
