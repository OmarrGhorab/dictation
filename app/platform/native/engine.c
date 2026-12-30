// Turns the microphone's sound into words on its own thread, so the interface never waits for the speech model.
#include "dict.h"
#include "tinyasr.h"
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

void tinyasr_set_refresh(int64_t samples); // scripts/tinyasr-refresh.patch adds it

enum {
    MAX_SECONDS = 600, EVENTS = 64, STEP = DICT_RATE / 10, LEVEL_STEP = DICT_RATE / 16,
    REFRESH = DICT_RATE * 8 / 25,     // 320 ms: how often the model looks at everything again
    // A command is over in a second or two, so it gets sound in smaller pieces and looks again sooner.
    QUICK_STEP = DICT_RATE / 25,      // 40 ms
    QUICK_REFRESH = DICT_RATE * 4 / 25, // 160 ms
    QUIET = DICT_RATE * 4 / 5,        // 0.8 s of quiet before it, or a short first word is lost
    // The model finishes phrases on its own: "scroll to" is "scroll down" for a moment. So while the person may still go on,
    // words only count once they paused and the model looked again, or once they stood unchanged for longer than that.
    PAUSE = DICT_RATE * 2 / 25,       // 80 ms
    STOOD = DICT_RATE * 8 / 25,       // 320 ms
    // Without a key it has to tell by itself when somebody speaks. A voice is louder than the room for most of 100 ms.
    EAR_STEP = DICT_RATE / 50,        // 20 ms
    VOICE_STEPS = 5,
    BEFORE = DICT_RATE * 3,           // what was heard last, because a voice is only noticed once it is there
    LEAD = DICT_RATE * 3 / 10,        // 0.3 s before that: words begin softly
    // They stopped once it is quiet this long: sooner when the model says that the sentence is over.
    COMPLETE = DICT_RATE * 8 / 25,    // 320 ms, two quick refreshes when the ending is clear
    OVER = DICT_RATE / 2,             // 0.5 s on a tentative ending, so a pause can join two commands
    OPEN = DICT_RATE * 9 / 10,        // 0.9 s
    NOTHING = DICT_RATE * 9 / 10,     // no word in it, such as a door or a cough
    NO_MORE = DICT_RATE * 5 / 2,      // 2.5 s without a new word, for a room with music in it
    TALK = DICT_RATE * 25,            // nobody asks for something this long: a film, or people talking
};

typedef struct { char *p; size_t n, cap; } Text;

static Lock g_lock;
static Cond g_cond;
static Thread g_thread;
static bool g_running, g_stop;

// Everything below is shared and guarded by g_lock.
static struct { uint32_t kind; int32_t a, b; } g_events[EVENTS];
static uint32_t g_ev_from, g_ev_count;
static float *g_pcm;          // everything said since dict_listen
static size_t g_pcm_n, g_pcm_cap;
static float g_level[DICT_LEVELS], g_loudest, g_sum;
static uint32_t g_sum_n;
static double g_began;
static uint64_t g_heard_ms;
static char g_mic[256];
static char *g_want_model, *g_want_folder, *g_want_lang, *g_names;
static bool g_want_load;
static bool g_commands;       // what is said is for voice control
static float *g_file;         // sound in the microphone's place, for tests
static size_t g_file_n;
static uint32_t g_take;       // counts listens, so work for an old one is dropped
static enum { IDLE, MEASURING, LISTENING, FINISHING, WAITING } g_mode;
static bool g_ear;            // nobody holds a key: once what was said is over, it waits for the next voice
static float g_before[BEFORE]; // the last sound, round and round
static uint64_t g_ear_n, g_voice_at, g_taken_to; // counted since it began to wait: all sound, where the voice began, what was heard already
static float g_ear_sum, g_room; // the room without a voice, in dB
static uint32_t g_ear_sum_n, g_voice, g_plays; // g_plays: counts dict_listen, for the recording in the microphone's place
static Text g_settled, g_open, g_final;

static char *dup_n(const uint8_t *s, size_t n) {
    char *p = malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

static void text_clear(Text *t) { t->n = 0; if (t->p) t->p[0] = 0; }

static void text_add(Text *t, const char *s, size_t n) {
    if (t->n + n + 1 > t->cap) {
        size_t cap = (t->n + n + 1) * 2;
        char *p = realloc(t->p, cap);
        if (!p) return;
        t->p = p;
        t->cap = cap;
    }
    memcpy(t->p + t->n, s, n);
    t->n += n;
    t->p[t->n] = 0;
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
    text_clear(&g_settled);
    text_clear(&g_open);
    text_clear(&g_final);
}

// Follows how loud the room is, and says whether somebody speaks in it. It gets used to a fan in a few seconds.
static void hear_room(const float *pcm, size_t n) {
    for (size_t i = 0; i < n; i++) {
        g_before[g_ear_n++ % BEFORE] = pcm[i];
        g_ear_sum += pcm[i] * pcm[i];
        if (++g_ear_sum_n < EAR_STEP) continue;
        float db = 10.0f * log10f(g_ear_sum / EAR_STEP + 1e-9f);
        g_ear_sum = 0;
        g_ear_sum_n = 0;
        bool loud = db > g_room + 9.0f && db > -56.0f;
        if (loud && !g_voice) g_voice_at = g_ear_n;
        g_voice = loud ? g_voice + 1 : g_voice ? g_voice - 1 : 0;
        g_room += db < g_room ? (db - g_room) * 0.2f : (db - g_room > 20.0f ? 20.0f : db - g_room) * 0.004f;
    }
}

// Somebody speaks: what they say counts from a moment before it was noticed, but nothing counts twice.
static bool voice_begins(void) {
    if (g_mode != WAITING || g_voice < VOICE_STEPS) return false;
    uint64_t from = g_voice_at > LEAD + EAR_STEP ? g_voice_at - LEAD - EAR_STEP : 0;
    if (from < g_taken_to) from = g_taken_to;
    if (g_ear_n - from > BEFORE) from = g_ear_n - BEFORE;
    begin_take();
    while (from < g_ear_n) {
        size_t at = (size_t)(from % BEFORE), n = BEFORE - at;
        if (n > g_ear_n - from) n = (size_t)(g_ear_n - from);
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
    g_plays++;
    g_mode = how == 2 ? WAITING : how ? LISTENING : MEASURING;
    g_ear = how == 2;
    g_ear_n = g_voice_at = g_taken_to = 0;
    g_ear_sum = 0;
    g_ear_sum_n = g_voice = 0;
    g_room = -50.0f;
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
    tinyasr_set_refresh(on ? QUICK_REFRESH : REFRESH);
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

uint32_t dict_save_audio(const uint8_t *path, size_t len) {
    char *name = dup_n(path, len);
    FILE *f = name ? OPEN_WRITE(name) : NULL;
    free(name);
    if (!f) return 0;
    lock(&g_lock);
    size_t n = g_pcm_n;
    int16_t *s = malloc(n * 2 + 2);
    for (size_t i = 0; s && i < n; i++) {
        float v = g_pcm[i] < -1 ? -1 : g_pcm[i] > 1 ? 1 : g_pcm[i];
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
    static uint8_t b[1 << 22];
    static Thread thread;
    static bool playing;
    char *name = dup_n(path, len);
    FILE *f = name ? OPEN_READ(name) : NULL;
    free(name);
    if (!f) return;
    size_t size = fread(b, 1, sizeof b, f), n = 0;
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
    if (!pcm) { fprintf(stderr, "I can't play that recording\n"); return; }
    lock(&g_lock);
    free(g_file);
    g_file = pcm;
    g_file_n = n;
    unlock(&g_lock);
    if (!playing) playing = THREAD_START(thread, play);
}

// ---- Words ----

// The model answers in JSON of a fixed shape: [{"type":"commit","words":[{"text":"Hi","start":0,"end":1,"join":true}]}].
typedef struct { const char *p; } Json;

static size_t json_string(Json *j, char *out, size_t cap) {
    size_t n = 0;
    if (*j->p != '"') return 0;
    for (j->p++; *j->p && *j->p != '"'; j->p++) {
        char c = *j->p;
        if (c == '\\') {
            c = *++j->p;
            if (c == 'n') c = '\n';
            else if (c == 'u') {
                char hex[5] = { 0 };
                for (int i = 0; i < 4 && j->p[1]; i++) hex[i] = *++j->p;
                c = (char)strtol(hex, NULL, 16); // only control characters are written this way
            }
            if (!c) break;
        }
        if (n + 1 < cap) out[n++] = c;
    }
    if (*j->p == '"') j->p++;
    out[n] = 0;
    return n;
}

static bool json_key(Json *j, char *key, size_t cap) {
    while (*j->p && *j->p != '"' && *j->p != '}') j->p++;
    if (*j->p != '"') return false;
    json_string(j, key, cap);
    if (*j->p == ':') j->p++;
    return true;
}

static void json_words(Json *j, Text *to) {
    char key[16], word[512];
    if (*j->p == '[') j->p++;
    while (*j->p && *j->p != ']') {
        if (*j->p != '{') { j->p++; continue; }
        size_t n = 0;
        bool join = false;
        while (json_key(j, key, sizeof key)) {
            if (!strcmp(key, "text")) n = json_string(j, word, sizeof word);
            else if (!strcmp(key, "join")) join = *j->p == 't';
            while (*j->p && *j->p != ',' && *j->p != '}') j->p++;
        }
        if (*j->p == '}') j->p++;
        if (n) {
            if (to->n && !join && to->p[to->n - 1] != '\n') text_add(to, " ", 1);
            text_add(to, word, n);
        }
    }
    if (*j->p == ']') j->p++;
}

// `ends`: how sure the model is that the sentence is over, from 0 to 1. It says so in a pause.
static void take_events(const char *json, Text *settled, Text *open, float *ends) {
    Json j = { json ? json : "" };
    char key[16], type[16] = "";
    while (*j.p) {
        if (*j.p != '{') { j.p++; continue; }
        while (json_key(&j, key, sizeof key)) {
            if (!strcmp(key, "type")) {
                json_string(&j, type, sizeof type);
                if (!strcmp(type, "replace")) text_clear(settled);
                if (strcmp(type, "eou")) text_clear(open);
            } else if (!strcmp(key, "p")) *ends = strtof(j.p, NULL);
            else if (*j.p == '[') json_words(&j, strcmp(type, "partial") ? settled : open);
            while (*j.p && *j.p != ',' && *j.p != '}') j.p++;
        }
    }
}

static void publish(uint32_t take, Text *settled, Text *open) {
    lock(&g_lock);
    if (take == g_take) {
        text_clear(&g_settled);
        text_clear(&g_open);
        if (settled->n) text_add(&g_settled, settled->p, settled->n);
        if (open->n) text_add(&g_open, open->p, open->n);
    }
    unlock(&g_lock);
}

// Whether a command's words stand still, said once for the same words.
typedef struct { Text words; size_t changed, quiet; float loudest, room, ends; bool told, over; } Steady;

static void steady_clear(Steady *s) { text_clear(&s->words); s->changed = s->quiet = 0; s->loudest = s->room = -90.0f; s->ends = 0; s->told = s->over = false; }

// Without a key to let go, this is how it knows that the person is done: it is quiet, or no more words come where it never is.
static bool stopped(const Steady *s, size_t fed) {
    if (s->words.n < 2) return s->quiet >= NOTHING;
    size_t pause = s->ends > 0.65f ? COMPLETE : s->ends > 0.5f ? OVER : OPEN;
    return s->quiet >= pause || fed - s->changed >= NO_MORE;
}

static bool steady(Steady *s, const float *pcm, size_t n, size_t fed, const Text *settled, const Text *open) {
    float sum = 0;
    for (size_t i = 0; i < n; i++) sum += pcm[i] * pcm[i];
    float db = 10.0f * log10f(sum / (float)n + 1e-9f);
    if (db > s->loudest) s->loudest = db;
    s->quiet = db < s->loudest - 20.0f || db < s->room + 6.0f ? s->quiet + n : 0;
    Text all = { 0 };
    // Moving the same words from partial to final is not new speech. Keep the empty sentinel
    // at the start, or that move loses the end-of-utterance signal and adds another pause.
    text_add(&all, "|", 1);
    if (settled->n) text_add(&all, settled->p, settled->n);
    if (settled->n && open->n && settled->p[settled->n - 1] != ' ' && open->p[0] != ' ') text_add(&all, " ", 1);
    if (open->n) text_add(&all, open->p, open->n);
    if (all.p && (!s->words.p || strcmp(all.p, s->words.p))) {
        Text was = s->words;
        s->words = all;
        all = was;
        s->changed = fed;
        s->told = s->over = false;
        s->ends = 0;
    }
    free(all.p);
    bool looked = s->changed > fed - s->quiet || fed - s->changed >= QUICK_REFRESH;
    if (s->told || s->words.n < 2 || !((s->quiet >= PAUSE && looked) || fed - s->changed >= STOOD)) return false;
    return s->told = true;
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
    tinyasr_session *session = NULL;
    char *lang = NULL;
    uint32_t take = 0;
    size_t fed = 0;
    float *chunk = malloc(STEP * sizeof *chunk);
    Text settled = { 0 }, open = { 0 };
    Steady still = { 0 };
    lock(&g_lock);
    while (!g_stop && chunk) {
        if (g_want_load && g_mode != LISTENING && g_mode != FINISHING) {
            char *model = g_want_model, *folder = g_want_folder;
            free(lang);
            lang = g_want_lang;
            g_want_model = g_want_folder = g_want_lang = NULL;
            g_want_load = false;
            unlock(&g_lock);
            tinyasr_session_free(session);
            session = NULL;
            tinyasr_free(models);
            models = load_models(model, folder);
            free(model);
            free(folder);
            dict_post(models ? DICT_EV_READY : DICT_EV_LOAD_FAILED, 0, 0);
            lock(&g_lock);
            continue;
        }
        bool active = g_mode == LISTENING || g_mode == FINISHING;
        if (session && (!active || take != g_take)) { // cancelled, or a new listen began
            tinyasr_session_free(session);
            session = NULL;
        }
        if (active && take != g_take) {
            take = g_take;
            fed = 0;
            text_clear(&settled);
            text_clear(&open);
            steady_clear(&still);
            bool command = g_commands;
            if (g_ear) still.room = g_room;
            char *names = g_names ? strdup(g_names) : NULL;
            unlock(&g_lock);
            char err[512] = "";
            if (models) {
                session = tinyasr_session_new(models, lang, now, 0, 0, err, sizeof err);
                if (!session) fprintf(stderr, "speech: %s\n", err);
                else if (names && *names) tinyasr_session_set_context(session, names, NULL, NULL, 0);
                memset(chunk, 0, QUICK_STEP * sizeof *chunk);
                for (size_t at = 0; session && command && at < QUIET; at += QUICK_STEP) tinyasr_session_push(session, chunk, QUICK_STEP);
            }
            free(names);
            lock(&g_lock);
            continue;
        }
        size_t ready = active ? g_pcm_n - fed : 0;
        bool finishing = g_mode == FINISHING;
        bool command = g_commands;
        size_t step = command ? QUICK_STEP : STEP;
        if (ready >= step || (finishing && ready)) {
            size_t n = ready < step ? ready : step;
            memcpy(chunk, g_pcm + fed, n * sizeof *chunk);
            fed += n;
            unlock(&g_lock);
            if (session) {
                float ends = -1;
                take_events(tinyasr_session_push(session, chunk, n), &settled, &open, &ends);
                publish(take, &settled, &open);
                if (command && steady(&still, chunk, n, fed, &settled, &open)) dict_post(DICT_EV_STEADY, 0, 0);
                if (ends >= 0) still.ends = ends;
            }
            lock(&g_lock);
            // After a click or a short press nothing is held either. The app knows which of them it was.
            if (!g_ear && command && take == g_take && g_mode == LISTENING && !still.over && still.words.n >= 2 && stopped(&still, fed)) {
                still.over = true;
                unlock(&g_lock);
                dict_post(DICT_EV_VOICE, 0, 0);
                lock(&g_lock);
            }
            if (g_ear && take == g_take && g_mode == LISTENING && (!session || fed > TALK || stopped(&still, fed))) {
                g_mode = FINISHING;
                g_taken_to = g_ear_n;
                g_voice = 0;
                unlock(&g_lock);
                dict_post(DICT_EV_VOICE, 0, 0);
                lock(&g_lock);
            }
            continue;
        }
        if (finishing) {
            unlock(&g_lock);
            if (session) {
                Text last = { 0 };
                float ends;
                take_events(tinyasr_session_finish(session), &settled, &last, &ends);
                if (last.n && !settled.n) text_add(&settled, last.p, last.n);
                free(last.p);
                tinyasr_session_free(session);
                session = NULL;
            }
            while (settled.n && strchr(" \n", settled.p[settled.n - 1])) settled.p[--settled.n] = 0;
            if (g_ear && fed > TALK) text_clear(&settled); // it was for nobody here
            lock(&g_lock);
            bool wanted = take == g_take;
            if (wanted) {
                g_mode = g_ear ? WAITING : IDLE;
                text_clear(&g_final);
                text_clear(&g_open);
                if (settled.n) text_add(&g_final, settled.p, settled.n);
            }
            unlock(&g_lock);
            if (wanted) dict_post(DICT_EV_TEXT, 0, 0);
            lock(&g_lock);
            continue;
        }
        cond_wait(&g_cond, &g_lock);
    }
    unlock(&g_lock);
    tinyasr_session_free(session);
    tinyasr_free(models);
    free(lang);
    free(chunk);
    free(settled.p);
    free(open.p);
    free(still.words.p);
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
