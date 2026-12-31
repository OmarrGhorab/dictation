// What windows.c lends to the other Windows files. All of it runs on the thread that does the jobs, unless it says so.
#ifndef CONTROL_DESK_H
#define CONTROL_DESK_H
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>

enum { DESK_OURS = 0x44494354 }; // marks the keys and clicks that this program makes itself, as the app's own

HWND desk_place(void);                // the window a command is for
bool desk_is_place(HWND w);           // whether somebody works in this window
bool desk_front(HWND w);              // brings it to the front
WORD desk_key(const wchar_t *name);   // what Windows calls the key with this name, or 0
bool desk_rest(DWORD ms);             // waits; false when Esc was pressed
bool desk_hands_off(void);            // waits until no Ctrl, Alt, Shift or Windows key is held
bool desk_press(const WORD *keys, UINT n); // together: down in order, up in reverse
bool desk_write(const wchar_t *text); // types it; a new line is Shift and Enter, so that no message is sent
bool desk_protected(HWND w);          // runs as administrator
bool desk_browser(HWND w);            // shows pages, which can be longer than the window
bool desk_known(HWND w);              // nothing has changed in this window since the last look
void desk_looked(void);               // a look begins
void desk_again(void);                // that look made way for a job, so there has to be another one
bool desk_settle(void);               // waits until what was done shows and stands still; false when it was stopped
bool desk_calm(DWORD starts, DWORD still); // the same for a program that shows at once what it does, and with other times
bool desk_changed(void);              // something may have changed in the window in front since the last look
bool desk_reports(void);              // whether Windows reports what changes, so that waiting for it says enough
void desk_seen(bool other);           // ctl_sight has news, and `other`: of another window or tab
bool desk_same(void);                 // the last job only brought a window to the front that was there already, so nothing will come of it
bool desk_waits(void);                // a job waits, so whatever only keeps up with the screen can come later
bool desk_let_go(void);               // something was asked for while a look went on, so nobody waits for that look any more
void desk_spot(int32_t x, int32_t y, int32_t how); // says where something is about to be done, with a CTL_SPOT_... number
void desk_narrow(const wchar_t *s, char *out, int cap);
void desk_program(HWND w, wchar_t out[64]); // the program's file name, without its ending

// see.c: what is on the screen, and working it.
uint32_t see_look(int32_t how, const wchar_t *next, bool had); // takes in the window in front; all as with CTL_LOOK
bool see_again(bool anyway);          // takes it in once more and says so when there is something else to see, or `anyway`; true when there was
void see_step(void);                  // something is about to be done (from any thread), and
void see_stepped(void);               // it has been done
uint32_t see_press(int32_t n, const wchar_t *name);
uint32_t see_fill(int32_t n, const wchar_t *text);
uint32_t see_picture(int32_t how);    // takes a picture of the window in front; `how` as with CTL_PICTURE
uint32_t see_at(int32_t spot, wchar_t *name, int cap); // the name of what is at a spot in the picture
uint32_t see_touch(int32_t spot, const wchar_t *name); // clicks it, and learns that it looks like this
bool see_caret(POINT *at);            // where the keyboard writes now
bool see_writes(void);                // whether that is something that is written in
void see_quit(void);

uint32_t see_numbers(void);
uint32_t see_grip(const wchar_t *name, const wchar_t *what); // `what` as with CTL_GRIP

// hands.c: the mouse. 0 is the left button, 1 the right and 2 the middle one.
bool hands_move(POINT at);
bool hands_glide(POINT at);
bool hands_turn(int dx, int dy);      // moves it on from where it is, for games that turn with it
bool hands_button(int which, bool down);
bool hands_wheel(int notches);        // up is above zero
uint32_t hands_here(int32_t how, int32_t much); // where the mouse is; all as with CTL_HAND, but for the wheel
void hands_let_go(void);              // of a button that CTL_HAND_HOLD holds. From any thread
uint32_t hands_grip(int32_t how, POINT at, POINT to, int32_t much); // a CTL_GRIP_... number

// picture.c: pictures of a window. They stay in this program's memory, and only the model that the person chose gets them.
uint32_t picture_take(HWND w, bool may_keep, bool whole); // `whole`: of the screen it is on. CTL_OK, CTL_FAILED, or CTL_SAME when the last one still shows it
HWND picture_of(bool *whole);         // the window in the last one, and whether that shows the whole screen
typedef struct { uint8_t *pixels; int wide, high; RECT room; void *sheet; } Shot; // four bytes each, from the top left
bool picture_shot(HWND w, Shot *s);   // the whole window as it is now, for this program only
void picture_drop(Shot *s);
void picture_hide_ours(bool hide);    // keeps what this program draws over the screen out of every picture of it, also out of other people's recordings
POINT picture_spot(int32_t spot);     // where a spot in it is on the screen

HWND picture_window(RECT *room);      // the window in the last one, and what that shows of the screen, where it is now

// play.c: plays in the window that was in the last picture.
uint32_t play_go(const wchar_t *what, int32_t ms, wchar_t *report, int cap); // all as with CTL_PLAY
void play_stop(void);                 // lets go of every key. From any thread

// person.c
uint32_t person_ago(void);            // milliseconds since the person moved the mouse, as far as that is followed

// live.c: the screen as it is now.
bool live_copy(RECT r, uint8_t *to, DWORD wait_ms, uint32_t *count); // four bytes for each pixel, from the top left. Waits for something new for at most `wait_ms`; `count` goes up with every new picture. False when Windows has none to give
int live_news(HWND w);                // how many parts of this window, each 32 pixels wide and high, look different than when this was asked last
void live_warm(HWND w);               // gets it ready for the screen that this window is on
void live_quit(void);

// words.c: reads what is written in such a picture.
enum { WORDS_LONG = 100 };
typedef struct { RECT where; wchar_t text[WORDS_LONG]; } Words; // where on the screen
int words_read(const Shot *s, Words *out, int cap);
void words_quit(void);

// icons.c: remembers what has no name of its own, and was found in a picture before.
void icons_file(const wchar_t *path);
bool icons_any(const wchar_t *app);   // whether anything is known about this program
const wchar_t *icons_name(const Shot *s, const wchar_t *app, POINT at); // what is here, or NULL
int icons_there(const Shot *s, const wchar_t *app, Words *out, int cap); // all that is where it was before
void icons_learn(const Shot *s, const wchar_t *app, POINT at, const wchar_t *name);
void icons_used(const wchar_t *app, const wchar_t *name);
void icons_proved(int32_t how);       // a CTL_LEARN_... number
#endif
