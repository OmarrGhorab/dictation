// What the C code here calls in Blood (control/play): finding things in pictures, and playing. Those functions are written in Blood,
// with @export and the same names, so a change here needs the same change there. scripts/check-native.py compares the two.
// Pictures have four bytes for each pixel, blue first, from the top left, and `bytes` is the size of all of it.
// Blood stops the program when a bool in a struct that it gets is neither 0 nor 1, so begin every struct with { 0 }.
#ifndef CONTROL_PLAY_H
#define CONTROL_PLAY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---- shapes.blood: what stands out in a picture ----

typedef struct { int32_t left, top, right, bottom; } Shape;
// `all`: also single lines, and what fills the picture. Returns how many.
int32_t shapes_find(const uint8_t *pixels, size_t bytes, int32_t wide, int32_t high, bool all, Shape *out, size_t cap);
// Moves a point that lies beside something onto its middle, when that is no larger than `largest`. True when it was moved.
bool shapes_aim(const uint8_t *pixels, size_t bytes, int32_t wide, int32_t high, int32_t reach, int32_t largest, int32_t *x, int32_t *y);
// The colour somebody would call it by, as 0xRRGGBB: what fills it, when that is another than what is around it, or else what is drawn in it.
uint32_t shapes_colour(const uint8_t *pixels, size_t bytes, int32_t wide, int32_t high, const Shape *s);
// How much is drawn in each of `cols` times `rows` equal parts of a picture, from 0 for nothing to 255. Soft shades count as nothing.
void shapes_drawn(const uint8_t *pixels, size_t bytes, int32_t wide, int32_t high, int32_t cols, int32_t rows, uint8_t *out, size_t cap);

// ---- game.blood: the moves and rules a model writes ----

typedef struct { int32_t x, y, w, h; } Box;
// Functions, as numbers: void key(const uint8_t *name, bool down), void button(int32_t which, bool down) with 0 left, 1 right and 2 middle,
// void go(int32_t x, int32_t y), void turn(int32_t dx, int32_t dy), void wheel(int32_t notches).
typedef struct { uint64_t key, button, go, turn, wheel; } Hands;
uint64_t game_new(void);
// Takes in what the model wrote, for a window of this size. `seen`: the picture it saw, three bytes for each pixel, blue first, from the
// bottom left, each line filled up to four bytes; or NULL and 0.
void game_read(uint64_t game, const uint8_t *text, size_t len, int32_t wide, int32_t high, const uint8_t *seen, size_t seen_bytes, int32_t seen_wide, int32_t seen_high, uint32_t now, const Hands *hands);
bool game_watches(uint64_t game, Box *all); // the part of the window its rules need to see. False when they need none
void game_step(uint64_t game, const uint8_t *pixels, size_t bytes, const Box *part, uint32_t now, const Hands *hands); // NULL and 0 when there is no new picture
bool game_moves(uint64_t game, uint32_t now); // whether some of the moves are left
void game_has(uint64_t game, int32_t *moves, int32_t *rules);
void game_let_go(uint64_t game, const Hands *hands); // of every key and button
void game_drop(uint64_t game, const Hands *hands);   // forgets everything
void game_report(uint64_t game, uint8_t *out, size_t cap); // which rules did something, and how often

// ---- table.blood: whole board games ----

// From one place to the other, by two clicks or by dragging. The same place twice is one click. Or an arrow key, 1 to 4 for left, right,
// up and down. `away`: then the mouse has to leave the board. `pause`: how long to think about it before the hand moves, in milliseconds.
typedef struct { int32_t x, y, to_x, to_y; bool drag, away; int32_t key; uint32_t pause; } TableMove;
typedef struct { bool over, calm, found, bare; } TableState; // `bare`: its board is there, and the pieces aren't yet
bool table_named(const uint8_t *line, size_t len);             // whether the line names a game
uint64_t table_begin(const uint8_t *line, size_t len, uint32_t now); // 0 when it names none
TableState table_state(uint64_t table);
// Takes in a picture of the whole window. True when `m` has to be done now. `clock`: uint32_t clock(void), in milliseconds, as a number.
bool table_step(uint64_t table, const uint8_t *pixels, size_t bytes, int32_t wide, int32_t high, uint64_t clock, TableMove *m);
void table_rests(uint64_t table, uint32_t now); // nothing is done or waited for meanwhile: the person has the mouse
void table_waits(uint64_t table);               // the last move wasn't made, because something came between. It comes again
void table_end(uint64_t table, uint8_t *says, size_t cap); // forgets the game, and writes how it ended or why it stopped
#endif
