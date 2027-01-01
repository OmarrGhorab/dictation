// Linux: PulseAudio (PipeWire speaks it too) for the microphone, X11 for keys and typing.
// On Wayland no app may watch keys or type into others, so there the words go to the clipboard.
// The libraries are opened at run time, so the app starts on systems that lack one of them.
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dlfcn.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <pulse/introspect.h>
#include <pulse/mainloop.h>
#include <pulse/simple.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "dict.h"
#include "unix.h"

struct dict_chord g_chords[DICT_KEYS];
volatile uint32_t g_keys_on = 1;

#define APP_TITLE "Dictation"

#define X_FNS(F) F(XOpenDisplay) F(XCloseDisplay) F(XQueryKeymap) F(XKeysymToKeycode) F(XSync) F(XFlush) F(XCreateSimpleWindow) \
    F(XSetSelectionOwner) F(XInternAtom) F(XNextEvent) F(XPending) F(XChangeProperty) F(XSendEvent) F(XGetWindowProperty) F(XFree) \
    F(XGetClassHint) F(XQueryPointer) F(XIconifyWindow) F(XSetErrorHandler) F(XQueryTree) F(XFetchName) F(XUngrabPointer) F(XGetWindowAttributes) \
    F(XGrabKeyboard) F(XUngrabKeyboard) F(XGrabKey) F(XUngrabKey) F(XkbKeycodeToKeysym) F(XGetSelectionOwner) F(XGetInputFocus)
#define DECL(n) static __typeof__(&n) p_##n;
X_FNS(DECL)
static int (*p_XTestFakeKeyEvent)(Display *, unsigned, int, unsigned long);
static void (*p_XShapeCombineRectangles)(Display *, Window, int, int, int, XRectangle *, int, int, int);

static Display *g_dpy;  // used by the interface's thread
static bool g_wayland, g_watching;
static pthread_t g_keys_thread, g_clip_thread, g_mic_thread, g_insert_thread;
static bool g_inserting;
static volatile bool g_mic_on;
static bool g_mic_started;
static char g_mic_name[256];
static pthread_mutex_t g_clip_lock = PTHREAD_MUTEX_INITIALIZER;
static char *g_clip;
static size_t g_clip_n;
static volatile unsigned g_clip_reads; // how often an app has asked for the words themselves
static int g_clip_pipe[2] = { -1, -1 };

static int ignore_error(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }
static void nap(int ms) { struct timespec t = { ms / 1000, (ms % 1000) * 1000000L }; nanosleep(&t, NULL); }

static bool load_x(void) {
    void *x = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL), *t = dlopen("libXtst.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (!x) return false;
#define LOAD(n) if (!(p_##n = (__typeof__(p_##n))dlsym(x, #n))) return false;
    X_FNS(LOAD)
    if (t) p_XTestFakeKeyEvent = (__typeof__(p_XTestFakeKeyEvent))dlsym(t, "XTestFakeKeyEvent");
    void *e = dlopen("libXext.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (e) p_XShapeCombineRectangles = (__typeof__(p_XShapeCombineRectangles))dlsym(e, "XShapeCombineRectangles");
    return true;
}

// ---- Keys ----

enum { LOOK_MS = 12 };
static volatile bool g_record;
static volatile bool g_typing; // the keys that move now are this app's own

// Windows' numbers for keys, which the app uses everywhere, and what X11 calls the same keys.
static const struct { uint32_t vk; KeySym sym; } KEYS[] = {
    { 0x08, XK_BackSpace }, { 0x09, XK_Tab }, { 0x0D, XK_Return }, { 0x13, XK_Pause }, { 0x14, XK_Caps_Lock }, { 0x1B, XK_Escape }, { 0x20, XK_space },
    { 0x21, XK_Page_Up }, { 0x22, XK_Page_Down }, { 0x23, XK_End }, { 0x24, XK_Home }, { 0x25, XK_Left }, { 0x26, XK_Up }, { 0x27, XK_Right }, { 0x28, XK_Down },
    { 0x2C, XK_Print }, { 0x2D, XK_Insert }, { 0x2E, XK_Delete }, { 0x5C, XK_Super_R }, { 0x5D, XK_Menu }, { 0x6A, XK_KP_Multiply }, { 0x6B, XK_KP_Add },
    { 0x6D, XK_KP_Subtract }, { 0x6E, XK_KP_Decimal }, { 0x6F, XK_KP_Divide }, { 0x91, XK_Scroll_Lock }, { 0xA1, XK_Shift_R }, { 0xA3, XK_Control_R },
    { 0xA5, XK_Alt_R }, { 0xA5, XK_ISO_Level3_Shift }, { 0xBA, XK_semicolon }, { 0xBB, XK_equal }, { 0xBC, XK_comma }, { 0xBD, XK_minus }, { 0xBE, XK_period },
    { 0xBF, XK_slash }, { 0xC0, XK_grave }, { 0xDB, XK_bracketleft }, { 0xDC, XK_backslash }, { 0xDD, XK_bracketright }, { 0xDE, XK_apostrophe },
};
enum { KEYS_N = sizeof KEYS / sizeof KEYS[0] };

static bool held(const char *map, unsigned k) { return k && (map[k / 8] >> (k % 8)) & 1; }

// The keys on this keyboard that have a number. Returns how many.
static int keys_of(Display *d, uint32_t vk, KeyCode out[2]) {
    KeySym sym = vk >= 'A' && vk <= 'Z' ? XK_a + (vk - 'A') : vk >= '0' && vk <= '9' ? XK_0 + (vk - '0') : vk >= 0x60 && vk <= 0x69 ? XK_KP_0 + (vk - 0x60) : vk >= 0x70 && vk <= 0x87 ? XK_F1 + (vk - 0x70) : 0;
    int n = 0;
    if (sym) { out[0] = p_XKeysymToKeycode(d, sym); return out[0] != 0; }
    for (int i = 0; i < KEYS_N && n < 2; i++) if (KEYS[i].vk == vk && (out[n] = p_XKeysymToKeycode(d, KEYS[i].sym))) n++;
    return n;
}

static bool key_held(Display *d, const char *map, uint32_t vk) {
    KeyCode k[2];
    for (int i = keys_of(d, vk, k); i > 0; i--) if (held(map, k[i - 1])) return true;
    return false;
}

// The key's number, whichever of the person's keyboard layouts is on. 0xFF: one the app has no name for.
static uint32_t vk_of(Display *d, KeyCode k) {
    KeySym pad = p_XkbKeycodeToKeysym(d, k, 0, 1);
    if (pad >= XK_KP_0 && pad <= XK_KP_9) return 0x60 + (uint32_t)(pad - XK_KP_0);
    for (unsigned layout = 0; layout < 4; layout++) {
        KeySym s = p_XkbKeycodeToKeysym(d, k, layout, 0);
        if (s >= XK_a && s <= XK_z) return 'A' + (uint32_t)(s - XK_a);
        if (s >= XK_0 && s <= XK_9) return '0' + (uint32_t)(s - XK_0);
        if (s >= XK_F1 && s <= XK_F24) return 0x70 + (uint32_t)(s - XK_F1);
        for (int i = 0; i < KEYS_N; i++) if (KEYS[i].sym == s) return KEYS[i].vk;
    }
    return 0xFF;
}

// The two of each kind stand side by side, in the order of DICT_CTRL, DICT_ALT, DICT_SHIFT and DICT_META.
static const struct { KeySym sym; uint32_t mod, right; } MODS[] = {
    { XK_Control_L, DICT_CTRL, 0 }, { XK_Control_R, DICT_CTRL, 0xA3 }, { XK_Alt_L, DICT_ALT, 0 }, { XK_Meta_L, DICT_ALT, 0 }, { XK_Alt_R, DICT_ALT, 0xA5 },
    { XK_ISO_Level3_Shift, DICT_ALT, 0xA5 }, { XK_Shift_L, DICT_SHIFT, 0 }, { XK_Shift_R, DICT_SHIFT, 0xA1 }, { XK_Super_L, DICT_META, 0 }, { XK_Super_R, DICT_META, 0x5C },
};
enum { MODS_N = sizeof MODS / sizeof MODS[0] };

static uint32_t mods_of(Display *d, const char *map) {
    uint32_t m = 0;
    for (int i = 0; i < MODS_N; i++) if (held(map, p_XKeysymToKeycode(d, MODS[i].sym))) m |= MODS[i].mod;
    return m;
}

// A key that is down now, was not down in `before`, and is no modifier. 0: none.
static KeyCode new_key(Display *d, const char *map, const char *before) {
    for (unsigned k = 8; k < 256; k++) {
        bool mod = false;
        if (!held(map, k) || held(before, k)) continue;
        for (int i = 0; i < MODS_N && !mod; i++) mod = p_XKeysymToKeycode(d, MODS[i].sym) == k;
        if (!mod) return (KeyCode)k;
    }
    return 0;
}

static KeyCode other_key(Display *d, const char *map) { static const char NONE[32]; return new_key(d, map, NONE); }

static uint32_t keys_down(Display *d) {
    char map[32] = { 0 };
    if (!d) return 0;
    p_XQueryKeymap(d, map);
    return mods_of(d, map);
}

uint32_t dict_keys_down(void) { return keys_down(g_dpy); }

// Takes the keyboard to itself while a new shortcut is pressed. False when that is over and every key is up again.
static bool record(Display *d, const char *map) {
    static bool grabbed;
    static uint32_t was, most, right;
    static KeyCode used;
    uint32_t mods = mods_of(d, map);
    KeyCode key = other_key(d, map);
    if (!g_record) {
        if (grabbed && !mods && !key) { p_XUngrabKeyboard(d, CurrentTime); p_XFlush(d); grabbed = false; }
        was = most = 0;
        return grabbed;
    }
    if (!grabbed) grabbed = p_XGrabKeyboard(d, DefaultRootWindow(d), False, GrabModeAsync, GrabModeAsync, CurrentTime) == GrabSuccess;
    if (key != used) used = 0;
    if (key && !used) {
        used = key;
        most = 0;
        was = mods;
        g_record = false;
        dict_post(DICT_EV_CHORD, (int32_t)mods, (int32_t)vk_of(d, key));
        return true;
    }
    if (mods & ~was) {
        most |= mods;
        right = 0;
        for (int i = 0; i < MODS_N; i++) if (MODS[i].right && MODS[i].mod == most && held(map, p_XKeysymToKeycode(d, MODS[i].sym))) right = MODS[i].right;
    }
    if (mods != was) dict_post(DICT_EV_CHORD_PART, (int32_t)mods, 0);
    was = mods;
    if (!mods && most) { // every key is up again, so the modifiers alone are the shortcut
        g_record = false;
        dict_post(DICT_EV_CHORD, right ? 0 : (int32_t)most, (int32_t)right);
        most = 0;
    }
    return true;
}

static void follow(Display *d);

// Asks for the keys of the shortcuts, so that no other app gets them. Looking at the keyboard would not prevent that.
static void claim(Display *d, int talking) {
    static struct dict_chord had[DICT_KEYS];
    static const unsigned LOCKS[4] = { 0, LockMask, Mod2Mask, LockMask | Mod2Mask }; // Caps Lock and Num Lock change nothing
    static bool any;
    static int was = -1;
    bool on = g_keys_on && !g_typing;
    Window root = DefaultRootWindow(d);
    if (any == on && was == talking && (!on || !memcmp(had, g_chords, sizeof had))) return;
    memcpy(had, g_chords, sizeof had);
    any = on;
    was = talking;
    p_XUngrabKey(d, AnyKey, AnyModifier, root);
    for (int i = 0; on && i < DICT_KEYS; i++) {
        KeyCode k[2];
        if (!had[i].key || chord_side(had[i].key)) continue;
        uint32_t mods = had[i].mods | (i == DICT_KEY_CANCEL && talking >= 0 ? chord_mods(talking) : 0);
        unsigned mask = (mods & DICT_CTRL ? ControlMask : 0) | (mods & DICT_ALT ? Mod1Mask : 0) | (mods & DICT_SHIFT ? ShiftMask : 0) | (mods & DICT_META ? Mod4Mask : 0);
        for (int n = keys_of(d, had[i].key, k); n > 0; n--)
            for (int l = 0; l < 4; l++) p_XGrabKey(d, k[n - 1], mask | LOCKS[l], root, False, GrabModeAsync, GrabModeAsync);
    }
    p_XFlush(d);
}

static bool button_down(Display *d) {
    Window r, c;
    int x, y, wx, wy;
    unsigned mask = 0;
    p_XQueryPointer(d, DefaultRootWindow(d), &r, &c, &x, &y, &wx, &wy, &mask);
    return mask & (Button1Mask | Button2Mask | Button3Mask | Button4Mask | Button5Mask);
}

static void *watch_keys(void *arg) {
    Display *d = arg;
    int talk = -1, tap = -1, since = 0, tap_since = 0; // the shortcut held to talk, and the one that counts if it is let go soon
    char map[32] = { 0 }, was[32];
    for (unsigned turn = 0; g_watching; nap(LOOK_MS), turn++) {
        if (turn % 12 == 0) follow(d);
        claim(d, talk);
        while (p_XPending(d)) { XEvent e; p_XNextEvent(d, &e); }
        memcpy(was, map, sizeof was);
        p_XQueryKeymap(d, map);
        bool recording = record(d, map);
        if (recording || !g_keys_on || g_typing) {
            if (talk >= 0 && (recording || !g_keys_on)) { dict_post(DICT_EV_KEY_UP, talk, 0); talk = -1; }
            tap = -1;
            continue;
        }
        since += LOOK_MS;
        tap_since += LOOK_MS;
        uint32_t mods = mods_of(d, map), before = mods_of(d, was) & mods, quiet = talk >= 0 ? chord_mods(talk) : 0, right = 0;
        // What went up
        if (talk >= 0 && ((mods & quiet) != quiet || (g_chords[talk].key && !key_held(d, map, g_chords[talk].key)))) { dict_post(DICT_EV_KEY_UP, talk, 0); talk = -1; }
        if (tap >= 0 && (mods & chord_mods(tap)) != chord_mods(tap)) {
            if (tap_since <= TAP_MS) dict_post(DICT_EV_KEY_DOWN, tap, 0);
            tap = -1;
        }
        // What went down
        for (int i = 0; i < MODS_N; i++) if (MODS[i].mod & mods & ~before && held(map, p_XKeysymToKeycode(d, MODS[i].sym))) right = MODS[i].right;
        KeyCode key = new_key(d, map, was);
        bool click = (tap >= 0 || (talk >= 0 && chord_is_one_mod(talk) && since <= SHORTCUT_MS)) && button_down(d);
        if (mods & ~before || key || click) tap = -1;
        int which = key ? chord_by_key(mods, quiet, vk_of(d, key)) : mods & ~before ? chord_by_mod(before, quiet, mods & ~before, right) : -1;
        // Another key or a click right after the keys to talk: it is another app's shortcut that starts with the same ones.
        bool stolen = which >= 0 ? chord_talks(which) || (key && which != DICT_KEY_HANDS_FREE && which != DICT_KEY_CANCEL)
                                 : click || (key && talk >= 0 && chord_is_mods(talk) && since <= SHORTCUT_MS);
        if (stolen && talk >= 0) { dict_post(DICT_EV_KEY_UP, talk, 1); talk = -1; }
        if (which < 0) continue;
        if (chord_talks(which)) { talk = which; since = 0; }
        else if (!key) { tap = which; tap_since = 0; continue; }
        dict_post(DICT_EV_KEY_DOWN, which, 0);
    }
    p_XCloseDisplay(d);
    return NULL;
}

void sys_shortcuts(void) {}
void dict_record(uint32_t on) { g_record = on && g_watching; }

// ---- Clipboard: on X11 the app that copied hands the text over itself ----

static void *serve_clipboard(void *arg) {
    Display *d = arg;
    Window w = p_XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
    Atom clip = p_XInternAtom(d, "CLIPBOARD", False), utf8 = p_XInternAtom(d, "UTF8_STRING", False), targets = p_XInternAtom(d, "TARGETS", False);
    struct pollfd fds[2] = { { ConnectionNumber(d), POLLIN, 0 }, { g_clip_pipe[0], POLLIN, 0 } };
    for (;;) {
        while (p_XPending(d)) {
            XEvent e;
            p_XNextEvent(d, &e);
            if (e.type != SelectionRequest) continue;
            XSelectionRequestEvent *r = &e.xselectionrequest;
            XEvent a = { .xselection = { .type = SelectionNotify, .requestor = r->requestor, .selection = r->selection, .target = r->target, .property = r->property ? r->property : r->target, .time = r->time } };
            pthread_mutex_lock(&g_clip_lock);
            if (r->target == targets) {
                Atom list[] = { targets, utf8, XA_STRING };
                p_XChangeProperty(d, r->requestor, a.xselection.property, XA_ATOM, 32, PropModeReplace, (unsigned char *)list, 3);
            } else if (r->target == utf8 || r->target == XA_STRING) {
                p_XChangeProperty(d, r->requestor, a.xselection.property, r->target, 8, PropModeReplace, (unsigned char *)g_clip, (int)g_clip_n);
                g_clip_reads++;
            } else a.xselection.property = None;
            pthread_mutex_unlock(&g_clip_lock);
            p_XSendEvent(d, r->requestor, False, 0, &a);
        }
        p_XFlush(d);
        poll(fds, 2, -1);
        if (fds[1].revents) {
            char c;
            if (read(g_clip_pipe[0], &c, 1) != 1 || c == 'q') break;
            p_XSetSelectionOwner(d, clip, w, CurrentTime);
        }
    }
    p_XCloseDisplay(d);
    return NULL;
}

void dict_copy(const uint8_t *text, size_t len) {
    pthread_mutex_lock(&g_clip_lock);
    free(g_clip);
    g_clip = malloc(len + 1);
    g_clip_n = g_clip ? len : 0;
    if (g_clip) memcpy(g_clip, text, len);
    pthread_mutex_unlock(&g_clip_lock);
    if (g_clip_pipe[1] >= 0) { ssize_t n = write(g_clip_pipe[1], "c", 1); (void)n; }
}

// ---- Start and stop ----

bool sys_start(void) {
    if (!unix_start()) return false;
    const char *wl = getenv("WAYLAND_DISPLAY");
    g_wayland = wl && *wl;
    if (!load_x()) return true;
    p_XSetErrorHandler(ignore_error);
    g_dpy = p_XOpenDisplay(NULL);
    Display *keys = g_dpy ? p_XOpenDisplay(NULL) : NULL, *clip = g_dpy ? p_XOpenDisplay(NULL) : NULL;
    if (keys) { g_watching = true; pthread_create(&g_keys_thread, NULL, watch_keys, keys); }
    if (clip && pipe(g_clip_pipe) == 0) pthread_create(&g_clip_thread, NULL, serve_clipboard, clip);
    return true;
}

void sys_stop(void) {
    if (g_inserting) { pthread_join(g_insert_thread, NULL); g_inserting = false; }
    if (g_watching) { g_watching = false; pthread_join(g_keys_thread, NULL); }
    if (g_clip_pipe[1] >= 0 && write(g_clip_pipe[1], "q", 1) == 1) pthread_join(g_clip_thread, NULL);
    if (g_dpy) { p_XCloseDisplay(g_dpy); g_dpy = NULL; }
}

// ---- Microphone ----

static void *mic_thread(void *arg) {
    (void)arg;
    void *lib = dlopen("libpulse-simple.so.0", RTLD_LAZY | RTLD_LOCAL);
    __typeof__(&pa_simple_new) open_ = lib ? (__typeof__(open_))dlsym(lib, "pa_simple_new") : NULL;
    __typeof__(&pa_simple_read) read_ = lib ? (__typeof__(read_))dlsym(lib, "pa_simple_read") : NULL;
    __typeof__(&pa_simple_free) free_ = lib ? (__typeof__(free_))dlsym(lib, "pa_simple_free") : NULL;
    pa_sample_spec spec = { PA_SAMPLE_FLOAT32LE, DICT_RATE, 1 };
    float pcm[DICT_RATE / 50];
    pa_buffer_attr attr = { .maxlength = (uint32_t)-1, .fragsize = sizeof pcm };
    int err = 0;
    pa_simple *s = open_ && read_ && free_ ? open_(NULL, APP_TITLE, PA_STREAM_RECORD, g_mic_name[0] ? g_mic_name : NULL, "Microphone", &spec, NULL, &attr, &err) : NULL;
    bool ok = s != NULL;
    while (ok && g_mic_on) {
        ok = read_(s, pcm, sizeof pcm, &err) == 0;
        if (ok && g_mic_on) dict_audio(pcm, DICT_RATE / 50);
    }
    if (s) free_(s);
    if (!ok && g_mic_on) dict_post(DICT_EV_MIC_LOST, err, 0);
    return NULL;
}

typedef struct { uint32_t n, want; char label[256], id[256]; const char *find; bool done; } Mics;

static void on_source(pa_context *c, const pa_source_info *i, int eol, void *user) {
    (void)c;
    Mics *m = user;
    if (eol) { m->done = true; return; }
    if (i->monitor_of_sink != PA_INVALID_INDEX) return;
    bool hit = m->find ? !strcmp(m->find, i->description) : m->n == m->want;
    if (hit) { snprintf(m->label, sizeof m->label, "%s", i->description); snprintf(m->id, sizeof m->id, "%s", i->name); }
    m->n++;
}

static void ask_pulse(Mics *m) {
    void *lib = dlopen("libpulse.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return;
#define P(n) __typeof__(&n) p_##n = (__typeof__(&n))dlsym(lib, #n);
    P(pa_mainloop_new) P(pa_mainloop_free) P(pa_mainloop_get_api) P(pa_mainloop_iterate) P(pa_context_new) P(pa_context_connect)
    P(pa_context_get_state) P(pa_context_get_source_info_list) P(pa_operation_unref) P(pa_context_disconnect) P(pa_context_unref)
    pa_mainloop *loop = p_pa_mainloop_new();
    pa_context *c = p_pa_context_new(p_pa_mainloop_get_api(loop), APP_TITLE);
    bool asked = false;
    if (p_pa_context_connect(c, NULL, PA_CONTEXT_NOAUTOSPAWN, NULL) >= 0) {
        while (!m->done && p_pa_mainloop_iterate(loop, 1, NULL) >= 0) {
            pa_context_state_t st = p_pa_context_get_state(c);
            if (st == PA_CONTEXT_FAILED || st == PA_CONTEXT_TERMINATED) break;
            if (st == PA_CONTEXT_READY && !asked) { asked = true; p_pa_operation_unref(p_pa_context_get_source_info_list(c, on_source, m)); }
        }
        p_pa_context_disconnect(c);
    }
    p_pa_context_unref(c);
    p_pa_mainloop_free(loop);
}

uint32_t dict_mic_count(void) { Mics m = { .want = UINT32_MAX }; ask_pulse(&m); return m.n; }

uint64_t dict_mic_name(uint32_t i, uint8_t *out, size_t cap) {
    Mics m = { .want = i };
    ask_pulse(&m);
    size_t n = strlen(m.label);
    if (n <= cap) memcpy(out, m.label, n);
    return n;
}

bool sys_mic_open(const char *name, bool open) {
    (void)open; // voice control, which leaves it on, only works on Windows
    Mics m = { .find = name };
    if (name[0]) ask_pulse(&m);
    if (name[0] && !m.id[0]) { dict_post(DICT_EV_MIC_LOST, 0, 0); return false; }
    snprintf(g_mic_name, sizeof g_mic_name, "%s", m.id);
    g_mic_on = true;
    g_mic_started = pthread_create(&g_mic_thread, NULL, mic_thread, NULL) == 0;
    return g_mic_started;
}

void sys_mic_close(void) {
    if (!g_mic_started) return;
    g_mic_on = false;
    pthread_join(g_mic_thread, NULL);
    g_mic_started = false;
}

// ---- Other apps' windows ----

static bool window_prop(Display *d, Window w, const char *name, unsigned long *value) {
    Atom type;
    int format;
    unsigned long n = 0, rest;
    unsigned char *data = NULL;
    if (p_XGetWindowProperty(d, w, p_XInternAtom(d, name, False), 0, 1, False, AnyPropertyType, &type, &format, &n, &rest, &data) != Success) return false;
    bool ok = data && n;
    if (ok) *value = *(unsigned long *)(void *)data;
    if (data) p_XFree(data);
    return ok;
}

static bool is_ours(Display *d, Window w) {
    unsigned long pid = 0;
    return window_prop(d, w, "_NET_WM_PID", &pid) && pid == (unsigned long)getpid();
}

static Window front(Display *d) {
    unsigned long w = 0;
    return window_prop(d, DefaultRootWindow(d), "_NET_ACTIVE_WINDOW", &w) ? (Window)w : 0;
}

static void tell(Display *d, Window w, const char *type, long a, long b, long c, long e) {
    XEvent m = { .xclient = { .type = ClientMessage, .window = w, .message_type = p_XInternAtom(d, type, False), .format = 32, .data.l = { a, b, c, e, 1 } } };
    p_XSendEvent(d, DefaultRootWindow(d), False, SubstructureRedirectMask | SubstructureNotifyMask, &m);
    p_XFlush(d);
}

static bool bring_front(Display *d, Window w) {
    tell(d, w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0);
    for (int i = 0; i < 50 && front(d) != w; i++) nap(10);
    return front(d) == w;
}

// ---- Getting words into the window where dictation started ----

// X11 knows windows but not the boxes inside them. In a browser the title at least tells one tab from another.
typedef struct { Window w; bool web, terminal; char app[128], title[256]; } Aim;
static Aim g_aim;
static bool g_aiming, g_away;
static pthread_mutex_t g_aim_lock = PTHREAD_MUTEX_INITIALIZER; // for these three

static void title_of(Display *d, Window w, char out[256]) {
    Atom type;
    int format;
    unsigned long n = 0, rest;
    unsigned char *data = NULL;
    out[0] = 0;
    if (p_XGetWindowProperty(d, w, p_XInternAtom(d, "_NET_WM_NAME", False), 0, 63, False, AnyPropertyType, &type, &format, &n, &rest, &data) != Success || !data) return;
    const char *s = (const char *)data;
    if (s[0] == '(') { // "(3) Inbox": the number of unread letters changes by itself
        size_t digits = strspn(s + 1, "0123456789+");
        if (digits && s[digits + 1] == ')') s += digits + 2 + strspn(s + digits + 2, " ");
    }
    snprintf(out, 256, "%s", s);
    p_XFree(data);
}

static bool is_like(const char *app, const char *const *names) {
    for (; *names; names++) if (strcasestr(app, *names)) return true;
    return false;
}

static bool look(Display *d, Aim *a) {
    static const char *const WEB[] = { "firefox", "chrom", "brave", "edge", "vivaldi", "opera", "librewolf", "epiphany", NULL }, *const TERMINALS[] = { "term", "konsole", "kitty", "alacritty", NULL };
    XClassHint hint = { 0 };
    Window w = front(d);
    *a = (Aim){ 0 };
    if (!w || g_wayland || is_ours(d, w)) return false;
    if (p_XGetClassHint(d, w, &hint) && hint.res_class) snprintf(a->app, sizeof a->app, "%s", hint.res_class);
    if (hint.res_class) p_XFree(hint.res_class);
    if (hint.res_name) p_XFree(hint.res_name);
    a->w = w;
    a->web = is_like(a->app, WEB);
    a->terminal = is_like(a->app, TERMINALS);
    if (a->web) title_of(d, w, a->title);
    return true;
}

static bool same_page(Display *d, const Aim *a) {
    char title[256];
    if (!a->web) return true;
    title_of(d, a->w, title);
    return !strcmp(title, a->title);
}

static void follow(Display *d) {
    pthread_mutex_lock(&g_aim_lock);
    if (g_aiming && !g_aim.w) look(d, &g_aim);
    g_away = g_aiming && g_aim.w && (front(d) != g_aim.w || !same_page(d, &g_aim));
    pthread_mutex_unlock(&g_aim_lock);
}

static void aim(bool on) {
    pthread_mutex_lock(&g_aim_lock);
    g_aiming = on;
    g_away = false;
    g_aim = (Aim){ 0 };
    if (on && g_dpy) look(g_dpy, &g_aim);
    pthread_mutex_unlock(&g_aim_lock);
}

void dict_aim(void) { aim(true); }
void dict_aim_drop(void) { aim(false); }
uint32_t dict_aim_away(void) { return g_away; }

uint64_t dict_aim_app(uint8_t *out, size_t cap) {
    pthread_mutex_lock(&g_aim_lock);
    size_t n = strlen(g_aim.app);
    if (n <= cap) memcpy(out, g_aim.app, n);
    pthread_mutex_unlock(&g_aim_lock);
    return n;
}

static void press_paste(Display *d, bool terminal) {
    unsigned ctrl = p_XKeysymToKeycode(d, XK_Control_L), shift = p_XKeysymToKeycode(d, XK_Shift_L), v = p_XKeysymToKeycode(d, XK_v);
    p_XTestFakeKeyEvent(d, ctrl, True, 0);
    if (terminal) p_XTestFakeKeyEvent(d, shift, True, 0);
    p_XTestFakeKeyEvent(d, v, True, 0);
    p_XTestFakeKeyEvent(d, v, False, 0);
    if (terminal) p_XTestFakeKeyEvent(d, shift, False, 0);
    p_XTestFakeKeyEvent(d, ctrl, False, 0);
    p_XSync(d, False);
}

// The window manager names the front window before the window itself can take keys.
static bool takes_keys(Display *d, Window w) {
    for (int i = 0; i < 50; i++) {
        Window at = 0, root, parent, *kids = NULL;
        unsigned n;
        int revert;
        p_XGetInputFocus(d, &at, &revert);
        for (int up = 0; up < 6 && at > PointerRoot; up++) {
            if (at == w) return true;
            if (!p_XQueryTree(d, at, &root, &parent, &kids, &n)) break;
            if (kids) p_XFree(kids);
            kids = NULL;
            at = parent == root ? 0 : parent;
        }
        nap(10);
    }
    return false;
}

static int insert(Display *d, Aim *a) {
    XWindowAttributes attr;
    if (!d || !p_XTestFakeKeyEvent || (!a->w && !look(d, a))) return DICT_NO_BOX;
    for (int i = 0; i < 60 && keys_down(d); i++) nap(10);
    if (!p_XGetWindowAttributes(d, a->w, &attr) || !same_page(d, a)) return DICT_BOX_GONE;
    Window was = front(d);
    unsigned long state = 0;
    bool folded = window_prop(d, a->w, "WM_STATE", &state) && state == IconicState;
    if (was != a->w && !bring_front(d, a->w)) return DICT_BOX_GONE;
    // The new clipboard owner has to be known first, and a window that was behind needs a moment to find its text cursor.
    nap(was == a->w ? 30 : 150);
    if (!takes_keys(d, a->w)) return DICT_BOX_GONE;
    unsigned reads = g_clip_reads;
    g_typing = true;
    nap(3 * LOOK_MS); // the thread that watches the keys gives up its claims first
    press_paste(d, a->terminal);
    nap(2 * LOOK_MS);
    g_typing = false;
    // The app asks for the words when it gets to the key press. One that never does has not typed them.
    for (int i = 0; i < 80 && g_clip_reads == reads; i++) nap(10);
    bool typed = g_clip_reads != reads;
    if (was != a->w) {
        nap(60);
        if (folded) p_XIconifyWindow(d, a->w, DefaultScreen(d));
        if (was) bring_front(d, was);
    }
    return typed ? DICT_TYPED : DICT_NO_BOX;
}

static void *insert_thread(void *arg) {
    Aim *a = arg;
    Display *d = p_XOpenDisplay ? p_XOpenDisplay(NULL) : NULL;
    int how = insert(d, a);
    pthread_mutex_lock(&g_aim_lock);
    g_aim = (Aim){ 0 };
    if (how == DICT_TYPED) snprintf(g_aim.app, sizeof g_aim.app, "%s", a->app);
    pthread_mutex_unlock(&g_aim_lock);
    dict_post(DICT_EV_TYPED, how, 0);
    if (d) p_XCloseDisplay(d);
    free(a);
    return NULL;
}

void dict_insert(const uint8_t *text, size_t len) {
    if (!len) return;
    dict_copy(text, len);
    if (g_inserting) pthread_join(g_insert_thread, NULL);
    Aim *a = malloc(sizeof *a);
    pthread_mutex_lock(&g_aim_lock);
    if (a) *a = g_aim;
    g_aiming = g_away = false;
    pthread_mutex_unlock(&g_aim_lock);
    g_inserting = a && pthread_create(&g_insert_thread, NULL, insert_thread, a) == 0;
    if (!g_inserting) { free(a); dict_post(DICT_EV_TYPED, DICT_NO_BOX, 0); }
}

static Window find_titled(const char *title, Window from, int depth) {
    char *name = NULL;
    Window root, parent, *kids = NULL, found = 0;
    unsigned n = 0;
    if (p_XFetchName(g_dpy, from, &name) && name) {
        if (!strcmp(name, title) && is_ours(g_dpy, from)) found = from;
        p_XFree(name);
    }
    if (found || depth > 4 || !p_XQueryTree(g_dpy, from, &root, &parent, &kids, &n)) return found;
    for (unsigned i = 0; i < n && !found; i++) found = find_titled(title, kids[i], depth + 1);
    if (kids) p_XFree(kids);
    return found;
}

void dict_window(uint32_t action) {
    Window w = g_dpy ? find_titled(APP_TITLE, DefaultRootWindow(g_dpy), 0) : 0;
    if (!w) return;
    int x = 0, y = 0;
    switch (action) {
        case DICT_WIN_MINIMIZE: p_XIconifyWindow(g_dpy, w, DefaultScreen(g_dpy)); break;
        case DICT_WIN_MAXIMIZE:
            tell(g_dpy, w, "_NET_WM_STATE", 2, (long)p_XInternAtom(g_dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False), (long)p_XInternAtom(g_dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False), 1);
            break;
        case DICT_WIN_FRONT: tell(g_dpy, w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0); break;
        case DICT_WIN_DRAG:
            dict_pointer(&x, &y);
            p_XUngrabPointer(g_dpy, CurrentTime);
            tell(g_dpy, w, "_NET_WM_MOVERESIZE", x, y, 8, 1);
            break;
        case DICT_WIN_DRESS: { // ask the window manager to leave out its own title bar
            long hints[5] = { 2, 0, 0, 0, 0 };
            Atom motif = p_XInternAtom(g_dpy, "_MOTIF_WM_HINTS", False);
            p_XChangeProperty(g_dpy, w, motif, motif, 32, PropModeReplace, (unsigned char *)hints, 5);
            break;
        }
        default: break;
    }
    p_XFlush(g_dpy);
}

void dict_bar(int32_t x, int32_t y, int32_t w, int32_t h) {
    enum { SHAPE_BOUNDING = 0, SHAPE_INPUT = 2, SHAPE_SET = 0 }; // from X11/extensions/shapeconst.h
    static Window bar;
    static XRectangle last;
    static bool moving;
    char *name = NULL;
    if (!g_dpy || !p_XShapeCombineRectangles) return;
    bool same = bar && p_XFetchName(g_dpy, bar, &name) && name && !strcmp(name, "Dictation bar");
    if (name) p_XFree(name);
    XRectangle r = { (short)x, (short)y, (unsigned short)w, (unsigned short)h };
    bool still = same && !memcmp(&r, &last, sizeof r);
    if (still && !moving) return;
    moving = !still;
    if (!same) bar = find_titled("Dictation bar", DefaultRootWindow(g_dpy), 0);
    if (!bar) return;
    last = r;
    p_XShapeCombineRectangles(g_dpy, bar, SHAPE_INPUT, 0, 0, &r, 1, SHAPE_SET, Unsorted);
    // Without a compositor the rest of the window would be a black box. While the bar grows, the next frame is a little larger.
    if (moving) r = (XRectangle){ (short)(x - 16), (short)(y - 16), (unsigned short)(w + 32), (unsigned short)(h + 32) };
    char screen[32];
    snprintf(screen, sizeof screen, "_NET_WM_CM_S%d", DefaultScreen(g_dpy));
    if (!p_XGetSelectionOwner(g_dpy, p_XInternAtom(g_dpy, screen, False))) p_XShapeCombineRectangles(g_dpy, bar, SHAPE_BOUNDING, 0, 0, &r, 1, SHAPE_SET, Unsorted);
    p_XFlush(g_dpy);
}

void dict_screen(int32_t *x, int32_t *y, int32_t *w, int32_t *h) {
    typedef struct { int number; short x, y, w, h; } One; // XineramaScreenInfo, from X11/extensions/Xinerama.h
    static One *(*ask)(Display *, int *);
    static bool looked;
    int n = 0, px = *x, py = *y;
    if (!looked) {
        void *lib = dlopen("libXinerama.so.1", RTLD_LAZY | RTLD_LOCAL);
        if (lib) ask = (__typeof__(ask))dlsym(lib, "XineramaQueryScreens");
        looked = true;
    }
    *x = *y = 0;
    *w = g_dpy ? DisplayWidth(g_dpy, DefaultScreen(g_dpy)) : 0;
    *h = g_dpy ? DisplayHeight(g_dpy, DefaultScreen(g_dpy)) : 0;
    One *all = g_dpy && ask ? ask(g_dpy, &n) : NULL;
    long best = LONG_MAX;
    for (int i = 0; all && i < n; i++) {
        One s = all[i];
        long dx = px < s.x ? s.x - px : px >= s.x + s.w ? px - s.x - s.w + 1 : 0, dy = py < s.y ? s.y - py : py >= s.y + s.h ? py - s.y - s.h + 1 : 0;
        if (dx * dx + dy * dy >= best) continue;
        best = dx * dx + dy * dy;
        *x = s.x; *y = s.y; *w = s.w; *h = s.h;
    }
    if (all) p_XFree(all);
}

void dict_monitor(int32_t *x, int32_t *y, int32_t *w, int32_t *h) { dict_screen(x, y, w, h); } // nobody asks for the panels here

void dict_points(int32_t *x, int32_t *y) { (void)x, (void)y; } // they are the same here
int32_t dict_origin(int32_t y, int32_t h) { (void)h; return y; }

void dict_pointer(int32_t *x, int32_t *y) {
    Window root, child;
    int wx, wy;
    unsigned mask;
    *x = *y = 0;
    if (g_dpy) p_XQueryPointer(g_dpy, DefaultRootWindow(g_dpy), &root, &child, x, y, &wx, &wy, &mask);
}

uint32_t dict_pressed(void) {
    Window root, child;
    int x, y, wx, wy;
    unsigned mask = 0;
    if (g_dpy) p_XQueryPointer(g_dpy, DefaultRootWindow(g_dpy), &root, &child, &x, &y, &wx, &wy, &mask);
    return (mask & (Button1Mask | Button3Mask)) != 0;
}

void dict_autostart(uint32_t on) {
    char dir[512], path[600], exe[512];
    const char *home = getenv("HOME");
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (!home || n < 0) return;
    exe[n] = 0;
    const char *config = getenv("XDG_CONFIG_HOME");
    if (config && *config) snprintf(dir, sizeof dir, "%s", config);
    else snprintf(dir, sizeof dir, "%s/.config", home);
    mkdir(dir, 0755);
    strncat(dir, "/autostart", sizeof dir - strlen(dir) - 1);
    mkdir(dir, 0755);
    snprintf(path, sizeof path, "%s/dictation.desktop", dir);
    if (!on) { unlink(path); return; }
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "[Desktop Entry]\nType=Application\nName=%s\nExec=\"%s\" --quiet\n", APP_TITLE, exe);
    fclose(f);
}

void dict_open_settings(uint32_t which) { (void)which; }
uint32_t dict_trusted(void) { return !g_wayland; }
uint32_t dict_graphics(void) { return 1; }
uint32_t dict_in_front(void) { return 1; } // the window itself knows it for sure

void dict_play(const uint8_t *path, size_t len) {
    char p[1024];
    snprintf(p, sizeof p, "%.*s", (int)len, (const char *)path);
    char *argv[] = { "paplay", p, NULL };
    unix_play(len ? argv : NULL);
}
