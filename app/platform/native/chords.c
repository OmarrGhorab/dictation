// What a key means for the app's shortcuts. The same on every system: win.c, mac.m and linux.c say which key moved.
#include "dict.h"

struct dict_chord g_chords[DICT_KEYS];
volatile uint32_t g_keys_on = 1;

// Shortcuts that are held down to talk. All the others do their work at once.
bool chord_talks(int which) { return which == DICT_KEY_HOLD || which == DICT_KEY_COMMAND; }

uint32_t chord_side(uint32_t key) {
    switch (key) {
        case DICT_VK_RCTRL: return DICT_CTRL;
        case DICT_VK_RALT: return DICT_ALT;
        case DICT_VK_RSHIFT: return DICT_SHIFT;
        case DICT_VK_RMETA: return DICT_META;
        default: return 0;
    }
}

uint32_t chord_mods(int which) { return g_chords[which].mods | chord_side(g_chords[which].key); }
bool chord_is_mods(int which) { return g_chords[which].key ? chord_side(g_chords[which].key) != 0 : g_chords[which].mods != 0; }

// Ctrl alone, for one. It is half of so many other things that a click or a key soon after it is never meant for this app.
bool chord_is_one_mod(int which) {
    uint32_t mods = g_chords[which].mods;
    return !g_chords[which].key && mods && !(mods & (mods - 1));
}

int chord_by_mod(uint32_t before, uint32_t quiet, uint32_t mod, uint32_t right) {
    int found = -1;
    for (int i = 0; g_keys_on && i < DICT_KEYS; i++) {
        struct dict_chord c = g_chords[i];
        uint32_t held = i == DICT_KEY_CANCEL ? before & ~quiet : before;
        if (c.key && c.key == right && held == c.mods) return i; // the right one by itself is more than either of the two
        if (!c.key && c.mods && held != c.mods && (held | mod) == c.mods) found = i;
    }
    return found;
}

int chord_by_key(uint32_t mods, uint32_t quiet, uint32_t key) {
    for (int i = 0; g_keys_on && i < DICT_KEYS; i++) {
        uint32_t held = i == DICT_KEY_CANCEL ? mods & ~quiet : mods;
        if (g_chords[i].key && g_chords[i].key == key && g_chords[i].mods == held) return i;
    }
    return -1;
}

bool chord_ends(int which, uint32_t left, uint32_t up) {
    struct dict_chord c = g_chords[which];
    return c.key ? c.key == up : (left & c.mods) != c.mods;
}
