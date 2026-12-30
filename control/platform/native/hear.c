// Turns speech into words with TinyASR while the key is held. A session that has already heard a little quiet always
// stands ready, because the first short word after silence is lost without it.
#include "control.h"
#include "hear.h"
#include "tinyasr.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef CRITICAL_SECTION Lock;
typedef CONDITION_VARIABLE Cond;
typedef HANDLE Thread;
static void lock(Lock *l) { EnterCriticalSection(l); }
static void unlock(Lock *l) { LeaveCriticalSection(l); }
static void cond_wait(Cond *c, Lock *l) { SleepConditionVariableCS(c, l, INFINITE); }
static void cond_signal(Cond *c) { WakeAllConditionVariable(c); }
static void pause_ms(uint32_t ms) { Sleep(ms); }
#define THREAD_FN(name) static DWORD WINAPI name(void *arg)
#define THREAD_START(t, fn) ((t = CreateThread(NULL, 0, fn, NULL, 0, NULL)) != NULL)
#define THREAD_JOIN(t) (WaitForSingleObject(t, 5000), CloseHandle(t))
static void locks_init(Lock *a, Cond *b) { InitializeCriticalSection(a); InitializeConditionVariable(b); }
static double now(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}
static uint32_t cores(void) { SYSTEM_INFO i; GetSystemInfo(&i); return i.dwNumberOfProcessors; }
static FILE *open_file(const char *path) {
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
static void lock(Lock *l) { pthread_mutex_lock(l); }
static void unlock(Lock *l) { pthread_mutex_unlock(l); }
static void cond_wait(Cond *c, Lock *l) { pthread_cond_wait(c, l); }
static void cond_signal(Cond *c) { pthread_cond_broadcast(c); }
static void pause_ms(uint32_t ms) { nanosleep(&(struct timespec){ .tv_nsec = (long)ms * 1000000 }, NULL); }
#define THREAD_FN(name) static void *name(void *arg)
#define THREAD_START(t, fn) (pthread_create(&t, NULL, fn, NULL) == 0)
#define THREAD_JOIN(t) pthread_join(t, NULL)
static void locks_init(Lock *a, Cond *b) { pthread_mutex_init(a, NULL); pthread_cond_init(b, NULL); }
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static uint32_t cores(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (uint32_t)n : 1; }
static FILE *open_file(const char *path) { return fopen(path, "rb"); }
#endif

void tinyasr_set_refresh(int64_t samples); // scripts/tinyasr-refresh.patch adds it

enum {
    STEP = HEAR_RATE / 25,        // 40 ms: how much sound the model gets at a time
    REFRESH = HEAR_RATE * 4 / 25, // 160 ms: how often it looks at everything again
    QUIET = HEAR_RATE * 4 / 5,    // 0.8 s of quiet before the first word
    HOP = HEAR_RATE / 50,         // 20 ms: how often the loudness is measured
    AFTER = HEAR_RATE / 4,        // at most this much is still heard after the key is let go
    // The model finishes phrases on its own: "scroll to" is "scroll down" for a moment. So words only count while the key
    // is held once the person paused and the model looked again, or once they stood unchanged for longer than that.
    PAUSE = HEAR_RATE * 2 / 25,   // 80 ms
    LOOKED = REFRESH,
    STOOD = HEAR_RATE * 8 / 25,   // 320 ms
    LONGEST = HEAR_RATE * 60,
    LEVEL_STEP = HEAR_RATE / 16, TEXT = 4096,
};

static Lock g_lock;
static Cond g_cond;
static Thread g_think, g_play;
static bool g_running;

// Everything below is guarded by g_lock.
static bool g_stop, g_load;
static char g_model[1024], g_vad[1024];
static float g_pcm[LONGEST];
static size_t g_heard;          // samples since the key went down
static uint32_t g_take;         // counts the times the key went down, so that words of an old one are dropped
static enum { REST, HELD, LET_GO, OVER } g_mode;
static size_t g_let_go;         // g_heard when the key came up
static bool g_again;            // the key went down again before the last words were out
static float g_hop, g_hop_db, g_loudest;
static uint32_t g_hop_n;
static float g_level[CTL_LEVELS], g_sum;
static uint32_t g_sum_n;
static char g_text[TEXT];
static float *g_file;           // sound that takes the microphone's place, for tests
static size_t g_file_n;

static float loudness(float sum, uint32_t n) { return 10.0f * log10f(sum / (float)n + 1e-9f); }

// ---- Sound ----

static void over(void) { // with the lock held
    if (g_mode != HELD && g_mode != LET_GO) return;
    g_mode = OVER;
    mic_close();
    cond_signal(&g_cond);
}

void hear_sound(const float *pcm, size_t n) {
    lock(&g_lock);
    if (g_mode == HELD || g_mode == LET_GO) {
        for (size_t i = 0; i < n && g_heard < LONGEST; i++) {
            float x = pcm[i];
            g_pcm[g_heard++] = x;
            g_sum += x * x;
            g_hop += x * x;
            if (++g_sum_n == LEVEL_STEP) { // speech spans about 40 dB: show that range from nothing to full height
                float v = (loudness(g_sum, LEVEL_STEP) + 55.0f) / 40.0f;
                memmove(g_level, g_level + 1, sizeof g_level - sizeof *g_level);
                g_level[CTL_LEVELS - 1] = v < 0 ? 0 : v > 1 ? 1 : v;
                g_sum = 0;
                g_sum_n = 0;
            }
            if (++g_hop_n == HOP) {
                g_hop_db = loudness(g_hop, HOP);
                if (g_hop_db > g_loudest) g_loudest = g_hop_db;
                g_hop = 0;
                g_hop_n = 0;
            }
        }
        // People let go while the last word is still ending. Quiet, or a quarter of a second, says it has.
        if (g_mode == LET_GO && (g_heard - g_let_go >= AFTER || (g_heard - g_let_go >= HOP * 2 && g_hop_db < g_loudest - 25.0f))) over();
        if (g_heard == LONGEST) over();
        cond_signal(&g_cond);
    }
    unlock(&g_lock);
}

void hear_lost(uint32_t why) {
    lock(&g_lock);
    bool was = g_mode == HELD || g_mode == LET_GO;
    if (was) { g_mode = REST; g_take++; cond_signal(&g_cond); }
    unlock(&g_lock);
    if (was) tell_plain(CTL_EV_MIC, (int32_t)why);
}

void hear_talk(uint32_t on) {
    int32_t say = -1;
    lock(&g_lock);
    if (on == CTL_TALK && g_mode == REST) {
        g_mode = HELD;
        g_take++;
        g_heard = g_let_go = 0;
        g_hop = g_sum = 0;
        g_hop_n = g_sum_n = 0;
        g_hop_db = g_loudest = -90.0f;
        memset(g_level, 0, sizeof g_level);
        g_text[0] = 0;
        if (!g_file) mic_open();
        say = CTL_TALK;
    } else if (on == CTL_TALK && g_mode != HELD) {
        g_again = true;
    } else if (on != CTL_TALK && g_again) {
        g_again = false;
    } else if (on == CTL_TALK_OVER && g_mode == HELD) {
        g_mode = LET_GO;
        g_let_go = g_heard;
        if (!g_heard) over(); // a tap: there is nothing to hear
        say = CTL_TALK_OVER;
    } else if (on == CTL_TALK_DROP && g_mode != REST) {
        g_mode = REST;
        g_take++;
        mic_close();
        say = CTL_TALK_DROP;
    }
    cond_signal(&g_cond);
    unlock(&g_lock);
    if (say >= 0) tell_plain(CTL_EV_TALK, say);
}

void ctl_talk(uint32_t on) { hear_talk(on); }

void ctl_levels(float *out, size_t n) {
    lock(&g_lock);
    for (size_t i = 0; i < n; i++) out[i] = i < CTL_LEVELS ? g_level[i] : 0;
    unlock(&g_lock);
}

uint64_t ctl_heard(uint8_t *out, size_t cap) {
    lock(&g_lock);
    size_t n = strlen(g_text);
    if (n <= cap) memcpy(out, g_text, n);
    unlock(&g_lock);
    return n;
}

// ---- A recording in the microphone's place ----

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

uint32_t ctl_sound(const uint8_t *path, size_t len) {
    char name[1024];
    snprintf(name, sizeof name, "%.*s", (int)len, (const char *)path);
    FILE *f = open_file(name);
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    uint8_t *b = size > 44 ? malloc((size_t)size) : NULL;
    bool ok = b && fread(b, 1, (size_t)size, f) == (size_t)size && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4);
    fclose(f);
    float *pcm = NULL;
    size_t n = 0;
    bool right = false;
    for (size_t at = 12; ok && at + 8 <= (size_t)size;) {
        size_t part = get32(b + at + 4), room = (size_t)size - at - 8;
        if (part > room) part = room;
        const uint8_t *in = b + at + 8;
        if (!memcmp(b + at, "fmt ", 4) && part >= 16) right = get32(in) == 0x00010001 && get32(in + 4) == HEAR_RATE && in[14] == 16;
        if (!memcmp(b + at, "data", 4) && right && (pcm = malloc((part / 2 + 1) * sizeof *pcm))) {
            for (n = 0; n < part / 2; n++) pcm[n] = (float)(int16_t)(in[n * 2] | in[n * 2 + 1] << 8) / 32768.0f;
            break;
        }
        at += 8 + part + (part & 1);
    }
    free(b);
    if (!pcm) return 0;
    lock(&g_lock);
    free(g_file);
    g_file = pcm;
    g_file_n = n;
    unlock(&g_lock);
    return (uint32_t)(n * 1000 / HEAR_RATE);
}

// Plays the recording as fast as a microphone would hear it. After its end there is only quiet.
THREAD_FN(play) {
    (void)arg;
    uint32_t take = 0;
    size_t at = 0;
    double from = 0;
    lock(&g_lock);
    while (!g_stop) {
        if (!g_file || (g_mode != HELD && g_mode != LET_GO)) { cond_wait(&g_cond, &g_lock); continue; }
        if (take != g_take) { take = g_take; at = 0; from = now(); }
        float some[HEAR_RATE / 100];
        size_t due = (size_t)((now() - from) * HEAR_RATE);
        bool send = at + HEAR_RATE / 100 <= due;
        if (send) for (size_t i = 0; i < HEAR_RATE / 100; i++, at++) some[i] = at < g_file_n ? g_file[at] : 0;
        unlock(&g_lock);
        if (send) hear_sound(some, HEAR_RATE / 100); else pause_ms(4);
        lock(&g_lock);
    }
    unlock(&g_lock);
    return 0;
}

// ---- Words ----

typedef struct { char settled[TEXT / 2], open[TEXT / 2], all[TEXT]; } Words;

static void add(char *to, size_t cap, const char *from, size_t n) {
    size_t at = strlen(to);
    if (at + n + 2 > cap) return;
    if (at) to[at++] = ' ';
    memcpy(to + at, from, n);
    to[at + n] = 0;
}

// The answer is JSON of a fixed shape: [{"type":"commit","words":[{"text":"Hi",...}]},{"type":"partial","open":[...],"tail":[...]}].
static void take_words(Words *w, const char *json) {
    char *to = w->open;
    for (const char *p = json ? json : ""; (p = strchr(p, '"'));) {
        if (!strncmp(p, "\"type\":\"", 8)) {
            p += 8;
            if (*p == 'r') w->settled[0] = 0;     // replace
            if (*p != 'e') w->open[0] = 0;        // anything but eou
            to = *p == 'p' ? w->open : w->settled; // partial, or commit and replace
            if (!(p = strchr(p, '"'))) break;
            p++;
        } else if (!strncmp(p, "\"text\":\"", 8)) {
            const char *from = p += 8;
            while (*p && *p != '"') p += *p == '\\' && p[1] ? 2 : 1;
            add(to, TEXT / 2, from, (size_t)(p - from));
            if (*p) p++;
        } else p++;
    }
    snprintf(w->all, sizeof w->all, "%s%s%s", w->settled, w->settled[0] && w->open[0] ? " " : "", w->open);
}

// Shows the words of this take. False when the take is over or nothing changed.
static bool show(uint32_t take, const Words *w) {
    lock(&g_lock);
    bool changed = take == g_take && strcmp(g_text, w->all) != 0;
    if (changed) snprintf(g_text, sizeof g_text, "%s", w->all);
    unlock(&g_lock);
    return changed;
}

static tinyasr_session *fresh(const tinyasr_models *m) {
    static const float quiet[STEP];
    char err[256] = "";
    tinyasr_session *s = m ? tinyasr_session_new(m, "en", now, 0, 0, err, sizeof err) : NULL;
    if (m && !s) fprintf(stderr, "speech: %s\n", err);
    for (size_t at = 0; s && at < QUIET; at += STEP) tinyasr_session_push(s, quiet, STEP);
    return s;
}

THREAD_FN(think) {
    (void)arg;
    static Words w;
    tinyasr_models *models = NULL;
    tinyasr_session *session = NULL;
    uint32_t take = 0;
    size_t fed = 0, changed = 0, quiet = 0; // samples: given to the model, given when its words last changed, quiet at the end
    float loudest = -90.0f;
    bool told = false;                      // that the words stand still
    lock(&g_lock);
    while (!g_stop) {
        if (g_load) {
            char model[1024], vad[1024], err[256] = "";
            memcpy(model, g_model, sizeof model);
            memcpy(vad, g_vad, sizeof vad);
            g_load = false;
            unlock(&g_lock);
            tinyasr_session_free(session);
            tinyasr_free(models);
            models = tinyasr_load_file(model, vad, err, sizeof err);
            if (!models) fprintf(stderr, "speech: %s\n", err);
            uint32_t n = cores() / 2;
            tinyasr_set_threads(models, n < 1 ? 1 : n > 4 ? 4 : n);
            tinyasr_set_refresh(REFRESH);
            session = fresh(models);
            tell_plain(CTL_EV_EAR, session != NULL);
            lock(&g_lock);
            continue;
        }
        bool active = g_mode != REST;
        if (take != g_take) { // a new take, or the last one was dropped
            bool used = fed > 0;
            take = g_take;
            fed = changed = quiet = 0;
            loudest = -90.0f;
            told = false;
            memset(&w, 0, sizeof w);
            if (used) {
                unlock(&g_lock);
                tinyasr_session_free(session);
                session = fresh(models);
                lock(&g_lock);
            }
            continue;
        }
        size_t ready = active ? g_heard - fed : 0;
        bool last = g_mode == OVER;
        if (ready >= STEP || (last && ready)) {
            float some[STEP];
            size_t n = ready < STEP ? ready : STEP;
            memcpy(some, g_pcm + fed, n * sizeof *some);
            fed += n;
            unlock(&g_lock);
            if (session) take_words(&w, tinyasr_session_push(session, some, n));
            float sum = 0;
            for (size_t i = 0; i < n; i++) sum += some[i] * some[i];
            float db = loudness(sum, (uint32_t)n);
            if (db > loudest) loudest = db;
            quiet = db < loudest - 20.0f ? quiet + n : 0;
            if (show(take, &w)) {
                changed = fed;
                told = false;
                tell_plain(CTL_EV_WORDS, CTL_WORDS_CHANGED);
            }
            bool looked = changed > fed - quiet || fed - changed >= LOOKED;
            if (!told && w.all[0] && ((quiet >= PAUSE && looked) || fed - changed >= STOOD)) {
                told = true;
                tell_plain(CTL_EV_WORDS, CTL_WORDS_STEADY);
            }
            lock(&g_lock);
            continue;
        }
        if (last) {
            unlock(&g_lock);
            if (session && fed) take_words(&w, tinyasr_session_finish(session));
            show(take, &w);
            lock(&g_lock);
            bool wanted = take == g_take;
            if (wanted) g_mode = REST;
            unlock(&g_lock);
            if (wanted) tell_plain(CTL_EV_WORDS, CTL_WORDS_LAST);
            tinyasr_session_free(session);
            session = fresh(models);
            fed = 0;
            memset(&w, 0, sizeof w);
            lock(&g_lock);
            bool again = g_again;
            g_again = false;
            unlock(&g_lock);
            if (again) hear_talk(CTL_TALK);
            lock(&g_lock);
            continue;
        }
        cond_wait(&g_cond, &g_lock);
    }
    unlock(&g_lock);
    tinyasr_session_free(session);
    tinyasr_free(models);
    return 0;
}

void ctl_listen(const uint8_t *model, size_t model_len, const uint8_t *vad, size_t vad_len) {
    lock(&g_lock);
    snprintf(g_model, sizeof g_model, "%.*s", (int)model_len, (const char *)model);
    snprintf(g_vad, sizeof g_vad, "%.*s", (int)vad_len, (const char *)vad);
    g_load = true;
    cond_signal(&g_cond);
    unlock(&g_lock);
}

bool hear_start(void) {
    locks_init(&g_lock, &g_cond);
    g_running = THREAD_START(g_think, think) && THREAD_START(g_play, play);
    return g_running;
}

void hear_quit(void) {
    if (!g_running) return;
    lock(&g_lock);
    g_stop = true;
    mic_close();
    cond_signal(&g_cond);
    unlock(&g_lock);
    THREAD_JOIN(g_think);
    THREAD_JOIN(g_play);
    g_running = false;
}
