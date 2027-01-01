// Where Codex and Claude Code are, for whoever starts or updates them.
#ifndef CONTROL_FAR_H
#define CONTROL_FAR_H
#include <stdbool.h>
#include <stdint.h>
#include <wchar.h>

enum { FAR_PATH = 2048 };
void far_ready(void); // once before the rest, from the thread that starts things
// `who`: CTL_CODEX or CTL_CLAUDE. False when it isn't here, and for a test's own program. `script`: it is a .cmd file.
#ifdef _WIN32
bool far_find(uint32_t who, wchar_t out[FAR_PATH], bool *script);
#else
bool far_find(uint32_t who, char out[FAR_PATH]);
#endif
#endif
