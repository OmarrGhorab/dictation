#include "table.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FIND_MS = 4000, COMES_MS = 25000, NUMBERS_MS = 60000, GROWS_MS = 10000, STILL_MS = 45, STRANGE_MS = 250, AGAIN_MS = 1100, TOOK_MOST = 2500, PICK_MS = 280, GUESS_MS = 2500, LOST_MS = 6000, MANY_MS = 1200, COVERED_MS = 1200, LONELY_MS = 120000, DOUBT_MS = 3000, SECOND_MS = 700, TRIES = 5, THINK_MS = 150, TILES_MS = 12, TAKEN_MS = 1300, ALONE_MS = 5000 };

bool table_begin(Table *t, const char *what, uint32_t now) {
    static const struct { const char *name; int game; } GAMES[] = { { "chess", 0 }, { "three", GRID_THREE }, { "four", GRID_FOUR }, { "2048", GRID_TILES } };
    int i = 0;
    while (i < 4 && (strncmp(what, GAMES[i].name, strlen(GAMES[i].name)) || (what[strlen(GAMES[i].name)] > ' '))) i++;
    if (i == 4) return false;
    *t = (Table){ .on = true, .began = now, .sure_at = now, .done_at = now, .think_ms = i == 3 ? TILES_MS : THINK_MS, .took = 500, .game = GAMES[i].game, .pressed = -1, .mine_kind = -1, .their_kind = -1 };
    what += strlen(GAMES[i].name);
    while (*what == ' ') what++;
    // Its page was opened just now, and may take long to come.
    t->find_ms = FIND_MS;
    if (!strncmp(what, "comes", 5)) { what += 5; t->find_ms = COMES_MS; }
    while (*what == ' ') what++;
    if (!strncmp(what, "calm", 4) && what[4] <= ' ') { what += 4; t->calm = true; t->luck = now | 1; }
    while (*what == ' ') what++;
    if (t->game == GRID_TILES) {
        int n = 0;
        for (char *next; n < 16; n++, what = next) { while (*what && (*what < '0' || *what > '9')) what++; long v = strtol(what, &next, 10); if (next == what) break; for (t->own[n] = 0; v > 1; v /= 2) t->own[n]++; }
        t->has_place = n == 16;
    }
    if (t->game) return true;
    if (!strncmp(what, "white", 5)) what += 5;
    else if (!strncmp(what, "black", 5)) { what += 5; t->asked_black = true; }
    while (*what == ' ' || *what == ':') what++;
    t->has_place = *what && chess_read(&t->now, what);
    return true;
}

void table_rests(Table *t, uint32_t now) { t->sure_at = t->done_at = t->moved_at = t->last_at = now; if (!t->found) t->began = now; }

void table_waits(Table *t) {
    if (t->tries) t->tries--;
    if (!t->game && t->moves) t->moves--;
}

static bool ends(Table *t, const char *says) { t->over = true; snprintf(t->says, sizeof t->says, "%s", says); return false; }

// Whether to look no longer for a board. A page that was opened just now gets more time for as long as more of it keeps coming. Small
// things that move all the time, like fireworks around the board, don't count.
static bool late(Table *t, const uint8_t *pixels, int wide, int high, uint32_t now) {
    if (t->find_ms != COMES_MS) return now - t->began > t->find_ms;
    int differ = 0;
    for (int i = 0; i < 24 * 24; i++) {
        const uint8_t *p = pixels + 4 * ((size_t)((i / 24 * 2 + 1) * high / 48) * wide + (i % 24 * 2 + 1) * wide / 48);
        uint32_t c = (uint32_t)(p[0] >> 3) | (uint32_t)(p[1] >> 3) << 8 | (uint32_t)(p[2] >> 3) << 16;
        differ += c != t->spots[i];
        t->spots[i] = c;
    }
    if (differ > 24 * 24 / 20) t->grew_at = now;
    return now - t->began > COMES_MS && (now - t->grew_at > GROWS_MS || now - t->began > NUMBERS_MS);
}

// How long to think: from `least` to `most`, a different time for every move.
static uint32_t ponder(Table *t, uint32_t least, uint32_t most) {
    if (!t->calm) return 0;
    t->luck ^= t->luck << 13, t->luck ^= t->luck >> 17, t->luck ^= t->luck << 5;
    return least + t->luck % (most - least + 1);
}

// The first moves and those that are clear are made soon, and a full board with many ways to go on takes a while.
static uint32_t ponder_chess(Table *t) {
    ChessMove all[CHESS_MOVES];
    int n = chess_moves(&t->now, all);
    bool takes = t->now.at[t->mine.to] != 0;
    if (n < 4) return ponder(t, 400, 900);
    if (t->moves < 5) return ponder(t, 600, 1500);
    if (takes) return ponder(t, 700, 1800);
    return ponder(t, 900 + (uint32_t)n * 15, 1600 + (uint32_t)n * 70);
}

static bool find(Table *t, const uint8_t *pixels, int wide, int high) {
    ChessBoard b;
    Chess c;
    bool black;
    t->bare = false;
    if (!chess_find(pixels, wide, high, &b)) return false;
    t->bare = true; // until the pieces are there
    if (chess_begins(pixels, wide, high, &b, &t->look, &black, &c)) { t->now = c; t->black = black; }
    else if (t->has_place) { t->black = t->asked_black; chess_learn(pixels, wide, high, &b, &t->now, t->black, &t->look); }
    else return false;
    t->board = b;
    t->past.count = 0;
    chess_note(&t->past, &t->now);
    return true;
}

static void middle(const Table *t, int square, int *x, int *y) {
    int sx = t->black ? 7 - square % 8 : square % 8, sy = t->black ? square / 8 : 7 - square / 8;
    *x = t->board.x + (int)(((float)sx + 0.5f) * t->board.square);
    *y = t->board.y + (int)(((float)sy + 0.5f) * t->board.square);
}

static const char *named(ChessMove m) {
    static char out[6];
    snprintf(out, sizeof out, "%c%d%c%d", 'a' + m.from % 8, m.from / 8 + 1, 'a' + m.to % 8, m.to / 8 + 1);
    return out;
}

// ---- Three and four in a row, and 2048 ----

static void away(const Table *t, TableMove *m) { // beside the board
    m->away = true;
    m->to_x = (int)t->grid.x - 24 > 2 ? (int)t->grid.x - 24 : (int)(t->grid.x + t->grid.across * (float)t->grid.cols) + 12;
    m->to_y = (int)t->grid.y - 10 > 2 ? (int)t->grid.y - 10 : 2;
}

// Whether it has tried long enough. A page that has only just been opened shows its board long before it listens on a busy computer,
// so the first move is worth more patience.
static bool tired(const Table *t, int tries, uint32_t now) { return tries > TRIES && (t->moves > 1 || now - t->began > t->find_ms); }

static bool press(Table *t, TableMove *m, int cell, uint32_t now) {
    int x, y;
    if (tired(t, ++t->tries, now)) return ends(t, "The board doesn't take my move");
    grid_middle(&t->grid, cell, &x, &y);
    *m = (TableMove){ .x = x, .y = y, .pause = t->tries > 1 ? 0 : t->game == GRID_THREE ? ponder(t, 400, 1100) : ponder(t, 700, 2000) };
    away(t, m);
    t->moved_at = now;
    return true;
}

// The same mark never looks quite the same where it is drawn by hand, or as if. So what counts is whose it looks like more.
static bool not_mine(const Table *t, int kind) {
    if (kind == t->mine_kind) return false;
    if (t->mine_kind < 0 || t->their_kind < 0) return kind == t->their_kind || (t->mine_kind >= 0 && t->game == GRID_FOUR);
    return grid_apart(&t->kinds, kind, t->their_kind) < grid_apart(&t->kinds, kind, t->mine_kind);
}

static bool row_step(Table *t, const int8_t is[], uint32_t (*clock)(void), TableMove *m) {
    int many = t->grid.cols * t->grid.rows, marks = 0, fresh = 0, cell = -1;
    uint32_t now = clock();
    if (t->game == GRID_FOUR) for (int i = 0; i < 35; i++) if (is[i] != t->empty && is[i + 7] == t->empty) return false; // it's still falling
    for (int i = 0; i < many; i++) {
        if (is[i] == t->empty) { t->own[i] = 0; continue; }
        marks++;
        if (t->own[i]) continue; // it may shine once it has won
        fresh++;
        bool here = t->pressed >= 0 && (t->game == GRID_THREE ? i == t->pressed : i % 7 == t->pressed && (i / 7 == 5 || is[i + 7] != t->empty));
        if (here && (!t->tries || not_mine(t, is[i]))) here = false;
        if (here) { // of two that fell into one column, the lower one was the first
            if (t->mine_kind < 0) t->mine_kind = is[i];
            cell = i;
            if (t->game == GRID_FOUR && t->mine_kind == is[i] && !t->moves) for (int k = i + 7; k < 42; k += 7) if (!t->own[k] && is[k] != t->empty) cell = k;
            if (t->mine_kind < 0 || t->game == GRID_FOUR) t->mine_kind = is[cell];
        }
    }
    if (fresh) {
        for (int i = 0; i < many; i++) if (is[i] != t->empty && !t->own[i]) { t->own[i] = i == cell || is[i] == t->mine_kind ? 1 : 2; if (t->own[i] == 2 && t->their_kind < 0) t->their_kind = is[i]; }
        t->done_at = now;
        if (cell >= 0) t->moves++;
        t->pressed = -1; // another board, another move
        t->tries = 0;
    }
    switch (grid_won(t->own, t->game)) {
        case 1: return ends(t, "The game is over: you won");
        case 2: return ends(t, "The game is over: the other side won");
        case 3: return ends(t, "The game is over: a draw");
    }
    int mine = 0;
    for (int i = 0; i < many; i++) mine += t->own[i] == 1;
    // Long silence: a piece seen while it fell may have been taken for the wrong side. Count again by what they look like.
    if (mine > marks - mine - t->second && now - t->done_at > DOUBT_MS && t->mine_kind >= 0 && t->their_kind >= 0) {
        int again = 0;
        for (int i = 0; i < many; i++) again += is[i] != t->empty && !not_mine(t, is[i]);
        if (again == marks - again - t->second) {
            for (int i = 0; i < many; i++) t->own[i] = is[i] == t->empty ? 0 : not_mine(t, is[i]) ? 2 : 1;
            mine = again;
            t->pressed = -1, t->tries = 0;
        }
    }
    // Nobody says who begins. An empty board is worth a try, and once they have one more than this side, they did.
    // But a piece that falls past two places may look like two for a moment.
    if (marks - mine > mine && !t->second) { if (now - t->done_at < SECOND_MS) return false; t->second = true; }
    if (t->second ? marks - mine <= mine : mine > marks - mine) return now - t->done_at > LONELY_MS ? ends(t, "The other side doesn't move any more") : false;
    if (t->pressed >= 0 && now - t->moved_at < TAKEN_MS) return false;
    if (t->pressed < 0) t->pressed = t->game == GRID_THREE ? grid_three(t->own) : grid_four(t->own, t->think_ms, clock);
    return t->pressed >= 0 && press(t, m, t->pressed, clock());
}

static bool tiles_know(Table *t, const int8_t is[], bool all) { // the board, from what is known of the kinds
    for (int i = 0; i < 16; i++) if (is[i] != t->empty && !t->rank[is[i]]) return false;
    for (int i = 0; all && i < 16; i++) t->own[i] = is[i] == t->empty ? 0 : (int8_t)t->rank[is[i]];
    return true;
}

static long unlike(const Table *t, int kind, int rank) { // how much this kind looks like the nearest one of that rank
    long least = LONG_MAX;
    for (int k = 0; k < t->kinds.count; k++) if (k != kind && t->rank[k] == rank) { long d = grid_apart(&t->kinds, k, kind); if (d < least) least = d; }
    return least;
}

// The same number looks a little different where its place on the board begins between two dots of the screen, or where something lies
// over its edge. A kind that nobody knows yet and that is far nearer to one known kind than to every other is that one. `next` and
// `joined`: what should be there now. A number that wasn't on the board before is a new one, whatever it looks like.
static void tiles_alike(Table *t, int8_t is[16], const uint8_t next[16], const bool joined[16]) {
    enum { ALIKE = 45000 };
    for (int i = 0; i < 16; i++) {
        int kind = is[i], best = -1;
        if (kind == t->empty || t->rank[kind]) continue;
        bool fresh = joined[i];
        for (int k = 0; k < t->kinds.count && fresh; k++) fresh = t->rank[k] != next[i];
        if (fresh) continue;
        long least = LONG_MAX, other = LONG_MAX;
        for (int k = 0; k < t->kinds.count; k++) if (k != kind && (k == t->empty || t->rank[k])) {
            long d = grid_apart(&t->kinds, k, kind);
            if (best >= 0 && t->rank[k] == t->rank[best]) { if (d < least) least = d, best = k; }
            else if (d < least) other = least, least = d, best = k;
            else if (d < other) other = d;
        }
        if (best < 0 || least > ALIKE || other / 3 < least) continue;
        if (best == t->empty) is[i] = (int8_t)t->empty; else t->rank[kind] = t->rank[best];
    }
}

// Several keys were taken at once, so nobody knows what became of what. A single kind that is new then is most likely the next number
// after the largest one, because that is how the largest one grows.
static void tiles_guess(Table *t, const int8_t is[]) {
    int fresh = -1, most = 0;
    for (int i = 0; i < 16; i++) {
        if (is[i] == t->empty) continue;
        if (t->rank[is[i]]) { if (t->rank[is[i]] > most) most = t->rank[is[i]]; } else if (fresh >= 0 && fresh != is[i]) return; else fresh = is[i];
    }
    for (int i = 0; i < 16; i++) if (t->own[i] > most) most = t->own[i];
    if (fresh < 0 || !most) return;
    t->rank[fresh] = (int8_t)(most + 1);
    if (most == 1) t->shaky = true;
}

static bool tiles_step(Table *t, int8_t is[], uint32_t (*clock)(void), TableMove *m) {
    uint32_t now = clock();
    if (t->way) {
        uint8_t next[16], was[16];
        bool joined[16], same = true, fits = true;
        for (int i = 0; i < 16; i++) { was[i] = (uint8_t)t->own[i]; same &= (is[i] == t->empty) == !was[i] && (is[i] == t->empty || !t->rank[is[i]] || t->rank[is[i]] == was[i]); }
        grid_slide(was, t->way - 1, next, joined);
        tiles_alike(t, is, next, joined);
        int extra = 0;
        for (int i = 0; i < 16; i++) { int r = is[i] == t->empty ? -1 : t->rank[is[i]]; if (next[i] && r != next[i] && !(joined[i] && (!r || (t->shaky && r > 0 && r != next[i] - 1)))) fits = false; if (!next[i] && is[i] != t->empty) extra++; }
        if (fits && extra == 1) {
            for (int i = 0; i < 16 && t->shaky; i++) if (joined[i] && next[i] == 2) {
                // Two of the smaller kind make the other one. When they don't, it was the larger.
                int less = -1, large = -1;
                for (int k = 0; k < t->kinds.count; k++) if (t->rank[k] == 1) less = k; else if (t->rank[k] == 2) large = k;
                if (large >= 0 && less >= 0 && is[i] != large) t->rank[less] = 2, t->rank[large] = 1, t->rank[is[i]] = 3;
                if (large >= 0) t->shaky = false;
            }
            for (int i = 0; i < 16; i++) if (next[i] && !t->rank[is[i]]) t->rank[is[i]] = next[i];
            for (int i = 0; i < 16; i++) if (!next[i] && is[i] != t->empty && !t->rank[is[i]]) { // the new one, a 2 or a 4
                bool one = false, two = false;
                for (int k = 0; k < t->kinds.count; k++) one |= t->rank[k] == 1, two |= t->rank[k] == 2;
                if (one && two && t->moves > 12) { t->rank[is[i]] = (int8_t)(unlike(t, is[i], 1) <= unlike(t, is[i], 2) ? 1 : 2); continue; } // it only looks a little different
                if (one && two) for (int k = 0; k < t->kinds.count; k++) if (t->rank[k]) t->rank[k]++; // so all the others are twice as much
                t->rank[is[i]] = one && !two ? 2 : 1;
                if (one && !two) t->shaky = true;
            }
            tiles_know(t, is, true);
            t->way = 0, t->tries = 0, t->moves++, t->done_at = now;
        } else if (same) {
            // A page that has only just been opened may take the first keys seconds later, and then all of them at once.
            if (now - t->moved_at < (t->moves > 1 ? 700u : 700u << (t->tries < 3 ? t->tries - 1 : 2))) return false;
            t->way = 0; // the key got lost
        } else {
            if (now - t->moved_at < 900) return false;
            if (!tiles_know(t, is, true) && now - t->moved_at > MANY_MS) tiles_guess(t, is);
            if (tiles_know(t, is, true)) t->way = 0; else return now - t->moved_at > LOST_MS / 2 ? ends(t, "I can't follow the board any more. Something may lie over it") : false;
        }
    }
    int most = 0, way;
    uint8_t at[16];
    for (int i = 0; i < 16; i++) { at[i] = (uint8_t)t->own[i]; if (at[i] > most) most = at[i]; }
    if (most >= 11 && !t->has_place) return ends(t, "You reached 2048");
    way = grid_tiles(at, t->think_ms, clock);
    if (way < 0) { snprintf(t->says, sizeof t->says, "The game is over: no move is left. The largest number is %d", 1 << most); t->over = true; return false; }
    if (tired(t, ++t->tries, now)) return ends(t, "The game doesn't take the arrow keys");
    t->way = way + 1;
    t->moved_at = clock();
    *m = (TableMove){ .key = way + 1 };
    if (t->tries % 3 == 0) { grid_middle(&t->grid, 5, &m->x, &m->y); m->key = 0; away(t, m); } // it may not have the keyboard
    return true;
}

// The usual colours of 2048, for a game that is on already.
static int usual(const uint8_t *print) {
    static const uint8_t COLOURS[12][3] = { { 0xcd, 0xc1, 0xb4 }, { 0xee, 0xe4, 0xda }, { 0xed, 0xe0, 0xc8 }, { 0xf2, 0xb1, 0x79 }, { 0xf5, 0x95, 0x63 }, { 0xf6, 0x7c, 0x5f }, { 0xf6, 0x5e, 0x3b }, { 0xed, 0xcf, 0x72 }, { 0xed, 0xcc, 0x61 }, { 0xed, 0xc8, 0x50 }, { 0xed, 0xc5, 0x3f }, { 0xed, 0xc2, 0x2e } };
    int best = -1, least = 22; // above the number there is nothing but the colour
    for (int i = 0; i < 12; i++) { int d = abs(print[2] - COLOURS[i][0]) + abs(print[1] - COLOURS[i][1]) + abs(print[0] - COLOURS[i][2]); if (d < least) least = d, best = i; }
    return best;
}

static bool grid_step(Table *t, const uint8_t *pixels, int wide, int high, uint32_t (*clock)(void), TableMove *m) {
    int8_t is[GRID_CELLS] = { 0 };
    uint32_t now = clock();
    if (!t->found) {
        if (t->find_at && now - t->find_at < 150) return false;
        t->find_at = now;
        t->found = grid_find(pixels, wide, high, t->game, &t->grid);
        if (!t->found) return late(t, pixels, wide, high, now) ? ends(t, "I can't find the board of this game here") : false;
        t->began = now;
        t->last_at = now;
        memset(t->cells, -1, sizeof t->cells);
    }
    int before = t->kinds.count, many = t->grid.cols * t->grid.rows;
    if (!grid_see(pixels, wide, high, &t->grid, &t->kinds, is)) {
        if (t->fresh_from >= t->kinds.count || now - t->last_at > LOST_MS) return ends(t, "The board looks different all the time");
        t->kinds.count = t->fresh_from; // tiles on their way look like nothing that stays
        return false;
    }
    if (memcmp(is, t->cells, sizeof is)) { memcpy(t->cells, is, sizeof is); t->last_at = now; t->fresh_from = t->fresh_from < before ? t->fresh_from : before; return false; }
    if (now - t->last_at < (uint32_t)(t->game == GRID_FOUR ? 90 : 35)) return false;
    // Something never seen before may be a tile that is still growing, or a mark that is still being drawn.
    for (int i = 0; i < many; i++) if (is[i] >= t->fresh_from && now - t->last_at < (uint32_t)(t->game == GRID_FOUR ? 250 : 160)) return false;
    // What was only there while something moved is no kind.
    if (t->fresh_from < t->kinds.count) {
        int to = t->fresh_from;
        for (int k = t->fresh_from; k < t->kinds.count; k++) {
            bool used = false;
            for (int i = 0; i < many; i++) used |= is[i] == k;
            if (!used) continue;
            for (int i = 0; i < many; i++) if (is[i] == k) is[i] = (int8_t)to;
            if (to != k) memcpy(t->kinds.is[to], t->kinds.is[k], GRID_PRINT);
            to++;
        }
        t->kinds.count = to;
        memcpy(t->cells, is, sizeof is);
    }
    t->fresh_from = GRID_KINDS;
    if (!t->begun) {
        int counts[GRID_KINDS] = { 0 }, others = 0;
        for (int i = 0; i < many; i++) counts[is[i]]++;
        for (int k = 0; k < t->kinds.count; k++) if (counts[k] > counts[t->empty]) t->empty = k;
        for (int k = 0; k < t->kinds.count; k++) others += k != t->empty && counts[k];
        // The page draws the board first and the numbers after it. A new game begins with two of them.
        if (t->game == GRID_TILES && !t->has_place && many - counts[t->empty] < 2) {
            // On a slow connection it can take half a minute until the page itself runs.
            if (now - t->began > (t->find_ms == COMES_MS ? NUMBERS_MS : t->find_ms)) return ends(t, "There are no numbers on this board");
            t->kinds.count = 0, t->fresh_from = GRID_KINDS;
            memset(t->cells, -1, sizeof t->cells);
            return false;
        }
        if (t->game == GRID_TILES) {
            if (t->has_place) { for (int i = 0; i < 16; i++) if (!t->own[i]) t->empty = is[i]; for (int i = 0; i < 16; i++) if (t->own[i]) t->rank[is[i]] = t->own[i]; }
            else if (others <= 2 && counts[t->empty] > 11) {
                int a = -1, b = -1;
                for (int k = 0; k < t->kinds.count; k++) if (k != t->empty && counts[k]) { if (a < 0) a = k; else if (counts[k] > counts[a]) b = a, a = k; else b = k; }
                if (a >= 0) t->rank[a] = 1;
                if (b >= 0) t->rank[b] = 2;
                t->shaky = true;
            } else for (int k = 0; k < t->kinds.count; k++) if (counts[k]) {
                int n = usual(t->kinds.is[k]);
                if (n < 0) return ends(t, "This game is on already. Write 2048 and the sixteen numbers, line by line, with 0 for an empty place");
                if (n) t->rank[k] = n; else t->empty = k;
            }
            if (!tiles_know(t, is, true)) return ends(t, "This game is on already. Write 2048 and the sixteen numbers, line by line, with 0 for an empty place");
        }
        t->begun = true;
        t->done_at = now;
    }
    return t->game == GRID_TILES ? tiles_step(t, is, clock, m) : row_step(t, is, clock, m);
}

bool table_step(Table *t, const uint8_t *pixels, int wide, int high, uint32_t (*clock)(void), TableMove *m) {
    uint32_t now = clock();
    int8_t at[64];
    if (!t->on || t->over) return false;
    if (t->game) return grid_step(t, pixels, wide, high, clock, m);
    if (!t->found) {
        if (t->find_at && now - t->find_at < 100) return false;
        t->find_at = now;
        t->found = find(t, pixels, wide, high);
        t->sure_at = t->done_at = now = clock();
        if (!t->found && late(t, pixels, wide, high, now)) return ends(t, t->has_place ? "There is no chess board here that I can read" : "This isn't the beginning of a game of chess. Write chess with the side and the position");
        if (!t->found) return false;
        t->began = now;
    }
    int odd = chess_see(pixels, wide, high, &t->board, &t->look, t->black, at);
    if (memcmp(at, t->last, sizeof at) || odd) { // something moves
        memcpy(t->last, at, sizeof at);
        t->last_at = now;
        t->alike = 0;
    } else t->alike++;
    // A piece that slides over a square looks like nothing that is known, and slow pictures can show it twice at the same place.
    bool strange = false;
    for (int i = 0; i < 64; i++) strange |= abs(at[i]) > 6;
    bool still = !odd && t->alike > 1 && now - t->last_at >= (strange ? STRANGE_MS : STILL_MS), mine = t->now.black == t->black;
    if (still) {
        ChessMove went[2];
        int n = chess_follow(&t->now, at, t->tries ? &t->mine : NULL, went);
        if (n == 2 && !t->tries) n = -1; // this side has done nothing, so it can't have moved
        // What still slid over the board was taken to be there already: the last move was another one.
        if (n < 0 && t->prior_count) {
            bool own = t->prior.black == t->black;
            n = chess_follow(&t->prior, at, own ? &t->mine : NULL, went);
            if (n == 1 || (n == 2 && (own || t->tries))) t->now = t->prior, t->past.count = t->prior_count, t->tries = 0; else n = -1;
        }
        // After a guess it may have been the other side's turn.
        if (n < 0) {
            Chess turned = t->now;
            if (chess_guess(&turned, t->now.at, !t->now.black) && chess_follow(&turned, at, NULL, went) == 1) n = 1, t->now = turned, t->tries = 0;
        }
        if (n >= 0) t->covered = false;
        else if ((t->covered || now - t->sure_at > 700) && now - t->last_at > STRANGE_MS) {
            int left = 0, less = 0;
            ChessMove other[2];
            bool own = t->prior.black == t->black;
            n = chess_follow_covered(&t->now, at, t->tries ? &t->mine : NULL, went, &left);
            int m = t->prior_count ? chess_follow_covered(&t->prior, at, own ? &t->mine : NULL, other, &less) : -1;
            if ((m == 1 || (m == 2 && own)) && (n < 0 || less / 4 < left / 4)) { n = m; memcpy(went, other, sizeof went); t->now = t->prior; t->past.count = t->prior_count; t->tries = 0; }
            t->covered = n >= 0;
        }
        if (n > 0 && t->tries) {
            if (t->tries == 1 && now - t->moved_at > t->took && now - t->moved_at < TOOK_MOST) t->took = now - t->moved_at;
            if (!t->mine.into && t->tries % 2 == 0) t->drags = !t->drags;
        }
        for (int i = 0; i < n; i++) {
            t->prior = t->now;
            t->prior_count = t->past.count;
            chess_make(&t->now, went[i]);
            chess_note(&t->past, &t->now);
        }
        if (n > 0) { t->tries = t->picks = 0; t->thought = false; t->done_at = now; if (!t->covered) chess_learn(pixels, wide, high, &t->board, &t->now, t->black, &t->look); } // a new kind may have come
        if (n >= 0) t->sure_at = now;
        mine = t->now.black == t->black;
        bool black;
        Chess c;
        if (n < 0 && now - t->sure_at > 700 && chess_begins(pixels, wide, high, &t->board, &t->look, &black, &c)) { t->found = false; t->tries = 0; return false; } // a new game
    }
    bool made = t->tries && !at[t->mine.from] && at[t->mine.to] && (at[t->mine.to] < 0) == t->black; // then it's the other side's turn
    if (still && now - t->sure_at > GUESS_MS && chess_guess(&t->now, at, t->black != made)) { t->sure_at = t->done_at = now; t->tries = t->prior_count = 0; t->thought = false; t->past.count = 0; chess_note(&t->past, &t->now); return false; }
    if (t->tries && now - t->sure_at > COVERED_MS) { // many games show who won right over the board
        Chess then = t->now;
        ChessMove after[CHESS_MOVES];
        chess_make(&then, t->mine);
        if (!chess_moves(&then, after)) return ends(t, chess_check(&then) ? "The game is over: checkmate, you won" : "The game is over: a draw, because no move is left");
    }
    if (t->tries && t->mine.into && now - t->moved_at > PICK_MS && now - t->sure_at > PICK_MS / 2) { // which piece it shall be is asked right there, the queen first
        t->moved_at = t->sure_at = now;
        if (++t->tries > TRIES) return ends(t, "The board doesn't let me choose a queen");
        if (!chess_choices(pixels, wide, high, &t->board, &m->x, &m->y)) middle(t, t->mine.to, &m->x, &m->y);
        *m = (TableMove){ .x = m->x, .y = m->y, .to_x = m->x, .to_y = m->y };
        return true;
    }
    if (now - t->sure_at > PICK_MS * 2 && now - t->moved_at > PICK_MS * 2 && t->picks < TRIES && chess_choices(pixels, wide, high, &t->board, &m->x, &m->y)) { // it asks, whatever was read of the board
        t->moved_at = now;
        t->picks++;
        *m = (TableMove){ .x = m->x, .y = m->y, .to_x = m->x, .to_y = m->y };
        return true;
    }
    if (now - t->sure_at > LOST_MS) {
        ChessBoard b;
        if (chess_find(pixels, wide, high, &b) && (abs(b.x - t->board.x) > 3 || abs(b.y - t->board.y) > 3 || fabsf(b.square - t->board.square) > 0.8f)) { t->board = b; t->sure_at = now; return false; } // it was moved
        return ends(t, "I can't follow the board any more. Something may lie over it");
    }
    if (!still || now - t->sure_at > STILL_MS * 2) return false;
    ChessMove all[CHESS_MOVES];
    if (!chess_moves(&t->now, all)) return ends(t, !chess_check(&t->now) ? "The game is over: a draw, because no move is left" : mine ? "The game is over: checkmate, the other side won" : "The game is over: checkmate, you won");
    int same = 0;
    for (int i = 0; i < t->past.count; i++) same += t->past.keys[i] == t->now.key;
    if (chess_dead(&t->now)) return ends(t, "The game is over: a draw, because nobody can win any more");
    if ((same >= 3 || t->now.quiet >= 100) && now - t->done_at > 1500) return ends(t, "The game is over: a draw");
    // When all stands as at the beginning, the colours of the pieces may have been taken for each other.
    if (!mine && t->past.count == 1 && now - t->done_at > ALONE_MS && !t->moves) { t->black = !t->black; t->look = (ChessLook){ 0 }; chess_learn(pixels, wide, high, &t->board, &t->now, t->black, &t->look); t->done_at = now; return false; }
    if (!mine) return now - t->done_at > LONELY_MS ? ends(t, "The other side doesn't move any more") : false;
    // A move that is only late must not be made again: the piece would go back.
    if (t->tries && now - t->moved_at < AGAIN_MS + t->took * 2) return false;
    if (tired(t, t->tries + 1, now)) { char says[96]; snprintf(says, sizeof says, "The board doesn't take my move %s", named(t->mine)); return ends(t, says); }
    // It takes a while to find a move. Only when the board looks the same after that is it done.
    if (!t->tries && !t->thought) { t->thought = chess_think(&t->now, &t->past, t->think_ms, clock, &t->mine); return false; }
    if (!t->tries) t->moves++;
    // Most boards take two clicks, and some only dragging.
    uint32_t pause = t->tries ? 0 : ponder_chess(t);
    *m = (TableMove){ .drag = (t->tries++ & 1) != t->drags, .pause = pause };
    middle(t, t->mine.from, &m->x, &m->y);
    middle(t, t->mine.to, &m->to_x, &m->to_y);
    t->moved_at = clock();
    return true;
}
