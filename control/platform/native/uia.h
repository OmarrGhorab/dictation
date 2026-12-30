// UI Automation, for every file that needs it. Microsoft's header defines its numbers as variables, so in C two files with
// it don't link. This keeps them inside each file.
#ifndef CONTROL_UIA_H
#define CONTROL_UIA_H
#include <windows.h>
#include <ole2.h>
#ifdef __clang__
#pragma clang attribute push(__attribute__((internal_linkage)), apply_to = variable(is_global))
#endif
#include <uiautomation.h>
#ifdef __clang__
#pragma clang attribute pop
#endif
#endif
