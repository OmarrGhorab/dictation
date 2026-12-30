// Plays a whole board game by itself, from pictures of the window to clicks. A model only says which game it is, once. Nothing here
// touches the computer. The same on every system.
#ifndef CONTROL_TABLE_H
#define CONTROL_TABLE_H
#include "chess.h"

typedef struct { int x, y, to_x, to_y; bool drag; } TableMove; // from one place to the other, by two clicks or by dragging. The same place twice is one click
typedef struct {
    bool on, over;
    char says[160];       // how it ended, or why it stopped
    int moves;            // own ones so far
    // From here on only table.c looks at it.
    bool found, black, asked_black, has_place;
    Chess now;
    ChessPast past;
    ChessLook look;
    ChessBoard board;
    int8_t last[64];
    uint32_t last_at, began, find_at, sure_at, moved_at, done_at;
    int tries;
    ChessMove mine;
    uint32_t think_ms;
} Table;

// `what` is what comes after "chess": nothing, "white" or "black", and the position as FEN when the game is on already.
void table_chess(Table *t, const char *what, uint32_t now);
// Takes in a picture of the whole window. True when `m` has to be done now. May take as long as `think_ms`.
bool table_step(Table *t, const uint8_t *pixels, int wide, int high, uint32_t (*clock)(void), TableMove *m);
// Nothing is done or waited for meanwhile: the person has the mouse.
void table_rests(Table *t, uint32_t now);
#endif
