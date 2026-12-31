// Finds what stands out in a picture of a window: icons, buttons and words that nobody gave a name. The same on every system.
#include "shapes.h"
#include <stdlib.h>
#include <string.h>

enum { CELL = 4 /* pixels of the picture to one of the grid */, STANDS_OUT = 26 /* how much brighter or darker than beside it */ };

typedef struct { int left, top, right, bottom, cells; } Heap; // cells of the grid

static int root(int *up, int i) {
    while (up[i] != i) i = up[i] = up[up[i]];
    return i;
}

// Which cells of the grid have an edge in them. `ink` has one byte for each.
static void find_ink(const uint8_t *p, int wide, int high, uint8_t *ink, int across) {
    size_t line = (size_t)wide * 4;
    for (int y = 0; y + 1 < high; y++) {
        const uint8_t *a = p + (size_t)y * line, *b = a + line;
        uint8_t *row = ink + (size_t)(y / CELL) * (size_t)across;
        for (int x = 0; x + 1 < wide; x++, a += 4, b += 4) {
            int edge = 0;
            for (int c = 0; c < 3; c++) {
                int right = abs(a[c] - a[c + 4]), down = abs(a[c] - b[c]);
                edge = right > edge ? right : edge;
                edge = down > edge ? down : edge;
            }
            row[x / CELL] |= edge > STANDS_OUT;
        }
    }
}

// Cells that touch are one shape. `reach`: how many empty cells may lie between two that belong together, side by side.
static int gather(const uint8_t *ink, int across, int down, int reach, Heap *out, int cap) {
    size_t all = (size_t)across * (size_t)down;
    int *up = malloc(all * 2 * sizeof *up), *which = up ? up + all : NULL, n = 0;
    if (!up) return 0;
    for (size_t i = 0; i < all; i++) up[i] = (int)i;
    for (int y = 0; y < down; y++) for (int x = 0; x < across; x++) {
        int i = y * across + x;
        if (!ink[i]) continue;
        for (int k = 1; k <= reach + 1 && x + k < across; k++) if (ink[i + k]) { up[root(up, i + k)] = root(up, i); break; }
        for (int k = -1; y + 1 < down && k <= 1; k++) if (x + k >= 0 && x + k < across && ink[i + across + k]) up[root(up, i + across + k)] = root(up, i);
    }
    for (size_t i = 0; i < all; i++) which[i] = -1;
    for (int y = 0; y < down; y++) for (int x = 0; x < across; x++) {
        int i = y * across + x, r;
        if (!ink[i]) continue;
        r = root(up, i);
        if (which[r] < 0) { if (n == cap) continue; which[r] = n; out[n++] = (Heap){ x, y, x, y, 0 }; }
        Heap *h = &out[which[r]];
        h->left = x < h->left ? x : h->left;
        h->right = x > h->right ? x : h->right;
        h->bottom = y;
        h->cells++;
    }
    free(up);
    return n;
}

// Makes a box as tight as what is in it.
static Shape tight(const uint8_t *p, int wide, int high, Heap h) {
    Shape s = { h.left * CELL, h.top * CELL, (h.right + 1) * CELL, (h.bottom + 1) * CELL };
    s.right = s.right < wide ? s.right : wide - 1;
    s.bottom = s.bottom < high ? s.bottom : high - 1;
    int l = s.right, t = s.bottom, r = s.left, b = s.top;
    for (int y = s.top; y < s.bottom; y++) for (int x = s.left; x < s.right; x++) {
        const uint8_t *a = p + ((size_t)y * (size_t)wide + (size_t)x) * 4, *d = a + (size_t)wide * 4;
        bool edge = false;
        for (int c = 0; c < 3 && !edge; c++) edge = abs(a[c] - a[c + 4]) > STANDS_OUT || abs(a[c] - d[c]) > STANDS_OUT;
        if (!edge) continue;
        l = x < l ? x : l, r = x + 1 > r ? x + 1 : r, t = y < t ? y : t, b = y + 1 > b ? y + 1 : b;
    }
    return r > l && b > t ? (Shape){ l, t, r + 1, b + 1 } : s;
}

int shapes_find(const uint8_t *pixels, int wide, int high, bool all, Shape *out, int cap) {
    enum { HEAPS = 4000, SMALLEST = 7 };
    int across = (wide + CELL - 1) / CELL, down = (high + CELL - 1) / CELL, n = 0;
    if (wide < 16 || high < 16) return 0;
    uint8_t *ink = calloc((size_t)across, (size_t)down);
    Heap *heaps = malloc(HEAPS * sizeof *heaps);
    if (ink && heaps) {
        find_ink(pixels, wide, high, ink, across);
        int many = gather(ink, across, down, 1, heaps, HEAPS);
        for (int i = 0; i < many && n < cap; i++) {
            Shape s = tight(pixels, wide, high, heaps[i]);
            int w = s.right - s.left, h = s.bottom - s.top;
            if (w < SMALLEST && h < SMALLEST) continue;
            if (!all && (w < 3 || h < 3 || w > wide * 2 / 3 || h > high * 2 / 3)) continue; // a line, or the frame around everything
            if (!all && (w > 24 * h || h > 12 * w) && (w < 6 || h < 6)) continue;
            out[n++] = s;
        }
    }
    free(heaps);
    free(ink);
    return n;
}

// The smallest one there, or -1.
static int shape_at(const Shape *all, int n, int x, int y) {
    int best = -1;
    long size = 0;
    for (int i = 0; i < n; i++) {
        const Shape *s = &all[i];
        if (x < s->left || x >= s->right || y < s->top || y >= s->bottom) continue;
        long area = (long)(s->right - s->left) * (s->bottom - s->top);
        if (best < 0 || area < size) { best = i; size = area; }
    }
    return best;
}

bool shapes_aim(const uint8_t *pixels, int wide, int high, int reach, int largest, int *x, int *y) {
    enum { MOST = 600 };
    Shape *all = malloc(MOST * sizeof *all);
    int n = all ? shapes_find(pixels, wide, high, true, all, MOST) : 0, at_x = -1, at_y = -1, off = reach * reach + 1;
    int is = shape_at(all, n, *x, *y);
    bool on = is >= 0 && all[is].right - all[is].left <= largest && all[is].bottom - all[is].top <= largest, moved = false; // on something already
    for (int v = *y - reach; !on && v <= *y + reach; v++) for (int u = *x - reach; u <= *x + reach; u++) { // the nearest edge
        int far_off = (u - *x) * (u - *x) + (v - *y) * (v - *y);
        if (u < 0 || v < 0 || u + 1 >= wide || v + 1 >= high || far_off >= off) continue;
        const uint8_t *a = pixels + ((size_t)v * (size_t)wide + (size_t)u) * 4, *d = a + (size_t)wide * 4;
        for (int c = 0; c < 3; c++) if (abs(a[c] - a[c + 4]) > STANDS_OUT || abs(a[c] - d[c]) > STANDS_OUT) { off = far_off; at_x = u; at_y = v; break; }
    }
    // The line around a square on a board belongs to the whole board, so an empty square stays what was meant.
    is = at_x >= 0 ? shape_at(all, n, at_x, at_y) : -1;
    if (is >= 0 && all[is].right - all[is].left <= largest && all[is].bottom - all[is].top <= largest) {
        *x = (all[is].left + all[is].right) / 2;
        *y = (all[is].top + all[is].bottom) / 2;
        moved = true;
    }
    free(all);
    return moved;
}

typedef struct { int r, g, b, n; } Mean;

// The colour that most of a part has: `out` false looks at what is in the box, true at what is right around it.
static Mean most(const uint8_t *pixels, int wide, int high, Shape s, bool out) {
    enum { EDGE = 4 };
    static const Mean NONE;
    uint16_t much[512] = { 0 };
    int best = 0, step = !out && (s.right - s.left) * (s.bottom - s.top) > 20000 ? 3 : 1;
    Mean m = NONE;
    Shape a = out ? (Shape){ s.left - EDGE, s.top - EDGE, s.right + EDGE, s.bottom + EDGE } : s;
    for (int turn = 0; turn < 2; turn++) for (int y = a.top < 0 ? 0 : a.top; y < a.bottom && y < high; y += step) for (int x = a.left < 0 ? 0 : a.left; x < a.right && x < wide; x += step) {
        if (out && x >= s.left - 1 && x < s.right + 1 && y >= s.top - 1 && y < s.bottom + 1) continue;
        const uint8_t *p = pixels + ((size_t)y * (size_t)wide + (size_t)x) * 4;
        int i = p[2] >> 5 << 6 | p[1] >> 5 << 3 | p[0] >> 5;
        if (!turn) { if (much[i] < 65535 && ++much[i] > much[best]) best = i; continue; }
        if (i == best) m.r += p[2], m.g += p[1], m.b += p[0], m.n++;
    }
    if (m.n) m.r /= m.n, m.g /= m.n, m.b /= m.n;
    return m;
}

static int apart(int r, int g, int b, Mean m) { return abs(r - m.r) + abs(g - m.g) + abs(b - m.b); }

uint32_t shapes_colour(const uint8_t *pixels, int wide, int high, Shape s) {
    Mean in = most(pixels, wide, high, s, false), around = most(pixels, wide, high, s, true);
    if (!in.n) return 0;
    if (around.n && apart(in.r, in.g, in.b, around) > 48) return (uint32_t)(in.r << 16 | in.g << 8 | in.b);
    // Only drawn on what is behind it. Its strongest pixels count, because the edges of thin lines are half of what is behind.
    int64_t r = 0, g = 0, b = 0, all = 0;
    for (int y = s.top < 0 ? 0 : s.top; y < s.bottom && y < high; y++) for (int x = s.left < 0 ? 0 : s.left; x < s.right && x < wide; x++) {
        const uint8_t *p = pixels + ((size_t)y * (size_t)wide + (size_t)x) * 4;
        int64_t far_off = apart(p[2], p[1], p[0], in);
        if (far_off < 48) continue;
        far_off *= far_off;
        r += p[2] * far_off, g += p[1] * far_off, b += p[0] * far_off, all += far_off;
    }
    return all ? (uint32_t)(r / all << 16 | g / all << 8 | b / all) : (uint32_t)(in.r << 16 | in.g << 8 | in.b);
}

void shapes_drawn(const uint8_t *pixels, int wide, int high, int cols, int rows, uint8_t *out) {
    enum { FULL = 20 }; // where one pixel in twenty stands out, there is something to see, even if it is only the edge of a button
    for (int row = 0; row < rows; row++) for (int col = 0; col < cols; col++) {
        int left = col * wide / cols, right = (col + 1) * wide / cols, top = row * high / rows, bottom = (row + 1) * high / rows, seen = 0, edges = 0;
        for (int y = top; y < bottom && y + 1 < high; y++) for (int x = left + (y & 1); x < right && x + 1 < wide; x += 2, seen++) {
            const uint8_t *a = pixels + ((size_t)y * (size_t)wide + (size_t)x) * 4, *d = a + (size_t)wide * 4;
            for (int c = 0; c < 3; c++) if (abs(a[c] - a[c + 4]) > STANDS_OUT || abs(a[c] - d[c]) > STANDS_OUT) { edges++; break; }
        }
        int much = seen ? edges * FULL * 255 / seen : 0;
        out[row * cols + col] = (uint8_t)(much > 255 ? 255 : much);
    }
}
