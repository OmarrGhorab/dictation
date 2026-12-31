// Chess: the rules, a player that thinks for as long as it's given, and a reader that finds a board in a picture of a window.
// Nothing here touches the computer. The same on every system.
#ifndef CONTROL_CHESS_H
#define CONTROL_CHESS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Squares are counted from a1 (0) over h1 (7) to h8 (63). Pieces are 1 to 6 for pawn, knight, bishop, rook, queen and king, and below zero for Black.
typedef struct { int8_t at[64]; bool black; uint8_t castles /* 1 K, 2 Q, 4 k, 8 q */; int8_t passed /* the square behind a pawn that went two, or -1 */; uint8_t quiet; uint64_t key; } Chess;
typedef struct { uint8_t from, to; int8_t into; } ChessMove; // `into`: what a pawn becomes, 2 to 5, or 0
enum { CHESS_MOVES = 256, CHESS_PAST = 512 };
typedef struct { uint64_t keys[CHESS_PAST]; int count; } ChessPast; // the positions of a game so far, because the third time is a draw

void chess_start(Chess *c);
bool chess_read(Chess *c, const char *fen);                   // the first two parts are enough. False when there aren't two kings or it makes no sense
int chess_moves(const Chess *c, ChessMove out[CHESS_MOVES]);  // all that are allowed
void chess_make(Chess *c, ChessMove m);
bool chess_check(const Chess *c);                             // whether the king of who is to move is attacked
uint64_t chess_count(const Chess *c, int deep);               // of all ways to go on for so many moves, to test the rules with
void chess_note(ChessPast *p, const Chess *c);
// The best move found within `ms`. `clock` gives milliseconds. False when there is none.
bool chess_think(const Chess *c, const ChessPast *p, uint32_t ms, uint32_t (*clock)(void), ChessMove *best);

// ---- In a picture: four bytes for each pixel, blue first, from the top left ----

typedef struct { int x, y; float square; bool grain; } ChessBoard;        // its left and top edge, and how wide a square is
// How each kind of piece looks, one side at the bottom and the other at the top, on light and dark squares.
enum { CHESS_CELLS = 12, CHESS_SOME = 100 /* a piece of which not even the side can be told */ };
typedef struct { bool known, there[13][2]; int light[2], many[2]; /* how light the pieces of Black and White are, added up */ uint8_t is[13][2][CHESS_CELLS * CHESS_CELLS]; } ChessLook;
bool chess_find(const uint8_t *pixels, int wide, int high, ChessBoard *b);
// Learns the pieces from a board of which the position is known. `black`: Black is at the bottom.
void chess_learn(const uint8_t *pixels, int wide, int high, const ChessBoard *b, const Chess *c, bool black, ChessLook *l);
// Learns them from a board where a game begins, up to three moves after that, and says who is at the bottom and where the game
// stands. False when it's any other position.
bool chess_begins(const uint8_t *pixels, int wide, int high, const ChessBoard *b, ChessLook *l, bool *black, Chess *c);
// What stands on each square, from a1 on, as in Chess. How sure that is comes back too: how many squares can't be told.
int chess_see(const uint8_t *pixels, int wide, int high, const ChessBoard *b, const ChessLook *l, bool black, int8_t at[64]);
// Finds the one or two moves that lead from the position to what is seen. How many, 0 when nothing has changed, or -1. `hope`: what
// the first one should be, or NULL.
int chess_follow(const Chess *c, const int8_t at[64], const ChessMove *hope, ChessMove went[2]);
// The same when something lies over a few squares. `left`: how many show something else after that.
int chess_follow_covered(const Chess *c, const int8_t at[64], const ChessMove *hope, ChessMove went[2], int *left);
// Takes what is seen for the position when the moves to it are lost. False when that can't be.
bool chess_guess(Chess *c, const int8_t at[64], bool black);
// Where the queen is when four pieces are shown to choose from, over the board or beside it: she comes first everywhere.
bool chess_choices(const uint8_t *pixels, int wide, int high, const ChessBoard *b, int *x, int *y);
bool chess_dead(const Chess *c);                              // nobody can win any more
#endif
