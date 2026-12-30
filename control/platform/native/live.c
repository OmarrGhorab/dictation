// Windows: the screen as it is now, straight from the graphics card. Windows keeps the newest picture there anyway (Desktop
// Duplication), so nothing runs meanwhile, and only the part that is asked for is fetched. It is let go of a while after it was
// last needed. Where Windows has none to give, as on a turned screen, picture.c copies the screen the slow way.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdlib.h>
#include <string.h>

static const GUID IS_MAKER = { 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };  // IID_IDXGIFactory1
static const GUID IS_SCREEN = { 0x00cddea8, 0x939b, 0x4b83, { 0xa3, 0x40, 0xa6, 0x85, 0x22, 0x66, 0x66, 0xcc } }; // IID_IDXGIOutput1
static const GUID IS_SHEET = { 0x6f15aaf2, 0xd208, 0x4e89, { 0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c } };  // IID_ID3D11Texture2D

enum { FIRST_MS = 120, REST_MS = 20000, AGAIN_MS = 3000 };

static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION g_lock; // guards all of the following
static PTP_TIMER g_timer;
static HMONITOR g_of;
static RECT g_room;
static ID3D11Device *g_card;
static ID3D11DeviceContext *g_does;
static IDXGIOutputDuplication *g_double;
static ID3D11Texture2D *g_newest, *g_near; // the newest picture on the card, and a sheet that can be read here
static int g_near_wide, g_near_high;
static bool g_has;                         // g_newest holds something
static ULONGLONG g_failed_at, g_used_at;
static HMONITOR g_failed_of;
static uint32_t g_count;                   // of the pictures so far

// A small copy of the newest picture, to see at a glance what has changed. The card makes it, so that next to nothing has to be fetched.
enum { SMALLER = 3 /* halved so many times */, CELL = 4 /* pixels of the small one in each direction, 32 on the screen */, ACROSS = 160, DOWN = 100 };
static ID3D11Texture2D *g_halves, *g_small;
static ID3D11ShaderResourceView *g_halves_view;
static int g_small_wide, g_small_high;
static uint8_t *g_small_was;
static struct { uint8_t busy, still; } g_cells[DOWN][ACROSS];
static uint32_t g_glanced; // the picture that was looked at last

#define LET_GO(type, p) do { if (p) type##_Release(p); p = NULL; } while (0)

static void close_all(void) {
    LET_GO(ID3D11ShaderResourceView, g_halves_view);
    LET_GO(ID3D11Texture2D, g_halves);
    LET_GO(ID3D11Texture2D, g_small);
    free(g_small_was);
    g_small_was = NULL;
    LET_GO(ID3D11Texture2D, g_near);
    LET_GO(ID3D11Texture2D, g_newest);
    LET_GO(IDXGIOutputDuplication, g_double);
    LET_GO(ID3D11DeviceContext, g_does);
    LET_GO(ID3D11Device, g_card);
    g_near_wide = g_near_high = 0;
    g_has = false;
    g_glanced = 0;
    g_of = NULL;
}

static void CALLBACK nobody_looks(PTP_CALLBACK_INSTANCE i, void *p, PTP_TIMER t) {
    (void)i, (void)p, (void)t;
    EnterCriticalSection(&g_lock);
    if (GetTickCount64() - g_used_at >= REST_MS) close_all();
    LeaveCriticalSection(&g_lock);
}

static BOOL CALLBACK make_lock(PINIT_ONCE once, PVOID p, PVOID *q) { (void)once, (void)p, (void)q; InitializeCriticalSection(&g_lock); g_timer = CreateThreadpoolTimer(nobody_looks, NULL, NULL); return TRUE; }

static void rest_later(void) {
    g_used_at = GetTickCount64();
    LARGE_INTEGER due = { .QuadPart = -(LONGLONG)(REST_MS + 200) * 10000 };
    FILETIME at = { due.LowPart, (DWORD)due.HighPart };
    if (g_timer) SetThreadpoolTimer(g_timer, &at, 0, 1000);
}

static bool open_card(IDXGIAdapter1 *adapter, IDXGIOutput *output) {
    typedef HRESULT(WINAPI * Make)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *, UINT, UINT, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);
    HMODULE lib = LoadLibraryW(L"d3d11.dll");
    Make make = lib ? (Make)(void *)GetProcAddress(lib, "D3D11CreateDevice") : NULL;
    IDXGIOutput1 *screen = NULL;
    DXGI_OUTDUPL_DESC about;
    if (!make || FAILED(make((IDXGIAdapter *)adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &g_card, NULL, &g_does))) return false;
    if (FAILED(IDXGIOutput_QueryInterface(output, &IS_SCREEN, (void **)&screen))) return false;
    HRESULT ok = IDXGIOutput1_DuplicateOutput(screen, (IUnknown *)g_card, &g_double);
    IDXGIOutput1_Release(screen);
    if (FAILED(ok)) return false;
    IDXGIOutputDuplication_GetDesc(g_double, &about);
    if (about.ModeDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM || (about.Rotation != DXGI_MODE_ROTATION_IDENTITY && about.Rotation != DXGI_MODE_ROTATION_UNSPECIFIED)) return false;
    if ((LONG)about.ModeDesc.Width != g_room.right - g_room.left || (LONG)about.ModeDesc.Height != g_room.bottom - g_room.top) return false; // this program is shown other sizes
    D3D11_TEXTURE2D_DESC d = { .Width = about.ModeDesc.Width, .Height = about.ModeDesc.Height, .MipLevels = 1, .ArraySize = 1, .Format = about.ModeDesc.Format, .SampleDesc = { 1, 0 }, .Usage = D3D11_USAGE_DEFAULT };
    return SUCCEEDED(ID3D11Device_CreateTexture2D(g_card, &d, NULL, &g_newest));
}

// Finds the card that draws this screen.
static bool open_screen(HMONITOR m) {
    typedef HRESULT(WINAPI * Make)(const GUID *, void **);
    MONITORINFO about = { .cbSize = sizeof about };
    HMODULE lib = LoadLibraryW(L"dxgi.dll");
    Make make = lib ? (Make)(void *)GetProcAddress(lib, "CreateDXGIFactory1") : NULL;
    IDXGIFactory1 *maker = NULL;
    IDXGIAdapter1 *adapter = NULL;
    bool found = false, ok = false;
    close_all();
    if (!make || !GetMonitorInfoW(m, &about) || FAILED(make(&IS_MAKER, (void **)&maker))) return false;
    g_room = about.rcMonitor;
    for (UINT i = 0; !found && IDXGIFactory1_EnumAdapters1(maker, i, &adapter) == S_OK; i++) {
        IDXGIOutput *output = NULL;
        for (UINT k = 0; !found && IDXGIAdapter1_EnumOutputs(adapter, k, &output) == S_OK; k++) {
            DXGI_OUTPUT_DESC d;
            found = SUCCEEDED(IDXGIOutput_GetDesc(output, &d)) && d.Monitor == m;
            if (found) ok = open_card(adapter, output);
            IDXGIOutput_Release(output);
        }
        IDXGIAdapter1_Release(adapter);
    }
    IDXGIFactory1_Release(maker);
    if (ok) g_of = m; else close_all();
    return ok;
}

static bool ready(HMONITOR m) {
    if (g_double && g_of == m) return true;
    if (g_failed_of == m && g_failed_at && GetTickCount64() - g_failed_at < AGAIN_MS) return false;
    bool ok = open_screen(m);
    g_failed_of = m;
    g_failed_at = ok ? 0 : GetTickCount64();
    return ok;
}

// Fetches what has been drawn since the last time. Waits for something new for at most `ms`. False when the screen is lost.
static bool catch_up(DWORD ms) {
    DXGI_OUTDUPL_FRAME_INFO about;
    IDXGIResource *drawn = NULL;
    ID3D11Texture2D *sheet = NULL;
    ULONGLONG from = GetTickCount64();
    for (;;) {
        HRESULT got = IDXGIOutputDuplication_AcquireNextFrame(g_double, g_has ? ms : FIRST_MS, &about, &drawn);
        if (got == DXGI_ERROR_WAIT_TIMEOUT) return g_has;
        if (FAILED(got)) return false;
        bool new_one = about.LastPresentTime.QuadPart || !g_has; // otherwise only the pointer moved
        if (new_one && SUCCEEDED(IDXGIResource_QueryInterface(drawn, &IS_SHEET, (void **)&sheet))) {
            ID3D11DeviceContext_CopyResource(g_does, (ID3D11Resource *)g_newest, (ID3D11Resource *)sheet);
            g_has = true;
            g_count++;
        }
        LET_GO(ID3D11Texture2D, sheet);
        LET_GO(IDXGIResource, drawn);
        IDXGIOutputDuplication_ReleaseFrame(g_double);
        ULONGLONG spent = GetTickCount64() - from;
        if (new_one || spent >= ms) return g_has;
        ms -= (DWORD)spent;
        from += spent;
    }
}

static bool fetch(RECT r, uint8_t *to, size_t line) {
    int wide = r.right - r.left, high = r.bottom - r.top;
    if (wide > g_near_wide || high > g_near_high) {
        LET_GO(ID3D11Texture2D, g_near);
        g_near_wide = max(wide, g_near_wide);
        g_near_high = max(high, g_near_high);
        D3D11_TEXTURE2D_DESC d = { .Width = (UINT)g_near_wide, .Height = (UINT)g_near_high, .MipLevels = 1, .ArraySize = 1, .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = { 1, 0 }, .Usage = D3D11_USAGE_STAGING, .CPUAccessFlags = D3D11_CPU_ACCESS_READ };
        if (FAILED(ID3D11Device_CreateTexture2D(g_card, &d, NULL, &g_near))) { g_near = NULL; g_near_wide = g_near_high = 0; return false; }
    }
    D3D11_BOX part = { (UINT)(r.left - g_room.left), (UINT)(r.top - g_room.top), 0, (UINT)(r.right - g_room.left), (UINT)(r.bottom - g_room.top), 1 };
    D3D11_MAPPED_SUBRESOURCE here;
    ID3D11DeviceContext_CopySubresourceRegion(g_does, (ID3D11Resource *)g_near, 0, 0, 0, 0, (ID3D11Resource *)g_newest, 0, &part);
    if (FAILED(ID3D11DeviceContext_Map(g_does, (ID3D11Resource *)g_near, 0, D3D11_MAP_READ, 0, &here))) return false;
    for (int y = 0; y < high; y++) memcpy(to + (size_t)y * line, (const uint8_t *)here.pData + (size_t)y * here.RowPitch, (size_t)wide * 4);
    ID3D11DeviceContext_Unmap(g_does, (ID3D11Resource *)g_near, 0);
    return true;
}

bool live_copy(RECT r, uint8_t *to, DWORD wait_ms, uint32_t *count) {
    RECT part;
    HMONITOR m = MonitorFromRect(&r, MONITOR_DEFAULTTONULL);
    size_t line = (size_t)(r.right - r.left) * 4;
    if (!m) return false;
    InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL);
    EnterCriticalSection(&g_lock);
    bool ok = false;
    for (int i = 0; i < 2 && !ok; i++) { // the screen is lost when a game takes all of it, or when its size changes
        if (!ready(m)) break;
        if (!catch_up(wait_ms)) { close_all(); continue; }
        if (!IntersectRect(&part, &r, &g_room)) break;
        // A window that reaches over to another screen isn't all here. One that is maximized only has its edge outside.
        if (!EqualRect(&part, &r) && (part.left - r.left > 16 || r.right - part.right > 16) && GetSystemMetrics(SM_CMONITORS) > 1) break;
        ok = fetch(part, to + (size_t)(part.top - r.top) * line + (size_t)(part.left - r.left) * 4, line);
        if (!ok) close_all();
    }
    if (count) *count = g_count;
    rest_later();
    LeaveCriticalSection(&g_lock);
    return ok;
}

static bool open_small(void) {
    if (g_small) return true;
    UINT wide = (UINT)(g_room.right - g_room.left), high = (UINT)(g_room.bottom - g_room.top);
    g_small_wide = (int)(wide >> SMALLER), g_small_high = (int)(high >> SMALLER);
    D3D11_TEXTURE2D_DESC d = { .Width = wide, .Height = high, .MipLevels = SMALLER + 1, .ArraySize = 1, .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = { 1, 0 }, .Usage = D3D11_USAGE_DEFAULT,
                               .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, .MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS };
    D3D11_TEXTURE2D_DESC n = { .Width = (UINT)g_small_wide, .Height = (UINT)g_small_high, .MipLevels = 1, .ArraySize = 1, .Format = d.Format, .SampleDesc = { 1, 0 }, .Usage = D3D11_USAGE_STAGING, .CPUAccessFlags = D3D11_CPU_ACCESS_READ };
    memset(g_cells, 0, sizeof g_cells);
    g_small_was = calloc((size_t)g_small_wide * (size_t)g_small_high, 4);
    return g_small_was && SUCCEEDED(ID3D11Device_CreateTexture2D(g_card, &d, NULL, &g_halves)) && SUCCEEDED(ID3D11Device_CreateShaderResourceView(g_card, (ID3D11Resource *)g_halves, NULL, &g_halves_view)) &&
           SUCCEEDED(ID3D11Device_CreateTexture2D(g_card, &n, NULL, &g_small));
}

// What changes at every glance is a video, a game or a sign that somebody waits, and says nothing. Once it stands still it does.
int live_news(HWND w) {
    enum { RESTLESS = 7, CALM = 3, FAINT = 30 };
    RECT r;
    int news = 0;
    HMONITOR m = MonitorFromWindow(w, MONITOR_DEFAULTTONULL);
    if (!m || !GetWindowRect(w, &r)) return 0;
    InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL);
    EnterCriticalSection(&g_lock);
    if (!ready(m)) { LeaveCriticalSection(&g_lock); return 0; }
    if (!catch_up(0) || !open_small()) { close_all(); LeaveCriticalSection(&g_lock); return 0; }
    bool first = !g_glanced, other = g_count != g_glanced;
    D3D11_MAPPED_SUBRESOURCE here = { 0 };
    if (other) {
        ID3D11DeviceContext_CopySubresourceRegion(g_does, (ID3D11Resource *)g_halves, 0, 0, 0, 0, (ID3D11Resource *)g_newest, 0, NULL);
        ID3D11DeviceContext_GenerateMips(g_does, g_halves_view);
        ID3D11DeviceContext_CopySubresourceRegion(g_does, (ID3D11Resource *)g_small, 0, 0, 0, 0, (ID3D11Resource *)g_halves, SMALLER, NULL);
        if (FAILED(ID3D11DeviceContext_Map(g_does, (ID3D11Resource *)g_small, 0, D3D11_MAP_READ, 0, &here))) { LeaveCriticalSection(&g_lock); return 0; }
        g_glanced = g_count;
    }
    OffsetRect(&r, -g_room.left, -g_room.top);
    enum { SIDE = CELL << SMALLER };
    for (int cy = 0; cy < DOWN && (cy + 1) * CELL <= g_small_high; cy++) for (int cx = 0; cx < ACROSS && (cx + 1) * CELL <= g_small_wide; cx++) {
        bool changed = false;
        for (int y = cy * CELL; other && y < (cy + 1) * CELL; y++) {
            const uint8_t *now = (const uint8_t *)here.pData + (size_t)y * here.RowPitch + (size_t)cx * CELL * 4;
            uint8_t *was = g_small_was + ((size_t)y * (size_t)g_small_wide + (size_t)cx * CELL) * 4;
            for (int i = 0; i < CELL * 4; i += 4) changed |= abs(now[i] - was[i]) + abs(now[i + 1] - was[i + 1]) + abs(now[i + 2] - was[i + 2]) > FAINT;
            memcpy(was, now, CELL * 4);
        }
        bool restless = g_cells[cy][cx].busy >= RESTLESS;
        if (changed) { g_cells[cy][cx].still = 0; if (!restless) g_cells[cy][cx].busy++; }
        else if (g_cells[cy][cx].busy && ++g_cells[cy][cx].still >= CALM) { g_cells[cy][cx].busy = g_cells[cy][cx].still = 0; changed = restless; restless = false; }
        POINT middle = { cx * SIDE + SIDE / 2, cy * SIDE + SIDE / 2 };
        news += changed && !restless && PtInRect(&r, middle);
    }
    if (other) ID3D11DeviceContext_Unmap(g_does, (ID3D11Resource *)g_small, 0);
    rest_later();
    LeaveCriticalSection(&g_lock);
    return first ? 0 : news;
}

void live_warm(HWND w) {
    InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL);
    EnterCriticalSection(&g_lock);
    if (ready(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY)) && !catch_up(0)) close_all();
    rest_later();
    LeaveCriticalSection(&g_lock);
}

void live_quit(void) {
    InitOnceExecuteOnce(&g_once, make_lock, NULL, NULL);
    EnterCriticalSection(&g_lock);
    close_all();
    LeaveCriticalSection(&g_lock);
}
