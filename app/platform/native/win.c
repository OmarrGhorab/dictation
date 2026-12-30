// Windows: WASAPI for the microphone, a keyboard hook for keys held down, SendInput for typing, a tray icon.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define UNICODE
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <uiautomation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dict.h"

#define HIDDEN_CLASS L"DictationHidden"
#define APP_TITLE L"Dictation"
enum { TRAY_ID = 1, WM_TRAY = WM_APP + 1, WM_REOPEN = WM_APP + 2, OURS = 0x44494354 };

// The Windows SDK names these but has no library that holds them for C.
static const GUID MAKE_DEVICES = { 0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e } }; // CLSID_MMDeviceEnumerator
static const GUID IS_DEVICES = { 0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 } }; // IID_IMMDeviceEnumerator
static const GUID IS_AUDIO = { 0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 } }; // IID_IAudioClient
static const GUID IS_CAPTURE = { 0xc8adbd64, 0xe71e, 0x48a0, { 0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17 } }; // IID_IAudioCaptureClient
static const GUID MAKE_AUTOMATION = { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } }; // CLSID_CUIAutomation
static const GUID IS_AUTOMATION = { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } }; // IID_IUIAutomation
static const GUID IS_VALUE = { 0xa94cd8b1, 0x0844, 0x4cd6, { 0x9d, 0x2d, 0x64, 0x05, 0x37, 0xab, 0x39, 0xe9 } }; // IID_IUIAutomationValuePattern
static const PROPERTYKEY KEY_FRIENDLY_NAME = { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 }; // PKEY_Device_FriendlyName

// Blood's window code, in this same program: it ends the interface's wait, and lets the app draw its own title bar.
void blood_win_wake_ui(void);
uint32_t blood_win_set_titlebar(void *hwnd, float height_pt, uint32_t flags, const float *client_rects_xywh, uint32_t rect_count);

static HANDLE g_thread, g_ready, g_mic_thread, g_mic_stop, g_once;
static HWND g_hidden;
static HHOOK g_hook;
static UINT g_taskbar_made;
static char g_mic_name[256];

static int wide(const uint8_t *s, size_t n, wchar_t *out, int cap) {
    int w = n ? MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, out, cap - 1) : 0;
    out[w] = 0;
    return w;
}

static uint64_t narrow(const wchar_t *s, uint8_t *out, size_t cap) {
    char b[1024];
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, b, sizeof b, NULL, NULL);
    if (n < 1) return 0;
    if ((size_t)(n - 1) <= cap) memcpy(out, b, (size_t)(n - 1));
    return (uint64_t)(n - 1);
}

static float screen_scale(void) { return (float)GetDpiForSystem() / 96.0f; }

// ---- Keys ----

static bool g_holding;
static uint32_t g_swallow; // the key whose release must not reach other apps

static bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static uint32_t mods_now(void) {
    return (down(VK_CONTROL) ? DICT_CTRL : 0) | (down(VK_MENU) ? DICT_ALT : 0) | (down(VK_SHIFT) ? DICT_SHIFT : 0) |
           (down(VK_LWIN) || down(VK_RWIN) ? DICT_META : 0);
}

uint32_t dict_keys_down(void) { return mods_now(); }

static uint32_t mod_of(DWORD vk) {
    switch (vk) {
        case VK_LCONTROL: case VK_RCONTROL: case VK_CONTROL: return DICT_CTRL;
        case VK_LMENU: case VK_RMENU: case VK_MENU: return DICT_ALT;
        case VK_LSHIFT: case VK_RSHIFT: case VK_SHIFT: return DICT_SHIFT;
        case VK_LWIN: case VK_RWIN: return DICT_META;
        default: return 0;
    }
}

static void send_key(WORD vk, DWORD flags) {
    INPUT in = { .type = INPUT_KEYBOARD, .ki = { .wVk = vk, .dwFlags = flags, .dwExtraInfo = OURS } };
    SendInput(1, &in, sizeof in);
}

// Windows opens Start when its key goes up alone. A key that does nothing, pressed in between, prevents that.
static void keep_start_closed(void) { send_key(0xE8, 0); send_key(0xE8, KEYEVENTF_KEYUP); }

static LRESULT CALLBACK on_key(int code, WPARAM wp, LPARAM lp) {
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    if (code != HC_ACTION || k->dwExtraInfo == OURS || !g_keys_on) return CallNextHookEx(NULL, code, wp, lp);
    bool press = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    uint32_t mod = mod_of(k->vkCode);
    uint32_t mods = mods_now(); // before this key
    if (mod) {
        mods = press ? mods | mod : mods & ~mod;
        if (press && !g_holding && g_chords[DICT_KEY_HOLD].mods && mods == g_chords[DICT_KEY_HOLD].mods) {
            g_holding = true;
            keep_start_closed();
            dict_post(DICT_EV_KEY_DOWN, DICT_KEY_HOLD, 0);
        } else if (!press && g_holding && (mod & g_chords[DICT_KEY_HOLD].mods)) {
            g_holding = false;
            dict_post(DICT_EV_KEY_UP, DICT_KEY_HOLD, 0);
        }
        return CallNextHookEx(NULL, code, wp, lp);
    }
    if (!press) {
        if (g_swallow == k->vkCode) { g_swallow = 0; return 1; }
        return CallNextHookEx(NULL, code, wp, lp);
    }
    for (uint32_t i = 0; i < DICT_KEYS; i++) {
        if (g_chords[i].key && k->vkCode == g_chords[i].key && mods == g_chords[i].mods) {
            if (g_swallow != k->vkCode) {
                if (mods & (DICT_META | DICT_ALT)) keep_start_closed();
                dict_post(DICT_EV_KEY_DOWN, (int32_t)i, 0);
            }
            g_swallow = k->vkCode;
            return 1;
        }
    }
    if (g_holding) { // another app's shortcut that starts with the same keys
        g_holding = false;
        dict_post(DICT_EV_KEY_UP, DICT_KEY_HOLD, 1);
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

void sys_shortcuts(void) {} // the hook reads g_chords itself

// ---- Tray and second start ----

static void tray_add(void) {
    NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = g_hidden, .uID = TRAY_ID, .uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP, .uCallbackMessage = WM_TRAY };
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    HICON small = NULL;
    ExtractIconExW(exe, 0, NULL, &small, 1);
    n.hIcon = small ? small : LoadIconW(NULL, IDI_APPLICATION);
    wcscpy_s(n.szTip, 128, APP_TITLE);
    Shell_NotifyIconW(NIM_ADD, &n);
}

static LRESULT CALLBACK on_hidden(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_TRAY && (LOWORD(lp) == WM_LBUTTONUP || LOWORD(lp) == WM_RBUTTONUP)) {
        POINT p;
        GetCursorPos(&p);
        dict_post(DICT_EV_TRAY, (int32_t)((float)p.x / screen_scale()), (int32_t)((float)p.y / screen_scale()));
        return 0;
    }
    if (m == WM_REOPEN) { dict_post(DICT_EV_OPEN, 0, 0); return 0; }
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
    SetEvent(g_ready);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    if (g_hook) UnhookWindowsHookEx(g_hook);
    return 0;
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
    g_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_mic_stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_thread = CreateThread(NULL, 0, hidden_thread, NULL, 0, NULL);
    WaitForSingleObject(g_ready, 3000);
    return true;
}

void sys_stop(void) {
    if (!g_thread) return;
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
    if (SUCCEEDED(hr)) hr = IMMDevice_Activate(dev, &IS_AUDIO, CLSCTX_ALL, NULL, (void **)&client);
    if (SUCCEEDED(hr))
        hr = IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, &f, NULL);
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

bool sys_mic_open(const char *name) {
    strcpy_s(g_mic_name, sizeof g_mic_name, name);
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

// ---- Typing into other apps ----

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

static bool can_type(HWND front) {
    DWORD pid = 0;
    wchar_t cls[64] = L"";
    if (!front) return false;
    GetWindowThreadProcessId(front, &pid);
    GetClassNameW(front, cls, 64);
    if (pid == GetCurrentProcessId() || !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd")) return false;
    // Ask what has the focus. Apps that don't say get the benefit of the doubt.
    bool ok = true;
    IUIAutomation *ui = NULL;
    IUIAutomationElement *el = NULL;
    CONTROLTYPEID type = 0;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(CoCreateInstance(&MAKE_AUTOMATION, NULL, CLSCTX_INPROC_SERVER, &IS_AUTOMATION, (void **)&ui)) &&
        SUCCEEDED(IUIAutomation_GetFocusedElement(ui, &el)) && el && SUCCEEDED(IUIAutomationElement_get_CurrentControlType(el, &type))) {
        switch (type) {
            case UIA_ButtonControlTypeId: case UIA_ImageControlTypeId: case UIA_CheckBoxControlTypeId: case UIA_RadioButtonControlTypeId:
            case UIA_MenuItemControlTypeId: case UIA_MenuControlTypeId: case UIA_ListControlTypeId: case UIA_ListItemControlTypeId:
            case UIA_TreeItemControlTypeId: case UIA_TabItemControlTypeId: case UIA_HyperlinkControlTypeId: case UIA_SliderControlTypeId: {
                // Some editors call their text a list or a button, so a place that takes text still counts.
                IUnknown *value = NULL;
                BOOL fixed = TRUE;
                if (SUCCEEDED(IUIAutomationElement_GetCurrentPatternAs(el, UIA_ValuePatternId, &IS_VALUE, (void **)&value)) && value) {
                    IUIAutomationValuePattern_get_CurrentIsReadOnly((IUIAutomationValuePattern *)value, &fixed);
                    IUnknown_Release(value);
                }
                ok = !fixed;
                break;
            }
            default: break;
        }
    }
    if (el) IUIAutomationElement_Release(el);
    if (ui) IUIAutomation_Release(ui);
    return ok;
}

static void let_go_of_keys(void) {
    for (int i = 0; i < 60 && mods_now(); i++) Sleep(10);
    static const WORD keys[] = { VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN };
    if (mods_now() & (DICT_META | DICT_ALT)) keep_start_closed();
    for (size_t i = 0; i < 8; i++)
        if (down(keys[i])) send_key(keys[i], KEYEVENTF_KEYUP);
}

uint32_t dict_insert(const uint8_t *text, size_t len) {
    if (!len) return 1;
    if (!can_type(GetForegroundWindow())) { dict_copy(text, len); return 0; }
    let_go_of_keys();
    // Several lines go in as a paste, because Enter would send a half-written message in a chat.
    if (memchr(text, '\n', len)) {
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
    wchar_t *w = malloc((len + 1) * sizeof *w);
    if (!w) return 0;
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
    if (!ok) dict_copy(text, len);
    return ok;
}

uint64_t dict_front_app(uint8_t *out, size_t cap) {
    HWND front = GetForegroundWindow();
    DWORD pid = 0, size = MAX_PATH;
    wchar_t path[MAX_PATH] = L"", name[256] = L"";
    GetWindowThreadProcessId(front, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) { QueryFullProcessImageNameW(p, 0, path, &size); CloseHandle(p); }
    const wchar_t *file = wcsrchr(path, L'\\');
    if (file && !_wcsicmp(file + 1, L"ApplicationFrameHost.exe")) { // a Store app: its window has the name
        GetWindowTextW(front, name, 256);
        return narrow(name, out, cap);
    }
    DWORD n = GetFileVersionInfoSizeW(path, NULL);
    void *info = n ? malloc(n) : NULL;
    if (info && GetFileVersionInfoW(path, 0, n, info)) {
        struct { WORD lang, page; } *tr = NULL;
        UINT len = 0;
        wchar_t *text = NULL, query[64];
        if (VerQueryValueW(info, L"\\VarFileInfo\\Translation", (void **)&tr, &len) && len >= sizeof *tr) {
            swprintf_s(query, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->lang, tr->page);
            if (VerQueryValueW(info, query, (void **)&text, &len) && len) wcsncpy_s(name, 256, text, _TRUNCATE);
        }
    }
    free(info);
    if (!name[0] && file) {
        wcsncpy_s(name, 256, file + 1, _TRUNCATE);
        wchar_t *dot = wcsrchr(name, L'.');
        if (dot) *dot = 0;
    }
    return narrow(name, out, cap);
}

// ---- The app's own window ----

static BOOL CALLBACK pick_main(HWND w, LPARAM out) {
    wchar_t title[64] = L"";
    GetWindowTextW(w, title, 64);
    if (wcscmp(title, APP_TITLE) || (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
    *(HWND *)out = w;
    return FALSE;
}

void dict_window(uint32_t action) {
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

void dict_screen(int32_t *w, int32_t *h) {
    RECT r = { 0 };
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    *w = (int32_t)((float)r.right / screen_scale());
    *h = (int32_t)((float)r.bottom / screen_scale());
}

void dict_pointer(int32_t *x, int32_t *y) {
    POINT p = { 0 };
    GetCursorPos(&p);
    *x = (int32_t)((float)p.x / screen_scale());
    *y = (int32_t)((float)p.y / screen_scale());
}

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
