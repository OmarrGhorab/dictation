// What voice control can do to the computer. Every function returns at once: the work happens on a thread of its own, one
// job at a time, and the answer arrives as an event.
#ifndef CONTROL_H
#define CONTROL_H
#include <stddef.h>
#include <stdint.h>

// Jobs. `n` means what stands beside it.
enum {
    CTL_APP = 1,    // a: name in the start menu, b: how to start it when nothing there has that name. Without b also a file or folder of theirs
    CTL_PAGE,       // a: address, opened in a new tab
    CTL_REPLACE,    // a: address, opened in the tab in front when its title contains b, otherwise in a new tab
    CTL_SCROLL,     // a: how far in percent, 100 without it. n: -1 up, 1 down, -2 to the top, 2 to the bottom, -3 and 3 a little and a pause, -4 and 4 with a longer pause
    CTL_BACK, CTL_FORWARD, CTL_REFRESH,
    CTL_NEXT_TAB, CTL_PREVIOUS_TAB, CTL_NEW_TAB, CTL_CLOSE_TAB,
    CTL_FULL_SCREEN, // n: 1 on, 0 off, 2 the window goes down to the taskbar
    CTL_MEDIA,       // n: 0 pause, 1 play, 2 next, 3 previous
    CTL_SOUND,       // n: 0 mute, 1 sound on, 2 louder, 3 quieter
    CTL_TYPE,        // a: the text, typed into the window in front without ever pressing Enter
    CTL_LOOK,        // takes in what is on the screen, for ctl_sight. n: 1 after a step that may bring another page, once that is there,
                     // 2 only when it isn't known yet, 3 after any other step, once nothing changes, 4 after Enter: a page has a new title.
                     // a: the name of what is needed next, and the look is over as soon as that is there. b: anything when it was there before
    CTL_PRESS,       // n: a number from the last look, a: its name then
    CTL_FILL,        // n: a number from the last look, a: the text that replaces what is there
    CTL_KEYS,        // a: keys pressed together, such as "ctrl+shift+t". "w 500" holds one for so many milliseconds. n: how often, once without it
    CTL_PICTURE,     // takes a picture of the window in front, for ctl_point. n: 1 when it may answer CTL_SAME and keep the last one,
                     // 2 of the whole screen
    CTL_AT,          // n: a spot in that picture, x * 1024 + y in thousandths, or below zero one of ctl_numbers. The answer's text is the name of what is there
    CTL_TOUCH,       // n: a spot like that, to click
    CTL_LEARN,       // remembers what was found in pictures, or forgets it. n: a CTL_LEARN_... number, a: the file
    CTL_GRIP,        // anything a hand does with the mouse beside a click. a: the name of what it is done to, b: five numbers: a CTL_GRIP_... number, where
                     // as a number from the last look below zero as a spot in the last picture (-1 - spot), or from 1000 on as one of ctl_numbers, where to in the same way, and how much
    CTL_NUMBERS,     // finds everything in the window in front that could be pressed, with a name or without, for ctl_numbers
    CTL_PLAY,        // plays in the window that was in the last picture. a: what to do, as control/mind/play.blood writes it, n: for how many milliseconds after the moves
                     // before the next look, or 0 until it stands still. What answers to the screen goes on after the job is over, until the next one
                     // or ctl_halt. The answer's text says what it did; CTL_GONE when another window came to the front
    CTL_HAND,        // the mouse where it is now, whatever lies under it and without looking. n: a CTL_HAND_... number, a: how often, or how far: in
                     // pixels for the mouse, in percent of a notch for the wheel
    CTL_RAISE,       // a: the number of a window from ctl_windows or ctl_front, which comes to the front
    CTL_COME_BACK = 256, // added to any of them: afterwards this program's own window is in front again, when it was before
};

// Answers.
enum {
    CTL_OK = 0,
    CTL_STOPPED,     // ctl_halt
    CTL_NOT_FOUND,   // no such program
    CTL_NO_WINDOW,   // nothing is open
    CTL_NOT_THERE,   // the app in front can't do that: it has no tabs or pages
    CTL_NOTHING_ON,  // nothing is playing, or there is nothing to play
    CTL_PROTECTED,   // the window runs as administrator
    CTL_FAILED,
    CTL_UNSUPPORTED, // not on this system yet
    CTL_GONE,        // what had this number isn't there any more
    CTL_SAME,        // the window looks as it did in the last picture
};

enum { CTL_HAND_CLICK = 0, CTL_HAND_DOUBLE, CTL_HAND_RIGHT, CTL_HAND_MIDDLE, CTL_HAND_HOLD, CTL_HAND_LET, CTL_HAND_UP, CTL_HAND_DOWN, CTL_HAND_LEFT, CTL_HAND_RIGHTWARD,
    CTL_HAND_CENTER, CTL_HAND_TURN_LEFT, CTL_HAND_TURN_RIGHT };

// What a hand does. `how much` is how long to hold in milliseconds, or how far to turn the wheel.
enum { CTL_GRIP_RIGHT = 0, CTL_GRIP_DOUBLE, CTL_GRIP_MIDDLE, CTL_GRIP_HOVER, CTL_GRIP_HOLD, CTL_GRIP_DRAG, CTL_GRIP_WHEEL, CTL_GRIP_PRESS };

// Events.
// For CTL_LEARN: a new request begins, what was found for the last one was right, it was wrong, or here is the file to keep it in.
enum { CTL_LEARN_BEGIN = 0, CTL_LEARN_RIGHT, CTL_LEARN_WRONG, CTL_LEARN_FILE };

enum {
    CTL_EV_NONE = 0,
    CTL_EV_DONE, // a: the job's number, b: the answer, c: milliseconds it took, text: the app it was done to
    CTL_EV_APPS, // the list of installed programs is ready
    CTL_EV_MIND, // a: a CTL_MIND_... number
    CTL_EV_GOT,  // a: a CTL_GOT_... number
    CTL_EV_SPOT = 5, // a, b: the place on the screen, in pixels, where a job is about to do something, c: a CTL_SPOT_... number
    CTL_EV_SEEN, // while ctl_watch is on: something else is on the screen now, and ctl_sight has it. a: 1 when another window or tab is in front.
                 // There may be several in a row: the list from the last time it was in front, the first one, and the whole one
};

// The language model: it can be asked, it can't (its files are missing, or it stopped), an answer stands in ctl_thought, or
// there won't be one, or more of it stands in ctl_thinks while it is still being written. The same for questions about a picture, which it can only take when it came with its eyes, and for the
// short question whom some words were meant for.
enum { CTL_MIND_MISSING = 0, CTL_MIND_READY, CTL_MIND_THOUGHT, CTL_MIND_FAILED, CTL_MIND_READY_TO_SEE, CTL_MIND_POINTED, CTL_MIND_BLIND, CTL_MIND_JUDGED, CTL_MIND_UNSURE, CTL_MIND_WRITES };

// What is about to be done at a spot: a press, writing, or something for the whole window.
enum { CTL_SPOT_PRESS = 0, CTL_SPOT_WRITE, CTL_SPOT_WINDOW };

// Fetching the language model: it didn't work and can be tried again, everything is there, a piece is here and being checked, or the
// next piece is on its way.
enum { CTL_GOT_FAILED = 0, CTL_GOT_ALL, CTL_GOT_CHECKING, CTL_GOT_FETCHING };

uint32_t ctl_works(void); // 1 where jobs can be done, 0 on systems that have no code for them yet
uint32_t ctl_start(void); // 0: started, or already running. 2: failed
void ctl_quit(void);
uint32_t ctl_event(int32_t *a, int32_t *b, int32_t *c, uint8_t *text, size_t cap); // `text` ends with a 0
void ctl_do(uint32_t number, uint32_t job, int32_t n, const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len);
void ctl_halt(void);      // stops the job that runs and forgets the ones that wait
uint64_t ctl_apps(uint8_t *out, size_t cap);  // installed programs, one per line; returns the size it needs
void ctl_back(void);      // gives the keyboard from a window of this program to the one that commands go to
uint64_t ctl_front(uint8_t *out, size_t cap); // the window commands go to: its app, its title and a number of its own, with line breaks between them
uint64_t ctl_windows(uint8_t *out, size_t cap); // every window somebody works in, from front to back, one per line: its number, its app and its title, with tabs between them
// What the last look saw. First line, with tabs: the title of the window in front, how many things in it have no name, and 1 when a picture says more than the list. Second line: the titles of all windows, with tabs
// between them. Then one thing per line: kind, name, what is in it, how it is. All but "text" have a number, from 1. Then
// "selected" and the text that is selected, when there is some, with 0x0b for its line breaks. The last line
// is "places", and then for each number where that is on the screen: left, top, width and height in pixels.
uint64_t ctl_sight(uint8_t *out, size_t cap);
void ctl_arrival(int32_t x, int32_t y, uint32_t ms);
uint32_t ctl_person(uint32_t follow); // milliseconds since the person moved the mouse or pressed a button on it. It is only followed while this is asked with 1; 0 ends that
uint64_t ctl_numbers(uint8_t *out, size_t cap); // what CTL_NUMBERS found, one per line in the order it's read: left, top, width, height, the name and the colour as a number (red * 65536 + green * 256 + blue, or -1), with tabs between them
void ctl_watch(uint32_t how); // 0: leaves the screen alone, 1: notes when Windows says that the window in front has changed, and reads another window or tab at once, 2: reads every change

// The language model, in llama.cpp's server. One question at a time: a new one calls off the one before. Questions about a
// picture and short ones about words have lines of their own, and all three can be busy together.
void ctl_mind(const uint8_t *server, size_t server_len, const uint8_t *model, size_t model_len); // starts it, with eyes.gguf when that lies beside the model
void ctl_mind_quit(void);
void ctl_think(const uint8_t *body, size_t len);  // what the server's /completion takes; empty only calls off
uint64_t ctl_thought(uint8_t *out, size_t cap);   // what it gave back
uint64_t ctl_thinks(uint8_t *out, size_t cap);    // the same, as far as it is written, when the question had "stream": true. With "n_probs"
                                                  // both say in "first" and "least" how likely the first piece and the least likely one were
void ctl_judge(const uint8_t *body, size_t len);  // the same, for a short question that mustn't disturb the others
uint64_t ctl_judged(uint8_t *out, size_t cap);
void ctl_point(const uint8_t *body, size_t len);  // the same, about the last picture: that takes the place of CTL_PICTURE_HERE
uint64_t ctl_pointed(uint8_t *out, size_t cap);

// The makers' own programs, for people who would rather ask a model in their own account: OpenAI's Codex, and Anthropic's Claude
// Code. Each runs in one of these ways, 0 for Codex and the others for talks with Claude. It isn't there, it has been started and
// takes lines, a line from it waits for ctl_cloud_said, or it ended.
enum { CTL_WAYS = 13, CTL_CODEX = 0, CTL_CLAUDE = 1, CTL_CLAUDE_PLAN = 2, CTL_CODEX_APP = 3 }; // the last two: Claude Code with its own sign-in instead of a key, and the Codex inside the ChatGPT app, which updates itself
enum { CTL_CLOUD_OFF = 0, CTL_CLOUD_STARTING, CTL_CLOUD_MISSING, CTL_CLOUD_UP, CTL_CLOUD_SAID, CTL_CLOUD_ENDED };
void ctl_cloud(uint32_t way, uint32_t who, const uint8_t *folder, size_t len, const uint8_t *model, size_t model_len); // looks for it and starts it in this folder. Codex is told its model later
void ctl_cloud_quit(uint32_t way);                    // doesn't wait until it is gone
void ctl_cloud_over(void);                            // ends all of them, and waits
uint32_t ctl_cloud_state(uint32_t way);
void ctl_cloud_say(uint32_t way, const uint8_t *line, size_t len); // one message, without a line break. The last picture takes the place of "(the picture)"
uint64_t ctl_cloud_said(uint32_t way, uint8_t *out, size_t cap);   // the next message from it, which is gone from here once it fits

// Keeps Codex and Claude Code on their newest version. Nothing waits for it: first it looks whether there is a newer one, and then it
// puts that in, for which Codex mustn't run.
enum { CTL_UPDATE_NOTHING = 0, CTL_UPDATE_WORKS, CTL_UPDATE_CURRENT, CTL_UPDATE_NEWER, CTL_UPDATE_NO, CTL_UPDATE_IN_USE };
void ctl_update(uint32_t who, uint32_t install);      // CTL_CODEX or CTL_CLAUDE. 0 only looks
uint32_t ctl_update_state(uint32_t who);              // what came of it: up to date, there is a newer one, it isn't here or didn't work, or it runs elsewhere

// The person's Claude API key. The app never gets to see it: it goes from the clipboard to where Windows keeps passwords, and from
// there to Claude Code. A key in ANTHROPIC_API_KEY counts when none was given here.
enum { CTL_KEY_NONE = 0, CTL_KEY_KEPT, CTL_KEY_SET };
uint32_t ctl_key_there(void);
enum { CTL_KEY_TAKEN = 0, CTL_KEY_NOT_ONE, CTL_KEY_OF_A_PLAN, CTL_KEY_NOT_KEPT };
uint32_t ctl_key_take(void);                          // takes what is on the clipboard, when it is a key
void ctl_key_forget(void);
void ctl_wake(void);                                  // the interface may be asleep, and there is news for it
uint64_t ctl_picture_copy(uint8_t *out, size_t cap);  // the last picture as a JPEG file. Returns the size it needs, 0 when there is none
uint32_t ctl_picture_size(void);                      // of the last picture: its width * 65536 + its height. 0 when there is none

// The part of the screen that the last picture shows, when it shows a whole one: left, top, width and height. 0 when it doesn't.
uint32_t ctl_picture_place(int32_t place[4]);
uint32_t ctl_picture_room(int32_t place[4]); // the same for a picture of a window too: where that was when it was taken

// Where on a screen there is room for a few words. ctl_room_ask takes a picture of the screen that has this place, or with `at` 0 of
// the one with the person's pointer. ctl_room gives which part of the desktop that was, in pixels, and how much is drawn in each of
// CTL_ROOM_COLS times CTL_ROOM_ROWS parts of it, from 0 to 255: 0 while it isn't known yet, 1 once, 2 when there won't be any.
enum { CTL_ROOM_COLS = 96, CTL_ROOM_ROWS = 54 };
void ctl_room_ask(uint32_t at, int32_t x, int32_t y);
uint32_t ctl_room(int32_t place[4], uint8_t *cells, size_t cap);
// Words of ours lie over the screen. They are left out of the pictures that a model gets while this is 1.
void ctl_words_over(uint32_t some);

// Fetches the language model and its server into a folder, or goes on with what is there of them.
void ctl_get(const uint8_t *folder, size_t len);
void ctl_get_stop(void);
uint64_t ctl_got(const uint8_t *folder, size_t len); // how many bytes of the model are there

// Between this folder's own files.
enum { CTL_KEY = 512 };
void ctl_key(char out[CTL_KEY]);                      // empty when there is none
#define CTL_PICTURE_HERE "(the picture)"      // in a question's data
#define CTL_PICTURE_MARK "<__the_picture__>"  // in its text, where the picture belongs
uint8_t *ctl_picture(size_t *size); // the last picture, as a BMP file for the caller to free. NULL when there is none
uint8_t *ctl_picture_small(size_t *size); // the same as a JPEG file
void ctl_tell(uint32_t kind, int32_t a); // puts an event in the queue
#endif
