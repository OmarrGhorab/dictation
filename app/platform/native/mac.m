// macOS: AudioQueue for the microphone, an event tap for keys, a menu bar icon. Typing into other apps is in mac_aim.m.
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudio/CoreAudio.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "mac.h"
#include "unix.h"

struct dict_chord g_chords[DICT_KEYS];
volatile uint32_t g_keys_on = 1;

#define APP_TITLE @"Dictation"
enum { BUFFERS = 4 };

@interface DictTray : NSObject
- (void)pressed:(id)sender;
@end

static NSStatusItem *g_item;
static DictTray *g_tray;
static pthread_t g_keys_thread;
static CFRunLoopRef g_keys_loop;
static CFMachPortRef g_watch;
static AudioQueueRef g_queue;
static bool g_stopping;

@implementation DictTray
- (void)pressed:(id)sender {
    (void)sender;
    int32_t x, y;
    dict_pointer(&x, &y);
    dict_post(DICT_EV_TRAY, x, y);
}
@end

uint64_t give(NSString *s, uint8_t *out, size_t cap) {
    const char *u = s.UTF8String;
    size_t n = u ? strlen(u) : 0;
    if (n <= cap && n) memcpy(out, u, n);
    return n;
}

NSString *text_of(const uint8_t *s, size_t n) { return [[NSString alloc] initWithBytes:s length:n encoding:NSUTF8StringEncoding] ?: @""; }

// ---- Keys ----

// The two of each kind stand side by side, in the order of DICT_CTRL, DICT_ALT, DICT_SHIFT and DICT_META.
static const struct { int64_t code; CGEventFlags side, kind; } MODS[8] = {
    { kVK_Control, 0x1, kCGEventFlagMaskControl }, { kVK_RightControl, 0x2000, kCGEventFlagMaskControl },
    { kVK_Option, 0x20, kCGEventFlagMaskAlternate }, { kVK_RightOption, 0x40, kCGEventFlagMaskAlternate },
    { kVK_Shift, 0x2, kCGEventFlagMaskShift }, { kVK_RightShift, 0x4, kCGEventFlagMaskShift },
    { kVK_Command, 0x8, kCGEventFlagMaskCommand }, { kVK_RightCommand, 0x10, kCGEventFlagMaskCommand },
};
static const uint32_t RIGHT[4] = { DICT_VK_RCTRL, DICT_VK_RALT, DICT_VK_RSHIFT, DICT_VK_RMETA };

// Windows' numbers for keys, which the app uses everywhere, by the place on the keyboard, whatever the layout.
static const uint8_t KEYS[128] = {
    [kVK_ANSI_A] = 'A', [kVK_ANSI_B] = 'B', [kVK_ANSI_C] = 'C', [kVK_ANSI_D] = 'D', [kVK_ANSI_E] = 'E', [kVK_ANSI_F] = 'F', [kVK_ANSI_G] = 'G',
    [kVK_ANSI_H] = 'H', [kVK_ANSI_I] = 'I', [kVK_ANSI_J] = 'J', [kVK_ANSI_K] = 'K', [kVK_ANSI_L] = 'L', [kVK_ANSI_M] = 'M', [kVK_ANSI_N] = 'N',
    [kVK_ANSI_O] = 'O', [kVK_ANSI_P] = 'P', [kVK_ANSI_Q] = 'Q', [kVK_ANSI_R] = 'R', [kVK_ANSI_S] = 'S', [kVK_ANSI_T] = 'T', [kVK_ANSI_U] = 'U',
    [kVK_ANSI_V] = 'V', [kVK_ANSI_W] = 'W', [kVK_ANSI_X] = 'X', [kVK_ANSI_Y] = 'Y', [kVK_ANSI_Z] = 'Z',
    [kVK_ANSI_0] = '0', [kVK_ANSI_1] = '1', [kVK_ANSI_2] = '2', [kVK_ANSI_3] = '3', [kVK_ANSI_4] = '4', [kVK_ANSI_5] = '5', [kVK_ANSI_6] = '6',
    [kVK_ANSI_7] = '7', [kVK_ANSI_8] = '8', [kVK_ANSI_9] = '9',
    [kVK_F1] = 0x70, [kVK_F2] = 0x71, [kVK_F3] = 0x72, [kVK_F4] = 0x73, [kVK_F5] = 0x74, [kVK_F6] = 0x75, [kVK_F7] = 0x76, [kVK_F8] = 0x77,
    [kVK_F9] = 0x78, [kVK_F10] = 0x79, [kVK_F11] = 0x7A, [kVK_F12] = 0x7B, [kVK_F13] = 0x7C, [kVK_F14] = 0x7D, [kVK_F15] = 0x7E, [kVK_F16] = 0x7F,
    [kVK_F17] = 0x80, [kVK_F18] = 0x81, [kVK_F19] = 0x82, [kVK_F20] = 0x83,
    [kVK_ANSI_Keypad0] = 0x60, [kVK_ANSI_Keypad1] = 0x61, [kVK_ANSI_Keypad2] = 0x62, [kVK_ANSI_Keypad3] = 0x63, [kVK_ANSI_Keypad4] = 0x64,
    [kVK_ANSI_Keypad5] = 0x65, [kVK_ANSI_Keypad6] = 0x66, [kVK_ANSI_Keypad7] = 0x67, [kVK_ANSI_Keypad8] = 0x68, [kVK_ANSI_Keypad9] = 0x69,
    [kVK_ANSI_KeypadMultiply] = 0x6A, [kVK_ANSI_KeypadPlus] = 0x6B, [kVK_ANSI_KeypadMinus] = 0x6D, [kVK_ANSI_KeypadDecimal] = 0x6E,
    [kVK_ANSI_KeypadDivide] = 0x6F, [kVK_ANSI_KeypadEnter] = 0x0D,
    [kVK_Delete] = 0x08, [kVK_Tab] = 0x09, [kVK_Return] = 0x0D, [kVK_Escape] = DICT_VK_ESC, [kVK_Space] = DICT_VK_SPACE, [kVK_PageUp] = 0x21,
    [kVK_PageDown] = 0x22, [kVK_End] = 0x23, [kVK_Home] = 0x24, [kVK_LeftArrow] = 0x25, [kVK_UpArrow] = 0x26, [kVK_RightArrow] = 0x27,
    [kVK_DownArrow] = 0x28, [kVK_Help] = 0x2D, [kVK_ForwardDelete] = 0x2E, [kVK_ANSI_Semicolon] = 0xBA, [kVK_ANSI_Equal] = 0xBB,
    [kVK_ANSI_Comma] = 0xBC, [kVK_ANSI_Minus] = 0xBD, [kVK_ANSI_Period] = 0xBE, [kVK_ANSI_Slash] = 0xBF, [kVK_ANSI_Grave] = 0xC0,
    [kVK_ANSI_LeftBracket] = 0xDB, [kVK_ANSI_Backslash] = 0xDC, [kVK_ANSI_RightBracket] = 0xDD, [kVK_ANSI_Quote] = 0xDE,
};
enum { KEEP_MS = 2000, LATE = 64, UNKNOWN_KEY = 0xFF };

// All of this belongs to the thread that watches the keys.
static uint32_t g_held;     // modifiers that are down: one bit for each of MODS
static uint32_t g_quiet;    // those of them that other apps' clicks and keys are not told about
static int g_talk = -1;     // the shortcut that is held to talk
static int g_tap = -1;      // the one that counts if its modifiers go up again with nothing else pressed
static uint64_t g_since, g_tap_since; // since when they are down
static int64_t g_swallow;   // 1 more than the code of the key whose repeats and release must not reach other apps
static bool g_record;
static uint32_t g_rec_most; // the most modifiers held at once for a new shortcut
static CGEventRef g_late[LATE];
static int g_late_n;
static uint64_t g_keep_from; // since when keys are kept back. 0: not now

static uint64_t ms_now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000000; }

static uint32_t mods_of(uint32_t bits) {
    uint32_t mods = 0;
    for (int i = 0; i < 8; i++) if (bits >> i & 1) mods |= 1u << (i / 2);
    return mods;
}

uint32_t dict_keys_down(void) {
    CGEventFlags f = CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState);
    uint32_t mods = 0;
    for (int i = 0; i < 8; i += 2) if (f & MODS[i].kind) mods |= 1u << (i / 2);
    return mods;
}

// Which modifiers are down. `changed` is the one of MODS this event is about, or -1. An event made by a program
// may not say which side of the keyboard it means.
static uint32_t held_now(CGEventFlags f, int changed) {
    uint32_t now = 0;
    for (int i = 0; i < 8; i++) if ((f & MODS[i].side) && (f & MODS[i].kind)) now |= 1u << i;
    for (int i = 0; i < 8; i += 2) {
        uint32_t both = 3u << i;
        if (!(f & MODS[i].kind) || (now & both)) continue;
        uint32_t was = (g_held | (changed >= 0 ? 1u << changed : 0)) & both;
        now |= was ? was : 1u << i;
    }
    return now;
}

// Other apps don't hear about the keys to talk while they are held. Otherwise every click would be a Control+click.
static void hide_quiet(CGEventRef e) {
    CGEventFlags f = CGEventGetFlags(e);
    for (int i = 0; i < 8; i++) if (g_quiet >> i & 1) f &= ~(MODS[i].side | (g_held & ~g_quiet & 3u << (i & ~1) ? 0 : MODS[i].kind));
    CGEventSetFlags(e, f);
}

static void let_talk_go(bool stolen) {
    if (g_talk < 0) return;
    dict_post(DICT_EV_KEY_UP, g_talk, stolen);
    g_talk = -1;
}

static void talk(int which) {
    let_talk_go(true);
    g_talk = which;
    g_since = ms_now();
    g_quiet = g_held;
    dict_post(DICT_EV_KEY_DOWN, which, 0);
}

static void on_mod(int i, bool press) {
    uint32_t bit = 1u << i, mod = 1u << (i / 2), key = i % 2 ? RIGHT[i / 2] : 0;
    if (g_record) {
        if (press) g_rec_most |= bit;
        if (g_held || !g_rec_most) { dict_post(DICT_EV_CHORD_PART, (int32_t)mods_of(g_held), 0); return; }
        // Every key is up again, so the modifiers alone are the shortcut. One on the right can be one by itself.
        bool alone = g_rec_most == bit && key;
        dict_post(DICT_EV_CHORD, alone ? 0 : (int32_t)mods_of(g_rec_most), alone ? (int32_t)key : 0);
        g_record = false;
        g_rec_most = 0;
        return;
    }
    int tap = g_tap;
    g_tap = -1;
    if (press) {
        int which = chord_by_mod(mods_of(g_held & ~bit), mods_of(g_quiet), mod, key);
        if (which < 0) return;
        if (chord_talks(which)) { talk(which); return; }
        g_tap = which;
        g_tap_since = ms_now();
        return;
    }
    g_quiet &= ~bit;
    if (g_talk >= 0 && chord_ends(g_talk, mods_of(g_held), key)) let_talk_go(false);
    if (tap >= 0 && ms_now() - g_tap_since <= TAP_MS) dict_post(DICT_EV_KEY_DOWN, tap, 0);
}

static void on_mods(CGEventFlags f, int64_t code) {
    int changed = -1;
    for (int i = 0; i < 8; i++) if (MODS[i].code == code) changed = i;
    uint32_t was = g_held;
    g_held = held_now(f, changed);
    uint32_t now = g_held;
    for (int i = 0; i < 8; i++) if ((was ^ now) >> i & 1) on_mod(i, now >> i & 1);
}

// Another key or a click right after the keys to talk: it is another app's shortcut that starts with the same ones.
// Later, the person is typing or clicking while they talk.
static void maybe_stolen(bool can_be) {
    if (g_talk < 0 || !can_be || ms_now() - g_since > SHORTCUT_MS) return;
    let_talk_go(true);
    g_quiet = 0;
}

// True when the key is for this app and must not go on to others.
static bool take_key(int64_t code, bool press) {
    uint32_t vk = code >= 0 && code < 128 && KEYS[code] ? KEYS[code] : UNKNOWN_KEY;
    if (!press) {
        if (g_swallow != code + 1) return g_record;
        g_swallow = 0;
        if (g_talk >= 0 && chord_ends(g_talk, ~0u, vk)) let_talk_go(false);
        return true;
    }
    if (g_swallow == code + 1) return true; // it repeats
    g_tap = -1;
    if (g_record) {
        dict_post(DICT_EV_CHORD, (int32_t)mods_of(g_held), (int32_t)vk);
        g_swallow = code + 1;
        g_quiet |= g_held;
        g_record = false;
        g_rec_most = 0;
        return true;
    }
    int which = chord_by_key(mods_of(g_held), mods_of(g_quiet), vk);
    if (which < 0) { maybe_stolen(g_talk >= 0 && chord_is_mods(g_talk)); return false; }
    g_swallow = code + 1;
    if (chord_talks(which)) { talk(which); return true; }
    if (which != DICT_KEY_HANDS_FREE && which != DICT_KEY_CANCEL) let_talk_go(true);
    dict_post(DICT_EV_KEY_DOWN, which, 0);
    return true;
}

static void give_back(void) {
    g_keep_from = 0;
    for (int i = 0; i < g_late_n; i++) { CGEventPost(kCGSessionEventTap, g_late[i]); CFRelease(g_late[i]); }
    g_late_n = 0;
}

static CGEventRef on_event(CGEventTapProxy proxy, CGEventType type, CGEventRef e, void *user) {
    (void)proxy; (void)user;
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
        // Keys may have gone up unseen, such as on the lock screen.
        on_mods(CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState), -1);
        CGEventTapEnable(g_watch, true);
        return e;
    }
    if (CGEventGetIntegerValueField(e, kCGEventSourceUserData) == OURS) return e;
    int64_t code = CGEventGetIntegerValueField(e, kCGKeyboardEventKeycode);
    if (type == kCGEventFlagsChanged) {
        // Caps Lock only says that it was switched. The app tells why it can't be a shortcut here.
        if (g_record && code == kVK_CapsLock) { g_record = false; g_rec_most = 0; dict_post(DICT_EV_CHORD, (int32_t)mods_of(g_held), DICT_VK_CAPS); }
        on_mods(CGEventGetFlags(e), code);
        return e;
    }
    if (type != kCGEventKeyDown && type != kCGEventKeyUp) {
        g_tap = -1; // Control and a click are not a tap on Control, and not Control held to talk either
        if (type != kCGEventLeftMouseUp && type != kCGEventRightMouseUp) maybe_stolen(g_talk >= 0 && chord_is_one_mod(g_talk));
        if (g_quiet) hide_quiet(e);
        return e;
    }
    if (g_keep_from) {
        if (ms_now() - g_keep_from < KEEP_MS && g_late_n < LATE) { g_late[g_late_n++] = CGEventCreateCopy(e); return NULL; }
        give_back();
    }
    if (take_key(code, type == kCGEventKeyDown)) return NULL;
    if (g_quiet) hide_quiet(e);
    return e;
}

// Runs something on the thread that watches the keys, and waits for it.
static void on_keys_thread(void (^what)(void)) {
    if (!g_keys_loop) return;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    CFRunLoopPerformBlock(g_keys_loop, kCFRunLoopCommonModes, ^{ what(); dispatch_semaphore_signal(done); });
    CFRunLoopWakeUp(g_keys_loop);
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC));
}

void keep_keys_back(bool on) { on_keys_thread(^{ if (on) g_keep_from = ms_now(); else give_back(); }); }
void dict_record(uint32_t on) { on_keys_thread(^{ g_record = on; g_rec_most = 0; }); }

static void *watch_keys(void *arg) {
    (void)arg;
    CGEventMask want = CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp) | CGEventMaskBit(kCGEventFlagsChanged) |
        CGEventMaskBit(kCGEventLeftMouseDown) | CGEventMaskBit(kCGEventLeftMouseUp) | CGEventMaskBit(kCGEventLeftMouseDragged) |
        CGEventMaskBit(kCGEventRightMouseDown) | CGEventMaskBit(kCGEventRightMouseUp) | CGEventMaskBit(kCGEventScrollWheel);
    // The tap needs the person's permission. Keep asking the system until it is given.
    while (!g_stopping && !(g_watch = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault, want, on_event, NULL))) sleep(1);
    if (g_stopping) return NULL;
    CFRunLoopSourceRef src = CFMachPortCreateRunLoopSource(NULL, g_watch, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopCommonModes);
    g_keys_loop = CFRunLoopGetCurrent();
    while (!g_stopping) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1.0, false);
    CFRelease(src);
    CFRelease(g_watch);
    return NULL;
}

void sys_shortcuts(void) {}
uint32_t dict_trusted(void) { return AXIsProcessTrusted(); }
uint32_t dict_graphics(void) { return 1; }
uint32_t dict_in_front(void) { return 1; } // the window itself knows it for sure

// ---- Start and stop ----

bool sys_start(void) {
    if (!unix_start()) return false;
    [NSApplication sharedApplication]; // the menu bar needs this, and the app's window doesn't exist yet
    g_tray = [DictTray new];
    g_item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
    // The mark as a template picture, so the menu bar colors it: three bars of sound and a caret.
    NSImage *mark = [NSImage imageWithSize:NSMakeSize(18, 18) flipped:NO drawingHandler:^BOOL(NSRect r) {
        (void)r;
        [NSColor.blackColor setFill];
        const CGFloat bars[4][3] = { { 2, 2.4, 6 }, { 6, 2.4, 12 }, { 10, 2.4, 8 }, { 14.2, 1.8, 15 } };
        for (int i = 0; i < 4; i++)
            [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(bars[i][0], 9 - bars[i][2] / 2, bars[i][1], bars[i][2]) xRadius:i < 3 ? 1.2 : 0 yRadius:i < 3 ? 1.2 : 0] fill];
        return YES;
    }];
    mark.template = YES;
    g_item.button.image = mark;
    g_item.button.target = g_tray;
    g_item.button.action = @selector(pressed:);
    [g_item.button sendActionOn:NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp];
    pthread_create(&g_keys_thread, NULL, watch_keys, NULL);
    aim_start();
    return true;
}

void sys_stop(void) {
    aim_stop();
    g_stopping = true;
    if (g_keys_loop) CFRunLoopStop(g_keys_loop);
    pthread_join(g_keys_thread, NULL);
    if (g_item) [NSStatusBar.systemStatusBar removeStatusItem:g_item];
    g_item = nil;
}

// ---- Microphone ----

static void on_sound(void *user, AudioQueueRef q, AudioQueueBufferRef b, const AudioTimeStamp *t, UInt32 n, const AudioStreamPacketDescription *d) {
    (void)user; (void)t; (void)n; (void)d;
    dict_audio(b->mAudioData, b->mAudioDataByteSize / sizeof(float));
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

static void on_running(void *user, AudioQueueRef q, AudioQueuePropertyID p) {
    (void)user; (void)p;
    UInt32 on = 1, size = sizeof on;
    if (AudioQueueGetProperty(q, kAudioQueueProperty_IsRunning, &on, &size) == noErr && !on && q == g_queue) dict_post(DICT_EV_MIC_LOST, 0, 0);
}

static AudioDeviceID *mics(uint32_t *count) {
    AudioObjectPropertyAddress all = { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    UInt32 size = 0;
    *count = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &all, 0, NULL, &size)) return NULL;
    AudioDeviceID *ids = malloc(size + sizeof *ids);
    if (!ids || AudioObjectGetPropertyData(kAudioObjectSystemObject, &all, 0, NULL, &size, ids)) { free(ids); return NULL; }
    for (UInt32 i = 0; i < size / sizeof *ids; i++) {
        AudioObjectPropertyAddress in = { kAudioDevicePropertyStreams, kAudioObjectPropertyScopeInput, kAudioObjectPropertyElementMain };
        UInt32 streams = 0;
        if (AudioObjectGetPropertyDataSize(ids[i], &in, 0, NULL, &streams) == noErr && streams) ids[(*count)++] = ids[i];
    }
    return ids;
}

static NSString *device_text(AudioDeviceID id, AudioObjectPropertySelector what) {
    AudioObjectPropertyAddress at = { what, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    CFStringRef s = NULL;
    UInt32 size = sizeof s;
    return AudioObjectGetPropertyData(id, &at, 0, NULL, &size, &s) == noErr && s ? (__bridge_transfer NSString *)s : @"";
}

uint32_t dict_mic_count(void) { uint32_t n; free(mics(&n)); return n; }

uint64_t dict_mic_name(uint32_t i, uint8_t *out, size_t cap) {
    uint32_t n;
    AudioDeviceID *ids = mics(&n);
    uint64_t len = i < n ? give(device_text(ids[i], kAudioObjectPropertyName), out, cap) : 0;
    free(ids);
    return len;
}

bool sys_mic_open(const char *name, bool open) {
    (void)open; // voice control, which leaves it on, only works on Windows
    AVAuthorizationStatus may = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
    if (may == AVAuthorizationStatusDenied || may == AVAuthorizationStatusRestricted) { dict_post(DICT_EV_MIC_BLOCKED, 0, 0); return false; }
    if (may == AVAuthorizationStatusNotDetermined)
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL ok) { if (!ok) dict_post(DICT_EV_MIC_BLOCKED, 0, 0); }];
    AudioStreamBasicDescription f = { .mSampleRate = DICT_RATE, .mFormatID = kAudioFormatLinearPCM, .mFormatFlags = kLinearPCMFormatFlagIsFloat | kLinearPCMFormatFlagIsPacked,
        .mBytesPerPacket = 4, .mFramesPerPacket = 1, .mBytesPerFrame = 4, .mChannelsPerFrame = 1, .mBitsPerChannel = 32 };
    AudioQueueRef q = NULL;
    OSStatus err = AudioQueueNewInput(&f, on_sound, NULL, NULL, NULL, 0, &q);
    if (!err && name[0]) {
        uint32_t n;
        AudioDeviceID *ids = mics(&n);
        err = kAudioHardwareBadDeviceError;
        for (uint32_t i = 0; i < n; i++)
            if ([device_text(ids[i], kAudioObjectPropertyName) isEqualToString:@(name)]) {
                CFStringRef uid = (__bridge_retained CFStringRef)device_text(ids[i], kAudioDevicePropertyDeviceUID);
                err = AudioQueueSetProperty(q, kAudioQueueProperty_CurrentDevice, &uid, sizeof uid);
                CFRelease(uid);
                break;
            }
        free(ids);
    }
    for (int i = 0; !err && i < BUFFERS; i++) {
        AudioQueueBufferRef b;
        err = AudioQueueAllocateBuffer(q, DICT_RATE / 25 * 4, &b);
        if (!err) err = AudioQueueEnqueueBuffer(q, b, 0, NULL);
    }
    if (!err) { AudioQueueAddPropertyListener(q, kAudioQueueProperty_IsRunning, on_running, NULL); err = AudioQueueStart(q, NULL); }
    if (err) {
        if (q) AudioQueueDispose(q, true);
        dict_post(DICT_EV_MIC_LOST, (int32_t)err, 0);
        return false;
    }
    g_queue = q;
    return true;
}

void sys_mic_close(void) {
    AudioQueueRef q = g_queue;
    if (!q) return;
    g_queue = NULL;
    AudioQueueStop(q, true);
    AudioQueueDispose(q, true);
}

// ---- Other apps ----

void dict_copy(const uint8_t *text, size_t len) {
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:text_of(text, len) forType:NSPasteboardTypeString];
}

// ---- The app's own window ----

void dict_window(uint32_t action) {
    NSWindow *w = nil;
    for (NSWindow *each in NSApp.windows)
        if ([each.title isEqualToString:APP_TITLE] && ![each isKindOfClass:NSPanel.class]) w = each;
    if (!w) return;
    switch (action) {
        case DICT_WIN_MINIMIZE: [w miniaturize:nil]; break;
        case DICT_WIN_MAXIMIZE: [w zoom:nil]; break;
        case DICT_WIN_FRONT:
            [NSApp activateIgnoringOtherApps:YES];
            [w makeKeyAndOrderFront:nil];
            break;
        case DICT_WIN_DRAG: if (NSApp.currentEvent) [w performWindowDragWithEvent:NSApp.currentEvent]; break;
        default: break;
    }
}

void dict_bar(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (dict_pressed()) return; // a press ends where it began: the bar is being carried, or something else goes over it
    for (NSWindow *each in NSApp.windows) {
        if (![each.title isEqualToString:@"Dictation bar"]) continue;
        NSRect f = each.frame;
        NSPoint p = NSEvent.mouseLocation;
        BOOL on = NSPointInRect(p, NSMakeRect(f.origin.x + x, NSMaxY(f) - y - h, w, h));
        if (each.ignoresMouseEvents == on) each.ignoresMouseEvents = !on;
    }
}

// The Mac counts from the main screen's lower edge.
static CGFloat main_tall(void) { return NSScreen.screens.firstObject.frame.size.height; }

static void nearest(bool whole, int32_t *x, int32_t *y, int32_t *w, int32_t *h) {
    CGFloat px = *x, py = main_tall() - *y, best = INFINITY;
    NSRect found = NSZeroRect;
    for (NSScreen *s in NSScreen.screens) {
        NSRect f = s.frame;
        CGFloat dx = MAX(MAX(NSMinX(f) - px, px - NSMaxX(f)), 0), dy = MAX(MAX(NSMinY(f) - py, py - NSMaxY(f)), 0);
        if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; found = whole ? s.frame : s.visibleFrame; }
    }
    *x = (int32_t)NSMinX(found);
    *y = (int32_t)(main_tall() - NSMaxY(found));
    *w = (int32_t)found.size.width;
    *h = (int32_t)found.size.height;
}

void dict_screen(int32_t *x, int32_t *y, int32_t *w, int32_t *h) { nearest(false, x, y, w, h); }
void dict_monitor(int32_t *x, int32_t *y, int32_t *w, int32_t *h) { nearest(true, x, y, w, h); }

void dict_points(int32_t *x, int32_t *y) { (void)x, (void)y; } // they are the same here
int32_t dict_origin(int32_t y, int32_t h) { return (int32_t)main_tall() - y - h; }

void dict_pointer(int32_t *x, int32_t *y) {
    NSPoint p = NSEvent.mouseLocation;
    *x = (int32_t)p.x;
    *y = (int32_t)(main_tall() - p.y);
}

uint32_t dict_pressed(void) { return NSEvent.pressedMouseButtons != 0; }

void dict_autostart(uint32_t on) {
    NSString *dir = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/LaunchAgents"];
    NSString *path = [dir stringByAppendingPathComponent:@"dictation.plist"];
    if (!on) { [NSFileManager.defaultManager removeItemAtPath:path error:nil]; return; }
    [NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    [@{ @"Label" : @"dictation", @"ProgramArguments" : @[ NSBundle.mainBundle.executablePath, @"--quiet" ], @"RunAtLoad" : @YES } writeToURL:[NSURL fileURLWithPath:path] error:nil];
}

void dict_open_settings(uint32_t which) {
    if (which) AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef) @{ (__bridge NSString *)kAXTrustedCheckOptionPrompt : @YES });
    NSString *page = which ? @"Privacy_Accessibility" : @"Privacy_Microphone";
    [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:[@"x-apple.systempreferences:com.apple.preference.security?" stringByAppendingString:page]]];
}

void dict_play(const uint8_t *path, size_t len) {
    char p[1024];
    snprintf(p, sizeof p, "%.*s", (int)len, (const char *)path);
    char *argv[] = { "afplay", p, NULL };
    unix_play(len ? argv : NULL);
}
