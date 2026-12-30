#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { M_DOWN = 1, M_UP, M_BUTTON, M_LET, M_MOVE, M_MOVE_IT, M_TURN, M_WHEEL, M_REST };
enum { W_THING = 1, W_CHANGE, W_COLOUR, W_EVERY, W_FOLLOW, W_STEER };
enum { WORDS = 72, TAP_MS = 45, BETWEEN_MS = 45, CLICK_MS = 25, AGAIN_MS = 350, AGAIN_IT_MS = 110, LONGEST_MS = 10000, CELL = 16 };

// ---- Keys and buttons ----

static bool holds(const Game *g, const char *name) { for (int i = 0; i < GAME_HELD; i++) if (!strcmp(g->held[i], name)) return true; return false; }

static void one_key(Game *g, const char *name, bool down, const Hands *h) {
    for (int i = 0; i < GAME_HELD; i++) {
        if (down ? g->held[i][0] != 0 : strcmp(g->held[i], name) != 0) continue;
        if (down) { if (holds(g, name)) return; strcpy(g->held[i], name); } else g->held[i][0] = 0;
        h->key(h->to, name, down);
        return;
    }
}

// Several at once, as in "w+space".
static void keys(Game *g, const char *names, bool down, const Hands *h) {
    char all[24], *rest = all;
    strcpy(all, names);
    while (rest) {
        char *plus = strchr(rest, '+');
        if (plus) *plus = 0;
        if (strlen(rest) < GAME_NAME) one_key(g, rest, down, h);
        rest = plus ? plus + 1 : NULL;
    }
}

static void button(Game *g, int which, bool down, const Hands *h) {
    if (((g->buttons >> which) & 1) == down) return;
    g->buttons = (uint8_t)(down ? g->buttons | 1 << which : g->buttons & ~(1 << which));
    h->button(h->to, which, down);
}

static void go(Game *g, int x, int y, const Hands *h) { g->last_x = x, g->last_y = y; h->move(h->to, x, y); }

static void lean(Game *g, Rule *r, int to, const Hands *h) {
    if (r->leans == to) return;
    if (r->leans) one_key(g, r->leans < 0 ? r->less : r->more, false, h);
    r->leans = (int8_t)to;
    if (to) one_key(g, to < 0 ? r->less : r->more, true, h);
}

// ---- Reading ----

typedef struct { char *word[WORDS]; int count, at; } Line;

static bool is(const Line *l, const char *w) { return l->at < l->count && !strcmp(l->word[l->at], w); }
static bool take(Line *l, const char *w) { bool yes = is(l, w); if (yes) l->at++; return yes; }

static bool number(Line *l, int *out) {
    if (l->at >= l->count) return false;
    char *end = NULL;
    double v = strtod(l->word[l->at], &end);
    if (end == l->word[l->at] || (*end && strcmp(end, "ms") && strcmp(end, "px")) || !(v > -100000 && v < 1000000)) return false;
    *out = (int)v;
    l->at++;
    return true;
}

static int clamp(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

// A place in the picture the model saw, in this window.
static bool place(const Game *g, Line *l, int *x, int *y) {
    int a, b;
    if (!number(l, &a) || !number(l, &b)) return false;
    *x = clamp((int)((int64_t)(2 * a + 1) * g->wide / (2 * g->in_wide)), 0, g->wide - 1);
    *y = clamp((int)((int64_t)(2 * b + 1) * g->high / (2 * g->in_high)), 0, g->high - 1);
    return true;
}

static bool box(const Game *g, Line *l, Box *out) {
    int x, y, w, h;
    if (!place(g, l, &x, &y) || !number(l, &w) || !number(l, &h) || w < 1 || h < 1) return false;
    w = (int)((int64_t)w * g->wide / g->in_wide), h = (int)((int64_t)h * g->high / g->in_high);
    *out = (Box){ x, y, clamp(w, 2, g->wide - x), clamp(h, 2, g->high - y) };
    return out->w >= 2 && out->h >= 2;
}

// Keys that leave the game, or do something to the computer, are no keys to play with.
static bool playable(const char *name) {
    static const char *const NO[] = { "alt", "win", "windows", "printscreen", "delete", "del", "volumeup", "volumedown", "volumemute", "mute", "playpause", "nexttrack", "prevtrack" };
    size_t n = strlen(name);
    if (!n || n >= GAME_NAME) return false;
    for (size_t i = 0; i < sizeof NO / sizeof *NO; i++) if (!strcmp(name, NO[i])) return false;
    return true;
}

static bool keys_of(Line *l, char out[24]) {
    if (l->at >= l->count || strlen(l->word[l->at]) >= 24) return false;
    strcpy(out, l->word[l->at]);
    char all[24], *rest = all;
    strcpy(all, out);
    bool many = strchr(all, '+') != NULL;
    while (rest) {
        char *plus = strchr(rest, '+');
        if (plus) *plus = 0;
        // Ctrl and a letter is a shortcut of the program, not a move.
        if (!playable(rest) || (many && !strcmp(rest, "ctrl"))) return false;
        rest = plus ? plus + 1 : NULL;
    }
    l->at++;
    return true;
}

typedef struct { Move *to; int count, cap; bool full; } List;

static Move *add(List *s, uint8_t what, int a, int b, int rest) {
    static Move spare;
    if (s->count >= s->cap) { s->full = true; return &spare; }
    s->to[s->count] = (Move){ .what = what, .a = (int16_t)a, .b = (int16_t)b, .rest = (uint16_t)clamp(rest, 0, 60000) };
    return &s->to[s->count++];
}

static void press(List *s, int which, int ms) { add(s, M_BUTTON, which, 0, ms); add(s, M_LET, which, 0, 30); }

// `it`: the place the rule found.
static bool go_to(const Game *g, List *s, Line *l, bool *it, int *x, int *y) {
    if (take(l, "it")) { add(s, M_MOVE_IT, 0, 0, 8); *it = true; return true; }
    if (l->at >= l->count || is(l, "and")) return true; // where the mouse is
    if (!place(g, l, x, y)) return false;
    add(s, M_MOVE, *x, *y, 12);
    return true;
}

// One move. True when it was understood.
static bool read_move(const Game *g, List *s, Line *l, bool *it) {
    int x = 0, y = 0, to_x, to_y, n = 0, ms = TAP_MS, times = 1;
    char names[24];
    if (take(l, "key") || take(l, "tap") || take(l, "press")) {
        if (!keys_of(l, names)) return false;
        while (l->at < l->count && !is(l, "and")) {
            if (l->word[l->at][0] == 'x' && atoi(l->word[l->at] + 1) > 0) times = clamp(atoi(l->word[l->at++] + 1), 1, 50);
            else if (is(l, "for")) l->at++;
            else if (number(l, &ms)) ms = clamp(ms, 10, LONGEST_MS);
            else return false;
        }
        for (int i = 0; i < times; i++) { strcpy(add(s, M_DOWN, 0, 0, ms)->keys, names); strcpy(add(s, M_UP, 0, 0, i + 1 < times ? BETWEEN_MS : 10)->keys, names); }
        return true;
    }
    if (is(l, "down") || is(l, "up")) {
        bool down = is(l, "down");
        l->at++;
        if (!keys_of(l, names)) return false;
        strcpy(add(s, down ? M_DOWN : M_UP, 0, 0, 5)->keys, names);
        return true;
    }
    if (take(l, "click")) { if (!go_to(g, s, l, it, &x, &y)) return false; press(s, 0, CLICK_MS); return true; }
    if (take(l, "right")) { if (!go_to(g, s, l, it, &x, &y)) return false; press(s, 1, CLICK_MS); return true; }
    if (take(l, "double")) { if (!go_to(g, s, l, it, &x, &y)) return false; press(s, 0, CLICK_MS); press(s, 0, CLICK_MS); return true; }
    if (take(l, "hold")) {
        if (!go_to(g, s, l, it, &x, &y)) return false;
        take(l, "for");
        ms = number(l, &n) ? clamp(n, 30, LONGEST_MS) : 600;
        press(s, 0, ms);
        return true;
    }
    if (take(l, "move")) return go_to(g, s, l, it, &x, &y);
    if (take(l, "drag")) {
        if (!place(g, l, &x, &y)) return false;
        take(l, "to");
        if (!place(g, l, &to_x, &to_y)) return false;
        int far_off = abs(to_x - x) + abs(to_y - y), steps = clamp(far_off / 25, 6, 30);
        add(s, M_MOVE, x, y, 25);
        add(s, M_BUTTON, 0, 0, 30);
        for (int i = 1; i <= steps; i++) add(s, M_MOVE, x + (to_x - x) * i / steps, y + (to_y - y) * i / steps, 8);
        s->to[s->count - 1].rest = 45;
        add(s, M_LET, 0, 0, 40);
        return true;
    }
    if (take(l, "turn")) {
        if (!number(l, &x) || !number(l, &y)) return false;
        x = clamp(x, -4000, 4000), y = clamp(y, -4000, 4000);
        int steps = clamp((abs(x) + abs(y)) / 40, 1, 12);
        for (int i = 1; i <= steps; i++) add(s, M_TURN, x * i / steps - x * (i - 1) / steps, y * i / steps - y * (i - 1) / steps, 8);
        return true;
    }
    if (take(l, "wheel")) {
        bool up = take(l, "up");
        if (!up) take(l, "down");
        if (!go_to(g, s, l, it, &x, &y)) return false;
        add(s, M_WHEEL, up ? 3 : -3, 0, 60);
        return true;
    }
    if (take(l, "wait")) { if (!number(l, &n)) return false; add(s, M_REST, 0, 0, clamp(n, 0, LONGEST_MS)); return true; }
    return false;
}

static bool read_moves(const Game *g, List *s, Line *l, bool *it) {
    do { if (!read_move(g, s, l, it)) return false; } while (take(l, "and") || take(l, "then"));
    return l->at >= l->count && !s->full;
}

// `#RRGGBB`, or `like X Y`: what is there in the picture the model saw. A model points better than it names a colour.
static bool tint(const Game *g, Line *l, const Seen *seen, Tint *out) {
    if (take(l, "like")) {
        int x, y;
        if (!number(l, &x) || !number(l, &y) || !seen || !seen->pixels) return false;
        x = clamp((int)((int64_t)(2 * x + 1) * seen->wide / (2 * g->in_wide)), 1, seen->wide - 2);
        y = clamp((int)((int64_t)(2 * y + 1) * seen->high / (2 * g->in_high)), 1, seen->high - 2);
        int line = (seen->wide * 3 + 3) & ~3, sum[3] = { 0 }, n = 0;
        const uint8_t *mid = seen->pixels + (size_t)(seen->high - 1 - y) * (size_t)line + (size_t)x * 3;
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            const uint8_t *p = mid + dy * line + dx * 3;
            if (abs(p[0] - mid[0]) + abs(p[1] - mid[1]) + abs(p[2] - mid[2]) > 40) continue;
            for (int k = 0; k < 3; k++) sum[k] += p[k];
            n++;
        }
        *out = (Tint){ .r = sum[2] / n, .g = sum[1] / n, .b = sum[0] / n, .off = 30 };
        return true;
    }
    unsigned v;
    if (l->at >= l->count || l->word[l->at][0] != '#' || strlen(l->word[l->at]) != 7 || sscanf(l->word[l->at] + 1, "%x", &v) != 1) return false;
    l->at++;
    *out = (Tint){ .r = (int)(v >> 16), .g = (int)(v >> 8 & 255), .b = (int)(v & 255), .off = 42 };
    return true;
}

static bool steer_key(Line *l, char out[GAME_NAME]) {
    if (l->at >= l->count || !playable(l->word[l->at])) return false;
    strcpy(out, l->word[l->at++]);
    return true;
}

static bool read_rule(const Game *g, Rule *r, Line *l, const Seen *seen) {
    if (take(l, "every")) {
        int ms;
        if (!number(l, &ms)) return false;
        r->when = W_EVERY;
        r->every = (uint32_t)clamp(ms, 15, 60000);
    } else if (take(l, "when")) {
        r->none = take(l, "no");
        if (take(l, "something") || take(l, "nothing")) { r->when = W_THING; if (!strcmp(l->word[l->at - 1], "nothing")) r->none = true; }
        else if (take(l, "change")) r->when = W_CHANGE;
        else if (tint(g, l, seen, &r->tint)) r->when = W_COLOUR;
        else return false;
        take(l, "in");
        if (!box(g, l, &r->in)) return false;
    } else if (take(l, "follow")) {
        r->when = W_FOLLOW;
        if (!tint(g, l, seen, &r->tint)) return false;
        take(l, "in");
        if (!box(g, l, &r->in)) return false;
        r->across = !take(l, "down"), r->along = !r->across || !take(l, "across");
        take(l, "both");
        return l->at >= l->count;
    } else if (take(l, "steer")) {
        r->when = W_STEER;
        if (!tint(g, l, seen, &r->mine)) return false;
        take(l, "in");
        if (!box(g, l, &r->home) || !take(l, "to") || !tint(g, l, seen, &r->tint)) return false;
        take(l, "in");
        if (!box(g, l, &r->in) || !take(l, "with") || !steer_key(l, r->less) || !steer_key(l, r->more)) return false;
        r->upright = !strcmp(r->less, "up") || !strcmp(r->less, "w");
        return l->at >= l->count;
    } else return false;
    take(l, "then");
    List does = { r->does, 0, GAME_DOES, false };
    if (!read_moves(g, &does, l, &r->it)) return false;
    r->count = r->at = does.count;
    if (r->it && r->when != W_COLOUR && r->when != W_THING && r->when != W_CHANGE) return false;
    if (r->when != W_EVERY) r->every = r->it ? AGAIN_IT_MS : AGAIN_MS;
    return r->count > 0;
}

void game_read(Game *g, const char *text, size_t len, int wide, int high, const Seen *seen, uint32_t now, const Hands *h) {
    char line[512];
    Rule *fresh = calloc(GAME_RULES, sizeof *fresh);
    int fresh_count = 0;
    bool keep = false;
    List moves = { g->moves, 0, GAME_MOVES, false };
    if (!fresh) return;
    g->wide = wide, g->high = high;
    if (g->in_wide < 1 || g->in_high < 1) g->in_wide = wide, g->in_high = high;
    g->skipped = 0;
    for (size_t i = 0; i < len;) {
        size_t n = 0;
        while (i < len && text[i] != '\n') { char c = text[i++]; if (n + 1 < sizeof line) line[n++] = (char)(c == ',' || c == '\r' || c == '\t' ? ' ' : c >= 'A' && c <= 'Z' ? c + 32 : c); }
        i++;
        line[n] = 0;
        Line l = { 0 };
        for (char *p = line; *p && l.count < WORDS;) {
            while (*p == ' ') p++;
            if (!*p) break;
            l.word[l.count++] = p;
            while (*p && *p != ' ') p++;
            if (*p) *p++ = 0;
        }
        if (!l.count) continue;
        if (take(&l, "picture")) { int w, t; if (number(&l, &w) && number(&l, &t) && w > 0 && t > 0) g->in_wide = w, g->in_high = t; continue; }
        if (take(&l, "keep")) { keep = true; continue; }
        if (is(&l, "when") || is(&l, "every") || is(&l, "follow") || is(&l, "steer")) {
            if (fresh_count == GAME_RULES) { g->skipped++; continue; }
            fresh[fresh_count] = (Rule){ 0 };
            if (read_rule(g, &fresh[fresh_count], &l, seen)) fresh_count++; else g->skipped++;
            continue;
        }
        bool it = false;
        int before = moves.count;
        if (!read_moves(g, &moves, &l, &it) || it) { moves.count = before; moves.full = false; g->skipped++; }
    }
    g->count = moves.count;
    g->at = 0;
    g->next = now;
    if (!keep || fresh_count) {
        for (int i = 0; i < g->rule_count; i++) { // what a rule from before holds down is let go of
            Rule *r = &g->rules[i];
            for (; r->at < r->count; r->at++) if (r->does[r->at].what == M_UP) keys(g, r->does[r->at].keys, false, h); else if (r->does[r->at].what == M_LET) button(g, r->does[r->at].a, false, h);
            lean(g, r, 0, h);
            if (!keep) free(r->before);
        }
        if (!keep) g->rule_count = 0;
        for (int i = 0; i < fresh_count && g->rule_count < GAME_RULES; i++) g->rules[g->rule_count++] = fresh[i];
    }
    for (int i = 0; i < g->rule_count; i++) g->rules[i].fired = 0;
    free(fresh);
}

// ---- Seeing ----

typedef struct { const uint8_t *at; int w, h; size_t line; int x, y; } View;

// The part of the picture that shows this box, or false when it isn't in it.
static bool view(const Frame *f, Box b, View *v) {
    if (!f || !f->pixels || b.x < f->box.x || b.y < f->box.y || b.x + b.w > f->box.x + f->box.w || b.y + b.h > f->box.y + f->box.h) return false;
    *v = (View){ .line = (size_t)f->box.w * 4, .w = b.w, .h = b.h, .x = b.x, .y = b.y };
    v->at = f->pixels + (size_t)(b.y - f->box.y) * v->line + (size_t)(b.x - f->box.x) * 4;
    return true;
}

static bool like(const uint8_t *p, const Tint *t) { return abs(p[2] - t->r) <= t->off && abs(p[1] - t->g) <= t->off && abs(p[0] - t->b) <= t->off; }

// The place where most of what counts lies together: first the fullest cell, then the middle of what is around it. `like` or
// `unlike` the colour. Returns how many pixels count.
static int thick(const View *v, const Tint *t, bool unlike, int near_x, int near_y, int *x, int *y) {
    int across = v->w / CELL + 1, down = v->h / CELL + 1, count = 0, best = 0, step = (int64_t)v->w * v->h > 600000 ? 2 : 1;
    uint16_t *cells = calloc((size_t)across * (size_t)down, sizeof *cells);
    if (!cells) return 0;
    for (int py = 0; py < v->h; py += step) {
        const uint8_t *row = v->at + (size_t)py * v->line;
        uint16_t *cell = cells + (size_t)(py / CELL) * (size_t)across;
        for (int px = 0; px < v->w; px += step) if (like(row + px * 4, t) != unlike) { cell[px / CELL]++; count++; }
    }
    int64_t most = -1;
    for (int i = 0; count && i < across * down; i++) {
        if (!cells[i]) continue;
        // Of several, the one next to the last place, so that it doesn't jump between them.
        int away = near_x < 0 ? 0 : abs(i % across * CELL + CELL / 2 + v->x - near_x) + abs(i / across * CELL + CELL / 2 + v->y - near_y);
        int64_t worth = (int64_t)cells[i] * 10000 / (100 + away);
        if (worth > most) most = worth, best = i;
    }
    free(cells);
    if (!count) return 0;
    int mx = best % across * CELL + CELL / 2, my = best / across * CELL + CELL / 2;
    for (int turn = 0; turn < 3; turn++) {
        int64_t sx = 0, sy = 0, n = 0;
        for (int py = clamp(my - 28, 0, v->h); py < clamp(my + 28, 0, v->h); py++) for (int px = clamp(mx - 28, 0, v->w); px < clamp(mx + 28, 0, v->w); px++)
            if (like(v->at + (size_t)py * v->line + px * 4, t) != unlike) sx += px, sy += py, n++;
        if (!n) break;
        mx = (int)(sx / n), my = (int)(sy / n);
    }
    *x = v->x + mx, *y = v->y + my;
    return count * step * step;
}

// The colour that most of it has.
static Tint ground(const View *v) {
    static const int SHIFT = 4;
    uint32_t much[4096] = { 0 }, best = 0;
    int step = v->w * v->h > 40000 ? 3 : 1, at = 0, n = 0, sum[3] = { 0 };
    for (int y = 0; y < v->h; y += step) for (int x = 0; x < v->w; x += step) {
        const uint8_t *p = v->at + (size_t)y * v->line + x * 4;
        int i = p[2] >> SHIFT << 8 | p[1] >> SHIFT << 4 | p[0] >> SHIFT;
        if (++much[i] > best) best = much[i], at = i;
    }
    for (int y = 0; y < v->h && n < 256; y += step) for (int x = 0; x < v->w && n < 256; x += step) {
        const uint8_t *p = v->at + (size_t)y * v->line + x * 4;
        if ((p[2] >> SHIFT << 8 | p[1] >> SHIFT << 4 | p[0] >> SHIFT) == at) { for (int k = 0; k < 3; k++) sum[k] += p[k]; n++; }
    }
    return (Tint){ .r = sum[2] / n, .g = sum[1] / n, .b = sum[0] / n, .off = 48 };
}

static void keep_view(Rule *r, const View *v) {
    size_t size = (size_t)v->w * (size_t)v->h * 4;
    if (r->kept != size) { free(r->before); r->before = malloc(size); r->kept = r->before ? size : 0; }
    for (int y = 0; r->before && y < v->h; y++) memcpy(r->before + (size_t)y * (size_t)v->w * 4, v->at + (size_t)y * v->line, (size_t)v->w * 4);
}

// How many pixels aren't what they were, and the middle of them.
static int changed(const Rule *r, const View *v, int *x, int *y) {
    int64_t sx = 0, sy = 0;
    int n = 0;
    for (int py = 0; py < v->h; py++) for (int px = 0; px < v->w; px++) {
        const uint8_t *p = v->at + (size_t)py * v->line + px * 4, *q = r->before + ((size_t)py * (size_t)v->w + (size_t)px) * 4;
        if (abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]) > 60) sx += px, sy += py, n++;
    }
    if (n) *x = v->x + (int)(sx / n), *y = v->y + (int)(sy / n);
    return n;
}

// Whether what the rule waits for is there.
static bool there(Rule *r, const View *v) {
    int enough = clamp(v->w * v->h / 60, 4, 60);
    if (r->when == W_CHANGE) {
        if (!r->before || r->kept != (size_t)v->w * (size_t)v->h * 4) { keep_view(r, v); return false; }
        return changed(r, v, &r->x, &r->y) >= enough;
    }
    Tint t = r->when == W_THING ? ground(v) : r->tint;
    bool some = thick(v, &t, r->when == W_THING, r->seen ? r->x : -1, r->y, &r->x, &r->y) >= enough;
    r->seen = some;
    return some;
}

bool game_watches(const Game *g, Box *all) {
    int left = 1 << 30, top = 1 << 30, right = 0, bottom = 0;
    for (int i = 0; i < g->rule_count; i++) {
        const Rule *r = &g->rules[i];
        if (r->when == W_EVERY) continue;
        for (int k = 0; k < (r->when == W_STEER ? 2 : 1); k++) {
            Box b = k ? r->home : r->in;
            if (b.x < left) left = b.x;
            if (b.y < top) top = b.y;
            if (b.x + b.w > right) right = b.x + b.w;
            if (b.y + b.h > bottom) bottom = b.y + b.h;
        }
    }
    if (right <= left) return false;
    *all = (Box){ left, top, right - left, bottom - top };
    return true;
}

// ---- Playing ----

static void do_move(Game *g, const Move *m, const Rule *r, const Hands *h) {
    switch (m->what) {
        case M_DOWN: keys(g, m->keys, true, h); break;
        case M_UP: keys(g, m->keys, false, h); break;
        case M_BUTTON: button(g, m->a, true, h); break;
        case M_LET: button(g, m->a, false, h); break;
        case M_MOVE: go(g, m->a, m->b, h); break;
        case M_MOVE_IT: if (r) go(g, r->x, r->y, h); break;
        case M_TURN: h->turn(h->to, m->a, m->b); break;
        case M_WHEEL: h->wheel(h->to, m->a); break;
    }
}

// Does what is due. A move that was late doesn't make the next one come sooner.
static void go_on(Game *g, const Move *all, int count, int *at, uint32_t *next, const Rule *r, uint32_t now, const Hands *h) {
    while (*at < count && (int32_t)(now - *next) >= 0) {
        const Move *m = &all[(*at)++];
        do_move(g, m, r, h);
        *next = now + m->rest;
    }
}

// The same for a thing that moves. What fills most of the box is what is behind it.
static bool thing(const View *v, const Tint *t, int near_x, int near_y, int *x, int *y) {
    int n = thick(v, t, false, near_x, near_y, x, y);
    return n >= 4 && n < v->w * v->h / 2;
}

static void steer(Game *g, Rule *r, const Frame *f, const Hands *h) {
    View mine, theirs;
    int x, y;
    if (!view(f, r->home, &mine) || !view(f, r->in, &theirs)) return;
    if (thing(&mine, &r->mine, r->seen ? r->mx : -1, r->my, &x, &y)) r->mx = x, r->my = y;
    else if (!r->seen) return;
    if (!thing(&theirs, &r->tint, r->seen ? r->x : -1, r->y, &x, &y)) { lean(g, r, 0, h); return; }
    r->x = x, r->y = y, r->seen = true;
    int away = r->upright ? r->y - r->my : r->x - r->mx, slack = r->leans ? 4 : 10; // so that it doesn't tremble
    lean(g, r, away < -slack ? -1 : away > slack ? 1 : 0, h);
    r->fired++;
}

void game_step(Game *g, const Frame *f, uint32_t now, const Hands *h) {
    g->steps++;
    go_on(g, g->moves, g->count, &g->at, &g->next, NULL, now, h);
    for (int i = 0; i < g->rule_count; i++) {
        Rule *r = &g->rules[i];
        View v;
        if (r->when == W_STEER) { steer(g, r, f, h); continue; }
        if (r->when == W_FOLLOW) {
            int x, y;
            if (!view(f, r->in, &v) || !thing(&v, &r->tint, r->seen ? r->x : -1, r->y, &x, &y)) continue;
            if (!g->last_x && !g->last_y) g->last_x = g->wide / 2, g->last_y = g->high * 9 / 10;
            if (!r->seen || abs(x - r->x) + abs(y - r->y) > 1) go(g, r->across ? x : g->last_x, r->along ? y : g->last_y, h), r->fired++;
            r->x = x, r->y = y, r->seen = true;
            continue;
        }
        if (r->at < r->count) { go_on(g, r->does, r->count, &r->at, &r->next, r, now, h); continue; }
        bool yes = r->when == W_EVERY, again = !r->fired || now - r->last >= r->every;
        if (!yes) { if (!view(f, r->in, &v)) continue; yes = there(r, &v) != r->none; }
        if (yes && (again || (!r->was && r->when != W_EVERY))) {
            r->fired++;
            r->last = now;
            r->at = 0;
            r->next = now;
            if (r->when == W_CHANGE) keep_view(r, &v);
            go_on(g, r->does, r->count, &r->at, &r->next, r, now, h);
        }
        r->was = yes;
    }
}

bool game_moves(const Game *g, uint32_t now) { return g->at < g->count || (g->count && (int32_t)(now - g->next) < 0); }

void game_let_go(Game *g, const Hands *h) {
    for (int i = 0; i < g->rule_count; i++) { g->rules[i].leans = 0; g->rules[i].at = g->rules[i].count; }
    for (int i = 0; i < GAME_HELD; i++) if (g->held[i][0]) { h->key(h->to, g->held[i], false); g->held[i][0] = 0; }
    for (int i = 0; i < 3; i++) button(g, i, false, h);
}

void game_drop(Game *g, const Hands *h) {
    game_let_go(g, h);
    for (int i = 0; i < g->rule_count; i++) free(g->rules[i].before);
    *g = (Game){ 0 };
}

size_t game_report(const Game *g, char *out, size_t cap) {
    size_t n = 0;
    if (cap) out[0] = 0;
    if (g->skipped) n += (size_t)snprintf(out, cap, "%d of your lines made no sense", g->skipped);
    for (int i = 0; i < g->rule_count && n + 40 < cap; i++) if (g->rules[i].when != W_FOLLOW && g->rules[i].when != W_STEER) n += (size_t)snprintf(out + n, cap - n, "%srule %d acted %u times", n ? ", " : "", i + 1, g->rules[i].fired);
    return n;
}
