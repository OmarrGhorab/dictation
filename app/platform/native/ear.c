// What one sentence is and when it is over. See ear.h.
#include "ear.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    QUIET = DICT_RATE * 4 / 5,        // 0.8 s of quiet before it, or a short first word is lost
    // The model finishes phrases on its own: "scroll to" is "scroll down" for a moment. So while the person may still go on,
    // words only count once they paused and the model looked again, or once they stood unchanged for longer than that.
    PAUSE = DICT_RATE * 2 / 25,       // 80 ms
    STOOD = DICT_RATE * 8 / 25,       // 320 ms
    // Without a key it has to tell by itself when somebody speaks. A voice is louder than the room for most of 100 ms.
    ROOM_STEP = DICT_RATE / 50,       // 20 ms
    VOICE_STEPS = 5,
    LEAD = DICT_RATE * 3 / 10,        // 0.3 s before that: words begin softly
    // They stopped once it is quiet this long: sooner when the model says that the sentence is over.
    OVER = DICT_RATE / 2,             // 0.5 s
    OPEN = DICT_RATE * 9 / 10,        // 0.9 s
    NOTHING = DICT_RATE * 9 / 10,     // no word in it, such as a door or a cough
    NO_MORE = DICT_RATE * 5 / 2,      // 2.5 s without a new word, for a room with music in it
};

void text_clear(Text *t) { t->n = 0; if (t->p) t->p[0] = 0; }

void text_add(Text *t, const char *s, size_t n) {
    if (t->n + n + 1 > t->cap) {
        size_t cap = (t->n + n + 1) * 2;
        char *p = realloc(t->p, cap);
        if (!p) return;
        t->p = p;
        t->cap = cap;
    }
    memcpy(t->p + t->n, s, n);
    t->n += n;
    t->p[t->n] = 0;
}

// ---- Words ----

// The model answers in JSON of a fixed shape: [{"type":"commit","words":[{"text":"Hi","start":0,"end":1,"join":true}]}].
typedef struct { const char *p; } Json;

static size_t json_string(Json *j, char *out, size_t cap) {
    size_t n = 0;
    if (*j->p != '"') return 0;
    for (j->p++; *j->p && *j->p != '"'; j->p++) {
        char c = *j->p;
        if (c == '\\') {
            c = *++j->p;
            if (c == 'n') c = '\n';
            else if (c == 'u') {
                char hex[5] = { 0 };
                for (int i = 0; i < 4 && j->p[1]; i++) hex[i] = *++j->p;
                c = (char)strtol(hex, NULL, 16); // only control characters are written this way
            }
            if (!c) break;
        }
        if (n + 1 < cap) out[n++] = c;
    }
    if (*j->p == '"') j->p++;
    out[n] = 0;
    return n;
}

static bool json_key(Json *j, char *key, size_t cap) {
    while (*j->p && *j->p != '"' && *j->p != '}') j->p++;
    if (*j->p != '"') return false;
    json_string(j, key, cap);
    if (*j->p == ':') j->p++;
    return true;
}

static void json_words(Json *j, Text *to) {
    char key[16], word[512];
    if (*j->p == '[') j->p++;
    while (*j->p && *j->p != ']') {
        if (*j->p != '{') { j->p++; continue; }
        size_t n = 0;
        bool join = false;
        while (json_key(j, key, sizeof key)) {
            if (!strcmp(key, "text")) n = json_string(j, word, sizeof word);
            else if (!strcmp(key, "join")) join = *j->p == 't';
            while (*j->p && *j->p != ',' && *j->p != '}') j->p++;
        }
        if (*j->p == '}') j->p++;
        if (n) {
            if (to->n && !join && to->p[to->n - 1] != '\n') text_add(to, " ", 1);
            text_add(to, word, n);
        }
    }
    if (*j->p == ']') j->p++;
}

// `ends`: how sure the model is that the sentence is over, from 0 to 1. It says so in a pause.
static void take_events(const char *json, Text *settled, Text *open, float *ends) {
    Json j = { json ? json : "" };
    char key[16], type[16] = "";
    while (*j.p) {
        if (*j.p != '{') { j.p++; continue; }
        while (json_key(&j, key, sizeof key)) {
            if (!strcmp(key, "type")) {
                json_string(&j, type, sizeof type);
                if (!strcmp(type, "replace")) text_clear(settled);
                if (strcmp(type, "eou")) text_clear(open);
            } else if (!strcmp(key, "p")) *ends = strtof(j.p, NULL);
            else if (*j.p == '[') json_words(&j, strcmp(type, "partial") ? settled : open);
            while (*j.p && *j.p != ',' && *j.p != '}') j.p++;
        }
    }
}

// ---- The room ----

void room_clear(Room *r) { memset(r, 0, sizeof *r); r->db = -50.0f; }

// Follows how loud the room is, and whether somebody speaks in it. It gets used to a fan in a few seconds.
void room_hear(Room *r, float sample) {
    r->n++;
    r->sum += sample * sample;
    if (++r->sum_n < ROOM_STEP) return;
    float db = 10.0f * log10f(r->sum / ROOM_STEP + 1e-9f);
    r->sum = 0;
    r->sum_n = 0;
    bool loud = db > r->db + 9.0f && db > -56.0f;
    if (loud && !r->voice) r->voice_at = r->n;
    r->voice = loud ? r->voice + 1 : r->voice ? r->voice - 1 : 0;
    r->db += db < r->db ? (db - r->db) * 0.2f : (db - r->db > 20.0f ? 20.0f : db - r->db) * 0.004f;
}

bool room_voice(const Room *r) { return r->voice >= VOICE_STEPS; }
uint64_t room_from(const Room *r) { return r->voice_at > LEAD + ROOM_STEP ? r->voice_at - LEAD - ROOM_STEP : 0; }

// ---- A sentence ----

void ear_drop(Ear *e) {
    tinyasr_session_free(e->session);
    e->session = NULL;
}

void ear_begin(Ear *e, const tinyasr_models *m, const char *lang, const char *names, bool command, float room, double (*clock)(void)) {
    static const float quiet[EAR_QUICK_STEP];
    ear_drop(e);
    text_clear(&e->settled);
    text_clear(&e->open);
    text_clear(&e->words);
    e->command = command;
    e->fed = e->changed = e->quiet = 0;
    e->loudest = -90.0f;
    e->room = room;
    e->ends = 0;
    e->told = false;
    char err[512] = "";
    if (!m) return;
    e->session = tinyasr_session_new(m, lang, clock, 0, 0, err, sizeof err);
    if (!e->session) { fprintf(stderr, "speech: %s\n", err); return; }
    if (names && *names) tinyasr_session_set_context(e->session, names, NULL, NULL, 0);
    for (size_t at = 0; command && at < QUIET; at += EAR_QUICK_STEP) tinyasr_session_push(e->session, quiet, EAR_QUICK_STEP);
}

bool ear_over(const Ear *e) {
    if (e->words.n < 2) return e->quiet >= NOTHING;
    return e->quiet >= (e->ends > 0.5f ? OVER : OPEN) || e->fed - e->changed >= NO_MORE;
}

bool ear_push(Ear *e, const float *pcm, size_t n) {
    float ends = -1, sum = 0;
    e->fed += n;
    if (!e->session) return false;
    take_events(tinyasr_session_push(e->session, pcm, n), &e->settled, &e->open, &ends);
    if (!e->command) return false;
    for (size_t i = 0; i < n; i++) sum += pcm[i] * pcm[i];
    float db = 10.0f * log10f(sum / (float)n + 1e-9f);
    if (db > e->loudest) e->loudest = db;
    e->quiet = db < e->loudest - 20.0f || db < e->room + 6.0f ? e->quiet + n : 0;
    Text all = { 0 };
    if (e->settled.n) text_add(&all, e->settled.p, e->settled.n);
    text_add(&all, "|", 1);
    if (e->open.n) text_add(&all, e->open.p, e->open.n);
    if (all.p && (!e->words.p || strcmp(all.p, e->words.p))) {
        Text was = e->words;
        e->words = all;
        all = was;
        e->changed = e->fed;
        e->told = false;
        e->ends = 0;
    }
    free(all.p);
    if (ends >= 0) e->ends = ends;
    bool looked = e->changed > e->fed - e->quiet || e->fed - e->changed >= EAR_QUICK_REFRESH;
    if (e->told || e->words.n < 2 || !((e->quiet >= PAUSE && looked) || e->fed - e->changed >= STOOD)) return false;
    return e->told = true;
}

void ear_finish(Ear *e) {
    if (e->session) {
        Text last = { 0 };
        float ends;
        take_events(tinyasr_session_finish(e->session), &e->settled, &last, &ends);
        if (last.n && !e->settled.n) text_add(&e->settled, last.p, last.n);
        free(last.p);
        ear_drop(e);
    }
    while (e->settled.n && strchr(" \n", e->settled.p[e->settled.n - 1])) e->settled.p[--e->settled.n] = 0;
}

void ear_free(Ear *e) {
    ear_drop(e);
    free(e->settled.p);
    free(e->open.p);
    free(e->words.p);
    memset(e, 0, sizeof *e);
}
