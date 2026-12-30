// Windows: fetches the language model and the program that runs it, on a thread of its own. Both are pinned: what arrives is
// checked before anything of it is used, and a download that broke off goes on where it was.
#include "control.h"
#include "threads.h"
#include <bcrypt.h>
#include <stdbool.h>
#include <string.h>

#ifndef BCRYPT_SHA256_ALG_HANDLE // Windows 10 has it, MinGW's header doesn't
#define BCRYPT_SHA256_ALG_HANDLE ((BCRYPT_ALG_HANDLE)0x00000041)
#endif

typedef struct { const wchar_t *url, *part; int64_t size; uint8_t sum[32]; } Piece;

// llama.cpp's server for any graphics card, build b13815 (MIT), and Qwen3.5 4B with its eyes as unsloth packed them (Apache 2.0).
static const Piece SERVER = { L"https://github.com/ggml-org/llama.cpp/releases/download/b13815/llama-b13815-bin-win-vulkan-x64.zip", L"server.part", 0,
    { 0xc0, 0x30, 0xa9, 0x56, 0x51, 0xca, 0x5d, 0xaf, 0x5d, 0x8a, 0x56, 0x63, 0x6f, 0x00, 0xd9, 0x4f, 0x67, 0xfc, 0x97, 0x77, 0x9b, 0xd2, 0x67, 0x41, 0xfb, 0x53, 0xb3, 0x20, 0xa9, 0x56, 0xa0, 0x7b } };
static const Piece MODEL = { L"https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/resolve/e87f176479d0855a907a41277aca2f8ee7a09523/Qwen3.5-4B-Q4_K_M.gguf", L"model.part", 2740937888,
    { 0x00, 0xfe, 0x79, 0x86, 0xff, 0x5f, 0x6b, 0x46, 0x3e, 0x62, 0x45, 0x58, 0x21, 0x14, 0x60, 0x49, 0xdb, 0x6f, 0x93, 0x13, 0x60, 0x39, 0x38, 0xa7, 0x08, 0x00, 0xd1, 0xfb, 0x69, 0xef, 0x11, 0xa4 } };

static const Piece EYES = { L"https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/resolve/e87f176479d0855a907a41277aca2f8ee7a09523/mmproj-F16.gguf", L"eyes.part", 672423616,
    { 0xcd, 0x88, 0xed, 0xcf, 0x8d, 0x03, 0x18, 0x94, 0x96, 0x0b, 0xb0, 0xc9, 0xc5, 0xb9, 0xb7, 0xe1, 0xfe, 0xa6, 0xeb, 0xee, 0x02, 0xb9, 0xf7, 0xce, 0x92, 0x5a, 0x00, 0xd1, 0x28, 0x91, 0xf8, 0x64 } };

static Thread g_thread;
static bool g_running;
static volatile bool g_stop;
static HANDLE g_tool; // guarded by g_lock
static Lock g_lock;
static wchar_t g_folder[1024];

static void in_folder(const wchar_t *name, wchar_t out[1200]) { swprintf_s(out, 1200, L"%s\\%s", g_folder, name); }

static int64_t size_of(const wchar_t *name) {
    wchar_t path[1200];
    WIN32_FILE_ATTRIBUTE_DATA d;
    in_folder(name, path);
    return GetFileAttributesExW(path, GetFileExInfoStandard, &d) ? (int64_t)((uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow) : -1;
}

// Runs one of Windows' own tools, `curl.exe` or `tar.exe`, and waits for it. True when it did what it should.
static bool run_tool(const wchar_t *tool, const wchar_t *with) {
    wchar_t system[MAX_PATH], line[4096];
    GetSystemDirectoryW(system, MAX_PATH);
    swprintf_s(line, 4096, L"\"%s\\%s\" %s", system, tool, with);
    STARTUPINFOW s = { .cb = sizeof s };
    PROCESS_INFORMATION p = { 0 };
    lock(&g_lock);
    bool began = !g_stop && CreateProcessW(NULL, line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, g_folder, &s, &p);
    if (began) g_tool = p.hProcess;
    unlock(&g_lock);
    if (!began) return false;
    DWORD code = 1;
    WaitForSingleObject(p.hProcess, INFINITE);
    GetExitCodeProcess(p.hProcess, &code);
    lock(&g_lock);
    g_tool = NULL;
    unlock(&g_lock);
    CloseHandle(p.hThread);
    CloseHandle(p.hProcess);
    return code == 0;
}

static bool is_right(const Piece *p) {
    static uint8_t some[1 << 20];
    wchar_t path[1200];
    uint8_t sum[32] = { 0 };
    BCRYPT_HASH_HANDLE h = NULL;
    in_folder(p->part, path);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    bool ok = BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, NULL, 0, NULL, 0, 0) == 0;
    for (DWORD n = 1; ok && n;) {
        ok = !g_stop && ReadFile(f, some, sizeof some, &n, NULL);
        if (ok && n) ok = BCryptHashData(h, some, n, 0) == 0;
    }
    ok = ok && BCryptFinishHash(h, sum, sizeof sum, 0) == 0 && !memcmp(sum, p->sum, sizeof sum);
    if (h) BCryptDestroyHash(h);
    CloseHandle(f);
    return ok;
}

static void drop(const wchar_t *name) {
    wchar_t path[1200];
    in_folder(name, path);
    DeleteFileW(path);
}

// Gets one piece, whole and checked, as its `part` file.
static bool get(const Piece *p) {
    wchar_t with[3000];
    // Asking to go on with a file that is already whole fails.
    if (!p->size || size_of(p->part) != p->size) {
        ctl_tell(CTL_EV_GOT, CTL_GOT_FETCHING);
        swprintf_s(with, 3000, L"-fsSL --retry 5 --connect-timeout 20 --speed-limit 1 --speed-time 40 -C - -o \"%s\\%s\" \"%s\"", g_folder, p->part, p->url);
        if (!run_tool(L"curl.exe", with) && (p->size || !is_right(p))) return false;
    }
    ctl_tell(CTL_EV_GOT, CTL_GOT_CHECKING);
    if (is_right(p)) return true;
    if (!g_stop) drop(p->part); // it can't be mended by going on
    return false;
}

static bool take(const wchar_t *from, const wchar_t *to) {
    wchar_t a[1200], b[1200];
    in_folder(from, a);
    in_folder(to, b);
    return MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING);
}

// The server needs Microsoft's C++ runtime, which not every computer has. This program brings it along.
static void copy_runtime(void) {
    static const wchar_t *const NAMES[] = { L"msvcp140.dll", L"vcruntime140.dll", L"vcruntime140_1.dll" };
    wchar_t own[1024], from[1200], to[1200];
    GetModuleFileNameW(NULL, own, 1024);
    wchar_t *slash = wcsrchr(own, L'\\');
    if (slash) *slash = 0;
    for (size_t i = 0; i < sizeof NAMES / sizeof *NAMES; i++) {
        swprintf_s(from, 1200, L"%s\\%s", own, NAMES[i]);
        in_folder(NAMES[i], to);
        CopyFileW(from, to, FALSE);
    }
}

THREAD_FN(get_all) {
    (void)arg;
    bool ok = true;
    if (size_of(L"llama-server.exe") < 0) {
        ok = get(&SERVER) && run_tool(L"tar.exe", L"-xf server.part *.dll LICENSE* llama-server.exe");
        if (ok) { copy_runtime(); drop(SERVER.part); }
    }
    if (ok && size_of(L"model.gguf") < 0) ok = get(&MODEL) && take(MODEL.part, L"model.gguf");
    if (ok && size_of(L"eyes.gguf") < 0) ok = get(&EYES) && take(EYES.part, L"eyes.gguf");
    if (!g_stop) ctl_tell(CTL_EV_GOT, ok ? CTL_GOT_ALL : CTL_GOT_FAILED);
    g_running = false;
    return 0;
}

static bool set_folder(const uint8_t *folder, size_t n) {
    int w = n && n < 1000 ? MultiByteToWideChar(CP_UTF8, 0, (const char *)folder, (int)n, g_folder, 1023) : 0;
    g_folder[w] = 0;
    for (wchar_t *c = g_folder; *c; c++) if (*c == L'/') *c = L'\\';
    return w > 0;
}

void ctl_get(const uint8_t *folder, size_t n) {
    static bool made;
    if (g_running) return;
    if (!made) { Cond unused; locks_init(&g_lock, &unused); made = true; }
    g_stop = false;
    if (!set_folder(folder, n)) { ctl_tell(CTL_EV_GOT, CTL_GOT_FAILED); return; }
    CreateDirectoryW(g_folder, NULL);
    g_running = true;
    if (!THREAD_START(g_thread, get_all)) { g_running = false; ctl_tell(CTL_EV_GOT, CTL_GOT_FAILED); }
}

void ctl_get_stop(void) {
    if (!g_thread) return;
    if (g_running) {
        lock(&g_lock);
        g_stop = true;
        if (g_tool) TerminateProcess(g_tool, 1);
        unlock(&g_lock);
    }
    THREAD_JOIN(g_thread);
    g_thread = NULL;
}

uint64_t ctl_got(const uint8_t *folder, size_t n) {
    if (!g_running && !set_folder(folder, n)) return 0;
    static const wchar_t *const NAMES[][2] = { { L"model.gguf", L"model.part" }, { L"eyes.gguf", L"eyes.part" } };
    uint64_t all = 0;
    for (int i = 0; i < 2; i++) {
        int64_t whole = size_of(NAMES[i][0]), part = size_of(NAMES[i][1]);
        all += whole > 0 ? (uint64_t)whole : part > 0 ? (uint64_t)part : 0;
    }
    return all;
}
