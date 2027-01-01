// Plays recordings to the part of the app that listens, as if somebody spoke them in a quiet room, and says how long it took to
// hear them and what was heard. No microphone is needed, and it runs much faster than somebody talks.
// usage: tryhearing <language pack> <folder with silero_vad.onnx> <language> <list> [short words, one per line]
// Each line of the list: a WAV file (16 kHz, one channel, 16 bits), a tab, and what is said in it.
#include "ear.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { BEFORE = DICT_RATE * 2, AFTER = DICT_RATE * 4, MOST = DICT_RATE * 40, BIT = DICT_RATE / 100 };

// Time as it would be: the sound that has come in, and what was thought about it since.
static double g_sound, g_from, g_behind;
static double real(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static double clock_now(void) { return g_sound + g_behind + real() - g_from; }

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static size_t read_wav(const char *path, float *out, size_t most) {
    static uint8_t b[MOST * 2 + 4096];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t size = fread(b, 1, sizeof b, f), n = 0;
    fclose(f);
    for (size_t at = 12; at + 8 <= size;) {
        size_t part = get32(b + at + 4), room = size - at - 8;
        if (part > room) part = room;
        if (!memcmp(b + at, "data", 4)) for (; n < part / 2 && n < most; n++) out[n] = (float)(int16_t)(b[at + 8 + n * 2] | b[at + 9 + n * 2] << 8) / 32768.0f;
        at += 8 + part + (part & 1);
    }
    return n;
}

// Where the voice in a recording ends: the last 20 ms that are less than 30 dB below its loudest.
static size_t voice_end(const float *p, size_t n) {
    enum { W = DICT_RATE / 50 };
    float most = 0;
    for (int turn = 0; turn < 2; turn++) {
        for (size_t at = turn ? n / W : 0; turn ? at-- > 0 : at < n / W; at += turn ? 0 : 1) {
            float sum = 0;
            for (size_t i = 0; i < W; i++) sum += p[at * W + i] * p[at * W + i];
            if (!turn) most = sum > most ? sum : most; else if (sum > most * 0.001f) return (at + 1) * W;
        }
    }
    return n;
}

// One of the ear's texts, or nothing when it is too long.
static void copy_text(uint64_t ear, uint32_t which, char *out, size_t cap) { size_t n = ear_text(ear, which, (uint8_t *)out, cap - 1); out[n < cap ? n : 0] = 0; }

int main(int argc, char **argv) {
    if (argc < 5) return 2;
    char err[512], vad[1024], line[4096];
    snprintf(vad, sizeof vad, "%s/silero_vad.onnx", argv[2]);
    tinyasr_models *m = tinyasr_load_file(argv[1], vad, err, sizeof err);
    FILE *list = fopen(argv[4], "r");
    if (!m || !list) { fprintf(stderr, "%s\n", m ? "no list" : err); return 2; }
    const char *noise = getenv("NOISE"), *threads = getenv("THREADS"), *whole = getenv("WHOLE");
    float hiss = powf(10.0f, (noise ? strtof(noise, NULL) : -62.0f) / 20.0f) * 1.732f; // even noise, so loud in dB
    tinyasr_set_threads(m, threads ? (uint32_t)atoi(threads) : 1);
    static float pcm[BEFORE + MOST + AFTER];
    while (fgets(line, sizeof line, list)) {
        line[strcspn(line, "\r\n")] = 0;
        char *said = strchr(line, '\t');
        if (!said) continue;
        *said++ = 0;
        size_t n = read_wav(line, pcm + BEFORE, MOST), end = BEFORE + voice_end(pcm + BEFORE, n), all = BEFORE + n + AFTER;
        if (!n) { fprintf(stderr, "can't read %s\n", line); continue; }
        memset(pcm, 0, BEFORE * sizeof *pcm);
        memset(pcm + BEFORE + n, 0, AFTER * sizeof *pcm);
        uint32_t seed = 1;
        for (size_t i = 0; i < all; i++) { seed = seed * 1664525u + 1013904223u; pcm[i] += hiss * ((float)(seed >> 8) / 8388608.0f - 1.0f); }
        // one line for each sentence it took it for: file, what was said, what was heard, and when, in ms after the voice ended:
        // the voice was noticed, the words stood still the first time and the last time, the person was done, the text was there
        Room room = room_clear();
        uint64_t ear = ear_new(), fed = 0;
        uint64_t taken = 0;
        bool found = false;
        for (size_t at = 0; at + BIT <= all; at += BIT) {
            room_hear(&room, pcm + at, BIT);
            if (!room_voice(&room)) continue;
            uint64_t from = room_from(&room);
            if (from < taken) from = taken;
            size_t have = at + BIT, noticed = have;
            double steady = -1, first = -1;
            char early[2048] = "";
            g_sound = (double)have / DICT_RATE;
            g_behind = 0;
            g_from = real();
            ear_begin(ear, m, argv[3], NULL, argc > 5 ? argv[5] : NULL, true, room.db, (uint64_t)(uintptr_t)clock_now);
            fed = 0;
            g_behind = real() - g_from;
            bool over = false;
            while (!over && from + fed + EAR_QUICK_STEP <= all) {
                size_t to = from + fed + EAR_QUICK_STEP;
                if (have < to) { room_hear(&room, pcm + have, to - have); have = to; }
                double came = (double)(to > noticed ? to : noticed) / DICT_RATE, free_at = g_sound + g_behind;
                g_sound = came;
                g_behind = free_at > came ? free_at - came : 0;
                g_from = real();
                if (ear_push(ear, pcm + from + fed, EAR_QUICK_STEP)) {
                    if (whole) ear_whole(ear, DICT_ENOUGH);
                    steady = clock_now();
                    if (first < 0) { first = steady; copy_text(ear, 0, early, sizeof early); strcat(early, " "); copy_text(ear, 1, early + strlen(early), sizeof early - strlen(early)); }
                }
                EarState e = ear_state(ear);
                over = e.over;
                fed = e.fed;
                g_behind = clock_now() - g_sound;
            }
            double done = g_sound + g_behind;
            g_from = real();
            ear_finish(ear);
            double text = done + real() - g_from, zero = (double)end / DICT_RATE;
            char heard[4096];
            copy_text(ear, 0, heard, sizeof heard);
            for (char *c = heard; *c; c++) if (*c == '\n' || *c == '\t') *c = ' ';
            printf("%s\t%s\t%s\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%s\n", line, said, heard, ((double)noticed / DICT_RATE - zero) * 1000, first < 0 ? 99999 : (first - zero) * 1000,
                   steady < 0 ? 99999 : (steady - zero) * 1000, (done - zero) * 1000, (text - zero) * 1000, early);
            found = true;
            // Real time goes on while it thinks.
            taken = (uint64_t)(g_sound * DICT_RATE);
            at = have > BIT ? have - BIT : 0;
            room.voice = 0;
        }
        if (!found) printf("%s\t%s\t\t99999\t99999\t99999\t99999\t99999\t\n", line, said);
        fflush(stdout);
        ear_free(ear);
    }
    return 0;
}
