// Recordings: reading and writing them, and finding where the speech starts and ends.
#include "race.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

// 16 kHz, one channel, 16 bits: what wav_write makes.
bool wav_read(const char *path, Clip *c) {
    memset(c, 0, sizeof *c);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t h[12], k[8], fmt[16] = { 0 };
    bool ok = fread(h, 1, 12, f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4);
    while (ok && fread(k, 1, 8, f) == 8) {
        uint32_t size = get32(k + 4);
        if (!memcmp(k, "fmt ", 4) && size >= 16) {
            ok = fread(fmt, 1, 16, f) == 16 && !fseek(f, (long)(size - 16 + (size & 1)), SEEK_CUR);
        } else if (!memcmp(k, "data", 4)) {
            ok = fmt[0] == 1 && fmt[2] == 1 && get32(fmt + 4) == RATE && fmt[14] == 16;
            size_t n = size / 2 > CLIP_MAX ? CLIP_MAX : size / 2;
            int16_t *s = ok ? malloc(n * 2 + 2) : NULL;
            c->pcm = s ? malloc(n * sizeof *c->pcm + 4) : NULL;
            if (c->pcm) c->n = fread(s, 2, n, f);
            for (size_t i = 0; i < c->n; i++) c->pcm[i] = (float)s[i] / 32768.0f;
            free(s);
            break;
        } else ok = !fseek(f, (long)(size + (size & 1)), SEEK_CUR);
    }
    fclose(f);
    return c->n > 0;
}

bool wav_write(const char *path, const float *pcm, size_t n) {
    FILE *f = fopen(path, "wb");
    int16_t *s = malloc(n * 2 + 2);
    if (!f || !s) { if (f) fclose(f); free(s); return false; }
    for (size_t i = 0; i < n; i++) s[i] = (int16_t)lrintf((pcm[i] < -1 ? -1 : pcm[i] > 1 ? 1 : pcm[i]) * 32767.0f);
    uint8_t h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\0\0\0\0\0\0\0\0\x02\0\x10\0data";
    put32(h + 4, (uint32_t)(36 + n * 2));
    put32(h + 24, RATE);
    put32(h + 28, RATE * 2);
    put32(h + 40, (uint32_t)(n * 2));
    bool ok = fwrite(h, 1, 44, f) == 44 && fwrite(s, 2, n, f) == n;
    ok = fclose(f) == 0 && ok;
    free(s);
    return ok;
}

static int up(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }

enum { HOP = RATE / 100, HOPS = CLIP_MAX / HOP };

const char *find_speech(Clip *c) {
    static float db[HOPS], sorted[HOPS];
    size_t n = c->n / HOP;
    float peak = 0;
    if (n > HOPS) n = HOPS;
    if (n < 30) return "it is too short";
    for (size_t i = 0; i < n; i++) {
        float sum = 0, mean = 0;
        for (size_t k = 0; k < HOP; k++) mean += c->pcm[i * HOP + k] / HOP;
        for (size_t k = 0; k < HOP; k++) { float v = c->pcm[i * HOP + k] - mean; sum += v * v; if (fabsf(v) > peak) peak = fabsf(v); }
        db[i] = sorted[i] = 10.0f * log10f(sum / HOP + 1e-9f);
    }
    qsort(sorted, n, sizeof *sorted, up);
    float noise = sorted[n / 10], loud = sorted[n - 1 - n / 50];
    if (loud < -50) return "it is too quiet";
    if (loud - noise < 15) return "the room is too loud, or nothing was said";
    if (peak > 0.995f) return "it is too loud and crackles";
    // The end of a word fades, so stay close to the noise without reaching it.
    float line = noise + 7 > loud - 40 ? noise + 7 : loud - 40;
    size_t begin = 0, end = 0, run = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && db[i] > line) { run++; continue; }
        // A click is short and stands alone; the last sound of a word is short but follows closely.
        if (run >= 6 || (run && end && i - run - end <= 15)) {
            if (!end) begin = i - run;
            end = i;
        }
        run = 0;
    }
    if (!end) return "nothing was said";
    if (end - begin < 12) return "it is too short";
    c->begin = begin * HOP;
    c->end = end * HOP;
    if (c->n - c->end < RATE / 5) return "it stopped before you finished";
    return NULL;
}
