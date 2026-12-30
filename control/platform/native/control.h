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
};

// Events.
enum {
    CTL_EV_NONE = 0,
    CTL_EV_DONE,  // a: the job's number, b: the answer, c: milliseconds it took, text: the app it was done to
    CTL_EV_STOP,  // Esc was pressed while something was going on
    CTL_EV_SHOW,  // the program was started again
    CTL_EV_APPS,  // the list of installed programs is ready
};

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
void ctl_window(uint64_t handle, uint32_t action);
void ctl_screen(int32_t *w, int32_t *h);          // the part of the screen without the taskbar, in points
uint64_t ctl_program(uint8_t *out, size_t cap);   // the folder the program is in
#endif
