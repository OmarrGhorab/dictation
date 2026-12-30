// macOS: getting words into the text box where dictation started, wherever the person has gone since.
// A plain Mac text box takes words while it is in the back. Any other one gets the focus back for a moment.
// It all happens on a queue of its own, because asking other apps about their text boxes takes a while.
#include "mac.h"
#include <pthread.h>
#include <string.h>
#include <unistd.h>

// A text box, and what it takes to find it again. The parts of other apps are AXUIElements.
@interface Aim : NSObject {
@public
    pid_t pid;
    id app, window, box, tab, bar; // the browser's tab and address bar too. No box: the app doesn't say
    NSString *role, *name, *page;  // on a web page: its address and what the box is called
    CFRange caret;                 // where the cursor was last seen in it
    bool has_caret, web, left;     // left: the person has been somewhere else since
    CGRect at;
}
@end
@implementation Aim
@end

// How long to look for the open tab. A browser that has just opened on a busy computer is slow to answer, and without
// its tab a box can't be found again. A large window that isn't a browser's is not worth as much.
static const double BROWSER_S = 3, OTHER_S = 0.3;

static dispatch_queue_t g_queue;
static pthread_mutex_t g_app_lock = PTHREAD_MUTEX_INITIALIZER;
static NSString *g_app = @""; // guarded by g_app_lock
static volatile bool g_away;

// The rest belongs to the queue.
static Aim *g_aim;
static bool g_aiming;
static unsigned g_round;

// ---- Asking about one element ----

static id get(id el, CFStringRef what) {
    CFTypeRef v = NULL;
    return el && AXUIElementCopyAttributeValue((__bridge AXUIElementRef)el, what, &v) == kAXErrorSuccess ? CFBridgingRelease(v) : nil;
}

static bool set(id el, CFStringRef what, id value) { return el && AXUIElementSetAttributeValue((__bridge AXUIElementRef)el, what, (__bridge CFTypeRef)value) == kAXErrorSuccess; }

static bool can_set(id el, CFStringRef what) {
    Boolean yes = false;
    return el && AXUIElementIsAttributeSettable((__bridge AXUIElementRef)el, what, &yes) == kAXErrorSuccess && yes;
}

static NSString *text(id el, CFStringRef what) { id v = get(el, what); return [v isKindOfClass:NSString.class] ? v : nil; }
static bool is_on(id el, CFStringRef what) { id v = get(el, what); return [v isKindOfClass:NSNumber.class] && [v boolValue]; }
static bool same(id a, id b) { return a && b && CFEqual((__bridge CFTypeRef)a, (__bridge CFTypeRef)b); }
static bool is_one_of(NSString *role, NSArray *all) { return role && [all containsObject:role]; }

static bool is_gone(id el) {
    CFTypeRef v = NULL;
    AXError e = AXUIElementCopyAttributeValue((__bridge AXUIElementRef)el, kAXRoleAttribute, &v);
    if (v) CFRelease(v);
    return e == kAXErrorInvalidUIElement;
}

static bool range_of(id el, CFRange *out) {
    id v = get(el, kAXSelectedTextRangeAttribute);
    return v && CFGetTypeID((__bridge CFTypeRef)v) == AXValueGetTypeID() && AXValueGetValue((__bridge AXValueRef)v, kAXValueTypeCFRange, out);
}

static CGRect frame_of(id el) {
    CGRect r = CGRectNull;
    id v = get(el, CFSTR("AXFrame"));
    if (v && CFGetTypeID((__bridge CFTypeRef)v) == AXValueGetTypeID()) AXValueGetValue((__bridge AXValueRef)v, kAXValueTypeCGRect, &r);
    return r;
}

static NSString *name_of(id el) {
    return [NSString stringWithFormat:@"%@|%@|%@", text(el, kAXTitleAttribute) ?: @"", text(el, kAXDescriptionAttribute) ?: @"", text(el, kAXPlaceholderValueAttribute) ?: @""];
}

// The whole page an element is on, not only the frame around it. Nil outside of web pages.
static id page_around(id el) {
    id page = nil;
    for (int up = 0; el && up < 200; up++, el = get(el, kAXParentAttribute)) {
        NSString *role = text(el, kAXRoleAttribute);
        if ([role isEqualToString:@"AXWebArea"]) page = el;
        if ([role isEqualToString:(__bridge NSString *)kAXWindowRole]) break;
    }
    return page;
}

// What the address bar says. A window without one says it in the page itself, but Chrome is slow to correct that.
static NSString *address_of(id page, id bar) {
    id v = text(bar, kAXValueAttribute) ?: get(page, CFSTR("AXURL"));
    NSString *s = [v isKindOfClass:NSURL.class] ? [v absoluteString] : [v isKindOfClass:NSString.class] ? v : nil;
    // Mail opens and closes under a letter that is being written, and only the end of the address changes.
    if ([s containsString:@"mail.google.com/"]) s = [s componentsSeparatedByString:@"#"].firstObject;
    return s;
}

static enum { NO_TEXT, MAY_TAKE_TEXT, TAKES_TEXT } takes_text(id el, bool web) {
    NSString *role = text(el, kAXRoleAttribute);
    bool box = is_one_of(role, @[ @"AXTextField", @"AXTextArea", @"AXComboBox", @"AXSearchField" ]);
    // Web pages say exactly which of their parts take text. That goes for apps made of web pages too.
    if (web) return can_set(el, kAXValueAttribute) && (box || get(el, CFSTR("AXHighestEditableAncestor"))) ? TAKES_TEXT : NO_TEXT;
    if (box) return TAKES_TEXT;
    return is_one_of(role, @[ @"AXButton", @"AXImage", @"AXCheckBox", @"AXRadioButton", @"AXMenuItem", @"AXMenu", @"AXMenuBar", @"AXPopUpButton", @"AXList", @"AXOutline",
        @"AXTable", @"AXBrowser", @"AXRow", @"AXCell", @"AXLink", @"AXSlider", @"AXTabGroup", @"AXToolbar", @"AXWebArea" ]) ? NO_TEXT : MAY_TAKE_TEXT; // the benefit of the doubt
}

static bool is_tab(id el, NSString *role) {
    return [role isEqualToString:@"AXRadioButton"] && ([text(el, kAXSubroleAttribute) isEqualToString:@"AXTabButton"] || [text(get(el, kAXParentAttribute), kAXRoleAttribute) isEqualToString:@"AXTabGroup"]);
}

static bool is_chosen(id tab) { return is_on(tab, kAXValueAttribute) || is_on(tab, kAXSelectedAttribute); }
static void choose(id tab) { if (tab) AXUIElementPerformAction((__bridge AXUIElementRef)tab, kAXPressAction); }

static bool is_address_bar(id el, NSString *role) {
    if (![role isEqualToString:@"AXTextField"] || [text(el, kAXSubroleAttribute) isEqualToString:@"AXSearchField"]) return false;
    for (int up = 0; el && up < 6; up++, el = get(el, kAXParentAttribute)) if ([text(el, kAXRoleAttribute) isEqualToString:@"AXToolbar"]) return true;
    return false;
}

// The tab a window shows now, and its address bar if `bar` is given.
// Looks at the window's own parts, level by level, and never inside a page.
static id open_tab(id window, id __strong *bar, double seconds) {
    id found = nil;
    NSMutableArray *line = [NSMutableArray new];
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:seconds];
    if (window) [line addObject:window];
    for (NSUInteger at = 0; at < line.count && at < 400 && (!found || (bar && !*bar)) && end.timeIntervalSinceNow > 0; at++) {
        id kids = get(line[at], kAXChildrenAttribute);
        if (![kids isKindOfClass:NSArray.class]) continue;
        for (id kid in kids) {
            NSString *role = text(kid, kAXRoleAttribute);
            if (is_tab(kid, role)) { if (!found && is_chosen(kid)) found = kid; continue; }
            if (bar && !*bar && is_address_bar(kid, role)) *bar = kid;
            if (!is_one_of(role, @[ @"AXWebArea", @"AXButton", @"AXStaticText", @"AXTextArea", @"AXTextField", @"AXImage", @"AXRow" ])) [line addObject:kid];
        }
    }
    return found;
}

// ---- Remembering a box ----

static pid_t front_pid(void) { return NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier; }

// Apps made of web pages describe their text boxes only when somebody asks, and take a moment to do it.
static id wake(pid_t pid) {
    id app = CFBridgingRelease(AXUIElementCreateApplication(pid));
    set(app, CFSTR("AXManualAccessibility"), @YES);
    return app;
}

static void see_caret(Aim *a) { a->has_caret = range_of(a->box, &a->caret); }

// The text box that has the focus now. Nil when nothing that takes text has it.
static Aim *look(void) {
    pid_t pid = front_pid();
    if (pid <= 0 || pid == getpid() || !AXIsProcessTrusted()) return nil;
    Aim *a = [Aim new];
    a->pid = pid;
    a->app = wake(pid);
    a->box = get(a->app, kAXFocusedUIElementAttribute);
    a->window = get(a->app, kAXFocusedWindowAttribute);
    id page = page_around(a->box), bar = nil;
    if (a->box && takes_text(a->box, page != nil) == NO_TEXT) return nil;
    a->tab = open_tab(a->window, &bar, page || !a->box ? BROWSER_S : OTHER_S);
    a->bar = bar;
    if (page || (!a->box && bar)) a->page = address_of(page, bar);
    if (!a->box) return a->window ? a : nil;
    a->web = page != nil;
    a->role = text(a->box, kAXRoleAttribute);
    a->at = frame_of(a->box);
    if (page) a->name = name_of(a->box);
    see_caret(a);
    return a;
}

// Pages that redraw themselves replace a box with one just like it. Without an address to tell that it is still
// the same page, that only counts for a person who has been there all the time.
static bool is_twin(const Aim *a, id el) {
    if (!a->page || (a->left && !a->bar) || !same(get(a->app, kAXFocusedWindowAttribute), a->window) || !is_gone(a->box) || ![text(el, kAXRoleAttribute) isEqualToString:a->role] || ![name_of(el) isEqualToString:a->name]) return false;
    CGRect r = frame_of(el);
    return !CGRectIsNull(r) && fabs(CGRectGetMinX(r) - CGRectGetMinX(a->at)) < 40 && fabs(CGRectGetMaxX(r) - CGRectGetMaxX(a->at)) < 40;
}

// Whether the box has the focus.
static bool there(Aim *a) {
    if (front_pid() != a->pid) return false;
    if (!a->box) return same(get(a->app, kAXFocusedWindowAttribute), a->window) && (!a->tab || is_chosen(a->tab));
    id now = get(a->app, kAXFocusedUIElementAttribute);
    if (same(now, a->box)) return true;
    if (!now || !is_twin(a, now)) return false;
    a->box = now;
    return true;
}

static bool wait_there(Aim *a, int ms) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:ms / 1000.0];
    do { if (there(a)) return true; usleep(8000); } while (end.timeIntervalSinceNow > 0);
    return false;
}

// Chat apps show another conversation in the same box. The page's address or the box's name tells.
static bool same_page(const Aim *a) {
    if (!a->page) return true;
    return [address_of(page_around(a->box), a->bar) isEqualToString:a->page] && (!a->box || [name_of(a->box) isEqualToString:a->name]);
}

// Whether what has the focus now can have the words. The person is there(). A browser that has just opened doesn't say
// which box it was when dictation starts, but it does a moment later.
static bool takes_them(Aim *a) {
    if (!same_page(a)) return false;
    if (a->box) return true;
    Aim *now = look();
    if (!now || now->pid != a->pid) return false;
    if (!now->box) return true; // this app never says
    if (a->page && !now->web) return false; // the person has gone from the page to the address bar
    a->box = now->box;
    a->role = now->role;
    a->name = now->name;
    a->web = now->web;
    a->at = now->at;
    see_caret(a);
    return true;
}

// ---- Writing into it ----

static bool bring_front(pid_t pid, id app, id window) {
    if (pid == getpid()) { dispatch_async(dispatch_get_main_queue(), ^{ [NSApp activateIgnoringOtherApps:YES]; }); return true; }
    if (front_pid() != pid) {
        set(app, kAXFrontmostAttribute, @YES);
        [[NSRunningApplication runningApplicationWithProcessIdentifier:pid] activateWithOptions:0];
    }
    if (window && !same(get(app, kAXFocusedWindowAttribute), window)) {
        AXUIElementPerformAction((__bridge AXUIElementRef)window, kAXRaiseAction);
        set(window, kAXMainAttribute, @YES);
    }
    for (int i = 0; i < 150 && front_pid() != pid; i++) usleep(8000); // going to a full screen window takes a while
    return front_pid() == pid;
}

// The keys go to that one app and to no other, whatever comes to the front meanwhile.
static void press(pid_t pid, CGKeyCode key, CGEventFlags flags, const UniChar *letters, NSUInteger n) {
    CGEventSourceRef src = CGEventSourceCreate(kCGEventSourceStatePrivate);
    for (int down = 1; down >= 0; down--) {
        CGEventRef e = CGEventCreateKeyboardEvent(src, key, down);
        if (n) CGEventKeyboardSetUnicodeString(e, n, letters);
        CGEventSetFlags(e, flags);
        CGEventSetIntegerValueField(e, kCGEventSourceUserData, OURS);
        CGEventPostToPid(pid, e);
        CFRelease(e);
    }
    CFRelease(src);
}

static void type(pid_t pid, NSString *s) {
    if ([s containsString:@"\n"]) { // Return would send a half-written message in a chat
        NSData *u = [s dataUsingEncoding:NSUTF8StringEncoding];
        dict_copy(u.bytes, u.length);
        press(pid, kVK_ANSI_V, kCGEventFlagMaskCommand, NULL, 0);
        return;
    }
    for (NSUInteger at = 0; at < s.length;) {
        NSRange r = [s rangeOfComposedCharacterSequencesForRange:NSMakeRange(at, MIN((NSUInteger)16, s.length - at))];
        r.length = MIN(r.length, (NSUInteger)20); // an event holds no more
        UniChar part[20];
        [s getCharacters:part range:r];
        press(pid, 0, 0, part, r.length);
        usleep(2000);
        at = NSMaxRange(r);
    }
}

// Waits until the words are in the box. Leaving earlier would take the last of them along.
static void wait_landed(const Aim *a, NSString *s) {
    NSString *tail = s.length > 12 ? [s substringFromIndex:s.length - 12] : s, *value = text(a->box, kAXValueAttribute);
    if (!value || [s containsString:@"\n"]) { usleep(150000 + (useconds_t)s.length * 1000); return; }
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:0.4 + s.length * 0.004];
    while (![value containsString:tail] && end.timeIntervalSinceNow > 0) { usleep(10000); value = text(a->box, kAXValueAttribute); }
}

static long letters_in(id el) {
    id n = get(el, kAXNumberOfCharactersAttribute);
    return [n isKindOfClass:NSNumber.class] ? [n longValue] : -1;
}

// The Mac's own text boxes take words without having the focus.
static bool write_behind(const Aim *a, NSString *s) {
    long before = letters_in(a->box);
    CFRange at;
    if (!a->box || a->web || before < 0 || !range_of(a->box, &at) || !can_set(a->box, kAXSelectedTextAttribute) || !set(a->box, kAXSelectedTextAttribute, s)) return false;
    for (int i = 0; i < 30; i++, usleep(10000)) if (letters_in(a->box) != before) return true;
    return false;
}

// Some boxes put the cursor at their start when they get the focus back. It belongs where it was.
static void fix_caret(const Aim *a) {
    CFRange now;
    if (!a->has_caret || !range_of(a->box, &now) || now.location >= a->caret.location) return;
    CFRange was = a->caret;
    id v = CFBridgingRelease(AXValueCreate(kAXValueTypeCFRange, &was));
    set(a->box, kAXSelectedTextRangeAttribute, v);
}

// Gives the focus back to the person's box, and waits until it is there. A busy browser takes its time, and the
// person's next key goes to whatever has the focus by then.
static void focus_back(id app, id box) {
    set(box, kAXFocusedAttribute, @YES);
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:0.5];
    while (!same(get(app, kAXFocusedUIElementAttribute), box) && end.timeIntervalSinceNow > 0) usleep(8000);
}

static void let_go_of_keys(void) { for (int i = 0; i < 60 && dict_keys_down(); i++) usleep(10000); }

// Goes to the box, writes, and brings the person back to where they were.
static int visit(Aim *a, NSString *s) {
    pid_t was = front_pid();
    id was_app = was > 0 && was != getpid() ? CFBridgingRelease(AXUIElementCreateApplication(was)) : nil;
    id was_window = get(was_app, kAXFocusedWindowAttribute), was_box = was == a->pid ? get(was_app, kAXFocusedUIElementAttribute) : nil, was_tab = nil;
    bool folded = is_on(a->window, kAXMinimizedAttribute), hidden = is_on(a->app, kAXHiddenAttribute), typed = false;
    let_go_of_keys();
    keep_keys_back(true);
    if (hidden) set(a->app, kAXHiddenAttribute, @NO);
    if (folded) set(a->window, kAXMinimizedAttribute, @NO);
    bool ok = bring_front(a->pid, a->app, a->window);
    if (ok && a->tab && !is_chosen(a->tab)) { was_tab = open_tab(a->window, NULL, BROWSER_S); choose(a->tab); }
    if (ok && !wait_there(a, was_tab ? 250 : 40)) {
        set(a->box, kAXFocusedAttribute, @YES);
        ok = wait_there(a, 500);
    }
    if (ok && takes_them(a)) {
        fix_caret(a);
        type(a->pid, s);
        wait_landed(a, s);
        typed = true;
    }
    if (was_tab) choose(was_tab);
    if (folded) set(a->window, kAXMinimizedAttribute, @YES);
    if (hidden) set(a->app, kAXHiddenAttribute, @YES);
    if (was > 0 && (was != a->pid || !same(was_window, a->window))) bring_front(was, was_app, was_window);
    if (was_box && !same(was_box, a->box)) focus_back(was_app, was_box);
    keep_keys_back(false);
    return typed ? DICT_TYPED : DICT_BOX_GONE;
}

static int insert(NSString *s) {
    if (!g_aim && !(g_aim = look())) return DICT_NO_BOX;
    if (there(g_aim) && takes_them(g_aim)) {
        let_go_of_keys();
        type(g_aim->pid, s);
        return DICT_TYPED;
    }
    if (![NSRunningApplication runningApplicationWithProcessIdentifier:g_aim->pid] || (g_aim->window && is_gone(g_aim->window))) return DICT_BOX_GONE;
    return write_behind(g_aim, s) ? DICT_TYPED : visit(g_aim, s);
}

// ---- The queue ----

// Says which app the box is in, or that there is none yet.
static void tell_app(pid_t pid) {
    NSString *name = pid > 0 ? [NSRunningApplication runningApplicationWithProcessIdentifier:pid].localizedName : nil;
    pthread_mutex_lock(&g_app_lock);
    g_app = name ?: @"";
    pthread_mutex_unlock(&g_app_lock);
    g_away = false;
}

static void drop(void) { g_aiming = false; g_aim = nil; }

static void follow(void) {
    if (!g_aim) {
        g_aim = look();
        if (g_aim) tell_app(g_aim->pid);
        return;
    }
    bool here = there(g_aim);
    g_away = !here;
    if (!here) g_aim->left = true;
    else if (g_aim->box) see_caret(g_aim);
    else if (!g_aim->left) takes_them(g_aim);
}

static void follow_on(unsigned round) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 150 * NSEC_PER_MSEC), g_queue, ^{
        if (!g_aiming || round != g_round) return;
        follow();
        follow_on(round);
    });
}

void aim_warm(void) { dispatch_async(g_queue, ^{ pid_t pid = front_pid(); if (pid > 0 && pid != getpid()) wake(pid); }); }

void aim_start(void) {
    g_queue = dispatch_queue_create("dictation.aim", DISPATCH_QUEUE_SERIAL);
    id all = CFBridgingRelease(AXUIElementCreateSystemWide());
    AXUIElementSetMessagingTimeout((__bridge AXUIElementRef)all, 0.6f); // for every app
    [NSWorkspace.sharedWorkspace.notificationCenter addObserverForName:NSWorkspaceDidActivateApplicationNotification object:nil queue:nil usingBlock:^(NSNotification *n) { (void)n; aim_warm(); }];
}

void aim_stop(void) {
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_async(g_queue, ^{ drop(); dispatch_semaphore_signal(done); });
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
}

void dict_aim(void) { dispatch_async(g_queue, ^{ drop(); tell_app(0); g_aiming = true; follow(); follow_on(++g_round); }); }
void dict_aim_drop(void) { dispatch_async(g_queue, ^{ drop(); tell_app(0); }); }
uint32_t dict_aim_away(void) { return g_away; }

void dict_insert(const uint8_t *utf8, size_t len) {
    NSString *s = text_of(utf8, len);
    if (!s.length) return;
    dispatch_async(g_queue, ^{
        int how = insert(s);
        if (how != DICT_TYPED) { NSData *u = [s dataUsingEncoding:NSUTF8StringEncoding]; dict_copy(u.bytes, u.length); }
        tell_app(how == DICT_TYPED ? g_aim->pid : 0);
        drop();
        dict_post(DICT_EV_TYPED, how, 0);
    });
}

uint64_t dict_aim_app(uint8_t *out, size_t cap) {
    pthread_mutex_lock(&g_app_lock);
    NSString *name = g_app;
    pthread_mutex_unlock(&g_app_lock);
    return give(name, out, cap);
}
