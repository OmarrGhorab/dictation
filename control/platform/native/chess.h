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

typedef struct { int x, y; float square; } ChessBoard;        // its left and top edge, and how wide a square is
typedef struct { int own[3], theirs[3]; bool known, black; } ChessLook; // what the pieces at the bottom and at the top look like, and whether Black is at the bottom
bool chess_find(const uint8_t *pixels, int wide, int high, ChessBoard *b);
// What stands on each square, from the top left as it is seen: 0 nothing, 1 a piece of the side at the bottom, 2 one of the other
// side, 3 something that can't be told. The first time the pieces are looked at as they stand when a game begins.
bool chess_see(const uint8_t *pixels, int wide, int high, const ChessBoard *b, ChessLook *l, uint8_t out[64]);
void chess_shape(const Chess *c, bool black, uint8_t out[64]); // the same for a position
#endif
