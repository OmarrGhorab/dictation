// Plays a whole board game by itself, from pictures of the window to clicks. A model only says which game it is, once. Nothing here
// touches the computer. The same on every system.
#ifndef CONTROL_TABLE_H
#define CONTROL_TABLE_H
#include "chess.h"
#include "grid.h"

// From one place to the other, by two clicks or by dragging. The same place twice is one click. Or an arrow key, 1 to 4 for left, right,
// up and down. `away`: then the mouse has to leave the board, because what lies under it may look different.
// `pause`: how long to think about it before the hand moves, in milliseconds.
typedef struct { int x, y, to_x, to_y; bool drag, away; int key; uint32_t pause; } TableMove;
typedef struct {
    bool on, over;
    char says[160];       // how it ended, or why it stopped
    int moves;            // own ones so far
    // From here on only table.c looks at it.
    bool found, bare, black, asked_black, has_place;
    Chess now, prior;     // and before the last move, which may have been read while the piece was still sliding
    ChessPast past;
    int prior_count;      // of `past` then, or 0
    bool thought;         // `mine` is found, and waits for one more look at the board
    ChessLook look;
    ChessBoard board;
    int8_t last[64];
    uint32_t last_at, began, find_at, sure_at, moved_at, done_at;
    int tries, picks;     // `picks`: how often a queen was chosen without the pawn getting there
    ChessMove mine;
    uint32_t find_ms;     // how long the board is looked for
    uint32_t grew_at;     // when much of the window looked different last, before there was a board
    uint32_t spots[24 * 24];
    uint32_t think_ms, took;  // `took`: how long the board needed at most to show a move
    bool drags;           // it took the last move by dragging
    int game;             // 0 chess, or a GRID_... number
    Grid grid;
    GridKinds kinds;
    int8_t cells[GRID_CELLS], own[GRID_CELLS]; // what each cell looked like last, and whose it is or how much
    int empty, pressed, way, rank[GRID_KINDS]; // kinds: that of an empty cell. `pressed`: the cell or column that waits to be taken, or -1
    bool begun, second, shaky, covered;    // `shaky`: which of the first two kinds is the 2 isn't sure yet
    bool calm;             // takes its time, as somebody who thinks about the moves and has a hand on the mouse
    uint32_t luck;
    int mine_kind, their_kind, fresh_from, alike;
} Table;

// The game that a line of a model's answer names: "chess", "three", "four" or "2048". What comes after it: nothing, or "calm" for a
// player that takes its time. After "chess" also "white" or "black", and the position as FEN when the game is on already. After "2048":
// the sixteen numbers, when it's on already. False when it's none.
bool table_begin(Table *t, const char *line, uint32_t now);
// Takes in a picture of the whole window. True when `m` has to be done now. May take as long as `think_ms`.
bool table_step(Table *t, const uint8_t *pixels, int wide, int high, uint32_t (*clock)(void), TableMove *m);
// Nothing is done or waited for meanwhile: the person has the mouse.
void table_rests(Table *t, uint32_t now);
// The last move wasn't made, because something came between while it was thought about. It comes again.
void table_waits(Table *t);
#endif
