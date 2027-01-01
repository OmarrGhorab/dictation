// Listens to one sentence: sound goes in, and out come its words, whether they stand still, and whether the person is done.
// Written in Blood, in app/platform/ear, with @export and the same names, so a change here needs the same change there.
// scripts/check-native.py compares the two. Blood stops the program when a struct it gets has a bool that is neither 0 nor 1.
#ifndef EAR_H
#define EAR_H
#include "dict.h"
#include "tinyasr.h"

// The room when nobody speaks in it, and whether somebody does. `n`: how much sound there was so far. `db`: how loud the room is.
typedef struct { uint64_t n, voice_at; float sum, db; uint32_t sum_n, voice; } Room;
Room room_clear(void);
void room_hear(Room *r, const float *pcm, size_t n);
bool room_voice(const Room *r);
uint64_t room_from(const Room *r); // where what they say begins
bool room_goes_on(const Room *r, const float *pcm, size_t n); // whether somebody speaks in this sound

uint64_t ear_new(void);
// `names`: words that are likely, such as people's names, or NULL. `few`: short words that are commands, one per line, or NULL. The model
// writes nothing for some of them, and is then asked which of these it was. `command`: it is for voice control, so it is quick and says
// when words stand still. `room`: how loud it is, or -90 when nobody measured it. `clock`: double clock(void), in seconds, as a number.
// False when nothing will be heard.
bool ear_begin(uint64_t ear, const tinyasr_models *m, const char *lang, const char *names, const char *few, bool command, float room, uint64_t clock);
void ear_quick(uint64_t ear, bool command); // the person switched between writing and commands while they talk
bool ear_push(uint64_t ear, const float *pcm, size_t n); // true once when a command's words stand still
void ear_whole(uint64_t ear, uint32_t whole); // DICT_ENOUGH, DICT_MORE or 0: whether the words that stand still are all there is to say
void ear_finish(uint64_t ear);                // text 0 is then all of it
void ear_drop(uint64_t ear);
void ear_free(uint64_t ear);

// `fed`: how much sound it got. `quiet`: how long nobody has spoken. `open`: it listens. `words`: something was said.
// `rests`: they said something and paused, though they may go on. `over`: the person is done, as far as one can hear.
typedef struct { uint64_t fed, quiet; bool open, command, words, rests, over; } EarState;
EarState ear_state(uint64_t ear);
// How long a text is: 0 what was said, 1 what of it may still change, 2 why nothing will be heard. Written when there is room for all of it.
uint64_t ear_text(uint64_t ear, uint32_t which, uint8_t *out, size_t cap);

enum {
    EAR_STEP = DICT_RATE / 10,        // how much sound it gets at a time when it is written down
    EAR_QUICK_STEP = DICT_RATE / 25,  // and for a command, which is over in a second or two
};
#endif
