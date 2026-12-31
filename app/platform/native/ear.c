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
    // Once it is quiet for a moment the model looks at all of it again and says whether the sentence is over. Asked again
    // when it stays quiet, because it gets surer.
    ASK = DICT_RATE * 2 / 25,         // 80 ms
    ASK_AGAIN = DICT_RATE * 4 / 25,   // 160 ms
    // They stopped once it is quiet this long: sooner the surer the model is.
    CERTAIN = DICT_RATE * 3 / 25,     // 120 ms
    SURE = DICT_RATE * 4 / 25,        // 160 ms
    LIKELY = DICT_RATE * 8 / 25,      // 320 ms
    OPEN = DICT_RATE * 7 / 10,        // 0.7 s
    MORE = DICT_RATE,                 // 1 s after "open the", where a word is missing
    UNKNOWN = DICT_RATE * 2 / 5,      // 0.4 s, for languages whose model can't say
    NOTHING = DICT_RATE * 6 / 10,     // no word in it, such as a door or a cough
    NO_MORE = DICT_RATE * 5 / 2,      // 2.5 s without a new word, for a room with music in it
    RESTS = DICT_RATE * 3 / 10,       // 0.3 s of voice, and then 0.3 s without: ChatGPT can begin with what there is
    OTHER = DICT_RATE * 2 / 5,        // 0.4 s without a voice, though it isn't quiet
    FEW = DICT_RATE * 6 / 25,         // 0.24 s after one of the few short words that say it all
    BRIEF = DICT_RATE * 12 / 10,      // a single short word is over in this time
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

bool room_goes_on(const Room *r, const float *pcm, size_t n) {
    uint32_t loud = 0;
    for (; n >= ROOM_STEP; pcm += ROOM_STEP, n -= ROOM_STEP) {
        float sum = 0;
        for (size_t i = 0; i < ROOM_STEP; i++) sum += pcm[i] * pcm[i];
        float db = 10.0f * log10f(sum / ROOM_STEP + 1e-9f);
        loud = db > r->db + 9.0f && db > -56.0f ? loud + 1 : loud ? loud - 1 : 0;
        if (loud >= VOICE_STEPS) return true;
    }
    return false;
}

// ---- A sentence ----

void ear_drop(Ear *e) {
    tinyasr_session_free(e->session);
    e->session = NULL;
}

void ear_begin(Ear *e, const tinyasr_models *m, const char *lang, const char *names, const char *few, bool command, float room, double (*clock)(void)) {
    static const float quiet[EAR_QUICK_STEP];
    ear_drop(e);
    text_clear(&e->settled);
    text_clear(&e->open);
    text_clear(&e->words);
    e->command = command;
    e->fed = e->changed = e->quiet = e->silent = e->voiced = e->asked = 0;
    e->loudest = -90.0f;
    e->room = room;
    e->ends = 0;
    e->told = e->picked = false;
    e->whole = 0;
    free(e->few);
    e->few = few && *few ? strdup(few) : NULL;
    char err[512] = "";
    if (!m) return;
    e->session = tinyasr_session_new(m, lang, clock, 0, 0, err, sizeof err);
    if (!e->session) { fprintf(stderr, "speech: %s\n", err); return; }
    if (names && *names) tinyasr_session_set_context(e->session, names, NULL, NULL, 0);
    tinyasr_session_quick(e->session, command);
    for (size_t at = 0; command && at < QUIET; at += EAR_QUICK_STEP) tinyasr_session_push(e->session, quiet, EAR_QUICK_STEP);
}

void ear_quick(Ear *e, bool command) {
    if (e->command == command) return;
    e->command = command;
    tinyasr_session_quick(e->session, command);
}

void ear_whole(Ear *e, uint32_t whole) { if (e->told) e->whole = whole; }

bool ear_rests(const Ear *e) { return e->voiced >= RESTS && e->quiet >= RESTS; }

bool ear_over(const Ear *e) {
    if (e->whole == DICT_ENOUGH) return e->quiet >= CERTAIN;
    if (e->whole == DICT_MORE) return e->quiet >= MORE || e->fed - e->changed >= NO_MORE;
    if (e->picked) return e->quiet >= FEW;
    if (e->words.n < 2) return e->quiet >= NOTHING;
    size_t wait = e->ends < 0 ? UNKNOWN : e->ends > 0.8f ? CERTAIN : e->ends > 0.5f ? SURE : e->ends > 0.35f ? LIKELY : OPEN;
    return e->quiet >= wait || e->fed - e->changed >= NO_MORE;
}

static bool one_word(const Ear *e) {
    size_t words = 0;
    bool in = false;
    for (const char *p = e->words.p; p && *p; p++) {
        bool gap = *p == ' ' || *p == '|';
        words += !gap && !in;
        in = !gap;
    }
    return words < 2;
}

// Which of the few short commands was said, when there is little or nothing written down for a short sound.
static void pick(Ear *e) {
    size_t long_ = 0;
    const char *w = e->words.p ? e->words.p + 1 : "";
    while (w[long_] && !strchr(" .!?،؟", w[long_])) long_++;
    for (const char *f = e->few; f && *f && long_; f = strchr(f, '\n') ? strchr(f, '\n') + 1 : NULL) {
        if (strcspn(f, "\n") != long_) continue;
        bool same = true;
        for (size_t i = 0; i < long_; i++) same = same && (w[i] == f[i] || (w[i] >= 'A' && w[i] <= 'Z' && w[i] + 32 == f[i]));
        if (same) { e->picked = true; return; }
    }
    float p[EAR_FEW + 1];
    size_t n = tinyasr_session_likely(e->session, e->few, p, EAR_FEW + 1), best = 0;
    if (n < 3) return;
    float next = -1e9f, none = p[n - 1];
    for (size_t i = 1; i + 1 < n; i++) if (p[i] > p[best]) best = i;
    for (size_t i = 0; i + 1 < n; i++) if (i != best && p[i] > next) next = p[i];
    // An odd sound fits all of them badly. One that fits far better than the others may fit less well itself.
    float lead = p[best] - next;
    if (p[best] < (lead > 6.0f ? -18.0f : -12.0f) || lead < 2.0f || p[best] - none < -8.0f) return;
    const char *from = e->few;
    while (best--) from = strchr(from, '\n') + 1;
    text_clear(&e->settled);
    text_clear(&e->open);
    text_clear(&e->words);
    text_add(&e->open, from, strcspn(from, "\n"));
    text_add(&e->words, "|", 1);
    text_add(&e->words, e->open.p, e->open.n);
    e->changed = e->fed;
    e->told = false;
    e->picked = true;
}

// Takes in what the model wrote, and notes when that is something else than before.
static void read_words(Ear *e, const char *events) {
    float ends = -1; // only `ended` says that for commands
    // Looking at a short word once more it sometimes finds nothing. It was a word all the same.
    Text settled = { 0 }, open = { 0 };
    bool had = e->command && e->told && e->quiet;
    if (had && e->settled.n) text_add(&settled, e->settled.p, e->settled.n);
    if (had && e->open.n) text_add(&open, e->open.p, e->open.n);
    take_events(events, &e->settled, &e->open, &ends);
    if (had && !e->settled.n && !e->open.n) {
        if (settled.n) text_add(&e->settled, settled.p, settled.n);
        if (open.n) text_add(&e->open, open.p, open.n);
    }
    free(settled.p);
    free(open.p);
    if (!e->command) return;
    // In a pause it puts dots behind a sentence that goes on.
    while (e->open.n > 2 && !strcmp(e->open.p + e->open.n - 3, "...")) e->open.p[e->open.n -= 3] = 0;
    Text all = { 0 };
    text_add(&all, "|", 1);
    if (e->settled.n) text_add(&all, e->settled.p, e->settled.n);
    if (e->settled.n && e->open.n) text_add(&all, " ", 1);
    if (e->open.n) text_add(&all, e->open.p, e->open.n);
    if (all.p && (!e->words.p || strcmp(all.p, e->words.p))) {
        Text was = e->words;
        e->words = all;
        all = was;
        e->changed = e->fed;
        e->told = false;
        e->whole = 0;
    }
    free(all.p);
}

bool ear_push(Ear *e, const float *pcm, size_t n) {
    float sum = 0;
    e->fed += n;
    if (!e->session) return false;
    for (size_t i = 0; i < n; i++) sum += pcm[i] * pcm[i];
    float db = 10.0f * log10f(sum / (float)n + 1e-9f);
    if (db > e->loudest) e->loudest = db;
    // In a quiet room the "s" of "lights" is heard, too, and that is 20 to 27 dB below the loudest sound.
    bool clear = e->room > -89.0f && e->room < e->loudest - 35.0f; // -90: nobody measured it
    bool quiet = db < e->loudest - (clear ? 27.0f : 20.0f) || db < e->room + 6.0f;
    e->silent = quiet ? e->silent + n : 0;
    read_words(e, tinyasr_session_push(e->session, pcm, n));
    // Where a fan or music plays it never gets as quiet as that. Another small model knows voices from other sounds.
    size_t no_voice = tinyasr_session_silent(e->session);
    e->quiet = no_voice > e->silent && (!clear || no_voice >= OTHER) ? no_voice : e->silent;
    if (!e->quiet) { e->voiced += n; e->asked = 0; e->ends = 0; }
    if (!e->command) return false;
    if (e->voiced && e->quiet >= ASK && (!e->asked || (e->quiet >= e->asked + ASK_AGAIN && e->ends <= 0.5f && e->ends >= 0))) {
        e->asked = e->quiet;
        read_words(e, tinyasr_session_ended(e->session, &e->ends));
        if (e->few && e->voiced < BRIEF && one_word(e) && !e->picked) pick(e);
    }
    bool looked = e->asked || e->fed - e->changed >= ASK_AGAIN;
    if (e->told || e->words.n < 2 || !((e->quiet >= PAUSE && looked) || e->fed - e->changed >= STOOD)) return false;
    return e->told = true;
}

void ear_finish(Ear *e) {
    // A command was looked at in its last pause, and nothing came after it.
    if (e->session && e->command && e->asked) {
        if (e->settled.n && e->open.n) text_add(&e->settled, " ", 1);
        if (e->open.n) text_add(&e->settled, e->open.p, e->open.n);
        text_clear(&e->open);
        ear_drop(e);
    }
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
    free(e->few);
    memset(e, 0, sizeof *e);
}
