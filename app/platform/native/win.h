// What win.c (the keyboard hook, the microphone, the tray) and win_aim.c (getting words into a text box) share.
#ifndef DICT_WIN_H
#define DICT_WIN_H
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <ole2.h>
#include "dict.h"

enum { OURS = 0x44494354 }; // marks the key presses this app makes itself

extern HWND g_hidden;

int wide(const uint8_t *s, size_t n, wchar_t *out, int cap);
uint64_t narrow(const wchar_t *s, uint8_t *out, size_t cap);
void app_name(HWND w, wchar_t *out, int cap);

void let_go_of_keys(void);
void keep_keys_back(bool on); // while on, what the person types waits, and then goes to the app they are in

bool aim_start(void);
void aim_stop(void);
void aim_warm(void); // another window came to the front
#endif
