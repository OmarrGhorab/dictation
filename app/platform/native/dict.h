// The app's own small layer over the system: microphone, speech, global keys, typing into other apps, tray icon.
// The interface calls only what is declared here, always from its own thread, and never waits on it.
#ifndef DICT_H
#define DICT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { DICT_RATE = 16000, DICT_LEVELS = 14 };

// What `dict_event` hands back.
enum {
    DICT_EV_NONE = 0,
    DICT_EV_KEY_DOWN = 1,      // a: which shortcut
    DICT_EV_KEY_UP = 2,        // a: which one of those held to talk, b: 1 when it was another app's shortcut after all
    DICT_EV_TRAY = 3,          // a, b: where on the screen, in points
    DICT_EV_OPEN = 4,          // the app was started a second time
    DICT_EV_READY = 5,         // the speech model is loaded
    DICT_EV_LOAD_FAILED = 6,   // the speech model did not load
    DICT_EV_TEXT = 7,          // the words are final: read them with dict_text(2). a: how many ms ago the person was done speaking.
                               // b: 1 when nothing was said after the last DICT_EV_REST
    DICT_EV_MIC_LOST = 8,      // the microphone went away or would not start
    DICT_EV_MIC_BLOCKED = 9,   // the system does not let the app use the microphone
    DICT_EV_TYPED = 10,        // a: how dict_insert went, one of DICT_TYPED..
    DICT_EV_CHORD_PART = 11,   // a: the modifiers held so far, while dict_record is on
    DICT_EV_CHORD = 12,        // a: modifiers, b: key. The person pressed a shortcut for dict_record, which is now off
    DICT_EV_STEADY = 13,       // a command's words stand still, though the person may go on
    DICT_EV_VOICE = 14,        // a: 1 when somebody began to speak while it waited for that, 0 when they stopped, and DICT_EV_TEXT comes next. While a
                               // command is heard the other way, 0 only says that they stopped, and it goes on
    DICT_EV_REST = 15,         // they talk and paused for a moment. What they said until then can be saved already. a: how many ms of sound that is
};

// How an insert went. Words that could not be typed are on the clipboard.
enum { DICT_TYPED, DICT_NO_BOX, DICT_BOX_GONE };

// Shortcuts, in the order Settings shows them.
enum { DICT_KEY_HOLD, DICT_KEY_HANDS_FREE, DICT_KEY_PASTE, DICT_KEY_LANGUAGE, DICT_KEY_CANCEL, DICT_KEY_OPEN, DICT_KEY_COMMAND, DICT_KEY_AWAKE, DICT_KEY_WRITE, DICT_KEYS };
enum { DICT_CTRL = 1, DICT_ALT = 2, DICT_SHIFT = 4, DICT_META = 8 };
// Keys have the numbers Windows gives them, on every system. keys.blood has their names.
enum { DICT_VK_CAPS = 0x14, DICT_VK_ESC = 0x1B, DICT_VK_SPACE = 0x20, DICT_VK_RMETA = 0x5C, DICT_VK_RSHIFT = 0xA1, DICT_VK_RCTRL = 0xA3, DICT_VK_RALT = 0xA5 };

// ---- Called by the app ----
uint32_t dict_start(void); // 0: started, 1: another copy is already running and was asked to open, 2: failed
void dict_stop(void);
int32_t dict_wake_fd(void); // readable when an event waits; -1 where there is none
uint32_t dict_event(int32_t *a, int32_t *b);
// key 0: the modifiers alone. They count when they go down for a shortcut that is held to talk, and for any other
// when they are let go again soon, with nothing else pressed. Both 0: no shortcut.
void dict_shortcut(uint32_t which, uint32_t mods, uint32_t key);
void dict_keys_enabled(uint32_t on);
void dict_record(uint32_t on); // the next keys go to the app as DICT_EV_CHORD, and nowhere else
uint32_t dict_keys_down(void); // DICT_CTRL.. held right now

uint32_t dict_mic_count(void);
uint64_t dict_mic_name(uint32_t i, uint8_t *out, size_t cap);
void dict_mic_choose(const uint8_t *name, size_t len); // empty: the system's choice

void dict_load(const uint8_t *model, size_t model_len, const uint8_t *folder, size_t folder_len, const uint8_t *lang, size_t lang_len);
void dict_names(const uint8_t *names, size_t len); // spelled the way they should be written, separated by ", "
// 0: only measure how loud it is. 1: hear what is said, until dict_finish. 2: wait for somebody to speak, hear what they say until
// they stop, and wait again, until dict_cancel or another dict_listen. Only what is said between DICT_EV_VOICE and its end is kept.
void dict_listen(uint32_t how);
// Whether what is said is a command. Then the words come sooner, and DICT_EV_STEADY says when they stand still.
void dict_commands(uint32_t on);
// Short words that are commands, one per line. The speech model writes nothing for some of them unless it is asked for them.
void dict_few(const uint8_t *words, size_t len);
// What the app makes of a command's words after DICT_EV_STEADY. DICT_ENOUGH: they say it all, so the end comes sooner. DICT_MORE: one
// is missing, so it comes later.
enum { DICT_ENOUGH = 1, DICT_MORE = 2 };
void dict_whole(uint32_t whole);
void dict_sound(const uint8_t *path, size_t len); // for tests: a recording in the microphone's place (16 kHz, one channel, 16 bits)
void dict_finish(void);
void dict_cancel(void);
void dict_levels(float *out, size_t n);
float dict_loudest(void); // the loudest moment since dict_listen
uint64_t dict_ms(void);   // how long it has listened
uint64_t dict_text(uint32_t part, uint8_t *out, size_t cap); // 0 settled, 1 may still change, 2 final
uint32_t dict_save_audio(uint32_t so_far, uint64_t from, const uint8_t *path, size_t len); // what was just said, as a WAV file, without its first `from` ms. so_far: what was said until the last DICT_EV_REST, while they talk
void dict_play(const uint8_t *path, size_t len);              // empty: stop

// Words go into the text box that had the focus when dict_aim was called, wherever the person has gone since.
// If none had it, the first one that gets it counts, and without any the one that has it in the end.
void dict_aim(void);
void dict_aim_drop(void);
uint64_t dict_aim_app(uint8_t *out, size_t cap); // the app it is in, or that the last words went to
uint32_t dict_aim_away(void);                    // 1: the person is somewhere else now
void dict_insert(const uint8_t *text, size_t len); // DICT_EV_TYPED says how it went. Forgets the box
void dict_copy(const uint8_t *text, size_t len);

// The last two are for the small window in which a request to voice control is typed: it gets the keyboard, and lets presses
// through while it fades away. macOS and Linux have no voice control, so nothing opens that window there and they do nothing.
enum { DICT_WIN_MINIMIZE, DICT_WIN_MAXIMIZE, DICT_WIN_FRONT, DICT_WIN_DRAG, DICT_WIN_DRESS, DICT_WIN_WRITE, DICT_WIN_WRITTEN };
void dict_window(uint32_t action);
// Where the bar is in its window, in points from the window's corner. The window is larger, so that the bar can change
// its size without moving it, and presses beside the bar go to whatever is under it. Called again and again.
void dict_bar(int32_t x, int32_t y, int32_t w, int32_t h);
// Places are in points from the main screen's upper left corner. x and y go in as a place on the desktop, and all four
// come back as the usable part of the screen nearest to it.
void dict_screen(int32_t *x, int32_t *y, int32_t *w, int32_t *h);
// The same with everything on it, the taskbar or the menu bar too.
void dict_monitor(int32_t *x, int32_t *y, int32_t *w, int32_t *h);
void dict_pointer(int32_t *x, int32_t *y);
void dict_points(int32_t *x, int32_t *y); // turns a place in the screen's pixels into one in points
int32_t dict_origin(int32_t y, int32_t h); // what Blood calls the place of a small window `h` tall whose upper edge is at y
uint32_t dict_pressed(void); // a mouse button is down, in any app
void dict_autostart(uint32_t on);
void dict_open_settings(uint32_t which); // 0: microphone access, 1: access to type and see keys
uint32_t dict_trusted(void);              // the system lets the app see keys and type into other apps
uint32_t dict_graphics(void);             // 0 when the processor has to draw everything, which is slow
uint32_t dict_in_front(void);             // 0 when the main window has the keyboard only by name

uint32_t dict_system(void);                    // 0 Linux, 1 macOS, 2 Windows
int64_t dict_now(void);                        // seconds since 1970
int64_t dict_utc_offset(int64_t at);           // seconds from UTC to the person's own clock
uint64_t dict_data(uint8_t *out, size_t cap);  // the folder for the app's files; made if it is missing
uint64_t dict_program(uint8_t *out, size_t cap); // the folder that holds `assets`

uint32_t dict_fetch(const uint8_t *url, size_t url_len, const uint8_t *path, size_t path_len);
uint32_t dict_fetch_state(void); // 0 idle, 1 running, 2 done, 3 failed
void dict_fetch_stop(void);

// ---- Between this layer's own files ----
void dict_post(uint32_t kind, int32_t a, int32_t b);
void dict_audio(const float *pcm, size_t n); // 16 kHz mono, from the microphone's thread

// One set per system: win.c, mac.m, linux.c.
bool sys_start(void);
void sys_stop(void);
void sys_wake(void);
// `open`: the microphone stays on, so what the computer itself plays is taken out where the system can do that.
bool sys_mic_open(const char *name, bool open); // false: it posts why itself
void sys_mic_close(void);
void sys_shortcuts(void);
extern struct dict_chord { uint32_t mods, key; } g_chords[DICT_KEYS];
extern volatile uint32_t g_keys_on;

// Which of g_chords a key belongs to. A shortcut is its place there, and -1 is none. Written in Blood, in app/platform/chords/chords.blood,
// which also says what each one does. scripts/check-native.py compares the two.
enum { SHORTCUT_MS = 700, TAP_MS = 400 }; // how soon another key makes it another app's shortcut, and how short a tap is
bool chords_talks(int32_t which);
uint32_t chords_side(uint32_t key);
uint32_t chords_mods(const struct dict_chord *all, size_t n, int32_t which);
bool chords_is_mods(const struct dict_chord *all, size_t n, int32_t which);
bool chords_is_one_mod(const struct dict_chord *all, size_t n, int32_t which);
int32_t chords_by_mod(const struct dict_chord *all, size_t n, uint32_t before, uint32_t quiet, uint32_t mod, uint32_t right);
int32_t chords_by_key(const struct dict_chord *all, size_t n, uint32_t mods, uint32_t quiet, uint32_t key);
bool chords_ends(const struct dict_chord *all, size_t n, int32_t which, uint32_t left, uint32_t up);

// The same for the app's own shortcuts.
static inline bool chord_talks(int which) { return chords_talks(which); }
static inline uint32_t chord_side(uint32_t key) { return chords_side(key); }
static inline uint32_t chord_mods(int which) { return chords_mods(g_chords, DICT_KEYS, which); }
static inline bool chord_is_mods(int which) { return chords_is_mods(g_chords, DICT_KEYS, which); }
static inline bool chord_is_one_mod(int which) { return chords_is_one_mod(g_chords, DICT_KEYS, which); }
static inline int chord_by_mod(uint32_t before, uint32_t quiet, uint32_t mod, uint32_t right) { return g_keys_on ? chords_by_mod(g_chords, DICT_KEYS, before, quiet, mod, right) : -1; }
static inline int chord_by_key(uint32_t mods, uint32_t quiet, uint32_t key) { return g_keys_on ? chords_by_key(g_chords, DICT_KEYS, mods, quiet, key) : -1; }
static inline bool chord_ends(int which, uint32_t left, uint32_t up) { return chords_ends(g_chords, DICT_KEYS, which, left, up); }

#endif
