#include "table.h"
#include <stdio.h>
#include <string.h>

enum { FIND_MS = 4000, STILL_MS = 45, AGAIN_MS = 1100, PICK_MS = 280, GUESS_MS = 2500, LOST_MS = 6000, LONELY_MS = 120000, TRIES = 5, THINK_MS = 150 };

void table_chess(Table *t, const char *what, uint32_t now) {
    *t = (Table){ .on = true, .began = now, .sure_at = now, .done_at = now, .think_ms = THINK_MS };
    while (*what == ' ') what++;
    if (!strncmp(what, "white", 5)) what += 5;
    else if (!strncmp(what, "black", 5)) { what += 5; t->asked_black = true; }
    while (*what == ' ' || *what == ':') what++;
    t->has_place = *what && chess_read(&t->now, what);
}

void table_rests(Table *t, uint32_t now) { t->sure_at = t->done_at = t->moved_at = t->last_at = now; if (!t->found) t->began = now; }

static bool ends(Table *t, const char *says) { t->over = true; snprintf(t->says, sizeof t->says, "%s", says); return false; }

static bool find(Table *t, const uint8_t *pixels, int wide, int high) {
    ChessBoard b;
    Chess c;
    bool black;
    if (!chess_find(pixels, wide, high, &b)) return false;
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

bool table_step(Table *t, const uint8_t *pixels, int wide, int high, uint32_t (*clock)(void), TableMove *m) {
    uint32_t now = clock();
    int8_t at[64];
    if (!t->on || t->over) return false;
    if (!t->found) {
        if (t->find_at && now - t->find_at < 100) return false;
        t->find_at = now;
        t->found = find(t, pixels, wide, high);
        t->sure_at = t->done_at = now = clock();
        if (!t->found && now - t->began > FIND_MS) return ends(t, t->has_place ? "There is no chess board here that I can read" : "This isn't the beginning of a game of chess. Write chess with the side and the position");
        if (!t->found) return false;
    }
    int odd = chess_see(pixels, wide, high, &t->board, &t->look, t->black, at);
    if (memcmp(at, t->last, sizeof at) || odd) { // something moves
        memcpy(t->last, at, sizeof at);
        t->last_at = now;
    }
    bool still = !odd && now - t->last_at >= STILL_MS, mine = t->now.black == t->black;
    if (still) {
        ChessMove went[2];
        int n = chess_follow(&t->now, at, t->tries ? &t->mine : NULL, went);
        for (int i = 0; i < n; i++) { chess_make(&t->now, went[i]); chess_note(&t->past, &t->now); }
        if (n > 0) { t->tries = 0; t->done_at = now; chess_learn(pixels, wide, high, &t->board, &t->now, t->black, &t->look); } // a new kind may have come
        if (n >= 0) t->sure_at = now;
        mine = t->now.black == t->black;
        bool black;
        Chess c;
        if (n < 0 && now - t->sure_at > 700 && chess_begins(pixels, wide, high, &t->board, &t->look, &black, &c)) { t->found = false; t->tries = 0; return false; } // a new game
    }
    if (still && now - t->sure_at > GUESS_MS && chess_guess(&t->now, at, t->black)) { t->sure_at = t->done_at = now; t->tries = 0; t->past.count = 0; chess_note(&t->past, &t->now); return false; }
    if (t->tries && t->mine.into && now - t->moved_at > PICK_MS && now - t->sure_at > PICK_MS / 2) { // which piece it shall be is asked right there, the queen first
        t->moved_at = t->sure_at = now;
        if (++t->tries > TRIES) return ends(t, "The board doesn't let me choose a queen");
        middle(t, t->mine.to, &m->x, &m->y);
        *m = (TableMove){ m->x, m->y, m->x, m->y, false };
        return true;
    }
    if (now - t->sure_at > LOST_MS) {
        ChessBoard b;
        if (chess_find(pixels, wide, high, &b) && (b.x != t->board.x || b.y != t->board.y || b.square != t->board.square)) { t->board = b; t->sure_at = now; return false; } // it was moved
        return ends(t, "I can't follow the board any more. Something may lie over it");
    }
    if (!still || now - t->sure_at > STILL_MS * 2) return false;
    ChessMove all[CHESS_MOVES];
    if (!chess_moves(&t->now, all)) return ends(t, !chess_check(&t->now) ? "The game is over: a draw, because no move is left" : mine ? "The game is over: checkmate, the other side won" : "The game is over: checkmate, you won");
    int same = 0;
    for (int i = 0; i < t->past.count; i++) same += t->past.keys[i] == t->now.key;
    if (chess_dead(&t->now)) return ends(t, "The game is over: a draw, because nobody can win any more");
    if ((same >= 3 || t->now.quiet >= 100) && now - t->done_at > 1500) return ends(t, "The game is over: a draw");
    if (!mine) return now - t->done_at > LONELY_MS ? ends(t, "The other side doesn't move any more") : false;
    if (t->tries && now - t->moved_at < AGAIN_MS) return false;
    if (t->tries >= TRIES) { char says[96]; snprintf(says, sizeof says, "The board doesn't take my move %s", named(t->mine)); return ends(t, says); }
    if (!t->tries && !chess_think(&t->now, &t->past, t->think_ms, clock, &t->mine)) return false;
    if (!t->tries) t->moves++;
    // Most boards take two clicks, and some only dragging.
    *m = (TableMove){ .drag = t->tries++ & 1 };
    middle(t, t->mine.from, &m->x, &m->y);
    middle(t, t->mine.to, &m->to_x, &m->to_y);
    t->moved_at = clock();
    return true;
}
