// The ear: takes the microphone's sound while the key is held and turns it into words. hear.c is the same on every
// system; the microphone and the events belong to the system's own file.
#ifndef CONTROL_HEAR_H
#define CONTROL_HEAR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { HEAR_RATE = 16000 };

// Offered by hear.c.
bool hear_start(void);
void hear_quit(void);
void hear_talk(uint32_t on);                  // as ctl_talk; safe to call from a keyboard hook, because it never waits
void hear_sound(const float *pcm, size_t n);  // from the microphone, 16 kHz, one channel
void hear_lost(uint32_t why);                 // the microphone can't be used: a CTL_MIC_... number

// Offered by the system's file. Both return at once.
void mic_open(void);
void mic_close(void);
void tell_plain(uint32_t kind, int32_t a);    // puts an event in the queue
#endif
