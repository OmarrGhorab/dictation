// Threads, locks, time and files, the same on every system. For hear.c and mind.c.
#ifndef CONTROL_THREADS_H
#define CONTROL_THREADS_H
#include <stdint.h>
#include <stdio.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
typedef CRITICAL_SECTION Lock;
typedef CONDITION_VARIABLE Cond;
typedef HANDLE Thread;
static inline void lock(Lock *l) { EnterCriticalSection(l); }
static inline void unlock(Lock *l) { LeaveCriticalSection(l); }
static inline void cond_wait(Cond *c, Lock *l) { SleepConditionVariableCS(c, l, INFINITE); }
static inline void cond_signal(Cond *c) { WakeAllConditionVariable(c); }
static inline void pause_ms(uint32_t ms) { Sleep(ms); }
#define THREAD_FN(name) static DWORD WINAPI name(void *arg)
#define THREAD_START(t, fn) ((t = CreateThread(NULL, 0, fn, NULL, 0, NULL)) != NULL)
#define THREAD_JOIN(t) (WaitForSingleObject(t, 5000), CloseHandle(t))
static inline void locks_init(Lock *a, Cond *b) { InitializeCriticalSection(a); InitializeConditionVariable(b); }
static inline double now(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}
static inline uint32_t cores(void) { SYSTEM_INFO i; GetSystemInfo(&i); return i.dwNumberOfProcessors; }
static inline FILE *open_file(const char *path) {
    wchar_t w[1024];
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) ? _wfopen(w, L"rb") : NULL;
}
#else
#include <pthread.h>
#include <time.h>
#include <unistd.h>
typedef pthread_mutex_t Lock;
typedef pthread_cond_t Cond;
typedef pthread_t Thread;
static inline void lock(Lock *l) { pthread_mutex_lock(l); }
static inline void unlock(Lock *l) { pthread_mutex_unlock(l); }
static inline void cond_wait(Cond *c, Lock *l) { pthread_cond_wait(c, l); }
static inline void cond_signal(Cond *c) { pthread_cond_broadcast(c); }
static inline void pause_ms(uint32_t ms) { nanosleep(&(struct timespec){ .tv_nsec = (long)ms * 1000000 }, NULL); }
#define THREAD_FN(name) static void *name(void *arg)
#define THREAD_START(t, fn) (pthread_create(&t, NULL, fn, NULL) == 0)
#define THREAD_JOIN(t) pthread_join(t, NULL)
static inline void locks_init(Lock *a, Cond *b) { pthread_mutex_init(a, NULL); pthread_cond_init(b, NULL); }
static inline double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static inline uint32_t cores(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (uint32_t)n : 1; }
static inline FILE *open_file(const char *path) { return fopen(path, "rb"); }
#endif
#endif
