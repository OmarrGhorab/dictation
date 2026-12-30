// What the race needs from the system: a clock, a microphone and how hard the program works.
// Recording works on Windows. Elsewhere it says so, and the race can still replay recordings.
#include "race.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <psapi.h>

// The Windows SDK names these but has no library that holds them for C.
static const GUID MAKE_DEVICES = { 0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e } }; // CLSID_MMDeviceEnumerator
static const GUID IS_DEVICES = { 0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 } }; // IID_IMMDeviceEnumerator
static const GUID IS_AUDIO = { 0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 } }; // IID_IAudioClient
static const GUID IS_CAPTURE = { 0xc8adbd64, 0xe71e, 0x48a0, { 0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17 } }; // IID_IAudioCaptureClient
static const PROPERTYKEY KEY_FRIENDLY_NAME = { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 }; // PKEY_Device_FriendlyName

double now(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}

void sleep_until(double t) {
    static HANDLE timer;
    if (!timer) timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    double left = t - now();
    if (left <= 0) return;
    LARGE_INTEGER due = { .QuadPart = -(LONGLONG)(left * 1e7) };
    if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, INFINITE);
    else Sleep((DWORD)(left * 1000.0));
}

double cpu_seconds(void) {
    FILETIME a, b, k, u;
    if (!GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u)) return 0;
    ULARGE_INTEGER x = { .LowPart = k.dwLowDateTime, .HighPart = k.dwHighDateTime }, y = { .LowPart = u.dwLowDateTime, .HighPart = u.dwHighDateTime };
    return (double)(x.QuadPart + y.QuadPart) * 1e-7;
}

double memory_mb(void) {
    PROCESS_MEMORY_COUNTERS m = { .cb = sizeof m };
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m) ? (double)m.WorkingSetSize / 1e6 : 0;
}

int core_count(void) { SYSTEM_INFO i; GetSystemInfo(&i); return (int)i.dwNumberOfProcessors; }

void go_home(void) {
    wchar_t p[1024];
    DWORD n = GetModuleFileNameW(NULL, p, 1024);
    while (n && p[n] != L'\\') n--;
    p[n] = 0;
    if (n) SetCurrentDirectoryW(p);
    SetConsoleOutputCP(CP_UTF8);
}

bool have_file(const char *path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }
void make_folder(const char *path) { CreateDirectoryA(path, NULL); }

void cpu_name(char *out, size_t cap) {
    DWORD n = (DWORD)cap;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString", RRF_RT_REG_SZ, NULL, out, &n)) snprintf(out, cap, "unknown");
}

// ---- Microphone ----

static IMMDeviceEnumerator *g_devices;
static IMMDeviceCollection *g_all;
static IAudioClient *g_client;
static IAudioCaptureClient *g_capture;
static HANDLE g_filled;

static void device_name(IMMDevice *d, char *out, size_t cap) {
    IPropertyStore *ps = NULL;
    PROPVARIANT v;
    PropVariantInit(&v);
    snprintf(out, cap, "Microphone");
    if (SUCCEEDED(IMMDevice_OpenPropertyStore(d, STGM_READ, &ps)) && SUCCEEDED(IPropertyStore_GetValue(ps, &KEY_FRIENDLY_NAME, &v)) && v.vt == VT_LPWSTR)
        WideCharToMultiByte(CP_UTF8, 0, v.pwszVal, -1, out, (int)cap, NULL, NULL);
    PropVariantClear(&v);
    if (ps) IPropertyStore_Release(ps);
}

int mic_list(char names[][256], int cap) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (!g_devices && FAILED(CoCreateInstance(&MAKE_DEVICES, NULL, CLSCTX_ALL, &IS_DEVICES, (void **)&g_devices))) return 0;
    IMMDevice *d = NULL;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(g_devices, eCapture, eConsole, &d))) return 0;
    device_name(d, names[0], 256);
    IMMDevice_Release(d);
    UINT n = 0;
    if (g_all) IMMDeviceCollection_Release(g_all);
    g_all = NULL;
    if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(g_devices, eCapture, DEVICE_STATE_ACTIVE, &g_all))) IMMDeviceCollection_GetCount(g_all, &n);
    int have = 1;
    for (UINT i = 0; i < n && have < cap; i++)
        if (SUCCEEDED(IMMDeviceCollection_Item(g_all, i, &d))) { device_name(d, names[have++], 256); IMMDevice_Release(d); }
    return have;
}

const char *mic_open(int which) {
    IMMDevice *d = NULL;
    HRESULT hr = which && g_all ? IMMDeviceCollection_Item(g_all, (UINT)(which - 1), &d) : IMMDeviceEnumerator_GetDefaultAudioEndpoint(g_devices, eCapture, eConsole, &d);
    WAVEFORMATEX f = { .wFormatTag = WAVE_FORMAT_IEEE_FLOAT, .nChannels = 1, .nSamplesPerSec = RATE, .wBitsPerSample = 32, .nBlockAlign = 4, .nAvgBytesPerSec = RATE * 4 };
    if (!g_filled) g_filled = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (SUCCEEDED(hr)) hr = IMMDevice_Activate(d, &IS_AUDIO, CLSCTX_ALL, NULL, (void **)&g_client);
    if (SUCCEEDED(hr))
        hr = IAudioClient_Initialize(g_client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 5000000, 0, &f, NULL);
    if (SUCCEEDED(hr)) hr = IAudioClient_SetEventHandle(g_client, g_filled);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetService(g_client, &IS_CAPTURE, (void **)&g_capture);
    if (SUCCEEDED(hr)) hr = IAudioClient_Start(g_client);
    if (d) IMMDevice_Release(d);
    if (SUCCEEDED(hr)) return NULL;
    mic_close();
    return hr == E_ACCESSDENIED ? "Windows doesn't let desktop programs use the microphone. Turn it on in Settings, Privacy & security, Microphone." : "The microphone didn't start. Check that it is plugged in and that no other program has taken it over.";
}

size_t mic_read(float *out, size_t cap) {
    size_t got = 0;
    UINT32 n = 0;
    WaitForSingleObject(g_filled, 50);
    while (g_capture && SUCCEEDED(IAudioCaptureClient_GetNextPacketSize(g_capture, &n)) && n && got + n <= cap) {
        BYTE *data;
        DWORD flags;
        if (FAILED(IAudioCaptureClient_GetBuffer(g_capture, &data, &n, &flags, NULL, NULL))) break;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) memset(out + got, 0, n * sizeof *out);
        else memcpy(out + got, data, n * sizeof *out);
        got += n;
        IAudioCaptureClient_ReleaseBuffer(g_capture, n);
    }
    return got;
}

void mic_close(void) {
    if (g_client) IAudioClient_Stop(g_client);
    if (g_capture) IAudioCaptureClient_Release(g_capture);
    if (g_client) IAudioClient_Release(g_client);
    g_capture = NULL;
    g_client = NULL;
}

#else
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

void sleep_until(double t) {
    double left = t - now();
    if (left > 0) usleep((useconds_t)(left * 1e6));
}

double cpu_seconds(void) {
    struct rusage r;
    getrusage(RUSAGE_SELF, &r);
    return (double)(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + (double)(r.ru_utime.tv_usec + r.ru_stime.tv_usec) * 1e-6;
}

double memory_mb(void) {
    long pages = 0, unused;
    FILE *f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    if (fscanf(f, "%ld %ld", &unused, &pages) != 2) pages = 0;
    fclose(f);
    return (double)pages * (double)sysconf(_SC_PAGESIZE) / 1e6;
}

int core_count(void) { return (int)sysconf(_SC_NPROCESSORS_ONLN); }
void go_home(void) {} // run it from its own folder
bool have_file(const char *path) { return access(path, R_OK) == 0; }
void make_folder(const char *path) { mkdir(path, 0755); }
void cpu_name(char *out, size_t cap) { snprintf(out, cap, "not read on this system"); }
int mic_list(char names[][256], int cap) { (void)names; (void)cap; return 0; }
const char *mic_open(int which) { (void)which; return "Recording works only on Windows."; }
size_t mic_read(float *out, size_t cap) { (void)out; (void)cap; return 0; }
void mic_close(void) {}
#endif
