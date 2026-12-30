// Runs the app's Mac layer without its window, driven by lines on standard input. Used by aim_test.py.
// It also presses keys and clicks for the test, because Python can't do that on a Mac.
#include "../../app/platform/native/mac_aim.m"
#include <stdio.h>
#include <stdlib.h>

struct dict_chord g_chords[DICT_KEYS];
volatile uint32_t g_keys_on = 1;

bool sys_start(void);
void sys_stop(void);
void dict_audio(const float *pcm, size_t n) { (void)pcm; (void)n; } // what the app itself has and this program doesn't need

static pthread_mutex_t g_say = PTHREAD_MUTEX_INITIALIZER;

static void say(NSString *f, ...) {
    va_list a;
    va_start(a, f);
    NSString *s = [[[NSString alloc] initWithFormat:f arguments:a] stringByReplacingOccurrencesOfString:@"\n" withString:@" "];
    va_end(a);
    pthread_mutex_lock(&g_say);
    printf("%s\n", s.UTF8String);
    fflush(stdout);
    pthread_mutex_unlock(&g_say);
}

void dict_post(uint32_t kind, int32_t a, int32_t b) { say(@"event %u %d %d", kind, a, b); }

// Tells everything about what has the focus, to see how an app describes its text boxes.
static void tell(void) {
    pid_t pid = front_pid();
    id app = wake(pid), el = get(app, kAXFocusedUIElementAttribute), page = page_around(el);
    id bar = nil, tab = open_tab(get(app, kAXFocusedWindowAttribute), &bar, BROWSER_S);
    if (!el) { say(@"focus none pid=%d trusted=%d role=%@", pid, AXIsProcessTrusted(), text(app, kAXRoleAttribute)); return; }
    say(@"focus pid=%d role=%@ name=[%@] value=%@ settable=%d editable=%d web=%d takes=%d page=%@ tab=[%@] bar=[%@]", pid, text(el, kAXRoleAttribute), name_of(el), text(el, kAXValueAttribute),
        can_set(el, kAXValueAttribute), get(el, CFSTR("AXHighestEditableAncestor")) != nil, page != nil, takes_text(el, page != nil), address_of(page, nil), text(tab, kAXTitleAttribute), text(bar, kAXValueAttribute));
}

// Tells what the app remembers about the box it is locked onto.
static void tell_lock(void) {
    Aim *a = g_aim;
    if (!a) { say(@"lock none"); return; }
    say(@"lock box=%d tab=%d bar=%d left=%d name=[%@] page=[%@]", a->box != nil, a->tab != nil, a->bar != nil, a->left, a->name, a->page);
}

// What a keyboard says with every key and click: the modifiers that are down, and on which side.
static CGEventFlags g_flags;
static void act(CGEventRef e) { CGEventSetFlags(e, g_flags | kCGEventFlagMaskNonCoalesced); CGEventPost(kCGHIDEventTap, e); CFRelease(e); }

static void hands(const char *what, int a, int b) {
    static CGEventSourceRef src;
    if (!src) src = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    static const struct { int key; CGEventFlags flags; } mods[] = { { kVK_Control, 0x1 | kCGEventFlagMaskControl }, { kVK_RightControl, 0x2000 | kCGEventFlagMaskControl },
        { kVK_Option, 0x20 | kCGEventFlagMaskAlternate }, { kVK_RightOption, 0x40 | kCGEventFlagMaskAlternate }, { kVK_Shift, 0x2 | kCGEventFlagMaskShift }, { kVK_Command, 0x8 | kCGEventFlagMaskCommand } };
    for (size_t i = 0; !strcmp(what, "key") && i < sizeof mods / sizeof *mods; i++) if (mods[i].key == a) g_flags = b ? g_flags | mods[i].flags : g_flags & ~mods[i].flags;
    if (!strcmp(what, "key")) { act(CGEventCreateKeyboardEvent(src, (CGKeyCode)a, b)); return; }
    CGPoint at = CGPointMake(a, b);
    act(CGEventCreateMouseEvent(src, kCGEventMouseMoved, at, 0));
    usleep(20000);
    act(CGEventCreateMouseEvent(src, kCGEventLeftMouseDown, at, 0));
    usleep(20000);
    act(CGEventCreateMouseEvent(src, kCGEventLeftMouseUp, at, 0));
}

static id window_of(int pid) {
    id app = CFBridgingRelease(AXUIElementCreateApplication(pid)), w = get(app, kAXFocusedWindowAttribute);
    return w ?: [get(app, kAXWindowsAttribute) firstObject];
}

static void *listen_to_lines(void *arg) {
    (void)arg;
    char line[4000];
    say(@"ready");
    while (fgets(line, sizeof line, stdin)) { @autoreleasepool {
        line[strcspn(line, "\n")] = 0;
        char *rest = strchr(line, ' ');
        if (rest) *rest++ = 0;
        int a = 0, b = 0, c = 0;
        if (rest) sscanf(rest, "%d %d %d", &a, &b, &c);
        if (!strcmp(line, "focus")) dispatch_sync(g_queue, ^{ tell(); });
        else if (!strcmp(line, "lock")) dispatch_sync(g_queue, ^{ tell_lock(); });
        else if (!strcmp(line, "aim")) dict_aim();
        else if (!strcmp(line, "drop")) dict_aim_drop();
        else if (!strcmp(line, "insert") && rest) { for (char *p = rest; *p; p++) if (*p == '|') *p = '\n'; dict_insert((const uint8_t *)rest, strlen(rest)); }
        else if (!strcmp(line, "state")) { uint8_t app[300] = { 0 }; dict_aim_app(app, 299); say(@"state away=%u app=%s", dict_aim_away(), app); }
        else if (!strcmp(line, "chord")) { g_chords[a].mods = (uint32_t)b; g_chords[a].key = (uint32_t)c; }
        else if (!strcmp(line, "record")) dict_record((uint32_t)a);
        else if (!strcmp(line, "held")) say(@"held %u", dict_keys_down());
        else if (!strcmp(line, "key") || !strcmp(line, "click")) hands(line, a, b);
        else if (!strcmp(line, "front")) say(@"front %d", front_pid());
        else if (!strcmp(line, "raise")) bring_front(a, CFBridgingRelease(AXUIElementCreateApplication(a)), nil);
        else if (!strcmp(line, "frame")) { CGRect r = frame_of(window_of(a)); say(@"frame %d %d", (int)CGRectGetMaxX(r), (int)CGRectGetMaxY(r)); }
        else if (!strcmp(line, "fold")) set(window_of(a), kAXMinimizedAttribute, @(b));
        else if (!strcmp(line, "folded")) say(@"folded %d", is_on(window_of(a), kAXMinimizedAttribute));
        else if (!strcmp(line, "value")) say(@"value %@", text(get(CFBridgingRelease(AXUIElementCreateApplication(a)), kAXFocusedUIElementAttribute), kAXValueAttribute));
        say(@"done");
    } }
    exit(0);
}

int main(void) {
    @autoreleasepool {
        if (!sys_start()) { say(@"failed"); return 1; }
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        pthread_t t;
        pthread_create(&t, NULL, listen_to_lines, NULL);
        [NSApp run];
    }
    return 0;
}
