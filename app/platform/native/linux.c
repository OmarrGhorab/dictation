// Linux: PulseAudio (PipeWire speaks it too) for the microphone, X11 for keys and typing.
// On Wayland no app may watch keys or type into others, so there the words go to the clipboard.
// The libraries are opened at run time, so the app starts on systems that lack one of them.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dlfcn.h>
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

#define APP_TITLE "Dictation"

#define X_FNS(F) F(XOpenDisplay) F(XCloseDisplay) F(XQueryKeymap) F(XKeysymToKeycode) F(XSync) F(XFlush) F(XCreateSimpleWindow) \
    F(XSetSelectionOwner) F(XInternAtom) F(XNextEvent) F(XPending) F(XChangeProperty) F(XSendEvent) F(XGetWindowProperty) F(XFree) \
    F(XGetClassHint) F(XQueryPointer) F(XIconifyWindow) F(XSetErrorHandler) F(XQueryTree) F(XFetchName) F(XUngrabPointer) F(XGetWindowAttributes)
#define DECL(n) static __typeof__(&n) p_##n;
X_FNS(DECL)
static int (*p_XTestFakeKeyEvent)(Display *, unsigned, int, unsigned long);

static Display *g_dpy;  // used by the interface's thread
static bool g_wayland, g_watching;
static pthread_t g_keys_thread, g_clip_thread, g_mic_thread;
static volatile bool g_mic_on;
static bool g_mic_started;
static char g_mic_name[256];
static pthread_mutex_t g_clip_lock = PTHREAD_MUTEX_INITIALIZER;
static char *g_clip;
static size_t g_clip_n;
static int g_clip_pipe[2] = { -1, -1 };

static int ignore_error(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }
static void nap(int ms) { struct timespec t = { ms / 1000, (ms % 1000) * 1000000L }; nanosleep(&t, NULL); }

static bool load_x(void) {
    void *x = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL), *t = dlopen("libXtst.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (!x) return false;
#define LOAD(n) if (!(p_##n = (__typeof__(p_##n))dlsym(x, #n))) return false;
    X_FNS(LOAD)
    if (t) p_XTestFakeKeyEvent = (__typeof__(p_XTestFakeKeyEvent))dlsym(t, "XTestFakeKeyEvent");
    return true;
}

// ---- Keys ----

static bool held(const char *map, KeyCode k) { return k && (map[k / 8] >> (k % 8)) & 1; }

static uint32_t mods_of(Display *d, const char *map) {
    static const struct { KeySym sym; uint32_t mod; } keys[] = {
        { XK_Control_L, DICT_CTRL }, { XK_Control_R, DICT_CTRL }, { XK_Alt_L, DICT_ALT }, { XK_Alt_R, DICT_ALT }, { XK_Meta_L, DICT_ALT },
        { XK_Shift_L, DICT_SHIFT }, { XK_Shift_R, DICT_SHIFT }, { XK_Super_L, DICT_META }, { XK_Super_R, DICT_META },
    };
    uint32_t m = 0;
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (held(map, p_XKeysymToKeycode(d, keys[i].sym))) m |= keys[i].mod;
    return m;
}

uint32_t dict_keys_down(void) {
    char map[32] = { 0 };
    if (!g_dpy) return 0;
    p_XQueryKeymap(g_dpy, map);
    return mods_of(g_dpy, map);
}

static KeySym sym_of(uint32_t key) { return key == 27 ? XK_Escape : key == ' ' ? XK_space : key >= 'A' && key <= 'Z' ? XK_a + (key - 'A') : key; }

static void *watch_keys(void *arg) {
    Display *d = arg;
    bool holding = false, was[DICT_KEYS] = { 0 };
    for (; g_watching; nap(12)) {
        char map[32];
        p_XQueryKeymap(d, map);
        uint32_t mods = mods_of(d, map);
        if (!g_keys_on) { holding = false; continue; }
        struct dict_chord hold = g_chords[DICT_KEY_HOLD];
        if (!holding && hold.mods && mods == hold.mods) { holding = true; dict_post(DICT_EV_KEY_DOWN, DICT_KEY_HOLD, 0); }
        else if (holding && (mods & hold.mods) != hold.mods) { holding = false; dict_post(DICT_EV_KEY_UP, DICT_KEY_HOLD, 0); }
        for (uint32_t i = 0; i < DICT_KEYS; i++) {
            struct dict_chord c = g_chords[i];
            bool now = c.key && mods == c.mods && held(map, p_XKeysymToKeycode(d, sym_of(c.key)));
            if (now && !was[i]) dict_post(DICT_EV_KEY_DOWN, (int32_t)i, 0);
            was[i] = now;
        }
    }
    p_XCloseDisplay(d);
    return NULL;
}

void sys_shortcuts(void) {}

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
            } else if (r->target == utf8 || r->target == XA_STRING)
                p_XChangeProperty(d, r->requestor, a.xselection.property, r->target, 8, PropModeReplace, (unsigned char *)g_clip, (int)g_clip_n);
            else a.xselection.property = None;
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

bool sys_mic_open(const char *name) {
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

static bool window_prop(Window w, const char *name, unsigned long *value) {
    Atom type;
    int format;
    unsigned long n = 0, rest;
    unsigned char *data = NULL;
    if (p_XGetWindowProperty(g_dpy, w, p_XInternAtom(g_dpy, name, False), 0, 1, False, AnyPropertyType, &type, &format, &n, &rest, &data) != Success) return false;
    bool ok = data && n;
    if (ok) *value = *(unsigned long *)(void *)data;
    if (data) p_XFree(data);
    return ok;
}

static Window front(void) { unsigned long w = 0; return g_dpy && window_prop(DefaultRootWindow(g_dpy), "_NET_ACTIVE_WINDOW", &w) ? (Window)w : 0; }

uint32_t dict_insert(const uint8_t *text, size_t len) {
    unsigned long pid = 0;
    Window w = front();
    if (!len) return 1;
    dict_copy(text, len);
    if (!w || g_wayland || !p_XTestFakeKeyEvent || (window_prop(w, "_NET_WM_PID", &pid) && pid == (unsigned long)getpid())) return 0;
    for (int i = 0; i < 60 && dict_keys_down(); i++) nap(10);
    XClassHint hint = { 0 };
    bool terminal = false;
    if (p_XGetClassHint(g_dpy, w, &hint)) terminal = hint.res_class && (strcasestr(hint.res_class, "term") || strcasestr(hint.res_class, "konsole") || strcasestr(hint.res_class, "kitty"));
    unsigned ctrl = p_XKeysymToKeycode(g_dpy, XK_Control_L), shift = p_XKeysymToKeycode(g_dpy, XK_Shift_L), v = p_XKeysymToKeycode(g_dpy, XK_v);
    nap(30); // the new clipboard owner has to be known first
    p_XTestFakeKeyEvent(g_dpy, ctrl, True, 0);
    if (terminal) p_XTestFakeKeyEvent(g_dpy, shift, True, 0);
    p_XTestFakeKeyEvent(g_dpy, v, True, 0);
    p_XTestFakeKeyEvent(g_dpy, v, False, 0);
    if (terminal) p_XTestFakeKeyEvent(g_dpy, shift, False, 0);
    p_XTestFakeKeyEvent(g_dpy, ctrl, False, 0);
    p_XSync(g_dpy, False);
    return 1;
}

uint64_t dict_front_app(uint8_t *out, size_t cap) {
    XClassHint hint = { 0 };
    Window w = front();
    if (!w || !p_XGetClassHint(g_dpy, w, &hint) || !hint.res_class) return 0;
    size_t n = strlen(hint.res_class);
    if (n <= cap) memcpy(out, hint.res_class, n);
    return n;
}

static Window find_titled(Window from, int depth) {
    char *name = NULL;
    Window root, parent, *kids = NULL, found = 0;
    unsigned n = 0;
    if (p_XFetchName(g_dpy, from, &name) && name) {
        unsigned long pid = 0;
        if (!strcmp(name, APP_TITLE) && window_prop(from, "_NET_WM_PID", &pid) && pid == (unsigned long)getpid()) found = from;
        p_XFree(name);
    }
    if (found || depth > 4 || !p_XQueryTree(g_dpy, from, &root, &parent, &kids, &n)) return found;
    for (unsigned i = 0; i < n && !found; i++) found = find_titled(kids[i], depth + 1);
    if (kids) p_XFree(kids);
    return found;
}

static void tell(Window w, const char *type, long a, long b, long c, long d) {
    XEvent e = { .xclient = { .type = ClientMessage, .window = w, .message_type = p_XInternAtom(g_dpy, type, False), .format = 32, .data.l = { a, b, c, d, 1 } } };
    p_XSendEvent(g_dpy, DefaultRootWindow(g_dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
}

void dict_window(uint32_t action) {
    Window w = g_dpy ? find_titled(DefaultRootWindow(g_dpy), 0) : 0;
    if (!w) return;
    int x = 0, y = 0;
    switch (action) {
        case DICT_WIN_MINIMIZE: p_XIconifyWindow(g_dpy, w, DefaultScreen(g_dpy)); break;
        case DICT_WIN_MAXIMIZE:
            tell(w, "_NET_WM_STATE", 2, (long)p_XInternAtom(g_dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False), (long)p_XInternAtom(g_dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False), 1);
            break;
        case DICT_WIN_FRONT: tell(w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0); break;
        case DICT_WIN_DRAG:
            dict_pointer(&x, &y);
            p_XUngrabPointer(g_dpy, CurrentTime);
            tell(w, "_NET_WM_MOVERESIZE", x, y, 8, 1);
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

void dict_screen(int32_t *w, int32_t *h) {
    *w = g_dpy ? DisplayWidth(g_dpy, DefaultScreen(g_dpy)) : 0;
    *h = g_dpy ? DisplayHeight(g_dpy, DefaultScreen(g_dpy)) : 0;
}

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

void dict_play(const uint8_t *path, size_t len) {
    char p[1024];
    snprintf(p, sizeof p, "%.*s", (int)len, (const char *)path);
    char *argv[] = { "paplay", p, NULL };
    unix_play(len ? argv : NULL);
}
