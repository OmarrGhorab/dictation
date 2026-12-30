// The speech race: record 40 commands once, replay them at normal speed through each model, and compare.
#include "race.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const double GOAL_MS = 225, WAIT = 1.0; // WAIT: seconds a model gets after the last word before it counts as wrong

typedef struct {
    double ms, release_ms;                 // INFINITY: never right
    bool right, release_right;
    char heard[TEXT], false_start[TEXT];
} Try;

typedef struct {
    Try tries[COMMANDS];
    int right, release_right, false_starts, threads;
    double median, p95, release_median, release_p95, look_median, look_p95, load_ms, cpu, memory;
    bool ran;
} Score;

static int up(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }

static double rank(double *v, size_t n, double p) { // the value that a share p of the runs stay at or under
    if (!n) return INFINITY;
    qsort(v, n, sizeof *v, up);
    size_t i = (size_t)ceil(p * (double)n);
    return v[(i ? i : 1) - 1];
}

// ---- Recording ----

static void clip_path(char *out, size_t cap, const char *folder, int i) { snprintf(out, cap, "%s/%02d.wav", folder, i + 1); }

static bool ask(char *line, size_t cap) {
    fflush(stdout);
    if (!fgets(line, (int)cap, stdin)) return false;
    line[strcspn(line, "\r\n")] = 0;
    return true;
}

// Listens until 1.2 s of quiet follow the words, or 7 s pass.
static const char *record(int mic, Clip *c) {
    const char *why = mic_open(mic);
    if (why) return why;
    double from = now(), last = from;
    float floor_db = 0, sum = 0;
    size_t in_sum = 0, hops = 0, voiced = 0, quiet = 0;
    c->n = 0;
    while (c->n + RATE / 2 < CLIP_MAX && now() - from < 7.0) {
        size_t n = mic_read(c->pcm + c->n, CLIP_MAX - c->n);
        if (n) last = now();
        else if (now() - last > 2.0) { mic_close(); return "The microphone sends no sound."; }
        for (size_t i = 0; i < n; i++) {
            float v = c->pcm[c->n + i];
            sum += v * v;
            if (++in_sum < RATE / 50) continue;
            float db = 10.0f * log10f(sum / (float)in_sum + 1e-9f);
            sum = 0;
            in_sum = 0;
            if (++hops <= 10) { floor_db = hops == 1 || db > floor_db ? db : floor_db; continue; } // the first 0.2 s is the room
            if (db > floor_db + 9 && db > -50) { voiced++; quiet = 0; }
            else if (voiced >= 5) quiet++;
        }
        c->n += n;
        if (quiet >= 60) break;
    }
    mic_close();
    return NULL;
}

static bool record_all(const char *folder) {
    static char names[17][256];
    char line[64], path[256];
    int mics = mic_list(names, 17), mic = 0;
    if (!mics) { printf("I can't find a microphone. Plug one in and start again.\n"); return false; }
    printf("Microphone: %s\n", names[0]);
    if (mics > 2) {
        for (int i = 1; i < mics; i++) printf("  %d  %s\n", i, names[i]);
        printf("Press Enter to use it, or type a number from the list: ");
        if (!ask(line, sizeof line)) return false;
        mic = atoi(line);
        if (mic < 0 || mic >= mics) mic = 0;
    }
    printf("\nI'll show 40 short commands. For each one, press Enter, wait for \"Speak now\" and say it\n"
           "the way you normally would. Recording stops by itself. Turn off music and videos first.\n\n");
    make_folder(folder);
    Clip c = { .pcm = malloc(CLIP_MAX * sizeof(float)) };
    if (!c.pcm) return false;
    for (int i = 0; i < COMMANDS; i++) {
        printf("%2d of %d   %s\n           Enter to record%s: ", i + 1, COMMANDS, g_commands[i].say, i ? ", or r and Enter to redo the one before" : "");
        if (!ask(line, sizeof line)) { free(c.pcm); return false; }
        if (i && (line[0] == 'r' || line[0] == 'R')) { i -= 2; continue; }
        sleep_until(now() + 0.35); // let the sound of the key pass
        printf("           Speak now\n");
        fflush(stdout);
        const char *why = record(mic, &c);
        if (why) { printf("\n%s\n", why); free(c.pcm); return false; }
        why = find_speech(&c);
        if (why) { printf("           Let's do that one again: %s.\n", why); i--; continue; }
        clip_path(path, sizeof path, folder, i);
        if (!wav_write(path, c.pcm, c.n)) { printf("\nI can't save %s. Is the folder read-only?\n", path); free(c.pcm); return false; }
        printf("           Saved, %.1f s of speech\n\n", (double)(c.end - c.begin) / RATE);
    }
    free(c.pcm);
    return true;
}

// ---- Racing ----

// For tests: don't wait for the clip to play. Add up when each piece would have come and how long the work took.
static bool g_fast;
static double g_looks[200000]; // how long each push took, when it did real work
static size_t g_look_count;

// Every change of the words, so that other rules can be tried on the same race later.
static char *g_log;
static size_t g_log_n, g_log_cap;

static void note(const char *who, int command, double ms, const char *text) {
    size_t need = g_log_n + strlen(text) + 64;
    if (need > g_log_cap) {
        char *p = realloc(g_log, need * 2);
        if (!p) return;
        g_log = p;
        g_log_cap = need * 2;
    }
    g_log_n += (size_t)snprintf(g_log + g_log_n, g_log_cap - g_log_n, "%s | %d | %.0f | %s\n", who, command, ms, text);
}

// Short words right after the start get lost: TinyASR hears nothing in "Stop" 0.3 s in, and hears it 1 s in.
// So every model first gets some quiet, all at once. It costs no time, because it comes before the person speaks.
static double g_quiet = 0.8;

static void begin(Engine *e) {
    static const float quiet[RATE * 2];
    e->begin(e);
    for (size_t at = 0; at + e->step <= (size_t)(g_quiet * RATE); at += e->step) e->feed(e, quiet, e->step);
}

static void run_live(Engine *e, const Clip *c, int command, Try *t) {
    const char *goal = g_commands[command].goal;
    size_t lead = 3 * RATE / 10, from = c->begin > lead ? c->begin - lead : 0, n = c->n - from;
    double end = (double)(c->end - from) / RATE, changed = 0;
    char last[TEXT] = "", asks[TEXT] = "";
    t->ms = INFINITY;
    begin(e);
    double start = now(), after = start;
    for (size_t at = 0; at + e->step <= n; at += e->step) {
        double due = start + (double)(at + e->step) / RATE;
        if (due - start > end + WAIT) break;
        if (!g_fast) sleep_until(due);
        double before = now();
        e->feed(e, c->pcm + from + at, e->step);
        const char *text = e->text(e);
        double took = now() - before;
        after = g_fast ? (after > due ? after : due) + took : now();
        if (took > 0.002 && g_look_count < sizeof g_looks / sizeof *g_looks) g_looks[g_look_count++] = took * 1000;
        if (strncmp(text, last, TEXT - 1)) {
            snprintf(last, sizeof last, "%s", text);
            changed = after;
            note(e->name, command + 1, (after - start - end) * 1000, last);
            goal_of(last, asks);
            if (!strcmp(asks, goal)) { if (isinf(t->ms)) t->ms = (after - start - end) * 1000; }
            else if (goal_runs_at_once(asks) && !t->false_start[0]) snprintf(t->false_start, TEXT, "%s", asks);
        }
        if (!isinf(t->ms) && after - start > end + 0.5 && after - changed > 0.4) break;
    }
    snprintf(t->heard, TEXT, "%s", last);
    t->right = !isinf(t->ms) && !strcmp(asks, goal) && !t->false_start[0];
    if (!t->right) t->ms = INFINITY;
}

// The talk key goes up 0.1 s after the last word: how long until the words are final?
static void run_release(Engine *e, const Clip *c, const char *goal, Try *t) {
    size_t lead = 3 * RATE / 10, from = c->begin > lead ? c->begin - lead : 0, to = c->end + RATE / 10;
    char asks[TEXT];
    if (to > c->n) to = c->n;
    begin(e);
    for (size_t at = from; at < to; at += e->step) e->feed(e, c->pcm + at, at + e->step <= to ? e->step : to - at);
    double before = now();
    e->finish(e);
    const char *text = e->text(e);
    t->release_ms = (now() - before) * 1000;
    goal_of(text, asks);
    t->release_right = !strcmp(asks, goal);
    if (!t->release_right) t->release_ms = INFINITY;
}

// Every model gets the number of threads it is fastest with on this PC.
static int best_threads(Engine *e, const Clip *clips, int count) {
    int best = 1;
    double best_time = INFINITY;
    for (int threads = 1; threads <= 4 && threads <= (core_count() + 1) / 2; threads *= 2) {
        if (!e->open(e, threads)) return 0;
        double from = 0;
        for (int i = -1; i < count && i < 4; i++) { // the first one only warms up
            const Clip *c = &clips[i < 0 ? 0 : i * count / 4];
            if (!i) from = now();
            e->begin(e);
            for (size_t at = 0; at + e->step <= c->n; at += e->step) e->feed(e, c->pcm + at, e->step);
        }
        double took = now() - from;
        if (took < best_time * 0.9) { best_time = took; best = threads; }
    }
    return best;
}

static void score(Engine *e, const Clip *clips, int count, Score *s) {
    double memory = memory_mb(), from = now();
    if (!e->open(e, 1)) return;
    s->load_ms = (now() - from) * 1000;
    s->threads = best_threads(e, clips, count);
    if (!s->threads || !e->open(e, s->threads)) return;
    g_look_count = 0;
    double cpu = cpu_seconds();
    from = now();
    for (int i = 0; i < count; i++) {
        run_live(e, &clips[i], i, &s->tries[i]);
        printf("\r  %-26s %2d of %d ", e->name, i + 1, count);
        fflush(stdout);
    }
    s->cpu = (cpu_seconds() - cpu) / (now() - from) / core_count() * 100;
    s->memory = memory_mb() - memory;
    s->look_median = rank(g_looks, g_look_count, 0.5);
    s->look_p95 = rank(g_looks, g_look_count, 0.95);
    for (int i = 0; i < count; i++) run_release(e, &clips[i], g_commands[i].goal, &s->tries[i]);
    e->close(e);
    double a[COMMANDS], b[COMMANDS];
    for (int i = 0; i < count; i++) {
        const Try *t = &s->tries[i];
        a[i] = t->ms;
        b[i] = t->release_ms;
        s->right += t->right;
        s->release_right += t->release_right;
        s->false_starts += t->false_start[0] != 0;
    }
    s->median = rank(a, (size_t)count, 0.5);
    s->p95 = rank(a, (size_t)count, 0.95);
    s->release_median = rank(b, (size_t)count, 0.5);
    s->release_p95 = rank(b, (size_t)count, 0.95);
    s->ran = true;
    printf("\r  %-26s %d of %d right\n", e->name, s->right, count);
}

// ---- Results ----

static const char *ms(double v) {
    static char b[8][16];
    static int k;
    char *s = b[k = (k + 1) % 8];
    if (isinf(v)) snprintf(s, 16, "wrong");
    else snprintf(s, 16, "%.0f", v);
    return s;
}

// The fastest of those with 95% right, or else the one with the most right.
static void verdict(FILE *f, const char *when, const Score *s, int count, bool release) {
    int best = -1, most = -1;
    for (int i = 0; i < (int)g_engine_count; i++) {
        if (!s[i].ran) continue;
        int right = release ? s[i].release_right : s[i].right;
        double time = release ? s[i].release_median : s[i].median;
        int most_right = most < 0 ? -1 : release ? s[most].release_right : s[most].right;
        if (right > most_right || (right == most_right && time < (release ? s[most].release_median : s[most].median))) most = i;
        if (right * 100 >= count * 95 && (best < 0 || time < (release ? s[best].release_median : s[best].median))) best = i;
    }
    if (most < 0) { fprintf(f, "%s: no model ran.\n", when); return; }
    int i = best < 0 ? most : best;
    double time = release ? s[i].release_median : s[i].median;
    fprintf(f, "%s: %s with %d of %d right", when, g_engines[i].name, release ? s[i].release_right : s[i].right, count);
    if (isinf(time)) fprintf(f, ". No model got 95%% right.\n");
    else fprintf(f, " and a median of %.0f ms, %s the %.0f ms limit.%s\n", time, time <= GOAL_MS ? "within" : "over", GOAL_MS, best < 0 ? " No model got 95% right." : "");
}

static void report(FILE *f, const Score *s, int count) {
    char cpu[128];
    cpu_name(cpu, sizeof cpu);
    fprintf(f, "Speech race, %d commands, %s\nPC: %s, %d threads\n\n", count, g_fast ? "quick test, not at normal speed" : "replayed at normal speed", cpu, core_count());
    fprintf(f, "While you hold the key: milliseconds from the end of the last word to the right command\n");
    fprintf(f, "%-26s %8s %8s %8s %14s\n", "", "right", "median", "p95", "wrong starts");
    for (size_t i = 0; i < g_engine_count; i++)
        if (s[i].ran) fprintf(f, "%-26s %5d/%-2d %8s %8s %14d\n", g_engines[i].name, s[i].right, count, ms(s[i].median), ms(s[i].p95), s[i].false_starts);
    fprintf(f, "\nWhen you let go of the key: milliseconds from letting go to the right command\n");
    fprintf(f, "%-26s %8s %8s %8s\n", "", "right", "median", "p95");
    for (size_t i = 0; i < g_engine_count; i++)
        if (s[i].ran) fprintf(f, "%-26s %5d/%-2d %8s %8s\n", g_engines[i].name, s[i].release_right, count, ms(s[i].release_median), ms(s[i].release_p95));
    fprintf(f, "\nLoad on this PC\n%-26s %8s %10s %10s %10s %10s %8s\n", "", "CPU %", "memory MB", "load ms", "look ms", "look p95", "threads");
    for (size_t i = 0; i < g_engine_count; i++)
        if (s[i].ran) fprintf(f, "%-26s %8.1f %10.0f %10.0f %10.1f %10.1f %8d\n", g_engines[i].name, s[i].cpu, s[i].memory, s[i].load_ms, s[i].look_median, s[i].look_p95, s[i].threads);
    fprintf(f, "\n");
    verdict(f, "While you hold the key", s, count, false);
    verdict(f, "When you let go", s, count, true);
    fprintf(f, "\"wrong\" as a time means that so many commands failed that the middle or 95%% mark falls on a failure.\n");
    fprintf(f, "The microphone's own delay is not included. The end of each word is found from its loudness.\n"
               "A soft ending can be missed, which makes a delay look longer than it is, not shorter.\n");
}

static void details(FILE *f, const Score *s, int count) {
    fprintf(f, "\nEvery command\n");
    for (int i = 0; i < count; i++) {
        fprintf(f, "\n%2d  %s\n", i + 1, g_commands[i].say);
        for (size_t k = 0; k < g_engine_count; k++) {
            const Try *t = &s[k].tries[i];
            if (!s[k].ran) continue;
            fprintf(f, "    %-26s %6s ms, let go %6s ms   %s", g_engines[k].name, ms(t->ms), ms(t->release_ms), t->heard[0] ? t->heard : "(nothing)");
            if (t->false_start[0]) fprintf(f, "   [first did: %s]", t->false_start);
            fprintf(f, "\n");
        }
    }
}

static int leave(int code, bool wait) {
    char line[8];
    if (wait) { printf("\nPress Enter to close this window."); ask(line, sizeof line); }
    return code;
}

// The grammar must understand every command as written, and the ways a model may write it.
static int check(void) {
    static const char *const MORE[][2] = {
        { "Open You Tube.", "open youtube" }, { "OPEN NOTE PAD", "open notepad" }, { "Open the 2nd result...", "result 2" },
        { "open second results", "result 2" }, { "Click the forth video", "result 4" }, { "Actually, make that Red Stone tutorial.", "change: redstone tutorial" },
        { "Fullscreen!", "full screen" }, { "open", "" }, { "Open the", "" }, { "stop motion", "" }, { "Search for", "" }, { "Paws.", "pause" }, { "", "" },
    };
    int bad = 0;
    char goal[TEXT];
    for (int i = 0; i < COMMANDS; i++) {
        goal_of(g_commands[i].say, goal);
        if (strcmp(goal, g_commands[i].goal)) { printf("\"%s\" gives \"%s\", not \"%s\"\n", g_commands[i].say, goal, g_commands[i].goal); bad++; }
    }
    for (size_t i = 0; i < sizeof MORE / sizeof *MORE; i++) {
        goal_of(MORE[i][0], goal);
        if (strcmp(goal, MORE[i][1])) { printf("\"%s\" gives \"%s\", not \"%s\"\n", MORE[i][0], goal, MORE[i][1]); bad++; }
    }
    printf(bad ? "%d wrong\n" : "The grammar is right\n", bad);
    return bad != 0;
}

int main(int argc, char **argv) {
    const char *folder = "recordings";
    bool talk = true;
    int count = COMMANDS, only = 0; // only: 1 for the first model
    static Clip clips[COMMANDS];
    static Score scores[8];
    char line[64], path[512];
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--replay") && i + 1 < argc) { folder = argv[++i]; talk = false; }
        else if (!strcmp(argv[i], "--first") && i + 1 < argc) count = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--only") && i + 1 < argc) only = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--quiet") && i + 1 < argc) g_quiet = atof(argv[++i]);
        else if (!strcmp(argv[i], "--fast")) g_fast = true;
        else if (!strcmp(argv[i], "--check")) return check();
        else if (!strcmp(argv[i], "--list")) { for (int k = 0; k < COMMANDS; k++) puts(g_commands[k].say); return 0; }
        else { fprintf(stderr, "Use: speech-race [--replay folder] [--first n] [--only model] [--fast] | --check | --list\n"); return 2; }
    }
    if (count < 1 || count > COMMANDS) count = COMMANDS;
    if (talk) go_home();
    printf("Speech race\n===========\n\nYour recordings stay in this folder. This program never goes online.\n\n");
    if (!have_file("models/tinyasr/en.tzf")) {
        printf("I can't find the speech models. If you opened me from inside the ZIP, first extract the whole folder\n(right-click the ZIP, Extract All), then start me from there.\n");
        return leave(1, talk);
    }
    if (talk) {
        clip_path(path, sizeof path, folder, COMMANDS - 1);
        line[0] = 'n';
        if (have_file(path)) {
            printf("You already recorded the commands. Press Enter to use them, or type n and Enter to record again: ");
            if (!ask(line, sizeof line)) return 1;
        }
        if ((line[0] == 'n' || line[0] == 'N') && !record_all(folder)) return leave(1, true);
    }
    for (int i = 0; i < count; i++) {
        clip_path(path, sizeof path, folder, i);
        const char *why = wav_read(path, &clips[i]) ? find_speech(&clips[i]) : "it can't be read";
        if (why) { printf("I can't use %s: %s.\n", path, why); return leave(1, talk); }
    }
    printf("\nThe race takes about 10 minutes. Leave the PC alone until it's done.\n\n");
    bool all = true;
    for (size_t i = 0; i < g_engine_count; i++) {
        if (only && (int)i + 1 != only) continue;
        snprintf(path, sizeof path, "models/%s", g_engines[i].folder);
        if (g_engines[i].optional && !have_file(path)) continue;
        score(&g_engines[i], clips, count, &scores[i]);
        if (!scores[i].ran) printf("\n  %s didn't start.\n", g_engines[i].name);
        all = all && scores[i].ran;
    }
    printf("\n");
    report(stdout, scores, count);
    FILE *f = fopen("results.txt", "w");
    if (f) {
        report(f, scores, count);
        details(f, scores, count);
        fprintf(f, "\nEvery change of the words: model | command | ms after the last word ended | words\n%s", g_log ? g_log : "");
        fclose(f);
        printf("\nSaved as results.txt in this folder. Send me that file.\n");
    } else printf("\nI couldn't save results.txt. Copy the text above instead.\n");
    return leave(all ? 0 : 1, talk);
}
