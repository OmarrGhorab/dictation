// macOS: AudioQueue for the microphone, an event tap for keys, key events for typing, a menu bar icon.
#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <AudioToolbox/AudioToolbox.h>
#import <Carbon/Carbon.h>
#import <CoreAudio/CoreAudio.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "dict.h"
#include "unix.h"

#define APP_TITLE @"Dictation"
enum { OURS = 0x44494354, BUFFERS = 4 };

@interface DictTray : NSObject
- (void)pressed:(id)sender;
@end

static NSStatusItem *g_item;
static DictTray *g_tray;
static pthread_t g_keys_thread;
static CFRunLoopRef g_keys_loop;
static CFMachPortRef g_tap;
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

static uint64_t give(NSString *s, uint8_t *out, size_t cap) {
    const char *u = s.UTF8String;
    size_t n = u ? strlen(u) : 0;
    if (n <= cap && n) memcpy(out, u, n);
    return n;
}

static NSString *text_of(const uint8_t *s, size_t n) { return [[NSString alloc] initWithBytes:s length:n encoding:NSUTF8StringEncoding] ?: @""; }

// ---- Keys ----

static uint32_t mods_of(CGEventFlags f) {
    return (f & kCGEventFlagMaskControl ? DICT_CTRL : 0) | (f & kCGEventFlagMaskAlternate ? DICT_ALT : 0) |
           (f & kCGEventFlagMaskShift ? DICT_SHIFT : 0) | (f & kCGEventFlagMaskCommand ? DICT_META : 0);
}

uint32_t dict_keys_down(void) { return mods_of(CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState)); }

static uint32_t key_of(CGEventRef e) {
    int64_t code = CGEventGetIntegerValueField(e, kCGKeyboardEventKeycode);
    if (code == kVK_Escape) return 27;
    if (code == kVK_Space) return ' ';
    // The letter printed on the key, whatever the keyboard layout, without the modifiers held.
    static const uint8_t ansi[] = { [kVK_ANSI_A] = 'A', [kVK_ANSI_B] = 'B', [kVK_ANSI_C] = 'C', [kVK_ANSI_D] = 'D', [kVK_ANSI_E] = 'E', [kVK_ANSI_F] = 'F',
        [kVK_ANSI_G] = 'G', [kVK_ANSI_H] = 'H', [kVK_ANSI_I] = 'I', [kVK_ANSI_J] = 'J', [kVK_ANSI_K] = 'K', [kVK_ANSI_L] = 'L', [kVK_ANSI_M] = 'M',
        [kVK_ANSI_N] = 'N', [kVK_ANSI_O] = 'O', [kVK_ANSI_P] = 'P', [kVK_ANSI_Q] = 'Q', [kVK_ANSI_R] = 'R', [kVK_ANSI_S] = 'S', [kVK_ANSI_T] = 'T',
        [kVK_ANSI_U] = 'U', [kVK_ANSI_V] = 'V', [kVK_ANSI_W] = 'W', [kVK_ANSI_X] = 'X', [kVK_ANSI_Y] = 'Y', [kVK_ANSI_Z] = 'Z' };
    return code >= 0 && code < (int64_t)sizeof ansi ? ansi[code] : 0;
}

static CGEventRef on_event(CGEventTapProxy proxy, CGEventType type, CGEventRef e, void *user) {
    (void)proxy; (void)user;
    static bool holding;
    static uint32_t swallow;
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) { CGEventTapEnable(g_tap, true); return e; }
    if (CGEventGetIntegerValueField(e, kCGEventSourceUserData) == OURS || !g_keys_on) return e;
    uint32_t mods = mods_of(CGEventGetFlags(e));
    struct dict_chord hold = g_chords[DICT_KEY_HOLD];
    if (type == kCGEventFlagsChanged) {
        if (!holding && hold.mods && mods == hold.mods) { holding = true; dict_post(DICT_EV_KEY_DOWN, DICT_KEY_HOLD, 0); }
        else if (holding && (mods & hold.mods) != hold.mods) { holding = false; dict_post(DICT_EV_KEY_UP, DICT_KEY_HOLD, 0); }
        return e;
    }
    uint32_t key = key_of(e);
    if (type == kCGEventKeyUp) {
        if (key && key == swallow) { swallow = 0; return NULL; }
        return e;
    }
    for (uint32_t i = 0; i < DICT_KEYS; i++)
        if (key && g_chords[i].key == key && g_chords[i].mods == mods) {
            if (swallow != key) dict_post(DICT_EV_KEY_DOWN, (int32_t)i, 0);
            swallow = key;
            return NULL;
        }
    if (holding) { holding = false; dict_post(DICT_EV_KEY_UP, DICT_KEY_HOLD, 1); }
    return e;
}

static void *watch_keys(void *arg) {
    (void)arg;
    CGEventMask want = CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp) | CGEventMaskBit(kCGEventFlagsChanged);
    // The tap needs the person's permission. Keep asking the system until it is given.
    while (!g_stopping && !(g_tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault, want, on_event, NULL))) sleep(1);
    if (g_stopping) return NULL;
    CFRunLoopSourceRef src = CFMachPortCreateRunLoopSource(NULL, g_tap, 0);
    g_keys_loop = CFRunLoopGetCurrent();
    CFRunLoopAddSource(g_keys_loop, src, kCFRunLoopCommonModes);
    while (!g_stopping) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1.0, false);
    CFRelease(src);
    CFRelease(g_tap);
    return NULL;
}

void sys_shortcuts(void) {}
uint32_t dict_trusted(void) { return AXIsProcessTrusted(); }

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
    return true;
}

void sys_stop(void) {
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

bool sys_mic_open(const char *name) {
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

// ---- Typing into other apps ----

void dict_copy(const uint8_t *text, size_t len) {
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:text_of(text, len) forType:NSPasteboardTypeString];
}

static bool can_type(void) {
    NSRunningApplication *app = NSWorkspace.sharedWorkspace.frontmostApplication;
    if (!app || app.processIdentifier == getpid() || !AXIsProcessTrusted()) return false;
    AXUIElementRef all = AXUIElementCreateSystemWide();
    CFTypeRef el = NULL, role = NULL;
    bool ok = true; // apps that don't say what has the focus get the benefit of the doubt
    AXUIElementSetMessagingTimeout(all, 0.3f);
    if (AXUIElementCopyAttributeValue(all, kAXFocusedUIElementAttribute, &el) == kAXErrorSuccess && el) {
        if (AXUIElementCopyAttributeValue(el, kAXRoleAttribute, &role) == kAXErrorSuccess && role)
            ok = ![@[ @"AXButton", @"AXImage", @"AXCheckBox", @"AXRadioButton", @"AXMenuItem", @"AXList", @"AXOutline", @"AXTable" ] containsObject:(__bridge NSString *)role];
    }
    if (role) CFRelease(role);
    if (el) CFRelease(el);
    CFRelease(all);
    return ok;
}

static void press(CGKeyCode key, CGEventFlags flags, const UniChar *text, NSUInteger n) {
    CGEventSourceRef src = CGEventSourceCreate(kCGEventSourceStatePrivate);
    for (int d = 1; d >= 0; d--) {
        CGEventRef e = CGEventCreateKeyboardEvent(src, key, d);
        if (n) CGEventKeyboardSetUnicodeString(e, n, text);
        CGEventSetFlags(e, flags);
        CGEventSetIntegerValueField(e, kCGEventSourceUserData, OURS);
        CGEventPost(kCGSessionEventTap, e);
        CFRelease(e);
    }
    CFRelease(src);
}

uint32_t dict_insert(const uint8_t *text, size_t len) {
    if (!len) return 1;
    if (!can_type()) { dict_copy(text, len); return 0; }
    for (int i = 0; i < 60 && dict_keys_down(); i++) usleep(10000);
    NSString *s = text_of(text, len);
    if ([s containsString:@"\n"]) { // Return would send a half-written message in a chat
        dict_copy(text, len);
        press(kVK_ANSI_V, kCGEventFlagMaskCommand, NULL, 0);
        return 1;
    }
    for (NSUInteger at = 0; at < s.length;) {
        NSRange r = [s rangeOfComposedCharacterSequencesForRange:NSMakeRange(at, MIN((NSUInteger)16, s.length - at))];
        if (r.length > 20) r.length = MIN(r.length, (NSUInteger)20);
        UniChar part[20];
        [s getCharacters:part range:r];
        press(0, 0, part, r.length);
        usleep(2000);
        at = NSMaxRange(r);
    }
    return 1;
}

uint64_t dict_front_app(uint8_t *out, size_t cap) { return give(NSWorkspace.sharedWorkspace.frontmostApplication.localizedName ?: @"", out, cap); }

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

void dict_screen(int32_t *w, int32_t *h) {
    NSScreen *s = NSScreen.screens.firstObject;
    *w = (int32_t)NSMaxX(s.visibleFrame);
    *h = (int32_t)(s.frame.size.height - s.visibleFrame.origin.y);
}

void dict_pointer(int32_t *x, int32_t *y) {
    NSPoint p = NSEvent.mouseLocation;
    *x = (int32_t)p.x;
    *y = (int32_t)(NSScreen.screens.firstObject.frame.size.height - p.y);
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
