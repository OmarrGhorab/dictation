// What stands out in a picture (shapes.c). Pictures have four bytes for each pixel, blue first, from the top left.
#ifndef CONTROL_SHAPES_H
#define CONTROL_SHAPES_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { int left, top, right, bottom; } Shape;
// `all`: also single lines, and what fills the picture.
int shapes_find(const uint8_t *pixels, int wide, int high, bool all, Shape *out, int cap);
// Moves a point that lies beside something onto its middle, when that is no larger than `largest`. True when it was moved.
bool shapes_aim(const uint8_t *pixels, int wide, int high, int reach, int largest, int *x, int *y);
// The colour somebody would call it by, as 0xRRGGBB: what fills it, when that is another than what is around it, or else what is drawn in it.
uint32_t shapes_colour(const uint8_t *pixels, int wide, int high, Shape s);
// How much is drawn in each of `cols` times `rows` equal parts of a picture, from 0 for nothing to 255. Soft shades count as nothing.
void shapes_drawn(const uint8_t *pixels, int wide, int high, int cols, int rows, uint8_t *out);
#endif
