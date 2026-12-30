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
bool see_caret(POINT *at);            // where the keyboard writes now
void see_quit(void);
#endif
