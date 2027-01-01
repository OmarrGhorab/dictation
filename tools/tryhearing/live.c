// Listens while somebody speaks: sound comes in on stdin (16 kHz, one channel, 16 bits) as fast as it is spoken, and what is heard goes
// out line by line, with the time in milliseconds first after the letter:
//   R                 ready
//   V ms              somebody began to speak
//   H ms sure open    the words so far: those that stand, and those that may still change
//   S ms sure open    they stand still
//   P ms sure open    nobody has spoken for a moment, so the last word was said to its end
//   L ms ago words    the sentence is over, and the voice ended `ago` milliseconds before
// usage: live <language pack> <folder with silero_vad.onnx> <language>
#include "ear.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { MOST = DICT_RATE * 600, BIT = DICT_RATE / 100, PAUSE = DICT_RATE * 2 / 25 };

static float g_pcm[MOST];
static uint64_t g_n;
static bool g_over;
static double g_zero = 1e18; // when the first sample was spoken, by the bit that came soonest
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cond = PTHREAD_COND_INITIALIZER;

static double clock_of(clockid_t which) { struct timespec t; clock_gettime(which, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static double steady_clock(void) { return clock_of(CLOCK_MONOTONIC); }
static double ms(void) { return clock_of(CLOCK_REALTIME) * 1000; }

static void *reads(void *none) {
    (void)none;
    int16_t b[BIT];
    for (size_t have = 0;;) {
        ssize_t n = read(0, (char *)b + have, sizeof b - have);
        if (n <= 0) break;
        if ((have += (size_t)n) < sizeof b) continue;
        have = 0;
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < BIT && g_n < MOST; i++) g_pcm[g_n++] = (float)b[i] / 32768.0f;
        double zero = ms() - (double)g_n / DICT_RATE * 1000;
        if (zero < g_zero) g_zero = zero;
        pthread_cond_signal(&g_cond);
        pthread_mutex_unlock(&g_lock);
    }
    pthread_mutex_lock(&g_lock);
    g_over = true;
    pthread_cond_signal(&g_cond);
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

static uint64_t there(uint64_t least) { // how much sound there is, once it is at least this much or no more comes
    pthread_mutex_lock(&g_lock);
    while (g_n < least && !g_over) pthread_cond_wait(&g_cond, &g_lock);
    uint64_t n = g_n;
    pthread_mutex_unlock(&g_lock);
    return n;
}

static void text(uint64_t ear, uint32_t which, char *out, size_t cap) {
    uint64_t n = ear_text(ear, which, (uint8_t *)out, cap - 1);
    out[n < cap ? n : 0] = 0;
    for (char *c = out; *c; c++) if (*c == '\n' || *c == '\t') *c = ' ';
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: live <language pack> <folder with silero_vad.onnx> <language>\n"); return 2; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    char err[512], vad[1024];
    snprintf(vad, sizeof vad, "%s/silero_vad.onnx", argv[2]);
    tinyasr_models *models = tinyasr_load_file(argv[1], vad, err, sizeof err);
    if (!models) { fprintf(stderr, "%s\n", err); return 2; }
    tinyasr_set_threads(models, 1);
    printf("R\t%.0f\n", ms());
    pthread_t thread;
    pthread_create(&thread, NULL, reads, NULL);

    static char sure[4096], open[4096], is[8200], was[8200], rested[8200];
    Room room = room_clear();
    uint64_t ear = ear_new(), at = 0, taken = 0;
    while (there(at + BIT) >= at + BIT) {
        room_hear(&room, g_pcm + at, BIT);
        at += BIT;
        if (!room_voice(&room)) continue;
        uint64_t from = room_from(&room), fed = 0;
        if (from < taken) from = taken;
        ear_begin(ear, models, argv[3], NULL, NULL, true, room.db, (uint64_t)(uintptr_t)steady_clock);
        was[0] = rested[0] = 0;
        printf("V\t%.0f\n", ms());
        for (;;) {
            uint64_t to = from + fed + EAR_QUICK_STEP;
            if (there(to) < to) return 0;
            if (at < to) { room_hear(&room, g_pcm + at, to - at); at = to; }
            bool still = ear_push(ear, g_pcm + from + fed, EAR_QUICK_STEP);
            text(ear, 0, sure, sizeof sure);
            text(ear, 1, open, sizeof open);
            snprintf(is, sizeof is, "%s\t%s", sure, open);
            if (strcmp(is, was)) { strcpy(was, is); printf("H\t%.0f\t%s\n", ms(), is); }
            if (still) printf("S\t%.0f\t%s\n", ms(), is);
            EarState e = ear_state(ear);
            fed = e.fed;
            if (e.words && e.quiet >= PAUSE && strcmp(is, rested)) { strcpy(rested, is); printf("P\t%.0f\t%s\n", ms(), is); }
            uint64_t n = there(0);
            if (!e.over || (n > from + fed && room_goes_on(&room, g_pcm + from + fed, n - from - fed))) continue;
            ear_finish(ear);
            text(ear, 0, sure, sizeof sure);
            printf("L\t%.0f\t%.0f\t%s\n", ms(), ms() - g_zero - (double)(from + fed - e.quiet) / DICT_RATE * 1000, sure);
            taken = from + fed;
            break;
        }
        if (at < taken) at = taken;
        room.voice = 0;
    }
    return 0;
}
