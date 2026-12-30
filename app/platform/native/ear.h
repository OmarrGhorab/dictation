// Listens to one sentence: sound goes in, and out come its words, whether they stand still, and whether the person is done.
// It knows nothing of threads or microphones, so tools/tryhearing can try it with recordings, much faster than somebody talks.
#ifndef EAR_H
#define EAR_H
#include "dict.h"
#include "tinyasr.h"

typedef struct { char *p; size_t n, cap; } Text;
void text_clear(Text *t);
void text_add(Text *t, const char *s, size_t n);

// The room when nobody speaks in it, and whether somebody does.
typedef struct { uint64_t n, voice_at; float sum, db; uint32_t sum_n, voice; } Room;
void room_clear(Room *r);
void room_hear(Room *r, float sample);
bool room_voice(const Room *r);
uint64_t room_from(const Room *r); // where what they say begins

typedef struct {
    tinyasr_session *session;
    Text settled, open;       // what the model wrote, and what of it may still change
    bool command;             // it is for voice control, so it is quick and says when words stand still
    size_t fed;
    Text words;
    size_t changed, quiet;
    float loudest, room, ends;
    bool told;
} Ear;
void ear_begin(Ear *e, const tinyasr_models *m, const char *lang, const char *names, bool command, float room, double (*clock)(void));
bool ear_push(Ear *e, const float *pcm, size_t n); // true once when a command's words stand still
bool ear_over(const Ear *e);                       // the person is done, as far as one can hear
void ear_finish(Ear *e);                           // `settled` is then all of it
void ear_drop(Ear *e);
void tinyasr_set_refresh(int64_t samples); // scripts/tinyasr-refresh.patch adds it
void ear_free(Ear *e);

enum {
    EAR_STEP = DICT_RATE / 10,        // how much sound it gets at a time when it is written down
    EAR_QUICK_STEP = DICT_RATE / 25,  // and for a command, which is over in a second or two
    EAR_REFRESH = DICT_RATE * 8 / 25, // 320 ms: how often the model looks at everything again
    EAR_QUICK_REFRESH = DICT_RATE * 4 / 25,
};
#endif
