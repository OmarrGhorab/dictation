#include "grid.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// ---- Finding it ----

typedef struct { int l, t, r, b, n, at; } Part; // a stretch of one colour, with its frame, how many pixels it has, and which is the first

static int apart(const uint8_t *a, const uint8_t *b) { return abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]); }
static int top_of(int *up, int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }

// All stretches of one colour that are large enough for a cell or a line.
static Part *parts(const uint8_t *p, int wide, int high, int *count) {
    enum { LIKE = 14, LEAST = 40 };
    int *up = malloc((size_t)wide * (size_t)high * sizeof *up);
    Part *all = NULL;
    *count = 0;
    if (!up) return NULL;
    for (int y = 0; y < high; y++) for (int x = 0; x < wide; x++) {
        int i = y * wide + x;
        const uint8_t *here = p + (size_t)i * 4;
        up[i] = x && apart(here, here - 4) <= LIKE ? top_of(up, i - 1) : i;
        if (y && apart(here, here - (size_t)wide * 4) <= LIKE) { int a = top_of(up, i), b = top_of(up, i - wide); if (a != b) up[a > b ? a : b] = a > b ? b : a; }
    }
    int cap = 0, n = 0;
    int *size = calloc((size_t)wide * (size_t)high, sizeof *size);
    for (int i = 0; size && i < wide * high; i++) size[top_of(up, i)]++;
    for (int i = 0; size && i < wide * high; i++) if (size[i] >= LEAST) cap++;
    all = cap ? malloc((size_t)cap * sizeof *all) : NULL;
    for (int i = 0; all && i < wide * high; i++) {
        int t = top_of(up, i), x = i % wide, y = i / wide;
        if (t == i) { if (size[i] < LEAST) { size[i] = -1; continue; } all[n] = (Part){ x, y, x, y, size[i], i }; size[i] = n++; }
        else if (size[t] >= 0) { Part *q = &all[size[t]]; if (x < q->l) q->l = x; if (x > q->r) q->r = x; if (y > q->b) q->b = y; }
    }
    free(size);
    free(up);
    *count = n;
    return all;
}

static bool beside(int a, int b, int by) { return abs(a - b) <= by; }

static const Part *there(const Part *all, int n, int x, int y, int w, int h, int by) {
    for (int i = 0; i < n; i++) if (beside(all[i].l, x, by) && beside(all[i].t, y, by) && beside(all[i].r - all[i].l, w, by + 2) && beside(all[i].b - all[i].t, h, by + 2)) return &all[i];
    return NULL;
}

// Cells of one size beside and below each other.
static bool find_cells(const Part *all, int n, int cols, int rows, Grid *g) {
    float best = 0;
    for (int i = 0; i < n; i++) {
        int w = all[i].r - all[i].l, h = all[i].b - all[i].t;
        if (w < 14 || h < 14 || w > 2 * h || h > 2 * w) continue;
        int by = 2 + w / 30;
        for (int k = 0; k < n; k++) { // its neighbour to the right says how far it is from one to the next
            int dx = all[k].l - all[i].l;
            if (dx <= w || dx > w * 2 || !beside(all[k].t, all[i].t, by) || !beside(all[k].r - all[k].l, w, by + 2) || !beside(all[k].b - all[k].t, h, by + 2)) continue;
            int dy = dx + h - w, have = 0;
            const Part *under = there(all, n, all[i].l, all[i].t + dy, w, h, by + 2);
            if (under) dy = under->t - all[i].t;
            for (int c = 0; c < cols * rows; c++) have += there(all, n, all[i].l + dx * (c % cols), all[i].t + dy * (c / cols), w, h, by + (c % cols + c / cols) / 2) != NULL;
            if (have * 100 < cols * rows * 88) continue;
            // More of them on any side: this is a part of something larger.
            bool more = false;
            for (int r = 0; r < rows && !more; r++) more = there(all, n, all[i].l - dx, all[i].t + dy * r, w, h, by) || there(all, n, all[i].l + dx * cols, all[i].t + dy * r, w, h, by + 3);
            // The piece that is to be dropped next waits over one of the seven columns.
            int above = 0;
            for (int c = 0; c < cols && !more; c++) {
                above += there(all, n, all[i].l + dx * c, all[i].t - dy, w, h, by) != NULL;
                more = above > (cols == 7) || there(all, n, all[i].l + dx * c, all[i].t + dy * rows, w, h, by + 3);
            }
            if (more || (float)(w * h) <= best) continue;
            const Part *last = there(all, n, all[i].l + dx * (cols - 1), all[i].t + dy * (rows - 1), w, h, by + (cols + rows) / 2);
            float ax = last ? (float)(last->l - all[i].l) / (float)(cols - 1) : (float)dx, ay = last ? (float)(last->t - all[i].t) / (float)(rows - 1) : (float)dy;
            best = (float)(w * h);
            *g = (Grid){ (float)all[i].l, (float)all[i].t, ax, ay, (float)w + 1, (float)h + 1, cols, rows };
        }
    }
    return best > 0;
}

// Lines that cross, as somebody draws three in a row on paper: two that stand and two that lie, in one piece or in four.
static bool find_lines(const uint8_t *p, int wide, const Part *all, int n, Grid *g) {
    for (int i = 0; i < n; i++) { // in one piece
        int w = all[i].r - all[i].l + 1, h = all[i].b - all[i].t + 1;
        if (w < 60 || h < 60 || w > h * 5 / 4 || h > w * 5 / 4 || all[i].n * 100 > w * h * 40) continue;
        int from[2][4] = { { 0 } }, to[2][4] = { { 0 } }, runs[2] = { 0 };
        const uint8_t *ink = p + (size_t)all[i].at * 4;
        for (int way = 0; way < 2; way++) {
            int length = way ? h : w, other = way ? w : h, in = 0;
            for (int a = 0; a < length && runs[way] < 4; a++) {
                int same = 0, many = 0;
                for (int b = other / 20; b < other - other / 20; b += 2, many++) {
                    const uint8_t *q = p + ((size_t)(all[i].t + (way ? a : b)) * (size_t)wide + (size_t)(all[i].l + (way ? b : a))) * 4;
                    same += apart(ink, q) <= 60;
                }
                bool line = same * 100 >= many * 90;
                if (line && !in) from[way][runs[way]] = a, in = 1;
                if (!line && in) to[way][runs[way]++] = a, in = 0;
            }
        }
        if (runs[0] != 2 || runs[1] != 2) continue;
        int x1 = (from[0][0] + to[0][0]) / 2, x2 = (from[0][1] + to[0][1]) / 2, y1 = (from[1][0] + to[1][0]) / 2, y2 = (from[1][1] + to[1][1]) / 2, thick = to[0][0] - from[0][0];
        if (!beside(x1 * 3, w, w / 3) || !beside(x2 * 3, w * 2, w / 3) || !beside(y1 * 3, h, h / 3) || !beside(y2 * 3, h * 2, h / 3)) continue;
        *g = (Grid){ (float)(all[i].l + x2 - 2 * (x2 - x1) + thick), (float)(all[i].t + y2 - 2 * (y2 - y1) + thick), (float)(x2 - x1), (float)(y2 - y1), (float)(x2 - x1 - 2 * thick), (float)(y2 - y1 - 2 * thick), 3, 3 };
        return true;
    }
    return false;
}

bool grid_find(const uint8_t *pixels, int wide, int high, int game, Grid *g) {
    int n = 0;
    Part *all = parts(pixels, wide, high, &n);
    if (!all) return false;
    bool ok = find_cells(all, n, game == GRID_THREE ? 3 : game == GRID_FOUR ? 7 : 4, game == GRID_THREE ? 3 : game == GRID_FOUR ? 6 : 4, g) || (game == GRID_THREE && find_lines(pixels, wide, all, n, g));
    free(all);
    return ok;
}

void grid_middle(const Grid *g, int cell, int *x, int *y) {
    *x = (int)(g->x + g->across * (float)(cell % g->cols) + g->wide / 2);
    *y = (int)(g->y + g->down * (float)(cell / g->cols) + g->high / 2);
}

long grid_apart(const GridKinds *k, int a, int b) {
    long sum = 0;
    for (int q = 0; q < GRID_PRINT; q++) { int d = k->is[a][q] - k->is[b][q]; sum += d * d; }
    return sum;
}

bool grid_see(const uint8_t *pixels, int wide, int high, const Grid *g, GridKinds *k, int8_t out[GRID_CELLS]) {
    enum { SIDE = 8, FINE = 4 };
    const long unlike = g->cols == 4 ? 60 : 260; // 128 and 256 have nearly the same colour, and the same place never looks different
    for (int c = 0; c < g->cols * g->rows; c++) {
        uint8_t is[GRID_PRINT];
        float left = g->x + g->across * (float)(c % g->cols), top = g->y + g->down * (float)(c / g->cols);
        for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
            int sum[3] = { 0 };
            for (int v = 0; v < FINE * FINE; v++) {
                int px = (int)(left + g->wide * (0.14f + 0.72f * ((float)x + ((float)(v % FINE) + 0.5f) / FINE) / SIDE)), py = (int)(top + g->high * (0.14f + 0.72f * ((float)y + ((float)(v / FINE) + 0.5f) / FINE) / SIDE));
                px = px < 0 ? 0 : px >= wide ? wide - 1 : px, py = py < 0 ? 0 : py >= high ? high - 1 : py;
                const uint8_t *q = pixels + ((size_t)py * (size_t)wide + (size_t)px) * 4;
                for (int i = 0; i < 3; i++) sum[i] += q[i];
            }
            for (int i = 0; i < 3; i++) is[(y * SIDE + x) * 3 + i] = (uint8_t)(sum[i] / (FINE * FINE));
        }
        long least = 0;
        int best = -1;
        for (int i = 0; i < k->count; i++) {
            long far_off = 0;
            for (int q = 0; q < GRID_PRINT; q++) { int d = is[q] - k->is[i][q]; far_off += d * d; }
            if (best < 0 || far_off < least) best = i, least = far_off;
        }
        if (best < 0 || least > unlike * GRID_PRINT) {
            if (k->count == GRID_KINDS) return false;
            memcpy(k->is[best = k->count++], is, sizeof is);
        }
        out[c] = (int8_t)best;
    }
    return true;
}

// ---- Three and four in a row ----

int grid_won(const int8_t *at, int game) {
    int cols = game == GRID_THREE ? 3 : 7, rows = game == GRID_THREE ? 3 : 6, need = game == GRID_THREE ? 3 : 4;
    static const int8_t WAYS[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
    bool full = true;
    for (int c = 0; c < cols * rows; c++) {
        if (!at[c]) { full = false; continue; }
        for (int w = 0; w < 4; w++) {
            int x = c % cols, y = c / cols, n = 0;
            for (; n < need && x >= 0 && y >= 0 && x < cols && y < rows && at[y * cols + x] == at[c]; n++) x += WAYS[w][0], y += WAYS[w][1];
            if (n == need) return at[c];
        }
    }
    return full ? 3 : 0;
}

static int three(int8_t *at, int who, int deep) { // for whoever is to move
    int won = grid_won(at, GRID_THREE), best = -100;
    if (won == 3) return 0;
    if (won) return won == who ? 20 - deep : deep - 20;
    for (int i = 0; i < 9; i++) if (!at[i]) { at[i] = (int8_t)who; int v = -three(at, 3 - who, deep + 1); at[i] = 0; if (v > best) best = v; }
    return best;
}

int grid_three(const int8_t at[9]) {
    static const int8_t ORDER[9] = { 4, 0, 2, 6, 8, 1, 3, 5, 7 };
    int8_t t[9];
    int best = -100, to = -1;
    memcpy(t, at, 9);
    if (grid_won(t, GRID_THREE)) return -1;
    for (int k = 0; k < 9; k++) { int i = ORDER[k]; if (t[i]) continue; t[i] = 1; int v = -three(t, 2, 1); t[i] = 0; if (v > best) best = v, to = i; }
    return to;
}

// Four in a row with one bit for each place: seven columns of seven, of which the topmost is always empty.
typedef struct { uint32_t (*clock)(void); uint32_t from, ms, nodes; bool over; struct { uint64_t key; int8_t worth, deep, kind, best; } *known; } Four;
enum { FOUR_KNOWN = 1 << 18 };
static bool lines_up(uint64_t b) { for (int d = 1; d < 9; d += d == 1 ? 5 : 1) { uint64_t m = b & (b >> d); if (m & (m >> (2 * d))) return true; } return false; }

static int open_lines(uint64_t mine, uint64_t theirs) { // how many fours could still be made, more for what is there already
    static uint64_t all[69];
    static int n;
    if (!n) {
        static const int8_t W[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
        for (int c = 0; c < 7; c++) for (int r = 0; r < 6; r++) for (int w = 0; w < 4; w++) { int x = c + 3 * W[w][0], y = r + 3 * W[w][1]; if (x > 6 || y > 5 || y < 0) continue; uint64_t m = 0; for (int i = 0; i < 4; i++) m |= 1ull << ((c + i * W[w][0]) * 7 + r + i * W[w][1]); all[n++] = m; }
    }
    int v = 0;
    for (int i = 0; i < n; i++) { int a = __builtin_popcountll(all[i] & mine), b = __builtin_popcountll(all[i] & theirs); if (!b) v += a * a; if (!a) v -= b * b; }
    return v;
}

static int four(Four *f, uint64_t mine, uint64_t all, int deep, int low, int high, int placed) {
    static const int8_t ORDER[7] = { 3, 2, 4, 1, 5, 0, 6 };
    if (!(++f->nodes & 1023) && f->clock() - f->from >= f->ms) f->over = true;
    if (f->over || placed == 42) return 0;
    if (!deep) { int v = open_lines(mine, mine ^ all); return v > 60 ? 60 : v < -60 ? -60 : v; }
    uint64_t key = mine * 3 + all + ((uint64_t)1 << 62);
    size_t slot = (size_t)((key * 0x9e3779b97f4a7c15u) >> 46);
    int first = -1, was = low, best = -127, to = -1;
    if (f->known[slot].key == key) {
        first = f->known[slot].best;
        int v = f->known[slot].worth, kind = f->known[slot].kind;
        if (f->known[slot].deep >= deep && (kind == 0 || (kind == 1 && v >= high) || (kind == 2 && v <= low))) return v;
    }
    for (int k = -1; k < 7; k++) {
        int c = k < 0 ? first : ORDER[k];
        if (c < 0 || (k >= 0 && c == first) || (all >> (c * 7 + 5) & 1)) continue;
        uint64_t next = all | (all + (1ull << (c * 7))), mover = mine | (next ^ all);
        int v = lines_up(mover) ? 120 - placed : -four(f, mover ^ next, next, deep - 1, -high, -low, placed + 1);
        if (f->over) return 0;
        if (v > best) best = v, to = c;
        if (v > low) low = v;
        if (low >= high) break;
    }
    f->known[slot].key = key, f->known[slot].worth = (int8_t)best, f->known[slot].deep = (int8_t)deep, f->known[slot].kind = (int8_t)(best >= high ? 1 : best <= was ? 2 : 0), f->known[slot].best = (int8_t)to;
    return best;
}

int grid_four(const int8_t at[42], uint32_t ms, uint32_t (*clock)(void)) {
    uint64_t mine = 0, all = 0;
    int placed = 0, best = -1;
    if (grid_won(at, GRID_FOUR)) return -1;
    for (int i = 0; i < 42; i++) if (at[i]) { uint64_t bit = 1ull << ((i % 7) * 7 + 5 - i / 7); all |= bit; if (at[i] == 1) mine |= bit; placed++; }
    static const int8_t ORDER[7] = { 3, 2, 4, 1, 5, 0, 6 };
    for (int k = 0; k < 7 && best < 0; k++) if (!at[ORDER[k]]) best = ORDER[k];
    Four f = { .clock = clock, .from = clock(), .ms = ms, .known = calloc(FOUR_KNOWN, sizeof *f.known) };
    if (!f.known) return best;
    for (int deep = 1; deep <= 42 - placed; deep++) {
        int v = four(&f, mine, all, deep, -127, 127, placed);
        if (f.over) break;
        size_t slot = (size_t)(((mine * 3 + all + ((uint64_t)1 << 62)) * 0x9e3779b97f4a7c15u) >> 46);
        if (f.known[slot].best >= 0) best = f.known[slot].best;
        if (abs(v) > 70) break;
    }
    free(f.known);
    return best;
}

// ---- 2048 ----

bool grid_slide(const uint8_t at[16], int way, uint8_t out[16], bool merged[16]) {
    bool moved = false;
    uint8_t to[16] = { 0 };
    bool joined[16] = { false };
    for (int line = 0; line < 4; line++) {
        int n = 0;
        uint8_t last = 0;
        for (int i = 0; i < 4; i++) {
            int k = way & 1 ? 3 - i : i, from = way < 2 ? line * 4 + k : k * 4 + line;
            if (!at[from]) continue;
            int slot = n;
            if (last && last == at[from]) { slot = --n; last = 0; } else last = at[from];
            int q = way & 1 ? 3 - slot : slot, there_at = way < 2 ? line * 4 + q : q * 4 + line;
            joined[there_at] = !last;
            to[there_at] = (uint8_t)(at[from] + !last);
            n = slot + 1;
            moved |= there_at != from;
        }
    }
    memcpy(out, to, 16);
    if (merged) memcpy(merged, joined, sizeof joined);
    return moved;
}

static float g_line[65536]; // how good a line is, from its four numbers

static void make_lines(void) {
    if (g_line[1] != 0) return;
    for (int i = 0; i < 65536; i++) {
        int v[4] = { i & 15, i >> 4 & 15, i >> 8 & 15, i >> 12 }, empty = 0, joins = 0;
        float sum = 0, up = 0, down = 0;
        for (int k = 0; k < 4; k++) { empty += !v[k]; sum += powf((float)v[k], 3.5f); if (k && v[k] && v[k] == v[k - 1]) joins++; }
        for (int k = 1; k < 4; k++) { float d = powf((float)v[k], 4) - powf((float)v[k - 1], 4); if (d > 0) up += d; else down -= d; }
        g_line[i] = 200000 + 270.0f * (float)empty + 700.0f * (float)joins - 47.0f * (up < down ? up : down) - 11.0f * sum;
    }
}

static float worth(const uint8_t at[16]) {
    float v = 0;
    for (int i = 0; i < 4; i++) {
        v += g_line[(at[i * 4] & 15) | (at[i * 4 + 1] & 15) << 4 | (at[i * 4 + 2] & 15) << 8 | (at[i * 4 + 3] & 15) << 12];
        v += g_line[(at[i] & 15) | (at[i + 4] & 15) << 4 | (at[i + 8] & 15) << 8 | (at[i + 12] & 15) << 12];
    }
    return v;
}

typedef struct { uint32_t (*clock)(void); uint32_t from, ms, nodes; bool over; } Tiles;

static float move_tiles(Tiles *t, const uint8_t at[16], int deep, float odds, int *way);
static float comes(Tiles *t, const uint8_t at[16], int deep, float odds) { // a new one comes in any empty place
    int empty = 0;
    float sum = 0;
    if (!(++t->nodes & 255) && t->clock() - t->from >= t->ms) t->over = true;
    if (t->over) return 0;
    if (deep <= 0 || odds < 0.0002f) return worth(at);
    for (int i = 0; i < 16; i++) empty += !at[i];
    uint8_t n[16];
    memcpy(n, at, 16);
    for (int i = 0; i < 16; i++) {
        if (at[i]) continue;
        n[i] = 1, sum += 0.9f * move_tiles(t, n, deep - 1, odds * 0.9f / (float)empty, NULL);
        n[i] = 2, sum += 0.1f * move_tiles(t, n, deep - 1, odds * 0.1f / (float)empty, NULL);
        n[i] = 0;
    }
    return empty ? sum / (float)empty : worth(at);
}

static float move_tiles(Tiles *t, const uint8_t at[16], int deep, float odds, int *way) {
    float best = 0;
    if (way) *way = -1;
    for (int w = 0; w < 4; w++) {
        uint8_t next[16];
        if (!grid_slide(at, w, next, NULL)) continue;
        float v = comes(t, next, deep, odds) + 1;
        if (t->over) return 0;
        if (v > best) { best = v; if (way) *way = w; }
    }
    return best;
}

int grid_tiles(const uint8_t at[16], uint32_t ms, uint32_t (*clock)(void)) {
    Tiles t = { .clock = clock, .from = clock(), .ms = ms };
    int way = -1;
    make_lines();
    for (int deep = 0; deep < 8; deep++) {
        int next;
        move_tiles(&t, at, deep, 1, &next);
        if (t.over) break;
        way = next;
        if (way < 0 || clock() - t.from > ms / 4) break;
    }
    return way;
}
