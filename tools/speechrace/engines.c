// The models in the race. TinyASR is its own library; the rest run in sherpa-onnx.
#include "race.h"
#include "sherpa-onnx/c-api/c-api.h"
#include "tinyasr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tinyasr_set_refresh(int64_t samples); // scripts/tinyasr-refresh.patch adds it

static char g_settled[TEXT * 4], g_open[TEXT * 4], g_all[TEXT * 8];

// ---- TinyASR ----

static tinyasr_models *g_tiny;
static tinyasr_session *g_session;

static bool tiny_open(Engine *e, int threads) {
    char err[512] = "";
    if (!g_tiny) g_tiny = tinyasr_load_file("models/tinyasr/en.tzf", "models/tinyasr/silero_vad.onnx", err, sizeof err);
    if (!g_tiny) { fprintf(stderr, "%s: %s\n", e->name, err); return false; }
    tinyasr_set_threads(g_tiny, (uint32_t)threads);
    tinyasr_set_refresh(e->refresh);
    return true;
}

static void tiny_close(Engine *e) {
    (void)e;
    tinyasr_session_free(g_session);
    tinyasr_free(g_tiny);
    g_session = NULL;
    g_tiny = NULL;
}

static void tiny_begin(Engine *e) {
    char err[512] = "";
    tinyasr_session_free(g_session);
    g_session = tinyasr_session_new(g_tiny, "en", now, 0, 0, err, sizeof err);
    if (!g_session) fprintf(stderr, "%s: %s\n", e->name, err);
    g_settled[0] = g_open[0] = 0;
}

static void add(char *to, size_t cap, const char *from, size_t n) {
    size_t at = strlen(to);
    if (at + n + 2 > cap) return;
    if (at) to[at++] = ' ';
    memcpy(to + at, from, n);
    to[at + n] = 0;
}

// The answer is JSON of a fixed shape: [{"type":"commit","words":[{"text":"Hi",...}]},{"type":"partial","open":[...],"tail":[...]}].
static void tiny_take(const char *json) {
    char *to = g_open;
    for (const char *p = json ? json : ""; (p = strchr(p, '"'));) {
        if (!strncmp(p, "\"type\":\"", 8)) {
            p += 8;
            if (*p == 'r') g_settled[0] = 0;         // replace
            if (*p != 'e') g_open[0] = 0;            // anything but eou
            to = *p == 'p' ? g_open : g_settled;     // partial, or commit and replace
            p = strchr(p, '"') + 1;
        } else if (!strncmp(p, "\"text\":\"", 8)) {
            const char *from = p += 8;
            while (*p && *p != '"') p += *p == '\\' && p[1] ? 2 : 1;
            add(to, sizeof g_open, from, (size_t)(p - from));
            if (*p) p++;
        } else p++;
    }
}

static void tiny_feed(Engine *e, const float *pcm, size_t n) { (void)e; tiny_take(tinyasr_session_push(g_session, pcm, n)); }
static void tiny_finish(Engine *e) { (void)e; tiny_take(tinyasr_session_finish(g_session)); }

static const char *tiny_text(Engine *e) {
    (void)e;
    snprintf(g_all, sizeof g_all, "%s%s%s", g_settled, g_settled[0] && g_open[0] ? " " : "", g_open);
    return g_all;
}

// ---- sherpa-onnx ----

static const SherpaOnnxOnlineRecognizer *g_rec;
static const SherpaOnnxOnlineStream *g_stream;

static bool sherpa_open(Engine *e, int threads) {
    char path[4][256];
    static const char *const FILES[4] = { "encoder.onnx", "decoder.onnx", "joiner.onnx", "tokens.txt" };
    for (int i = 0; i < 4; i++) snprintf(path[i], sizeof path[i], "models/%s/%s", e->folder, FILES[i]);
    if (g_rec) SherpaOnnxDestroyOnlineRecognizer(g_rec);
    SherpaOnnxOnlineRecognizerConfig c;
    memset(&c, 0, sizeof c);
    c.feat_config.sample_rate = RATE;
    c.feat_config.feature_dim = 80;
    c.model_config.transducer.encoder = path[0];
    c.model_config.transducer.decoder = path[1];
    c.model_config.transducer.joiner = path[2];
    c.model_config.tokens = path[3];
    c.model_config.num_threads = threads;
    c.model_config.provider = "cpu";
    c.decoding_method = "greedy_search";
    g_rec = SherpaOnnxCreateOnlineRecognizer(&c);
    return g_rec != NULL;
}

static void sherpa_close(Engine *e) {
    (void)e;
    if (g_stream) SherpaOnnxDestroyOnlineStream(g_stream);
    if (g_rec) SherpaOnnxDestroyOnlineRecognizer(g_rec);
    g_stream = NULL;
    g_rec = NULL;
}

static void sherpa_begin(Engine *e) {
    (void)e;
    if (g_stream) SherpaOnnxDestroyOnlineStream(g_stream);
    g_stream = SherpaOnnxCreateOnlineStream(g_rec);
}

static void sherpa_decode(void) {
    while (SherpaOnnxIsOnlineStreamReady(g_rec, g_stream)) SherpaOnnxDecodeOnlineStream(g_rec, g_stream);
}

static void sherpa_feed(Engine *e, const float *pcm, size_t n) {
    (void)e;
    SherpaOnnxOnlineStreamAcceptWaveform(g_stream, RATE, pcm, (int32_t)n);
    sherpa_decode();
}

static void sherpa_finish(Engine *e) {
    static const float quiet[RATE * 2];
    SherpaOnnxOnlineStreamAcceptWaveform(g_stream, RATE, quiet, (int32_t)(e->flush * RATE));
    SherpaOnnxOnlineStreamInputFinished(g_stream);
    sherpa_decode();
}

static const char *sherpa_text(Engine *e) {
    (void)e;
    const SherpaOnnxOnlineRecognizerResult *r = SherpaOnnxGetOnlineStreamResult(g_rec, g_stream);
    snprintf(g_all, sizeof g_all, "%s", r && r->text ? r->text : "");
    if (r) SherpaOnnxDestroyOnlineRecognizerResult(r);
    return g_all;
}

#define TINY tiny_open, tiny_close, tiny_begin, tiny_feed, tiny_finish, tiny_text
#define SHERPA sherpa_open, sherpa_close, sherpa_begin, sherpa_feed, sherpa_finish, sherpa_text

Engine g_engines[] = {
    { "TinyASR, as in the app", "tinyasr", false, RATE / 10, 0, 5120, TINY },
    { "TinyASR, twice as often", "tinyasr", false, RATE / 25, 0, 2560, TINY },
    { "Zipformer 20M", "zipformer-20m", false, RATE / 50, 0.8f, 0, SHERPA },
    { "Zipformer Kroko", "zipformer-kroko", false, RATE / 50, 1.6f, 0, SHERPA },
    { "FastConformer 80 ms", "fastconformer-80ms", false, RATE / 50, 0.8f, 0, SHERPA },
    { "Nemotron 160 ms", "nemotron-160ms", true, RATE / 50, 0.8f, 0, SHERPA }, // 464 MB, for a second round
};
const size_t g_engine_count = sizeof g_engines / sizeof *g_engines;
