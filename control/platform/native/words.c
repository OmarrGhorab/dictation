// Windows: reads the words in a picture of a window with the text reader that comes with Windows, for games and drawings that
// don't say what is in them. It works on this computer. Its interfaces are written out here, because not every compiler's
// headers have them.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <objbase.h>
#include <roapi.h>
#include <winstring.h>
#include <string.h>

static const GUID IS_READERS = { 0x5bffa85a, 0x3384, 0x3540, { 0x99, 0x40, 0x69, 0x91, 0x20, 0xd4, 0x28, 0xa8 } }; // IOcrEngineStatics
static const GUID IS_BUFFERS = { 0x71af914d, 0xc10f, 0x484b, { 0xbc, 0x50, 0x14, 0xbc, 0x62, 0x3b, 0x3a, 0x27 } }; // IBufferFactory
static const GUID IS_BYTES = { 0x905a0fef, 0xbc53, 0x11df, { 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda } }; // IBufferByteAccess
static const GUID IS_PICTURES = { 0xdf0385db, 0x672f, 0x4a9d, { 0x80, 0x6e, 0xc2, 0x44, 0x2f, 0x34, 0x3e, 0x86 } }; // ISoftwareBitmapStatics
static const GUID IS_WAITING = { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } }; // IAsyncInfo

typedef struct { float x, y, w, h; } Place; // Windows.Foundation.Rect
typedef void *Thing;

// The n-th function of an interface. The first six are the same for all of them.
#define CALL(thing, n, types, ...) (((HRESULT(STDMETHODCALLTYPE *) types)(*(void ***)(thing))[n])(thing, __VA_ARGS__))
enum { GRAY8 = 62, WORKING = 0, READY = 1, LONGEST_MS = 1500 };

static Thing g_reader, g_buffers, g_pictures;
static UINT32 g_largest;
static bool g_tried;

static void drop(Thing t) { if (t) IUnknown_Release((IUnknown *)t); }

static Thing factory(const wchar_t *name, const GUID *is) {
    HSTRING_HEADER h;
    HSTRING s = NULL;
    Thing t = NULL;
    if (FAILED(WindowsCreateStringReference(name, (UINT32)wcslen(name), &h, &s)) || FAILED(RoGetActivationFactory(s, is, &t))) return NULL;
    return t;
}

// Windows has a reader for the languages it is set to, if they were installed with one.
static bool ready(void) {
    if (g_tried) return g_reader != NULL;
    g_tried = true;
    Thing readers = factory(L"Windows.Media.Ocr.OcrEngine", &IS_READERS);
    g_buffers = factory(L"Windows.Storage.Streams.Buffer", &IS_BUFFERS);
    g_pictures = factory(L"Windows.Graphics.Imaging.SoftwareBitmap", &IS_PICTURES);
    if (readers && g_buffers && g_pictures && FAILED(CALL(readers, 10, (Thing, Thing *), &g_reader))) g_reader = NULL; // TryCreateFromUserProfileLanguages
    if (readers) CALL(readers, 6, (Thing, UINT32 *), &g_largest);
    drop(readers);
    return g_reader != NULL;
}

// The picture as Windows wants it: gray, in one of its own bitmaps.
static Thing bitmap(const Shot *s) {
    Thing buffer = NULL, bytes = NULL, map = NULL;
    uint8_t *to = NULL;
    UINT32 size = (UINT32)(s->wide * s->high);
    if (SUCCEEDED(CALL(g_buffers, 6, (Thing, UINT32, Thing *), size, &buffer)) && SUCCEEDED(IUnknown_QueryInterface((IUnknown *)buffer, &IS_BYTES, &bytes)) &&
        SUCCEEDED(CALL(bytes, 3, (Thing, uint8_t **), &to)) && to) {
        const uint8_t *p = s->pixels;
        for (UINT32 i = 0; i < size; i++, p += 4) to[i] = (uint8_t)((p[0] * 29 + p[1] * 150 + p[2] * 77) >> 8);
        if (FAILED(CALL(buffer, 8, (Thing, UINT32), size)) || FAILED(CALL(g_pictures, 9, (Thing, Thing, INT32, INT32, INT32, Thing *), buffer, GRAY8, s->wide, s->high, &map))) map = NULL;
    }
    drop(bytes);
    drop(buffer);
    return map;
}

static Thing result(Thing map) {
    Thing job = NULL, info = NULL, all = NULL;
    INT32 state = WORKING;
    if (FAILED(CALL(g_reader, 6, (Thing, Thing, Thing *), map, &job)) || !job) return NULL;
    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)job, &IS_WAITING, &info))) {
        ULONGLONG from = GetTickCount64();
        while (SUCCEEDED(CALL(info, 7, (Thing, INT32 *), &state)) && state == WORKING && GetTickCount64() - from < LONGEST_MS && desk_rest(4)) {}
        if (state == WORKING) (((HRESULT(STDMETHODCALLTYPE *)(Thing))(*(void ***)info)[9])(info)); // calls it off
        if (state == READY && FAILED(CALL(job, 8, (Thing, Thing *), &all))) all = NULL;
        drop(info);
    }
    drop(job);
    return all;
}

static UINT32 count(Thing list) {
    UINT32 n = 0;
    return list && SUCCEEDED(CALL(list, 7, (Thing, UINT32 *), &n)) ? n : 0;
}

static void add(Words *w, const wchar_t *text, UINT32 n) {
    size_t have = wcslen(w->text);
    if (have && have + 1 < WORDS_LONG) w->text[have++] = L' ';
    for (UINT32 i = 0; i < n && have + 1 < WORDS_LONG; i++) w->text[have++] = text[i];
    w->text[have] = 0;
}

// A line reaches over everything that stands beside each other, such as all the entries of a menu. It ends where a gap is wider
// than the words are tall.
static int split(Thing words, const Shot *s, Words *out, int n, int cap) {
    UINT32 many = count(words);
    RECT last = { 0 };
    for (UINT32 i = 0; i < many; i++) {
        Thing word = NULL;
        HSTRING text = NULL;
        Place p = { 0 };
        if (FAILED(CALL(words, 6, (Thing, UINT32, Thing *), i, &word)) || !word) continue;
        CALL(word, 6, (Thing, Place *), &p);
        CALL(word, 7, (Thing, HSTRING *), &text);
        RECT r = { s->room.left + (LONG)p.x, s->room.top + (LONG)p.y, s->room.left + (LONG)(p.x + p.w), s->room.top + (LONG)(p.y + p.h) };
        UINT32 size = 0;
        const wchar_t *letters = WindowsGetStringRawBuffer(text, &size);
        bool new_one = !i || r.left - last.right > max(r.bottom - r.top, last.bottom - last.top);
        if (new_one && n == cap) { WindowsDeleteString(text); drop(word); break; }
        if (new_one) out[n++] = (Words){ .where = r };
        else UnionRect(&out[n - 1].where, &out[n - 1].where, &r);
        add(&out[n - 1], letters, size);
        last = r;
        WindowsDeleteString(text);
        drop(word);
    }
    return n;
}

int words_read(const Shot *s, Words *out, int cap) {
    if (!ready() || !s->pixels || (UINT32)s->wide > g_largest || (UINT32)s->high > g_largest) return 0;
    int n = 0;
    Thing map = bitmap(s), all = map ? result(map) : NULL, lines = NULL;
    if (all && SUCCEEDED(CALL(all, 6, (Thing, Thing *), &lines))) {
        UINT32 many = count(lines);
        for (UINT32 i = 0; i < many && n < cap; i++) {
            Thing line = NULL, words = NULL;
            if (FAILED(CALL(lines, 6, (Thing, UINT32, Thing *), i, &line)) || !line) continue;
            if (SUCCEEDED(CALL(line, 6, (Thing, Thing *), &words))) n = split(words, s, out, n, cap);
            drop(words);
            drop(line);
        }
    }
    drop(lines);
    drop(all);
    drop(map);
    return n;
}

void words_quit(void) {
    drop(g_reader);
    drop(g_buffers);
    drop(g_pictures);
    g_reader = g_buffers = g_pictures = NULL;
    g_tried = false;
}
