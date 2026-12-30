// What windows.c lends to the other Windows files. All of it runs on the thread that does the jobs.
#ifndef CONTROL_DESK_H
#define CONTROL_DESK_H
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>

HWND desk_place(void);                // the window a command is for
bool desk_is_place(HWND w);           // whether somebody works in this window
bool desk_front(HWND w);              // brings it to the front
bool desk_rest(DWORD ms);             // waits; false when Esc was pressed
bool desk_hands_off(void);            // waits until no Ctrl, Alt, Shift or Windows key is held
bool desk_press(const WORD *keys, UINT n); // together: down in order, up in reverse
bool desk_write(const wchar_t *text); // types it; a new line is Shift and Enter, so that no message is sent
bool desk_protected(HWND w);          // runs as administrator
void desk_spot(int32_t x, int32_t y, int32_t how); // says where something is about to be done, with a CTL_SPOT_... number
void desk_narrow(const wchar_t *s, char *out, int cap);

// see.c: what is on the screen, and working it.
uint32_t see_look(int32_t settle);    // takes in the window in front; with `settle`, once it has stopped changing
uint32_t see_press(int32_t n, const wchar_t *name);
uint32_t see_fill(int32_t n, const wchar_t *text);
uint32_t see_picture(void);           // takes a picture of the window in front
uint32_t see_at(int32_t spot, wchar_t *name, int cap); // the name of what is at a spot in the picture
uint32_t see_touch(int32_t spot);     // clicks it
bool see_caret(POINT *at);            // where the keyboard writes now
void see_quit(void);

// picture.c: pictures of a window. They stay in this program's memory, and only the model on this computer gets them.
bool picture_take(HWND w);
HWND picture_of(void);                // the window in the last one
POINT picture_spot(int32_t spot);     // where a spot in it is on the screen
#endif
