// What the program can do to the computer. Every function returns at once: the work happens on a thread of its own, one
// job at a time, and the answer arrives as an event.
#ifndef CONTROL_H
#define CONTROL_H
#include <stddef.h>
#include <stdint.h>

// Jobs. `n` means what stands beside it.
enum {
    CTL_APP = 1,    // a: name in the start menu, b: how to start it when nothing there has that name, or empty
    CTL_PAGE,       // a: address, opened in a new tab
    CTL_REPLACE,    // a: address, opened in the tab in front when its title contains b, otherwise in a new tab
    CTL_SCROLL,     // n: -1 up, 1 down, -2 to the top, 2 to the bottom
    CTL_BACK, CTL_FORWARD, CTL_REFRESH,
    CTL_NEXT_TAB, CTL_PREVIOUS_TAB, CTL_NEW_TAB, CTL_CLOSE_TAB,
    CTL_FULL_SCREEN, // n: 1 on, 0 off
    CTL_MEDIA,       // n: 0 pause, 1 play, 2 next, 3 previous
    CTL_SOUND,       // n: 0 mute, 1 sound on, 2 louder, 3 quieter
    CTL_TYPE,        // a: the text, typed into the window in front without ever pressing Enter
    CTL_LOOK,        // takes in what is on the screen, for ctl_sight. n: 1 once it has stopped changing
    CTL_PRESS,       // n: a number from the last look, a: its name then
    CTL_FILL,        // n: a number from the last look, a: the text that replaces what is there
    CTL_KEYS,        // a: keys pressed together, such as "ctrl+shift+t"
};

// Answers.
enum {
    CTL_OK = 0,
    CTL_STOPPED,     // Esc
    CTL_NOT_FOUND,   // no such program
    CTL_NO_WINDOW,   // nothing is open
    CTL_NOT_THERE,   // the app in front can't do that: it has no tabs or pages
    CTL_NOTHING_ON,  // nothing is playing, or there is nothing to play
    CTL_PROTECTED,   // the window runs as administrator
    CTL_FAILED,
    CTL_UNSUPPORTED, // not on this system yet
    CTL_GONE,        // what had this number isn't there any more
};

// Events.
enum {
    CTL_EV_NONE = 0,
    CTL_EV_DONE,  // a: the job's number, b: the answer, c: milliseconds it took, text: the app it was done to
    CTL_EV_STOP,  // Esc was pressed while something was going on
    CTL_EV_SHOW,  // the program was started again
    CTL_EV_APPS,  // the list of installed programs is ready
    CTL_EV_EAR,   // a: 1 when speech can be understood from now on, 0 when its files are missing or broken
    CTL_EV_TALK,  // a: CTL_TALK, CTL_TALK_OVER or CTL_TALK_DROP
    CTL_EV_WORDS, // something to read in ctl_heard. a: a CTL_WORDS_... number
    CTL_EV_MIND,  // a: a CTL_MIND_... number
    CTL_EV_MIC,   // the microphone can't be used. a: a CTL_MIC_... number
};

// The key to talk with: held, let go, or used for something else, which drops what was said.
enum { CTL_TALK_OVER = 0, CTL_TALK, CTL_TALK_DROP };

// The words of a turn: they changed, they are the last, or they have stood still long enough to act on.
enum { CTL_WORDS_CHANGED = 0, CTL_WORDS_LAST, CTL_WORDS_STEADY };

// The language model: it can be asked, it can't (its files are missing, or it stopped), an answer stands in ctl_thought, or
// there won't be one.
enum { CTL_MIND_MISSING = 0, CTL_MIND_READY, CTL_MIND_THOUGHT, CTL_MIND_FAILED };

// Why there is no sound.
enum { CTL_MIC_NONE = 0, CTL_MIC_BLOCKED, CTL_MIC_UNSUPPORTED };

enum { CTL_LEVELS = 14 };

// What the program does to its own window.
enum {
    CTL_WIN_DRESS = 0, // the program draws its title bar, and the window stays above the others
    CTL_WIN_MINIMIZE, CTL_WIN_MAXIMIZE, CTL_WIN_FRONT, CTL_WIN_DRAG,
};

uint32_t ctl_start(void); // 0 started, 1 already running, 2 failed
void ctl_quit(void);
uint32_t ctl_event(int32_t *a, int32_t *b, int32_t *c, uint8_t *text, size_t cap); // `text` ends with a 0
void ctl_do(uint32_t number, uint32_t job, int32_t n, const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len);
void ctl_halt(void);      // stops the job that runs and forgets the ones that wait
void ctl_busy(uint32_t on); // while on, Esc belongs to this program
uint64_t ctl_apps(uint8_t *out, size_t cap);  // installed programs, one per line; returns the size it needs
uint64_t ctl_front(uint8_t *out, size_t cap); // the window commands go to: its app, a line break, its title
// What the last look saw. First line: the title of the window in front. Second line: the titles of all windows, with tabs
// between them. Then one thing per line: kind, name, what is in it, how it is. All but "text" have a number, from 1.
uint64_t ctl_sight(uint8_t *out, size_t cap);
void ctl_window(uint64_t handle, uint32_t action);
void ctl_screen(int32_t *w, int32_t *h);          // the part of the screen without the taskbar, in points
uint64_t ctl_program(uint8_t *out, size_t cap);   // the folder the program is in

// The language model, in llama.cpp's server. One question at a time: a new one calls off the one before.
void ctl_mind(const uint8_t *server, size_t server_len, const uint8_t *model, size_t model_len); // starts it
void ctl_mind_quit(void);
void ctl_think(const uint8_t *body, size_t len);  // what the server's /completion takes; empty only calls off
uint64_t ctl_thought(uint8_t *out, size_t cap);   // what it gave back

// Speech. Sound is only taken in while the key is held, and none of it is kept.
void ctl_listen(const uint8_t *model, size_t model_len, const uint8_t *vad, size_t vad_len); // loads the speech model
void ctl_talk(uint32_t on);                       // what the key does, for programs without a keyboard
uint64_t ctl_heard(uint8_t *out, size_t cap);     // the words of this turn, so far or all of them
void ctl_levels(float *out, size_t n);            // how loud the last moments were, from 0 to 1
uint32_t ctl_sound(const uint8_t *path, size_t len); // a recording in the microphone's place; its length in ms, or 0
#endif
