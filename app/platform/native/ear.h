// Listens to one sentence: sound goes in, and out come its words, whether they stand still, and whether the person is done.
// It knows nothing of threads or microphones, so tools/tryhearing can try it with recordings, much faster than somebody talks.
#ifndef EAR_H
#define EAR_H
#include "dict.h"
#include "tinyasr.h"

enum { EAR_FEW = 64 };        // so many short words at most

typedef struct { char *p; size_t n, cap; } Text;
void text_clear(Text *t);
void text_add(Text *t, const char *s, size_t n);

// The room when nobody speaks in it, and whether somebody does.
typedef struct { uint64_t n, voice_at; float sum, db; uint32_t sum_n, voice; } Room;
void room_clear(Room *r);
void room_hear(Room *r, float sample);
bool room_voice(const Room *r);
uint64_t room_from(const Room *r); // where what they say begins
bool room_goes_on(const Room *r, const float *pcm, size_t n); // whether somebody speaks in this sound

typedef struct {
    tinyasr_session *session;
    Text settled, open;       // what the model wrote, and what of it may still change
    bool command;             // it is for voice control, so it is quick and says when words stand still
    size_t fed;
    Text words;
    size_t changed, voiced, silent, quiet, asked; // when the words changed last, how much of it was voice, how long it is as good as silent, how long nobody speaks, and how long it was when the model was asked last
    float loudest, room, ends; // ends: how sure the model is that the sentence is over, or less than 0 where it can't say
    bool told, picked;
    uint32_t whole;           // what the app says about the words: DICT_ENOUGH, DICT_MORE or 0
    char *few;                // short words that count as commands, one per line
} Ear;
// `names`: words that are likely, such as people's names. `few`: short words that are commands, one per line. The model writes
// nothing for some of them, and is then asked which of these it was.
void ear_begin(Ear *e, const tinyasr_models *m, const char *lang, const char *names, const char *few, bool command, float room, double (*clock)(void));
void ear_quick(Ear *e, bool command); // the person switched between writing and commands while they talk
bool ear_push(Ear *e, const float *pcm, size_t n); // true once when a command's words stand still
void ear_whole(Ear *e, uint32_t whole);             // whether the words that stand still are all there is to say
bool ear_rests(const Ear *e);                      // they said something and paused, though they may go on
bool ear_over(const Ear *e);                       // the person is done, as far as one can hear
void ear_finish(Ear *e);                           // `settled` is then all of it
void ear_drop(Ear *e);

// scripts/tinyasr-commands.patch adds these.
void tinyasr_session_quick(tinyasr_session *s, int on);
const char *tinyasr_session_ended(tinyasr_session *s, float *p);
size_t tinyasr_session_likely(tinyasr_session *s, const char *phrases, float *out, size_t most);
size_t tinyasr_session_silent(const tinyasr_session *s);
void tinyasr_session_phrases(tinyasr_session *s, const char *phrases, float score);

void ear_free(Ear *e);

enum {
    EAR_STEP = DICT_RATE / 10,        // how much sound it gets at a time when it is written down
    EAR_QUICK_STEP = DICT_RATE / 25,  // and for a command, which is over in a second or two
};
#endif
