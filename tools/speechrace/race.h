// The speech race: replays short spoken commands through several speech models and times them.
// A test tool, not part of the app.
#ifndef RACE_H
#define RACE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RATE = 16000, COMMANDS = 40, TEXT = 512, CLIP_MAX = RATE * 8 };

typedef struct { const char *say, *goal; } Command;
extern const Command g_commands[COMMANDS];

// What a transcript asks for, such as "open youtube" or "search: redstone tutorial". Empty: nothing yet.
void goal_of(const char *heard, char goal[TEXT]);
// Goals that would run at once. The others, such as a search, wait until the words settle.
bool goal_runs_at_once(const char *goal);

typedef struct { float *pcm; size_t n, begin, end; } Clip; // begin, end: where the speech is, in samples

bool wav_read(const char *path, Clip *c);
bool wav_write(const char *path, const float *pcm, size_t n);
// Finds the speech in a clip. Returns why it can't be used, or NULL.
const char *find_speech(Clip *c);

typedef struct Engine Engine;
struct Engine {
    const char *name, *folder;
    bool optional;        // left out when its folder is missing
    size_t step;          // samples handed over at a time
    float flush;          // seconds of silence that make the last word come out when the key is released
    int64_t refresh;      // TinyASR: samples between its second looks
    bool (*open)(Engine *, int threads);
    void (*close)(Engine *);
    void (*begin)(Engine *);
    void (*feed)(Engine *, const float *pcm, size_t n);
    void (*finish)(Engine *);
    const char *(*text)(Engine *); // everything heard since begin
};
extern Engine g_engines[];
extern const size_t g_engine_count;

// system.c: one part per system.
double now(void);                 // seconds
void sleep_until(double t);
double cpu_seconds(void);         // used by this program, over all cores
double memory_mb(void);           // the most this program has used
int core_count(void);
void go_home(void);               // the folder this program is in
bool have_file(const char *path);
void make_folder(const char *path);
void cpu_name(char *out, size_t cap);
int mic_list(char names[][256], int cap); // the first is the system's choice; 0: no microphone
const char *mic_open(int which);          // why it failed, or NULL
size_t mic_read(float *out, size_t cap);  // takes what has arrived, waiting at most 50 ms
void mic_close(void);
#endif
