// Plays: does the moves a model wrote, one after the other, and watches parts of the screen for what it wrote to answer at once.
// Nothing here touches the computer or waits. `game_step` is called for every picture, and says through `Hands` what to do.
#ifndef CONTROL_GAME_H
#define CONTROL_GAME_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { int x, y, w, h; } Box;
typedef struct { const uint8_t *pixels; Box box; } Frame; // which part of the window it shows; four bytes for each pixel, blue first
typedef struct {
    void *to;
    void (*key)(void *to, const char *name, bool down);
    void (*button)(void *to, int which, bool down); // 0 left, 1 right, 2 middle
    void (*move)(void *to, int x, int y);
    void (*turn)(void *to, int dx, int dy);
    void (*wheel)(void *to, int notches);
} Hands;

enum { GAME_RULES = 8, GAME_MOVES = 512, GAME_DOES = 24, GAME_HELD = 8, GAME_NAME = 12 };
typedef struct { uint8_t what; int8_t held; int16_t a, b; uint16_t rest; char keys[24]; } Move;
typedef struct { int r, g, b, off; } Tint; // `off`: how far a colour may be from it
typedef struct {
    uint8_t when; bool none, was, it, seen; Tint tint, mine; Box in, home; char less[GAME_NAME], more[GAME_NAME]; bool upright, across, along;
    uint32_t every, fired, last; Move does[GAME_DOES]; int count, at; uint32_t next; int x, y, mx, my; int8_t leans; uint8_t *before; size_t kept;
} Rule;
typedef struct {
    Move moves[GAME_MOVES]; int count, at; uint32_t next;
    Rule rules[GAME_RULES]; int rule_count;
    char held[GAME_HELD][GAME_NAME]; uint8_t buttons;
    int wide, high, in_wide, in_high, last_x, last_y;
    uint32_t steps; int skipped;
} Game;

// The picture the model saw: three bytes for each pixel, blue first, from the bottom left, each line filled up to four bytes.
typedef struct { const uint8_t *pixels; int wide, high; } Seen;

// Takes in what the model wrote, for a window of this size. Without `keep` in it the rules from before are gone. What is held stays held.
void game_read(Game *g, const char *text, size_t len, int wide, int high, const Seen *seen, uint32_t now, const Hands *h);
bool game_watches(const Game *g, Box *all);           // the part of the window its rules need to see. False when they need none
void game_step(Game *g, const Frame *f, uint32_t now, const Hands *h); // `f` can be NULL
bool game_moves(const Game *g, uint32_t now);         // whether some of the moves are left
void game_let_go(Game *g, const Hands *h);            // of every key and button
void game_drop(Game *g, const Hands *h);              // forgets everything
size_t game_report(const Game *g, char *out, size_t cap); // which rules did something, and how often
#endif
