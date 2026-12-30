// What mac.m (keys, the microphone, the menu bar) and mac_aim.m (getting words into a text box) share.
#ifndef DICT_MAC_H
#define DICT_MAC_H
#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>
#include "dict.h"

enum { OURS = 0x44494354 }; // marks the key presses this app makes itself

uint64_t give(NSString *s, uint8_t *out, size_t cap);
NSString *text_of(const uint8_t *s, size_t n);

void keep_keys_back(bool on); // while on, what the person types waits, and then goes to the app they are in

void aim_start(void);
void aim_stop(void);
void aim_warm(void); // another app came to the front
#endif
