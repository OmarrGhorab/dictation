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

// ---- The board in a picture ----

static int apart(const uint8_t *a, const uint8_t *b) { return abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]); }

enum { SQUARE_LEAST = 18, TOLERANT = 30, OTHER = 36, GRAIN = 80 }; // GRAIN: for boards of wood or stone, whose squares have no one colour
typedef struct { int from, square, votes; } Guess;

// One more line in which eight squares can begin at `from`.
static void vote(Guess *all, int *count, int cap, int from, int square, int votes) {
    int at = -1;
    for (int q = 0; q < *count && at < 0; q++) if (abs(all[q].from - from) <= 2 && abs(all[q].square - square) <= 4) at = q;
    if (at < 0 && *count < cap) all[at = (*count)++] = (Guess){ from, square, 0 };
    if (at >= 0) all[at].votes += votes;
}

// How many of the stretches that begin at `ends` have two colours by turns, or 0 when both are much the same.
static int by_turns(const uint8_t *p, int step, const int *ends, int n, int soft, int tolerant) {
    const uint8_t *a = p + (ptrdiff_t)(ends[2] + soft) * step, *b = p + (ptrdiff_t)(ends[3] + soft) * step;
    int like = 0;
    for (int q = 0; q < n; q++) like += apart(p + (ptrdiff_t)(ends[q] + soft + 1) * step, q & 1 ? b : a) <= tolerant;
    return apart(a, b) >= tolerant + OTHER - TOLERANT ? like : 0;
}

// Finds eight stretches of one length and two colours by turns in a line of pixels, as an empty part of a board has. A frame of wood
// can have the colour of the square beside it. Then there are only seven, with one more on either side.
static void line_votes(const uint8_t *p, int step, int n, Guess *all, int *count, int cap, int tolerant) {
    const int soft = tolerant > TOLERANT ? 8 : 3; // how wide the edge between two squares can be
    int ends[9], k = 0; // where the last stretches began
    const uint8_t *first = p;
    ends[k++] = 0;
    for (int i = 1; i <= n; i++) {
        const uint8_t *here = p + (ptrdiff_t)i * step;
        if (i < n && apart(here, first) <= tolerant) continue;
        int last = i - ends[k - 1];
        bool much = last > n / 8 + 2 || last < SQUARE_LEAST;
        if (much && last <= soft && k > 1) { first = i < n ? here : first; continue; } // a soft edge between two squares
        bool another = k > 1 && !much && abs(last - (ends[k - 1] - ends[k - 2])) > 3 + last / 24;
        if (k == 8 && tolerant > TOLERANT && (much || another) && by_turns(p, step, ends, 7, soft, tolerant) >= 6) {
            int square8 = (ends[7] - ends[0]) * 8 / 7;
            vote(all, count, cap, ends[0], square8, 1);
            if (ends[0] >= square8 / 8) vote(all, count, cap, ends[0] - square8 / 8, square8, 1);
        }
        if (another) { ends[0] = ends[k - 1]; k = 1; }
        if (much) { k = 1; ends[0] = i; }
        else if (k == 9) { memmove(ends, ends + 1, 8 * sizeof *ends); ends[8] = i; }
        else ends[k++] = i;
        if (k == 9) {
            int like = by_turns(p, step, ends, 8, soft, tolerant); // a frame beside the board can pass for a square, but not for one of the right colour
            if (like >= 6) vote(all, count, cap, ends[0], ends[8] - ends[0], (like - 5) * (like - 5));
        }
        first = i < n ? here : first;
    }
}

static bool find_board(const uint8_t *pixels, int wide, int high, ChessBoard *b, int tolerant) {
    enum { MANY = 64 };
    Guess across[MANY], down[MANY], *best_a = NULL, *best_d = NULL;
    int na = 0, nd = 0;
    for (int y = 0; y < high; y += 2) line_votes(pixels + (size_t)y * (size_t)wide * 4, 4, wide, across, &na, MANY, tolerant);
    for (int i = 0; i < na; i++) if (!best_a || across[i].votes * across[i].square > best_a->votes * best_a->square) best_a = &across[i];
    if (!best_a || best_a->votes < 12) return false;
    int left = best_a->from, right = left + best_a->square;
    for (int x = left; x < right && x < wide; x += 2) line_votes(pixels + (size_t)x * 4, wide * 4, high, down, &nd, MANY, tolerant);
    for (int i = 0; i < nd; i++) if (abs(down[i].square - best_a->square) <= 6 && (!best_d || down[i].votes > best_d->votes)) best_d = &down[i];
    if (!best_d || best_d->votes < 12) return false;
    *b = (ChessBoard){ best_a->from, best_d->from, (float)best_a->square / 8, tolerant > TOLERANT };
    return b->x >= 0 && b->y >= 0 && b->x + best_a->square <= wide && b->y + best_d->square <= high;
}

// Every pixel becomes the middle of those around it, `AWAY` in both directions, so that the grain of wood goes.
static uint8_t *smooth(const uint8_t *pixels, int wide, int high) {
    enum { AWAY = 3, SIZE = 2 * AWAY + 1 };
    uint8_t *half = malloc((size_t)wide * (size_t)high * 4), *all = malloc((size_t)wide * (size_t)high * 4);
    for (int way = 0; way < 2 && half && all; way++) {
        const uint8_t *from = way ? half : pixels;
        uint8_t *to = way ? all : half;
        int lines = way ? wide : high, n = way ? high : wide, step = way ? wide * 4 : 4, next = way ? 4 : wide * 4;
        for (int l = 0; l < lines; l++) for (int c = 0; c < 3; c++) {
            const uint8_t *p = from + (size_t)l * (size_t)next + c;
            uint8_t *q = to + (size_t)l * (size_t)next + c;
            int sum = p[0] * (AWAY + 1);
            for (int i = 1; i <= AWAY; i++) sum += p[(ptrdiff_t)(i < n ? i : n - 1) * step];
            for (int i = 0; i < n; i++) {
                q[(ptrdiff_t)i * step] = (uint8_t)(sum / SIZE);
                sum += p[(ptrdiff_t)(i + AWAY + 1 < n ? i + AWAY + 1 : n - 1) * step] - p[(ptrdiff_t)(i > AWAY ? i - AWAY : 0) * step];
            }
        }
    }
    free(half);
    return half ? all : (free(all), NULL);
}

// Where the squares begin and end along one line, to the pixel: where the picture changes the most. `size`: of all eight.
static void sit(const uint8_t *pixels, int step, int n, int next, int lines, int *at, int *size) {
    enum { REACH = 6 };
    long best = -1, sums[9][4 * REACH + 1];
    int from = *at, all = *size;
    for (int q = 0; q < 9; q++) for (int d = -2 * REACH; d <= 2 * REACH; d++) {
        int x = from + all * q / 8 + d;
        long sum = 0;
        if (x > 0 && x < n) for (int l = lines / 16; l < lines; l += 3) { const uint8_t *p = pixels + (ptrdiff_t)l * next + (ptrdiff_t)x * step; sum += apart(p, p - step); }
        sums[q][d + 2 * REACH] = sum;
    }
    for (int a = -REACH; a <= REACH; a++) for (int b = -REACH; b <= REACH; b++) {
        long sum = 0;
        for (int q = 0; q < 9; q++) sum += sums[q][a + (b * q + (b < 0 ? -4 : 4)) / 8 + 2 * REACH];
        if (sum > best) best = sum, *at = from + a, *size = all + b;
    }
}

bool chess_find(const uint8_t *pixels, int wide, int high, ChessBoard *b) {
    if (find_board(pixels, wide, high, b, TOLERANT)) return true;
    uint8_t *soft = smooth(pixels, wide, high);
    bool ok = soft && find_board(soft, wide, high, b, GRAIN);
    free(soft);
    if (!ok) return false;
    int size = (int)(b->square * 8 + 0.5f), tall = size;
    sit(pixels + (size_t)b->y * (size_t)wide * 4, 4, wide, wide * 4, size, &b->x, &size);
    sit(pixels + (size_t)b->x * 4, wide * 4, high, 4, size, &b->y, &tall);
    b->square = (float)size / 8;
    return b->x + size <= wide && b->y + size <= high;
}

// One square as a small gray picture in which everything around the piece is 128, and how many percent of the piece are light and
// not dark. False when it's empty.
static bool square_of(const uint8_t *pixels, int wide, int high, const ChessBoard *b, int sx, int sy, uint8_t out[CHESS_CELLS * CHESS_CELLS], int *light) {
    enum { N = 48 };
    static const int8_t STEPS[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    uint8_t around[N * N] = { 0 };
    const uint8_t *at[N][N];
    uint16_t line[N * N];
    int n = 0, m = 0, full = 0, wing = 0;
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        // The outermost part of a square may hold a letter, a number or a frame.
        int px = b->x + (int)(((float)sx + 0.05f + 0.90f * ((float)x + 0.5f) / N) * b->square), py = b->y + (int)(((float)sy + 0.05f + 0.90f * ((float)y + 0.5f) / N) * b->square);
        px = px < 0 ? 0 : px >= wide ? wide - 1 : px, py = py < 0 ? 0 : py >= high ? high - 1 : py;
        at[y][x] = pixels + ((size_t)py * (size_t)wide + (size_t)px) * 4;
    }
    // The square's own colour is the one that most of its edge has.
    const uint8_t *edge[N * 4], *ground = at[0][0];
    int most = 0, tolerant = b->grain ? GRAIN : TOLERANT;
    for (int i = 0; i < N; i++) edge[n++] = at[0][i], edge[n++] = at[N - 1][i], edge[n++] = at[i][0], edge[n++] = at[i][N - 1];
    for (int i = 0; i < n; i += 7) { int like = 0; for (int k = 0; k < n; k++) like += apart(edge[i], edge[k]) <= tolerant; if (like > most) most = like, ground = edge[i]; }
    // What can be reached from the edge without crossing anything else is around the piece.
    n = 0;
    for (int i = 0; i < N * N; i++) { int x = i % N, y = i / N; if ((!x || !y || x == N - 1 || y == N - 1) && !around[i] && apart(at[y][x], ground) <= tolerant) around[i] = 1, line[n++] = (uint16_t)i; }
    for (; m < n; m++) for (int k = 0; k < 4; k++) {
        int x = line[m] % N + STEPS[k][0], y = line[m] / N + STEPS[k][1];
        if (x < 0 || y < 0 || x >= N || y >= N || around[y * N + x] || apart(at[y][x], ground) > tolerant) continue;
        around[y * N + x] = 1, line[n++] = (uint16_t)(y * N + x);
    }
    // A dot in the middle shows where a piece may go. A piece reaches further.
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) if (!around[y * N + x]) { int dx = 2 * x - N + 1, dy = 2 * y - N + 1; full++; wing += dx * dx + dy * dy > (N * 2 / 5) * (N * 2 / 5) && abs(dx) < N * 4 / 5 && abs(dy) < N * 9 / 10; }
    if (full * 100 < N * N * 6 || wing * 100 < N * N * 3) return false;
    int lights = 0, darks = 1;
    for (int y = 0; y < CHESS_CELLS; y++) for (int x = 0; x < CHESS_CELLS; x++) {
        int sum = 0;
        for (int v = 0; v < N / CHESS_CELLS; v++) for (int h = 0; h < N / CHESS_CELLS; h++) {
            int ay = y * (N / CHESS_CELLS) + v, ax = x * (N / CHESS_CELLS) + h;
            const uint8_t *q = at[ay][ax];
            int gray = around[ay * N + ax] ? 128 : (q[0] * 29 + q[1] * 150 + q[2] * 77) >> 8;
            sum += gray;
            // Its outline says nothing: white pieces have a dark one, and black ones often a light one.
            bool inside = ay > 2 && ax > 2 && ay < N - 3 && ax < N - 3 && !around[ay * N + ax - 3] && !around[ay * N + ax + 3] && !around[(ay - 3) * N + ax] && !around[(ay + 3) * N + ax];
            if (inside) lights += gray > 150, darks += gray < 100;
        }
        out[y * CHESS_CELLS + x] = (uint8_t)(sum / ((N / CHESS_CELLS) * (N / CHESS_CELLS)));
    }
    *light = lights * 100 / (lights + darks);
    return true;
}

static int place(int sx, int sy, bool black) { return black ? sy * 8 + 7 - sx : (7 - sy) * 8 + sx; }

void chess_learn(const uint8_t *pixels, int wide, int high, const ChessBoard *b, const Chess *c, bool black, ChessLook *l) {
    for (int sy = 0; sy < 8; sy++) for (int sx = 0; sx < 8; sx++) {
        uint8_t is[CHESS_CELLS * CHESS_CELLS];
        int what = c->at[place(sx, sy, black)], light;
        if (!what || l->there[what + 6][(sx + sy) & 1] || !square_of(pixels, wide, high, b, sx, sy, is, &light)) continue;
        l->light[what > 0] += light, l->many[what > 0]++;
        memcpy(l->is[what + 6][(sx + sy) & 1], is, sizeof is);
        l->there[what + 6][(sx + sy) & 1] = l->known = true;
    }
}

static uint64_t taken(const Chess *c) { uint64_t all = 0; for (int i = 0; i < 64; i++) all |= (uint64_t)(c->at[i] != 0) << i; return all; }

// Finds the first position with pieces on just these squares, at most `deep` moves from here.
static bool reaches(const Chess *c, uint64_t squares, int deep, Chess *found) {
    if (taken(c) == squares) { *found = *c; return true; }
    ChessMove all[CHESS_MOVES];
    int n = deep ? chess_moves(c, all) : 0;
    for (int i = 0; i < n; i++) { Chess t = *c; chess_make(&t, all[i]); if (reaches(&t, squares, deep - 1, found)) return true; }
    return false;
}

bool chess_begins(const uint8_t *pixels, int wide, int high, const ChessBoard *b, ChessLook *l, bool *black, Chess *c) {
    long sum[2] = { 0 };
    int many[2] = { 0 }, back[2] = { 0 };
    uint64_t squares[2] = { 0 };
    for (int sy = 0; sy < 8; sy++) for (int sx = 0; sx < 8; sx++) {
        uint8_t is[CHESS_CELLS * CHESS_CELLS];
        int light;
        if (!square_of(pixels, wide, high, b, sx, sy, is, &light)) continue;
        many[sy > 3]++;
        for (int k = 0; k < 2; k++) squares[k] |= 1ull << place(sx, sy, k);
        if (!sy || sy == 7) sum[sy > 3] += light, back[sy > 3]++; // a pawn is so thin that it can be more outline than anything else
    }
    if (many[0] < 15 || many[1] < 15 || many[0] + many[1] < 31 || !back[0] || !back[1]) return false;
    *black = sum[1] * back[0] < sum[0] * back[1];
    Chess first;
    chess_start(&first);
    bool found = false;
    for (int deep = 0; deep < 4 && !found; deep++) found = reaches(&first, squares[*black], deep, c);
    if (!found) return false;
    *l = (ChessLook){ 0 };
    chess_learn(pixels, wide, high, b, c, *black, l);
    return l->known;
}

int chess_see(const uint8_t *pixels, int wide, int high, const ChessBoard *b, const ChessLook *l, bool black, int8_t at[64]) {
    enum { ANOTHER = 7 }; // a kind that wasn't seen before, such as the first queen of an endgame
    int odd = 0;
    for (int sy = 0; sy < 8; sy++) for (int sx = 0; sx < 8; sx++) {
        uint8_t is[CHESS_CELLS * CHESS_CELLS];
        int here = place(sx, sy, black), best = 0, light;
        long least = 0;
        at[here] = 0;
        if (!square_of(pixels, wide, high, b, sx, sy, is, &light)) continue;
        for (int k = 0; k < 13; k++) for (int s = 0; s < 2; s++) {
            if (!l->there[k][s]) continue;
            long far_off = 0;
            for (int i = 0; i < CHESS_CELLS * CHESS_CELLS; i++) { int d = is[i] - l->is[k][s][i]; far_off += d * d; }
            if (!best || far_off < least) least = far_off, best = k + 1;
        }
        at[here] = (int8_t)(best - 7);
        if (best && least <= 1000L * CHESS_CELLS * CHESS_CELLS) continue;
        if (!l->many[0] || !l->many[1]) { odd++; continue; }
        int blacks = l->light[0] / l->many[0], whites = l->light[1] / l->many[1], to_black = abs(light - blacks), to_white = abs(light - whites);
        at[here] = abs(to_black - to_white) * 4 < abs(whites - blacks) ? CHESS_SOME : to_white < to_black ? ANOTHER : -ANOTHER;
    }
    return odd;
}

// How many pieces look like another kind, or -1 when there is something else on the squares. One kind can pass for another, a side can't.
static int unlike(const Chess *c, const int8_t at[64]) {
    int n = 0;
    for (int i = 0; i < 64; i++) { if (at[i] == CHESS_SOME) { if (!c->at[i]) return -1; n += 3; continue; } if ((c->at[i] > 0) != (at[i] > 0) || (c->at[i] < 0) != (at[i] < 0)) return -1; n += c->at[i] != at[i]; }
    return n;
}

int chess_follow(const Chess *c, const int8_t at[64], const ChessMove *hope, ChessMove went[2]) {
    ChessMove one[CHESS_MOVES], two[CHESS_MOVES];
    if (unlike(c, at) >= 0) return 0;
    int n = chess_moves(c, one), least = 1000, found = -1;
    for (int i = 0; i < n; i++) { Chess t = *c; chess_make(&t, one[i]); int u = unlike(&t, at); if (u >= 0 && u < least) went[0] = one[i], least = u, found = 1; }
    for (int i = 0; i < n && found < 0; i++) {
        Chess t = *c;
        chess_make(&t, one[i]);
        int m = chess_moves(&t, two);
        for (int k = 0; k < m; k++) { Chess v = t; chess_make(&v, two[k]); int u = unlike(&v, at); if (u >= 0 && !(hope && same(*hope, one[i]))) u += 100; if (u >= 0 && u < least) went[0] = one[i], went[1] = two[k], least = u, found = 2; }
    }
    return found;
}

static bool known(int what) { return what && abs(what) <= K; }

// How much the squares show something else than this position: 4 for each, and 5 where a piece is seen that is known, because what
// covers a square seldom looks like one. Not more than a little over `most` squares are looked at.
static int others(const Chess *c, const int8_t at[64], int most) {
    int n = 0;
    for (int i = 0; i < 64 && n <= most * 4; i++) if (at[i] == CHESS_SOME || (c->at[i] > 0) != (at[i] > 0) || (c->at[i] < 0) != (at[i] < 0)) n += known(at[i]) ? 5 : 4;
    return n;
}

// Where it came from may be what is covered, and looks like anything then, but not like the piece itself.
static bool shows(const Chess *c, const int8_t at[64], ChessMove m) {
    int moved = m.into ? c->at[m.to] > 0 ? P : -P : c->at[m.to];
    return at[m.from] != moved && at[m.to] != CHESS_SOME && at[m.to] && (at[m.to] > 0) == (c->at[m.to] > 0);
}

// How badly this move fits what is seen. What covers a square can look like a piece that went there, so one that is known counts more.
static int misfit(const Chess *c, const int8_t at[64], ChessMove m, int most) { return others(c, at, most) + (at[m.to] != c->at[m.to]) + (abs(at[m.to]) > K) + known(at[m.from]); }

int chess_follow_covered(const Chess *c, const int8_t at[64], const ChessMove *hope, ChessMove went[2], int *left) {
    enum { COVERED = 6 };
    ChessMove one[CHESS_MOVES], two[CHESS_MOVES];
    int least = others(c, at, COVERED), found = 0, n = chess_moves(c, one);
    bool sure = true;
    for (int i = 0; i < n; i++) {
        Chess t = *c;
        chess_make(&t, one[i]);
        bool hoped = hope && same(*hope, one[i]);
        if (shows(&t, at, one[i])) {
            int u = misfit(&t, at, one[i], COVERED);
            if (u < least) least = u, found = 1, went[0] = one[i], sure = true; else if (u == least && found) sure = false;
        }
        bool stayed = at[one[i].from] && (at[one[i].from] > 0) == (c->at[one[i].from] > 0); // what stands there still can't have gone
        int m = hoped && !stayed ? chess_moves(&t, two) : 0;
        for (int k = 0; k < m; k++) {
            Chess v = t;
            chess_make(&v, two[k]);
            if (!shows(&v, at, two[k])) continue;
            int u = misfit(&v, at, two[k], COVERED);
            if (u < least) least = u, found = 2, went[0] = one[i], went[1] = two[k], sure = true; else if (u == least && found) sure = false;
        }
    }
    *left = least;
    return least > COVERED * 4 + 3 || !sure ? -1 : found;
}

bool chess_choices(const uint8_t *pixels, int wide, int high, const ChessBoard *b, int *x, int *y) {
    int most = (int)b->square, from_x = b->x - most * 2 < 0 ? 0 : b->x - most * 2, to_x = b->x + most * 10 > wide ? wide : b->x + most * 10;
    int from_y = b->y < 0 ? 0 : b->y, to_y = b->y + most * 8 > high ? high : b->y + most * 8;
    bool *full = malloc((size_t)wide);
    bool found = false;
    // A row of four things as large as pieces, with nothing but one colour around them.
    for (int cy = from_y + most / 2; full && !found && cy < to_y - most / 2; cy += most / 8 + 1) for (int start = from_x; !found && start < to_x - most * 3; start += most / 2) {
        const uint8_t *ground = pixels + ((size_t)cy * (size_t)wide + (size_t)start) * 4;
        int top = cy - most * 6 / 10, low = cy + most * 6 / 10, end = start, last = -1, n = 0, left[4] = { 0 }, right[4] = { 0 };
        if (top < 0 || low >= high) continue;
        for (; end < to_x; end++) {
            int others = 0;
            for (int v = top; v < low; v += 2) others += apart(pixels + ((size_t)v * (size_t)wide + (size_t)end) * 4, ground) > TOLERANT;
            full[end] = others > 0;
            if (others * 2 > low - top - 4) break; // the edge of what they lie on
            if (!full[end]) continue;
            if (last < 0 || end - last > most / 12 + 2) { if (n == 4) { n = 5; break; } left[n++] = end; }
            right[n - 1] = last = end;
        }
        if (n != 4 || left[0] - start < 2 || end - last < 3) continue;
        found = true;
        for (int i = 0; i < 4; i++) { int size = right[i] - left[i]; found &= size > most * 4 / 10 && size < most * 13 / 10 && (!i || abs((left[i] + right[i]) - (left[i - 1] + right[i - 1]) - (left[1] + right[1] - left[0] - right[0])) < most / 2); }
        if (found) *x = (left[0] + right[0]) / 2, *y = cy;
    }
    free(full);
    return found;
}

bool chess_dead(const Chess *c) {
    int light = 0;
    for (int i = 0; i < 64; i++) { int k = abs(c->at[i]); if (k == P || k == R || k == Q) return false; light += k == N || k == B; }
    return light < 2;
}

bool chess_guess(Chess *c, const int8_t at[64], bool black) {
    int kings[2] = { 0 };
    for (int i = 0; i < 64; i++) {
        if (abs(at[i]) > K || (abs(at[i]) == P && (i < 8 || i > 55))) return false;
        if (abs(at[i]) == K) kings[at[i] > 0]++;
    }
    if (kings[0] != 1 || kings[1] != 1) return false;
    Chess t = { .black = black, .castles = c->castles, .passed = -1 };
    memcpy(t.at, at, 64);
    static const struct { uint8_t right, king, rook; int8_t side; } HOMES[4] = { { 1, 4, 7, 1 }, { 2, 4, 0, 1 }, { 4, 60, 63, -1 }, { 8, 60, 56, -1 } };
    for (int i = 0; i < 4; i++) if (at[HOMES[i].king] != K * HOMES[i].side || at[HOMES[i].rook] != R * HOMES[i].side) t.castles &= (uint8_t)~HOMES[i].right;
    if (!safe(&t)) return false; // whose turn it is can't take a king
    t.key = key_of(&t);
    *c = t;
    return true;
}
