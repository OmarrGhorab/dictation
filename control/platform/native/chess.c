#include "chess.h"
#include <stdlib.h>
#include <string.h>

// ---- The rules ----

enum { P = 1, N, B, R, Q, K };

static uint64_t g_keys[13][64], g_side, g_castle[16], g_file[9];

static uint64_t mix(uint64_t *s) { uint64_t z = (*s += 0x9e3779b97f4a7c15u); z = (z ^ z >> 30) * 0xbf58476d1ce4e5b9u; z = (z ^ z >> 27) * 0x94d049bb133111ebu; return z ^ z >> 31; }

static void make_keys(void) {
    if (g_side) return;
    uint64_t s = 7;
    for (int i = 0; i < 13; i++) for (int k = 0; k < 64; k++) g_keys[i][k] = mix(&s);
    for (int i = 0; i < 16; i++) g_castle[i] = mix(&s);
    for (int i = 0; i < 9; i++) g_file[i] = mix(&s);
    g_side = mix(&s);
}

static uint64_t key_of(const Chess *c) {
    uint64_t k = g_castle[c->castles] ^ g_file[c->passed < 0 ? 8 : c->passed % 8] ^ (c->black ? g_side : 0);
    for (int i = 0; i < 64; i++) if (c->at[i]) k ^= g_keys[c->at[i] + 6][i];
    return k;
}

bool chess_read(Chess *c, const char *fen) {
    make_keys();
    *c = (Chess){ .passed = -1 };
    int x = 0, y = 7, kings = 0;
    const char *f = fen;
    while (*f == ' ') f++;
    for (; *f && *f != ' '; f++) {
        static const char NAMES[] = "pnbrqk";
        if (*f == '/') { if (x != 8 || !y) return false; x = 0; y--; continue; }
        if (*f >= '1' && *f <= '8') { x += *f - '0'; if (x > 8) return false; continue; }
        const char *kind = strchr(NAMES, *f | 32);
        if (!kind || x > 7) return false;
        int what = (int)(kind - NAMES) + 1;
        if (what == P && (y == 0 || y == 7)) return false;
        c->at[y * 8 + x++] = (int8_t)(*f & 32 ? -what : what);
        kings += what == K ? (*f & 32 ? 100 : 1) : 0;
    }
    if (y || x != 8 || kings != 101) return false;
    while (*f == ' ') f++;
    c->black = *f == 'b' || *f == 'B';
    if (*f) f++;
    while (*f == ' ') f++;
    // When nobody says who may castle, whoever has king and rook at home may.
    bool said = *f != 0;
    for (; *f && *f != ' '; f++) c->castles |= *f == 'K' ? 1 : *f == 'Q' ? 2 : *f == 'k' ? 4 : *f == 'q' ? 8 : 0;
    if (!said) c->castles = 15;
    if (c->at[4] != K) c->castles &= 12;
    if (c->at[60] != -K) c->castles &= 3;
    if (c->at[7] != R) c->castles &= 14;
    if (c->at[0] != R) c->castles &= 13;
    if (c->at[63] != -R) c->castles &= 11;
    if (c->at[56] != -R) c->castles &= 7;
    while (*f == ' ') f++;
    if (f[0] >= 'a' && f[0] <= 'h' && (f[1] == '3' || f[1] == '6')) c->passed = (int8_t)((f[1] - '1') * 8 + f[0] - 'a');
    c->key = key_of(c);
    return true;
}

void chess_start(Chess *c) { chess_read(c, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -"); }

static const int8_t HOPS[8][2] = { { 1, 2 }, { 2, 1 }, { 2, -1 }, { 1, -2 }, { -1, -2 }, { -2, -1 }, { -2, 1 }, { -1, 2 } };
static const int8_t WAYS[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };

static bool attacked(const Chess *c, int at, bool by_black) {
    int x = at & 7, y = at >> 3, s = by_black ? -1 : 1, pawn = y - s;
    if (pawn >= 0 && pawn < 8) { if (x > 0 && c->at[pawn * 8 + x - 1] == s * P) return true; if (x < 7 && c->at[pawn * 8 + x + 1] == s * P) return true; }
    for (int i = 0; i < 8; i++) { int a = x + HOPS[i][0], b = y + HOPS[i][1]; if (!((a | b) & ~7) && c->at[b * 8 + a] == s * N) return true; }
    for (int i = 0; i < 8; i++) for (int a = x + WAYS[i][0], b = y + WAYS[i][1], far_off = 1; !((a | b) & ~7); a += WAYS[i][0], b += WAYS[i][1], far_off++) {
        int p = c->at[b * 8 + a] * s;
        if (!p) continue;
        if (p == Q || (p == K && far_off == 1) || p == (i < 4 ? R : B)) return true;
        break;
    }
    return false;
}

static int king(const Chess *c, bool black) { int k = black ? -K : K; for (int i = 0; i < 64; i++) if (c->at[i] == k) return i; return 0; }
bool chess_check(const Chess *c) { return attacked(c, king(c, c->black), !c->black); }

static void put(Chess *c, int at, int what) {
    if (c->at[at]) c->key ^= g_keys[c->at[at] + 6][at];
    c->at[at] = (int8_t)what;
    if (what) c->key ^= g_keys[what + 6][at];
}

void chess_make(Chess *c, ChessMove m) {
    static const uint8_t KEEPS[64] = { [0] = 2, [4] = 3, [7] = 1, [56] = 8, [60] = 12, [63] = 4 };
    int what = c->at[m.from], s = c->black ? -1 : 1, kind = what * s;
    c->quiet = kind == P || c->at[m.to] ? 0 : (uint8_t)(c->quiet + 1);
    c->key ^= g_castle[c->castles] ^ g_file[c->passed < 0 ? 8 : c->passed % 8];
    if (kind == P && m.to == c->passed) put(c, m.to - 8 * s, 0);
    if (kind == K && abs(m.to - m.from) == 2) { int rook = m.to > m.from ? m.from + 3 : m.from - 4; put(c, (m.from + m.to) / 2, c->at[rook]); put(c, rook, 0); }
    put(c, m.from, 0);
    put(c, m.to, m.into ? m.into * s : what);
    c->castles &= (uint8_t)~(KEEPS[m.from] | KEEPS[m.to]);
    c->passed = (int8_t)(kind == P && abs(m.to - m.from) == 16 ? (m.from + m.to) / 2 : -1);
    c->black = !c->black;
    c->key ^= g_castle[c->castles] ^ g_file[c->passed < 0 ? 8 : c->passed % 8] ^ g_side;
}

// All moves, also those that leave the king to be taken. `takes`: only those that take something, or make a queen.
static int all_moves(const Chess *c, bool takes, ChessMove *out) {
    int n = 0, s = c->black ? -1 : 1;
#define ADD(f, t, i) (out[n++] = (ChessMove){ (uint8_t)(f), (uint8_t)(t), (int8_t)(i) })
    for (int from = 0; from < 64; from++) {
        int kind = c->at[from] * s, x = from & 7, y = from >> 3;
        if (kind <= 0) continue;
        if (kind == P) {
            int to = from + 8 * s;
            bool last = (y + s) == (c->black ? 0 : 7);
            if (!c->at[to]) {
                if (last) { for (int i = Q; i >= (takes ? Q : N); i--) ADD(from, to, i); }
                else if (!takes) { ADD(from, to, 0); if (y == (c->black ? 6 : 1) && !c->at[to + 8 * s]) ADD(from, to + 8 * s, 0); }
            }
            for (int d = -1; d <= 1; d += 2) {
                if (x + d < 0 || x + d > 7) continue;
                if (c->at[to + d] * s < 0) { if (last) { for (int i = Q; i >= (takes ? Q : N); i--) ADD(from, to + d, i); } else ADD(from, to + d, 0); }
                else if (to + d == c->passed) ADD(from, to + d, 0);
            }
            continue;
        }
        if (kind == N) {
            for (int i = 0; i < 8; i++) { int a = x + HOPS[i][0], b = y + HOPS[i][1]; if ((a | b) & ~7) continue; int there = c->at[b * 8 + a] * s; if (there < 0 || (!there && !takes)) ADD(from, b * 8 + a, 0); }
            continue;
        }
        for (int i = kind == B ? 4 : 0; i < (kind == R ? 4 : 8); i++) for (int a = x + WAYS[i][0], b = y + WAYS[i][1]; !((a | b) & ~7); a += WAYS[i][0], b += WAYS[i][1]) {
            int there = c->at[b * 8 + a] * s;
            if (there > 0) break;
            if (there < 0 || !takes) ADD(from, b * 8 + a, 0);
            if (there || kind == K) break;
        }
        if (kind == K && !takes && from == (c->black ? 60 : 4)) {
            int mine = c->black ? c->castles >> 2 : c->castles & 3;
            if ((mine & 1) && !c->at[from + 1] && !c->at[from + 2] && !attacked(c, from, !c->black) && !attacked(c, from + 1, !c->black)) ADD(from, from + 2, 0);
            if ((mine & 2) && !c->at[from - 1] && !c->at[from - 2] && !c->at[from - 3] && !attacked(c, from, !c->black) && !attacked(c, from - 1, !c->black)) ADD(from, from - 2, 0);
        }
    }
#undef ADD
    return n;
}

static bool safe(const Chess *after) { return !attacked(after, king(after, !after->black), after->black); }

int chess_moves(const Chess *c, ChessMove out[CHESS_MOVES]) {
    int all = all_moves(c, false, out), n = 0;
    for (int i = 0; i < all; i++) { Chess t = *c; chess_make(&t, out[i]); if (safe(&t)) out[n++] = out[i]; }
    return n;
}

uint64_t chess_count(const Chess *c, int deep) {
    ChessMove all[CHESS_MOVES];
    int n = chess_moves(c, all);
    if (deep <= 1) return (uint64_t)n;
    uint64_t sum = 0;
    for (int i = 0; i < n; i++) { Chess t = *c; chess_make(&t, all[i]); sum += chess_count(&t, deep - 1); }
    return sum;
}

void chess_note(ChessPast *p, const Chess *c) { if (p->count < CHESS_PAST) p->keys[p->count++] = c->key; }

// ---- The player ----

static const int16_t WORTH[7] = { 0, 100, 320, 330, 500, 900, 0 };
// What a place is worth to each piece, from White's side with the eighth rank first. (The "simplified evaluation function".)
static const int8_t PLACES[8][64] = {
    { 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 50, 50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30, 20, 10, 10, 5, 5, 10, 25, 25, 10, 5, 5, 0, 0, 0, 20, 20, 0, 0, 0, 5, -5, -10, 0, 0, -10, -5, 5, 5, 10, 10, -20, -20, 10, 10, 5, 0, 0, 0, 0, 0, 0, 0, 0 },
    { -50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0, 0, 0, 0, -20, -40, -30, 0, 10, 15, 15, 10, 0, -30, -30, 5, 15, 20, 20, 15, 5, -30, -30, 0, 15, 20, 20, 15, 0, -30, -30, 5, 10, 15, 15, 10, 5, -30, -40, -20, 0, 5, 5, 0, -20, -40, -50, -40, -30, -30, -30, -30, -40, -50 },
    { -20, -10, -10, -10, -10, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10, -10, 0, 5, 10, 10, 5, 0, -10, -10, 5, 5, 10, 10, 5, 5, -10, -10, 0, 10, 10, 10, 10, 0, -10, -10, 10, 10, 10, 10, 10, 10, -10, -10, 5, 0, 0, 0, 0, 5, -10, -20, -10, -10, -10, -10, -10, -10, -20 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 5, 10, 10, 10, 10, 10, 10, 5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, 0, 0, 0, 5, 5, 0, 0, 0 },
    { -20, -10, -10, -5, -5, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10, -10, 0, 5, 5, 5, 5, 0, -10, -5, 0, 5, 5, 5, 5, 0, -5, 0, 0, 5, 5, 5, 5, 0, -5, -10, 5, 5, 5, 5, 5, 0, -10, -10, 0, 5, 0, 0, 0, 0, -10, -20, -10, -10, -5, -5, -10, -10, -20 },
    { -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -20, -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20, -20, -20, -20, -10, 20, 20, 0, 0, 0, 0, 20, 20, 20, 30, 10, 0, 0, 10, 30, 20 },
    { -50, -40, -30, -20, -20, -30, -40, -50, -30, -20, -10, 0, 0, -10, -20, -30, -30, -10, 20, 30, 30, 20, -10, -30, -30, -10, 30, 40, 40, 30, -10, -30, -30, -10, 30, 40, 40, 30, -10, -30, -30, -10, 20, 30, 30, 20, -10, -30, -30, -30, 0, 0, 0, 0, -30, -30, -50, -30, -30, -30, -30, -30, -30, -50 },
};

enum { FAR = 30000, MATE = 20000, DEEPEST = 40, KNOWN = 1 << 17 };
typedef struct { uint64_t key; int16_t worth; uint8_t deep, kind; ChessMove best; } Known;
typedef struct {
    Known *known; ChessMove killers[DEEPEST + 8][2]; int tried[2][64][64]; uint64_t line[DEEPEST + 8]; const ChessPast *past;
    uint32_t (*clock)(void); uint32_t from, ms; uint32_t nodes; bool over;
} Search;

static bool same(ChessMove a, ChessMove b) { return a.from == b.from && a.to == b.to && a.into == b.into; }

// How good it is for whoever is to move, in hundredths of a pawn.
static int judge(const Chess *c) {
    int sum = 0, big = 0, bishops[2] = { 0 }, pawns[2][10] = { 0 }, kings[2] = { 0 }, ends[2] = { 0 };
    for (int i = 0; i < 64; i++) if (abs(c->at[i]) == P) pawns[c->at[i] < 0][(i & 7) + 1]++;
    for (int i = 0; i < 64; i++) {
        int what = c->at[i], side = what < 0, kind = abs(what), v;
        if (!what) continue;
        int from = side ? i : i ^ 56, x = i & 7, up = side ? 7 - (i >> 3) : i >> 3;
        if (kind == K) { kings[side] = PLACES[6][from]; ends[side] = PLACES[7][from]; continue; }
        v = WORTH[kind] + PLACES[kind][from];
        if (kind != P) big += WORTH[kind];
        if (kind == B) bishops[side]++;
        if (kind == P) {
            if (pawns[side][x + 1] > 1) v -= 12;
            if (!pawns[side][x] && !pawns[side][x + 2]) v -= 12;
            bool passed = true;
            for (int y = (i >> 3) + (side ? -1 : 1); y > 0 && y < 7 && passed; y += side ? -1 : 1) for (int a = x - 1; a <= x + 1; a++) if (a >= 0 && a < 8 && c->at[y * 8 + a] == (side ? P : -P)) passed = false;
            if (passed) v += 6 * up * up / 2;
        }
        if (kind == R && !pawns[side][x + 1]) v += pawns[!side][x + 1] ? 10 : 20;
        if (kind == B || kind == R || kind == Q) {
            int free_ones = 0;
            for (int w = kind == B ? 4 : 0; w < (kind == R ? 4 : 8); w++) for (int a = x + WAYS[w][0], b = (i >> 3) + WAYS[w][1]; !((a | b) & ~7); a += WAYS[w][0], b += WAYS[w][1]) { free_ones++; if (c->at[b * 8 + a]) break; }
            v += kind == Q ? free_ones : 3 * free_ones;
        }
        sum += side ? -v : v;
    }
    int full = big > 6000 ? 6000 : big;
    for (int s = 0; s < 2; s++) { int v = (kings[s] * full + ends[s] * (6000 - full)) / 6000 + (bishops[s] > 1 ? 30 : 0); sum += s ? -v : v; }
    // With enough to win, the other king is driven to the edge and ours goes near it.
    if (abs(sum) > 300 && big < 2600) {
        int win = king(c, sum < 0), lose = king(c, sum > 0), dx = abs((lose & 7) * 2 - 7), dy = abs((lose >> 3) * 2 - 7), near = abs((win & 7) - (lose & 7)) + abs((win >> 3) - (lose >> 3));
        int v = 5 * (dx + dy) + 4 * (14 - near);
        sum += sum > 0 ? v : -v;
    }
    return (c->black ? -sum : sum) + 8;
}

static bool out_of_time(Search *s) { if (!(++s->nodes & 1023) && s->clock() - s->from >= s->ms) s->over = true; return s->over; }

static void order(Search *s, const Chess *c, ChessMove *all, int n, ChessMove first, int ply) {
    int worth[CHESS_MOVES];
    for (int i = 0; i < n; i++) {
        ChessMove m = all[i];
        int taken = abs(c->at[m.to]);
        worth[i] = same(m, first) ? 1 << 30 : taken || m.into == Q ? (1 << 28) + WORTH[taken] * 16 + (m.into ? 9000 : 0) - abs(c->at[m.from]) : same(m, s->killers[ply][0]) ? 1 << 27 : same(m, s->killers[ply][1]) ? 1 << 26 : s->tried[c->black][m.from][m.to];
    }
    for (int i = 1; i < n; i++) { ChessMove m = all[i]; int w = worth[i], k = i; for (; k && worth[k - 1] < w; k--) all[k] = all[k - 1], worth[k] = worth[k - 1]; all[k] = m, worth[k] = w; }
}

// Only what is taken, until nothing hangs any more.
static int settle(Search *s, const Chess *c, int low, int high, int ply) {
    if (out_of_time(s)) return 0;
    int now = judge(c);
    if (now >= high || ply >= DEEPEST + 6) return now;
    if (now > low) low = now;
    ChessMove all[CHESS_MOVES], none = { 0 };
    int n = all_moves(c, true, all);
    order(s, c, all, n, none, ply);
    for (int i = 0; i < n; i++) {
        if (now + WORTH[abs(c->at[all[i].to])] + (all[i].into ? 800 : 0) + 180 < low) continue;
        Chess t = *c;
        chess_make(&t, all[i]);
        if (!safe(&t)) continue;
        int v = -settle(s, &t, -high, -low, ply + 1);
        if (s->over) return 0;
        if (v > now) now = v;
        if (v > low) low = v;
        if (low >= high) break;
    }
    return now;
}

static int think(Search *s, const Chess *c, int deep, int low, int high, int ply, bool may_pass) {
    if (out_of_time(s)) return 0;
    s->line[ply] = c->key;
    if (ply) {
        if (c->quiet >= 100) return 0;
        for (int i = ply - 2; i >= 0 && i >= ply - c->quiet; i -= 2) if (s->line[i] == c->key) return 0;
        for (int i = 0; s->past && i < s->past->count; i++) if (s->past->keys[i] == c->key) return 0;
    }
    bool check = chess_check(c);
    if (check) deep++;
    if (deep <= 0 || ply >= DEEPEST) return settle(s, c, low, high, ply);
    Known *k = &s->known[c->key & (KNOWN - 1)];
    ChessMove first = { 0 };
    if (k->key == c->key) {
        first = k->best;
        int v = k->worth > MATE - 200 ? k->worth - ply : k->worth < 200 - MATE ? k->worth + ply : k->worth;
        if (ply && k->deep >= deep && (k->kind == 0 || (k->kind == 1 && v >= high) || (k->kind == 2 && v <= low))) return v;
    }
    int big = 0;
    for (int i = 0; i < 64 && !big; i++) { int what = c->at[i] * (c->black ? -1 : 1); big = what >= N && what <= Q; }
    if (may_pass && ply && deep >= 3 && !check && big && high < MATE - 200 && judge(c) >= high) {
        Chess t = *c;
        t.key ^= g_side ^ g_file[t.passed < 0 ? 8 : t.passed % 8] ^ g_file[8];
        t.black = !t.black, t.passed = -1;
        int v = -think(s, &t, deep - 3 - deep / 6, -high, 1 - high, ply + 1, false);
        if (s->over) return 0;
        if (v >= high) return high;
    }
    ChessMove all[CHESS_MOVES], best = { 0 };
    int n = all_moves(c, false, all), done = 0, was = low, most = -FAR;
    order(s, c, all, n, first, ply);
    for (int i = 0; i < n; i++) {
        Chess t = *c;
        bool calm = !c->at[all[i].to] && !all[i].into;
        chess_make(&t, all[i]);
        if (!safe(&t)) continue;
        int less = done > 3 && deep > 2 && calm && !check ? 1 + (done > 12) : 0, v;
        if (!done) v = -think(s, &t, deep - 1, -high, -low, ply + 1, true);
        else {
            v = -think(s, &t, deep - 1 - less, -low - 1, -low, ply + 1, true);
            if (v > low && (less || v < high)) v = -think(s, &t, deep - 1, -high, -low, ply + 1, true);
        }
        if (s->over) return 0;
        done++;
        if (v > most) most = v, best = all[i];
        if (v > low) low = v;
        if (low >= high) {
            if (calm) { if (!same(s->killers[ply][0], all[i])) s->killers[ply][1] = s->killers[ply][0], s->killers[ply][0] = all[i]; s->tried[c->black][all[i].from][all[i].to] += deep * deep; }
            break;
        }
    }
    if (!done) return check ? ply - MATE : 0;
    *k = (Known){ c->key, (int16_t)(most > MATE - 200 ? most + ply : most < 200 - MATE ? most - ply : most), (uint8_t)deep, (uint8_t)(most >= high ? 1 : most <= was ? 2 : 0), best };
    return most;
}

bool chess_think(const Chess *c, const ChessPast *p, uint32_t ms, uint32_t (*clock)(void), ChessMove *best) {
    ChessMove all[CHESS_MOVES];
    int n = chess_moves(c, all);
    if (!n) return false;
    *best = all[0];
    Search *s = calloc(1, sizeof *s);
    if (s) s->known = calloc(KNOWN, sizeof *s->known);
    if (!s || !s->known || n == 1) { if (s) free(s->known); free(s); return true; }
    s->past = p, s->clock = clock, s->from = clock(), s->ms = ms;
    for (int deep = 1; deep < DEEPEST; deep++) {
        int v = think(s, c, deep, -FAR, FAR, 0, false);
        Known *k = &s->known[c->key & (KNOWN - 1)];
        if (s->over) break;
        if (k->key == c->key) for (int i = 0; i < n; i++) if (same(all[i], k->best)) *best = k->best;
        if (abs(v) > MATE - 200 || clock() - s->from > ms / 2) break; // the next step wouldn't be done in time
    }
    free(s->known);
    free(s);
    return true;
}
