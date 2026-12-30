// Windows: remembers what was found in a picture once, so that it has a name the next time. An icon is known again by how it
// looks: a small gray print of it. The prints and names stay in one file on this computer.
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "desk.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"

enum { SIDE = 12, STEP = 3, ACROSS = SIDE * STEP, PRINT = SIDE * SIDE, KNOWN = 400, APP = 64 };

// `x` and `y` are its middle in the window, whose size was `wide` by `high`.
typedef struct { wchar_t app[APP], name[WORDS_LONG]; int x, y, wide, high; uint8_t print[PRINT]; bool sure, used; } Icon;

static Icon *g_icons; // KNOWN of them
static int g_count;
static wchar_t g_path[MAX_PATH];

// How the place around a point looks. False when there is nothing to know it by, such as a plain surface.
static bool print_of(const Shot *s, int x, int y, uint8_t out[PRINT]) {
    int left = x - ACROSS / 2, top = y - ACROSS / 2;
    if (left < 0 || top < 0 || left + ACROSS > s->wide || top + ACROSS > s->high) return false;
    int low = 255, high = 0;
    for (int j = 0; j < SIDE; j++) for (int i = 0; i < SIDE; i++) {
        int sum = 0;
        for (int v = 0; v < STEP; v++) for (int u = 0; u < STEP; u++) {
            const uint8_t *p = s->pixels + ((size_t)(top + j * STEP + v) * (size_t)s->wide + (size_t)(left + i * STEP + u)) * 4;
            sum += (p[0] * 29 + p[1] * 150 + p[2] * 77) >> 8;
        }
        int light = sum / (STEP * STEP);
        out[j * SIDE + i] = (uint8_t)light;
        low = min(low, light);
        high = max(high, light);
    }
    return high - low > 24;
}

// The same picture, though the button may be lighter or darker now, because it is chosen or the mouse is over it.
static bool same(const uint8_t *a, const uint8_t *b) {
    double x = 0, y = 0, xx = 0, yy = 0, xy = 0;
    for (int i = 0; i < PRINT; i++) { x += a[i]; y += b[i]; xx += a[i] * a[i]; yy += b[i] * b[i]; xy += a[i] * b[i]; }
    double dx = xx - x * x / PRINT, dy = yy - y * y / PRINT;
    return dx > 0 && dy > 0 && (xy - x * y / PRINT) / sqrt(dx * dy) > 0.94;
}

static void forget(int i) { g_icons[i] = g_icons[--g_count]; }

static void save(void) {
    FILE *f = g_path[0] ? _wfopen(g_path, L"wb") : NULL;
    if (!f) return;
    for (int i = 0; i < g_count; i++) {
        const Icon *k = &g_icons[i];
        char app[APP * 4], name[WORDS_LONG * 4];
        if (!k->sure) continue;
        desk_narrow(k->app, app, sizeof app);
        desk_narrow(k->name, name, sizeof name);
        fprintf(f, "%s\t%s\t%d\t%d\t%d\t%d\t", app, name, k->x, k->y, k->wide, k->high);
        for (int j = 0; j < PRINT; j++) fprintf(f, "%02x", k->print[j]);
        fputc('\n', f);
    }
    fclose(f);
}

static void load(void) {
    char line[2048];
    FILE *f = g_path[0] ? _wfopen(g_path, L"rb") : NULL;
    while (f && g_count < KNOWN && fgets(line, sizeof line, f)) {
        Icon k = { .sure = true };
        char *part[7] = { line };
        int n = 1;
        for (char *p = line; *p && n < 7; p++) if (*p == '\t') { *p = 0; part[n++] = p + 1; }
        if (n < 7 || strlen(part[6]) < PRINT * 2) continue;
        MultiByteToWideChar(CP_UTF8, 0, part[0], -1, k.app, APP);
        MultiByteToWideChar(CP_UTF8, 0, part[1], -1, k.name, WORDS_LONG);
        k.x = atoi(part[2]), k.y = atoi(part[3]), k.wide = atoi(part[4]), k.high = atoi(part[5]);
        for (int j = 0; j < PRINT; j++) { char two[3] = { part[6][j * 2], part[6][j * 2 + 1], 0 }; k.print[j] = (uint8_t)strtoul(two, NULL, 16); }
        if (k.app[0] && k.name[0]) g_icons[g_count++] = k;
    }
    if (f) fclose(f);
}

static bool ready(void) {
    if (g_icons) return true;
    g_icons = calloc(KNOWN, sizeof *g_icons);
    if (g_icons) load();
    return g_icons != NULL;
}

void icons_file(const wchar_t *path) {
    wcscpy_s(g_path, MAX_PATH, path);
    free(g_icons);
    g_icons = NULL;
    g_count = 0;
}

bool icons_any(const wchar_t *app) {
    if (!ready()) return false;
    for (int i = 0; i < g_count; i++) if (!wcscmp(g_icons[i].app, app)) return true;
    return false;
}

const wchar_t *icons_name(const Shot *s, const wchar_t *app, POINT at) {
    uint8_t print[PRINT];
    if (!ready() || !print_of(s, at.x - s->room.left, at.y - s->room.top, print)) return NULL;
    for (int i = 0; i < g_count; i++) if (!wcscmp(g_icons[i].app, app) && same(g_icons[i].print, print)) return g_icons[i].name;
    return NULL;
}

// Where in the window it would be, if it keeps its distance to this corner.
static POINT where(const Icon *k, const Shot *s, int corner) {
    return (POINT){ corner & 1 ? s->wide - (k->wide - k->x) : k->x, corner & 2 ? s->high - (k->high - k->y) : k->y };
}

int icons_there(const Shot *s, const wchar_t *app, Words *out, int cap) {
    int n = 0;
    for (int i = 0; ready() && i < g_count && n < cap; i++) {
        const Icon *k = &g_icons[i];
        if (wcscmp(k->app, app)) continue;
        for (int corner = 0; corner < 4; corner++) {
            uint8_t print[PRINT];
            POINT at = where(k, s, corner);
            if (!print_of(s, at.x, at.y, print) || !same(k->print, print)) continue;
            int x = s->room.left + at.x, y = s->room.top + at.y;
            out[n] = (Words){ .where = { x - ACROSS / 2, y - ACROSS / 2, x + ACROSS / 2, y + ACROSS / 2 } };
            wcscpy_s(out[n++].text, WORDS_LONG, k->name);
            break;
        }
    }
    return n;
}

void icons_learn(const Shot *s, const wchar_t *app, POINT at, const wchar_t *name) {
    Icon k = { .x = at.x - s->room.left, .y = at.y - s->room.top, .wide = s->wide, .high = s->high, .used = true };
    if (!ready() || !name[0] || wcslen(name) >= WORDS_LONG || !print_of(s, k.x, k.y, k.print)) return;
    for (int i = g_count - 1; i >= 0; i--) if (!wcscmp(g_icons[i].app, app) && (!wcscmp(g_icons[i].name, name) || same(g_icons[i].print, k.print))) forget(i);
    if (g_count == KNOWN) memmove(g_icons, g_icons + 1, (size_t)--g_count * sizeof *g_icons);
    wcscpy_s(k.app, APP, app);
    wcscpy_s(k.name, WORDS_LONG, name);
    g_icons[g_count++] = k;
}

void icons_used(const wchar_t *app, const wchar_t *name) {
    for (int i = 0; ready() && i < g_count; i++) if (!wcscmp(g_icons[i].app, app) && !wcscmp(g_icons[i].name, name)) g_icons[i].used = true;
}

void icons_proved(int32_t how) {
    if (!ready()) return;
    bool news = false;
    for (int i = g_count - 1; i >= 0; i--) {
        Icon *k = &g_icons[i];
        if (how == CTL_LEARN_BEGIN) { if (k->sure) k->used = false; else forget(i); }
        else if (k->used && how == CTL_LEARN_RIGHT) { news |= !k->sure; k->sure = true; } // stays marked, in case it was the wrong one after all
        else if (k->used && how == CTL_LEARN_WRONG) { news = true; forget(i); }
    }
    if (news) save();
}
