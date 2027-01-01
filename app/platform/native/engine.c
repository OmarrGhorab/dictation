// Turns the microphone's sound into words on its own thread, so the interface never waits for the speech model.
#include "dict.h"
#include "ear.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
typedef CRITICAL_SECTION Lock;
typedef CONDITION_VARIABLE Cond;
typedef HANDLE Thread;
static void lock(Lock *l) { EnterCriticalSection(l); }
static void unlock(Lock *l) { LeaveCriticalSection(l); }
static void cond_wait(Cond *c, Lock *l) { SleepConditionVariableCS(c, l, INFINITE); }
static void cond_signal(Cond *c) { WakeConditionVariable(c); }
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
static void pause_ms(uint32_t ms) { Sleep(ms); }
static uint32_t cores(void) { SYSTEM_INFO i; GetSystemInfo(&i); return i.dwNumberOfProcessors; }
static FILE *open_utf8(const char *path, const wchar_t *mode) {
    wchar_t w[1024];
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) ? _wfopen(w, mode) : NULL;
}
#define OPEN_WRITE(p) open_utf8(p, L"wb")
#define OPEN_READ(p) open_utf8(p, L"rb")
#else
#include <pthread.h>
#include <unistd.h>
#include "unix.h"
typedef pthread_mutex_t Lock;
typedef pthread_cond_t Cond;
typedef pthread_t Thread;
static void lock(Lock *l) { pthread_mutex_lock(l); }
static void unlock(Lock *l) { pthread_mutex_unlock(l); }
static void cond_wait(Cond *c, Lock *l) { pthread_cond_wait(c, l); }
static void cond_signal(Cond *c) { pthread_cond_signal(c); }
#define THREAD_FN(name) static void *name(void *arg)
#define THREAD_START(t, fn) (pthread_create(&t, NULL, fn, NULL) == 0)
#define THREAD_JOIN(t) pthread_join(t, NULL)
static void locks_init(Lock *a, Cond *b) { pthread_mutex_init(a, NULL); pthread_cond_init(b, NULL); }
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static void pause_ms(uint32_t ms) { usleep(ms * 1000); }
static uint32_t cores(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (uint32_t)n : 1; }
#define OPEN_WRITE(p) fopen(p, "wb")
#define OPEN_READ(p) fopen(p, "rb")
#endif

typedef struct { uint8_t *p; size_t n, cap; } Text;

enum {
    MAX_SECONDS = 600, EVENTS = 64, LEVEL_STEP = DICT_RATE / 16,
    BEFORE = DICT_RATE * 3,           // what was heard last, because a voice is only noticed once it is there
    TALK = DICT_RATE * 25,            // nobody asks for something this long: a film, or people talking
};

static Lock g_lock;
static Cond g_cond;
static Thread g_thread;
static bool g_running, g_stop;

// Everything below is shared and guarded by g_lock.
static struct { uint32_t kind; int32_t a, b; } g_events[EVENTS];
static uint32_t g_ev_from, g_ev_count;
static float *g_pcm;          // everything said since dict_listen
static size_t g_pcm_n, g_pcm_cap;
static float *g_said;         // the last sentence that was finished, which stays while somebody goes on talking
static size_t g_said_n, g_said_cap;
static size_t g_rest_n;       // how much of g_pcm there was when they paused last, or 0
static float g_level[DICT_LEVELS], g_loudest, g_sum;
static uint32_t g_sum_n;
static double g_began;
static uint64_t g_heard_ms;
static char g_mic[256];
static char *g_want_model, *g_want_folder, *g_want_lang, *g_names, *g_few;
static bool g_want_load;
static bool g_commands;       // what is said is for voice control
static uint32_t g_whole, g_whole_of; // what the app said about the words so far, and of which listen
static float *g_file;         // sound in the microphone's place, for tests
static size_t g_file_n;
static uint32_t g_take;       // counts listens, so work for an old one is dropped
static enum { IDLE, MEASURING, LISTENING, FINISHING, WAITING } g_mode;
static bool g_ear;            // nobody holds a key: once what was said is over, it waits for the next voice
static float g_before[BEFORE]; // the last sound, round and round
static Room g_room;
static uint64_t g_taken_to;   // what was heard already, counted like g_room.n
static uint32_t g_plays;      // counts dict_listen, for the recording in the microphone's place
static Text g_settled, g_open, g_final;

// Takes over one of the ear's texts.
static void take_text(Text *t, uint64_t ear, uint32_t which) {
    size_t n = (size_t)ear_text(ear, which, NULL, 0);
    if (n > t->cap) {
        uint8_t *p = realloc(t->p, n * 2);
        if (!p) return;
        t->p = p;
        t->cap = n * 2;
    }
    t->n = n ? (size_t)ear_text(ear, which, t->p, t->cap) : 0;
}

static char *dup_n(const uint8_t *s, size_t n) {
    char *p = malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

void dict_post(uint32_t kind, int32_t a, int32_t b) {
    lock(&g_lock);
    if (g_ev_count < EVENTS) {
        uint32_t at = (g_ev_from + g_ev_count++) % EVENTS;
        g_events[at].kind = kind;
        g_events[at].a = a;
        g_events[at].b = b;
    }
    unlock(&g_lock);
    sys_wake();
}

uint32_t dict_event(int32_t *a, int32_t *b) {
    uint32_t kind = DICT_EV_NONE;
#ifndef _WIN32
    unix_drained();
#endif
    lock(&g_lock);
    if (g_ev_count) {
        kind = g_events[g_ev_from].kind;
        *a = g_events[g_ev_from].a;
        *b = g_events[g_ev_from].b;
        g_ev_from = (g_ev_from + 1) % EVENTS;
        g_ev_count--;
    }
    unlock(&g_lock);
    return kind;
}

// ---- Sound ----

static void keep(const float *pcm, size_t n) {
    if (g_pcm_n + n > (size_t)MAX_SECONDS * DICT_RATE) return;
    if (g_pcm_n + n > g_pcm_cap) {
        size_t cap = (g_pcm_n + n) * 2 < DICT_RATE * 30 ? DICT_RATE * 30 : (g_pcm_n + n) * 2;
        float *p = realloc(g_pcm, cap * sizeof *p);
        if (!p) return;
        g_pcm = p;
        g_pcm_cap = cap;
    }
    memcpy(g_pcm + g_pcm_n, pcm, n * sizeof *pcm);
    g_pcm_n += n;
}

static void begin_take(void) {
    g_take++;
    g_pcm_n = 0;
    g_began = now();
    g_heard_ms = 0;
    g_settled.n = 0;
    g_open.n = 0;
    // The last sentence stays until the next one is finished: who goes on talking at once must not take it
    // away before the app has fetched it.
}

static void hear_room(const float *pcm, size_t n) {
    for (size_t i = 0; i < n; i++) g_before[(g_room.n + i) % BEFORE] = pcm[i];
    room_hear(&g_room, pcm, n);
}

// Somebody speaks: what they say counts from a moment before it was noticed, but nothing counts twice.
static bool voice_begins(void) {
    if (g_mode != WAITING || !room_voice(&g_room)) return false;
    uint64_t from = room_from(&g_room);
    if (from < g_taken_to) from = g_taken_to;
    if (g_room.n - from > BEFORE) from = g_room.n - BEFORE;
    begin_take();
    while (from < g_room.n) {
        size_t at = (size_t)(from % BEFORE), n = BEFORE - at;
        if (n > g_room.n - from) n = (size_t)(g_room.n - from);
        keep(g_before + at, n);
        from += n;
    }
    g_mode = LISTENING;
    cond_signal(&g_cond);
    return true;
}

void dict_audio(const float *pcm, size_t n) {
    lock(&g_lock);
    if (g_mode == LISTENING) keep(pcm, n);
    if (g_ear) hear_room(pcm, n);
    bool began = voice_begins();
    if (g_mode == MEASURING || g_mode == LISTENING || g_mode == WAITING) {
        for (size_t i = 0; i < n; i++) {
            g_sum += pcm[i] * pcm[i];
            if (++g_sum_n == LEVEL_STEP) {
                // Speech spans about 45 dB; show that range from nothing to full height.
                float db = 10.0f * log10f(g_sum / LEVEL_STEP + 1e-9f);
                float v = (db + 55.0f) / 40.0f;
                v = v < 0 ? 0 : v > 1 ? 1 : v;
                memmove(g_level, g_level + 1, sizeof g_level - sizeof g_level[0]);
                g_level[DICT_LEVELS - 1] = v;
                if (v > g_loudest) g_loudest = v;
                g_sum = 0;
                g_sum_n = 0;
            }
        }
        g_heard_ms = (uint64_t)((now() - g_began) * 1000.0);
    }
    if (g_mode == LISTENING) cond_signal(&g_cond);
    unlock(&g_lock);
    if (began) dict_post(DICT_EV_VOICE, 1, 0);
}

void dict_levels(float *out, size_t n) {
    lock(&g_lock);
    for (size_t i = 0; i < n; i++) out[i] = i < DICT_LEVELS ? g_level[i] : 0;
    unlock(&g_lock);
}

float dict_loudest(void) { lock(&g_lock); float v = g_loudest; unlock(&g_lock); return v; }
uint64_t dict_ms(void) { lock(&g_lock); uint64_t v = g_heard_ms; unlock(&g_lock); return v; }

void dict_mic_choose(const uint8_t *name, size_t len) {
    if (len >= sizeof g_mic) len = 0;
    memcpy(g_mic, name, len);
    g_mic[len] = 0;
}

void dict_listen(uint32_t how) {
    sys_mic_close();
    lock(&g_lock);
    begin_take();
    g_final.n = 0;
    g_plays++;
    g_mode = how == 2 ? WAITING : how ? LISTENING : MEASURING;
    g_ear = how == 2;
    g_taken_to = 0;
    g_room = room_clear();
    memset(g_level, 0, sizeof g_level);
    g_loudest = g_sum = 0;
    g_sum_n = 0;
    cond_signal(&g_cond);
    unlock(&g_lock);
    if (!g_file && !sys_mic_open(g_mic, how == 2)) dict_cancel();
}

void dict_commands(uint32_t on) {
    lock(&g_lock);
    g_commands = on;
    unlock(&g_lock);
}

void dict_whole(uint32_t whole) {
    lock(&g_lock);
    g_whole = whole;
    g_whole_of = g_take;
    unlock(&g_lock);
}

void dict_finish(void) {
    sys_mic_close();
    lock(&g_lock);
    g_ear = false;
    g_mode = g_mode == LISTENING || g_mode == FINISHING ? FINISHING : IDLE;
    cond_signal(&g_cond);
    unlock(&g_lock);
}

void dict_cancel(void) {
    sys_mic_close();
    lock(&g_lock);
    g_ear = false;
    g_mode = IDLE;
    g_take++;
    memset(g_level, 0, sizeof g_level);
    cond_signal(&g_cond);
    unlock(&g_lock);
}

uint64_t dict_text(uint32_t part, uint8_t *out, size_t cap) {
    lock(&g_lock);
    Text *t = part == 0 ? &g_settled : part == 1 ? &g_open : &g_final;
    size_t n = t->n;
    if (n <= cap && n) memcpy(out, t->p, n);
    unlock(&g_lock);
    return n;
}

static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

uint32_t dict_save_audio(uint32_t so_far, uint64_t from, const uint8_t *path, size_t len) {
    char *name = dup_n(path, len);
    FILE *f = name ? OPEN_WRITE(name) : NULL;
    free(name);
    if (!f) return 0;
    lock(&g_lock);
    const float *pcm = so_far ? g_pcm : g_said;
    size_t n = so_far ? g_rest_n : g_said_n;
    size_t skip = from > n / (DICT_RATE / 1000) ? n : (size_t)from * (DICT_RATE / 1000);
    n -= skip;
    if ((so_far || from) && !n) { // they were done meanwhile
        unlock(&g_lock);
        fclose(f);
        return 0;
    }
    int16_t *s = malloc(n * 2 + 2);
    for (size_t i = 0; s && i < n; i++) {
        float v = pcm[skip + i] < -1 ? -1 : pcm[skip + i] > 1 ? 1 : pcm[skip + i];
        s[i] = (int16_t)lrintf(v * 32767.0f);
    }
    unlock(&g_lock);
    uint8_t h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\0\0\0\0\0\0\0\0\x02\0\x10\0data";
    put32(h + 4, (uint32_t)(36 + n * 2));
    put32(h + 24, DICT_RATE);
    put32(h + 28, DICT_RATE * 2);
    put32(h + 40, (uint32_t)(n * 2));
    bool ok = s && fwrite(h, 1, 44, f) == 44 && fwrite(s, 2, n, f) == n;
    ok = fclose(f) == 0 && ok;
    free(s);
    return ok;
}

// ---- A recording in the microphone's place ----

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// Plays it as fast as a microphone would hear it, from its start each time the app listens. After its end there is only quiet.
THREAD_FN(play) {
    (void)arg;
    enum { SOME = DICT_RATE / 100 };
    uint32_t plays = 0;
    size_t at = 0;
    double from = 0;
    for (;;) {
        float some[SOME];
        lock(&g_lock);
        bool stop = g_stop, on = g_mode == LISTENING || g_mode == MEASURING || g_ear;
        if (plays != g_plays) { plays = g_plays; at = 0; from = now(); }
        bool send = on && at + SOME <= (size_t)((now() - from) * DICT_RATE);
        if (send) for (size_t i = 0; i < SOME; i++, at++) some[i] = at < g_file_n ? g_file[at] : 0;
        unlock(&g_lock);
        if (stop) return 0;
        if (send) dict_audio(some, SOME); else pause_ms(on ? 4 : 15);
    }
}

void dict_sound(const uint8_t *path, size_t len) {
    enum { MOST = 1 << 25 }; // seventeen minutes
    static Thread thread;
    static bool playing;
    char *name = dup_n(path, len);
    FILE *f = name ? OPEN_READ(name) : NULL;
    free(name);
    if (!f) return;
    uint8_t *b = malloc(MOST);
    size_t size = b ? fread(b, 1, MOST, f) : 0, n = 0;
    fclose(f);
    bool right = false;
    float *pcm = NULL;
    for (size_t at = 12; at + 8 <= size && !pcm;) {
        size_t part = get32(b + at + 4), room = size - at - 8;
        const uint8_t *in = b + at + 8;
        if (part > room) part = room;
        if (!memcmp(b + at, "fmt ", 4) && part >= 16) right = get32(in) == 0x00010001 && get32(in + 4) == DICT_RATE && in[14] == 16;
        if (!memcmp(b + at, "data", 4) && right && (pcm = malloc(part * 2 + 4))) {
            for (n = 0; n < part / 2; n++) pcm[n] = (float)(int16_t)(in[n * 2] | in[n * 2 + 1] << 8) / 32768.0f;
        }
        at += 8 + part + (part & 1);
    }
    free(b);
    if (!pcm) { fprintf(stderr, "I can't play that recording\n"); return; }
    lock(&g_lock);
    free(g_file);
    g_file = pcm;
    g_file_n = n;
    unlock(&g_lock);
    if (!playing) playing = THREAD_START(thread, play);
}

static void publish(uint32_t take, uint64_t ear) {
    lock(&g_lock);
    if (take == g_take) {
        take_text(&g_settled, ear, 0);
        take_text(&g_open, ear, 1);
    }
    unlock(&g_lock);
}

static tinyasr_models *load_models(const char *model, const char *folder) {
    char err[512] = "", vad[1200], para[1200];
    snprintf(vad, sizeof vad, "%s/silero_vad.onnx", folder);
    snprintf(para, sizeof para, "%s/tinypar.tpar", folder);
    tinyasr_models *m = tinyasr_load_file(model, vad, err, sizeof err);
    if (!m) { fprintf(stderr, "speech model: %s\n", err); return NULL; }
    if (!tinyasr_set_para_file(m, para, err, sizeof err)) fprintf(stderr, "paragraphs: %s\n", err);
    uint32_t n = cores() / 2;
    tinyasr_set_threads(m, n < 1 ? 1 : n > 4 ? 4 : n);
    return m;
}

THREAD_FN(work) {
    (void)arg;
    tinyasr_models *models = NULL;
    char *lang = NULL;
    uint32_t take = 0;
    float *chunk = malloc(EAR_STEP * sizeof *chunk);
    uint64_t ear = ear_new();
    bool told = false, rests = false;
    size_t late = 0; // what came in while the end was being noticed
    lock(&g_lock);
    while (!g_stop && chunk) {
        EarState e = ear_state(ear);
        if (g_want_load && g_mode != LISTENING && g_mode != FINISHING) {
            char *model = g_want_model, *folder = g_want_folder;
            free(lang);
            lang = g_want_lang;
            g_want_model = g_want_folder = g_want_lang = NULL;
            g_want_load = false;
            unlock(&g_lock);
            ear_drop(ear);
            tinyasr_free(models);
            models = load_models(model, folder);
            free(model);
            free(folder);
            dict_post(models ? DICT_EV_READY : DICT_EV_LOAD_FAILED, 0, 0);
            lock(&g_lock);
            continue;
        }
        bool active = g_mode == LISTENING || g_mode == FINISHING;
        if (e.open && (!active || take != g_take)) ear_drop(ear); // cancelled, or a new listen began
        if (active && take != g_take) {
            take = g_take;
            told = rests = false;
            late = 0;
            g_rest_n = 0;
            bool command = g_commands;
            float room = g_ear ? g_room.db : -90.0f;
            char *names = g_names ? strdup(g_names) : NULL, *few = g_few ? strdup(g_few) : NULL;
            unlock(&g_lock);
            if (!ear_begin(ear, models, lang, names, few, command, room, (uint64_t)(uintptr_t)now) && models) {
                char why[512] = "";
                ear_text(ear, 2, (uint8_t *)why, sizeof why - 1);
                fprintf(stderr, "speech: %s\n", why);
            }
            free(names);
            free(few);
            lock(&g_lock);
            continue;
        }
        size_t ready = active ? g_pcm_n - e.fed : 0;
        bool finishing = g_mode == FINISHING;
        size_t step = e.command ? EAR_QUICK_STEP : EAR_STEP;
        if (ready >= step || (finishing && ready)) {
            size_t n = ready < step ? ready : step;
            memcpy(chunk, g_pcm + e.fed, n * sizeof *chunk);
            bool command = g_commands;
            unlock(&g_lock);
            ear_quick(ear, command);
            bool steady = ear_push(ear, chunk, n);
            publish(take, ear);
            if (steady) dict_post(DICT_EV_STEADY, 0, 0);
            bool rested = rests;
            e = ear_state(ear);
            rests = e.rests;
            lock(&g_lock);
            if (rests && !rested && take == g_take && g_mode == LISTENING) {
                g_rest_n = e.fed;
                unlock(&g_lock);
                dict_post(DICT_EV_REST, (int32_t)(e.fed / (DICT_RATE / 1000)), 0);
                lock(&g_lock);
            }
            if (g_whole_of == take && g_whole) ear_whole(ear, g_whole);
            g_whole = 0;
            e = ear_state(ear);
            // After a click or a short press nothing is held either. The app knows which of them it was.
            if (!g_ear && e.command && take == g_take && g_mode == LISTENING && !told && e.words && e.over) {
                told = true;
                unlock(&g_lock);
                dict_post(DICT_EV_VOICE, 0, 0);
                lock(&g_lock);
            }
            // On a slow computer they may have gone on by the time their pause is noticed. Ending it then would cut a word in two.
            bool over = !e.open || e.fed > TALK || (e.over && !(g_pcm_n > e.fed && room_goes_on(&g_room, g_pcm + e.fed, g_pcm_n - e.fed)));
            if (g_ear && take == g_take && g_mode == LISTENING && over) {
                late = g_pcm_n > e.fed ? g_pcm_n - e.fed : 0;
                g_mode = FINISHING;
                g_taken_to = g_room.n;
                g_room.voice = 0;
                unlock(&g_lock);
                dict_post(DICT_EV_VOICE, 0, 0);
                lock(&g_lock);
            }
            continue;
        }
        if (finishing) {
            unlock(&g_lock);
            ear_finish(ear);
            e = ear_state(ear);
            lock(&g_lock);
            bool wanted = take == g_take, all = g_rest_n && e.fed - e.quiet <= g_rest_n;
            if (wanted) {
                g_mode = g_ear ? WAITING : IDLE;
                float *was = g_said;
                size_t cap = g_said_cap;
                g_said = g_pcm;
                g_said_n = g_pcm_n;
                g_said_cap = g_pcm_cap;
                g_pcm = was;
                g_pcm_n = g_rest_n = 0;
                g_pcm_cap = cap;
                g_final.n = 0;
                g_open.n = 0;
                if (!g_ear || e.fed <= TALK) take_text(&g_final, ear, 0); // longer than that it was for nobody here
            }
            unlock(&g_lock);
            if (wanted) dict_post(DICT_EV_TEXT, (int32_t)((e.quiet + late) * 1000 / DICT_RATE), all);
            lock(&g_lock);
            continue;
        }
        cond_wait(&g_cond, &g_lock);
    }
    unlock(&g_lock);
    ear_free(ear);
    tinyasr_free(models);
    free(lang);
    free(chunk);
    return 0;
}

void dict_load(const uint8_t *model, size_t model_len, const uint8_t *folder, size_t folder_len, const uint8_t *lang, size_t lang_len) {
    lock(&g_lock);
    free(g_want_model);
    free(g_want_folder);
    free(g_want_lang);
    g_want_model = dup_n(model, model_len);
    g_want_folder = dup_n(folder, folder_len);
    g_want_lang = dup_n(lang, lang_len);
    g_want_load = g_want_model && g_want_folder && g_want_lang;
    cond_signal(&g_cond);
    unlock(&g_lock);
}

void dict_names(const uint8_t *names, size_t len) {
    lock(&g_lock);
    free(g_names);
    g_names = dup_n(names, len);
    unlock(&g_lock);
}

void dict_few(const uint8_t *words, size_t len) {
    lock(&g_lock);
    free(g_few);
    g_few = dup_n(words, len);
    unlock(&g_lock);
}

void dict_shortcut(uint32_t which, uint32_t mods, uint32_t key) {
    if (which >= DICT_KEYS) return;
    g_chords[which].mods = mods;
    g_chords[which].key = key;
    sys_shortcuts();
}

int64_t dict_now(void) { return (int64_t)time(NULL); }

int64_t dict_utc_offset(int64_t at) {
    time_t t = (time_t)at;
    struct tm l = { 0 };
#ifdef _WIN32
    localtime_s(&l, &t);
    return _mkgmtime(&l) - at;
#else
    localtime_r(&t, &l);
    return timegm(&l) - at;
#endif
}

void dict_keys_enabled(uint32_t on) { g_keys_on = on; }

uint32_t dict_start(void) {
    if (g_running) return 0;
    locks_init(&g_lock, &g_cond);
    g_stop = false;
    if (!THREAD_START(g_thread, work)) return 2;
    g_running = true;
    return sys_start() ? 0 : 1;
}

void dict_stop(void) {
    if (!g_running) return;
    dict_cancel();
    dict_fetch_stop();
    sys_stop();
    lock(&g_lock);
    g_stop = true;
    cond_signal(&g_cond);
    unlock(&g_lock);
    THREAD_JOIN(g_thread);
    g_running = false;
}
