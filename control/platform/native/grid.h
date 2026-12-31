// Finds the board of a small game in a picture, tells what lies on it, and knows the best move. Nothing here touches the computer.
// The same on every system.
#ifndef CONTROL_GRID_H
#define CONTROL_GRID_H
#include <stdbool.h>
#include <stdint.h>

enum { GRID_THREE = 1 /* three in a row on 3 by 3 */, GRID_FOUR /* four in a row, 7 by 6 */, GRID_TILES /* 2048, 4 by 4 */ };
enum { GRID_CELLS = 42, GRID_PRINT = 8 * 8 * 3, GRID_KINDS = 48 };
typedef struct { float x, y, across, down, wide, high; int cols, rows; } Grid; // the first cell's left and top, from one to the next, and how large they are
bool grid_find(const uint8_t *pixels, int wide, int high, int game, Grid *g);
void grid_middle(const Grid *g, int cell, int *x, int *y);           // cells are counted line by line from the top left

// What lies in a cell looks like one of the kinds that were seen before, or is a new one.
typedef struct { uint8_t is[GRID_KINDS][GRID_PRINT]; int count; } GridKinds;
long grid_apart(const GridKinds *k, int a, int b);
bool grid_see(const uint8_t *pixels, int wide, int high, const Grid *g, GridKinds *k, int8_t out[GRID_CELLS]); // false when there are too many kinds

// `at`: 0 nothing, 1 mine, 2 theirs. The cell to press, or for four in a row the column. Below zero when nobody can move any more.
int grid_three(const int8_t at[9]);
int grid_four(const int8_t at[42], uint32_t ms, uint32_t (*clock)(void));
int grid_won(const int8_t *at, int game);                            // 1 or 2 when one of them has won, 3 when the board is full, otherwise 0
// 2048: each cell holds how often two was doubled: 0 nothing, 1 for 2, 2 for 4. 0 left, 1 right, 2 up, 3 down, or below zero.
int grid_tiles(const uint8_t at[16], uint32_t ms, uint32_t (*clock)(void));
bool grid_slide(const uint8_t at[16], int way, uint8_t out[16], bool merged[16]); // what a move makes of it before a new one comes. False when it changes nothing
#endif
