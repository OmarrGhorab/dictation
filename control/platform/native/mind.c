// Runs the language model that works out what somebody wants. It is llama.cpp's own server, a program beside this one that only
// this computer can reach and that needs a key made up at every start. Nothing leaves the computer.
#include "control.h"
#include "threads.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <ws2tcpip.h>
#include <bcrypt.h>
typedef SOCKET Socket;
#define NO_SOCKET INVALID_SOCKET
#define close_socket closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
extern char **environ;
typedef int Socket;
#define NO_SOCKET (-1)
#define close_socket close
#define SD_BOTH SHUT_RDWR
#endif

enum { START_S = 120, ROOM = 8192 /* tokens a line can hold */ };

// Questions about the screen's list, short ones about words, and questions about a picture. Each has a thread and a place in the
// server of its own (`id_slot` in the question, in this order), so that what one of them has read already isn't lost to another.
typedef struct {
    Thread thread;
    bool running;
    char *body, *answer; // the next question, and the last answer
    size_t body_size, answer_size;
    uint32_t number, asked; // the question that waits, and the one being answered
    Socket talking;
    int32_t well, badly; // what to tell about an answer
    char *so_far; // what the server has written of the answer it is at, still as the inside of a JSON string
    size_t so_far_size, so_far_room;
    bool told; // that there is more of it, and nobody has read it since
    double first, least; // how likely its first piece was, and the least likely one, as logarithms, when the question asked for that
    bool reads, rests; // whether it only reads ahead, and whether it stopped to let a short question go first
    long left;         // how many words it still has to read, or -1 before it said so
} Line;

// This model can't go back to an earlier word, only to a mark. By default the last mark is 512 words before the end, and all of that
// is read again for every question. With a mark at the end of the screen only the question is read. Each mark takes 50 MB.
// It also takes up to 2048 words at a time by default, and nothing else is answered until those are done. The graphics card takes 512.
#define READS_ONCE L" --checkpoint-min-step 0 --ctx-checkpoints 4 --cache-ram 0 -b 512"
enum { PORTION = 512 };

static Lock g_lock;
static Cond g_wake;
static bool g_made, g_quit, g_up, g_eyes;
static char g_server[1024], g_model[1024], g_eye_file[1100], g_key[33];
static uint16_t g_port;
static Line g_text = { .talking = NO_SOCKET, .well = CTL_MIND_THOUGHT, .badly = CTL_MIND_FAILED };
static Line g_words = { .talking = NO_SOCKET, .well = CTL_MIND_JUDGED, .badly = CTL_MIND_UNSURE };
static Line g_picture = { .talking = NO_SOCKET, .well = CTL_MIND_POINTED, .badly = CTL_MIND_BLIND };

#ifdef _WIN32
static HANDLE g_process, g_family;
static bool alive(void) { return g_process && WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT; }

static void end_server(void) {
    if (g_family) CloseHandle(g_family); // ends what is in it
    if (g_process) { WaitForSingleObject(g_process, 2000); CloseHandle(g_process); }
    g_process = g_family = NULL;
}

static bool begin_server(void) {
    static wchar_t line[5120], server[1024], model[1024], eyes[1100], folder[1024];
    MultiByteToWideChar(CP_UTF8, 0, g_server, -1, server, 1024);
    MultiByteToWideChar(CP_UTF8, 0, g_model, -1, model, 1024);
    MultiByteToWideChar(CP_UTF8, 0, g_eye_file, -1, eyes, 1100);
    for (wchar_t *c = server; *c; c++) if (*c == L'/') *c = L'\\';
    wcscpy_s(folder, 1024, server);
    wchar_t *slash = wcsrchr(folder, L'\\');
    if (slash) *slash = 0;
    // The key goes through the environment, because every program can read another's command line.
    wchar_t key[33];
    MultiByteToWideChar(CP_UTF8, 0, g_key, -1, key, 33);
    SetEnvironmentVariableW(L"LLAMA_API_KEY", key);
    SetEnvironmentVariableW(L"LLAMA_MEDIA_MARKER", L"" CTL_PICTURE_MARK);
    int n = swprintf_s(line, 5120, L"\"%s\" -m \"%s\" --host 127.0.0.1 --port %u -c %d -np %d -ngl 99 --no-webui" READS_ONCE, server, model, g_port, (g_eyes ? 3 : 2) * ROOM, g_eyes ? 3 : 2);
    if (g_eyes) swprintf_s(line + n, 5120 - (size_t)n, L" --mmproj \"%s\"", eyes);
    STARTUPINFOW s = { .cb = sizeof s };
    PROCESS_INFORMATION p = { 0 };
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = { .BasicLimitInformation = { .LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE } };
    g_family = CreateJobObjectW(NULL, NULL); // so that it never outlives this program
    if (!g_family || !SetInformationJobObject(g_family, JobObjectExtendedLimitInformation, &limit, sizeof limit)) return false;
    bool ok = CreateProcessW(server, line, NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, folder, &s, &p);
    SetEnvironmentVariableW(L"LLAMA_API_KEY", NULL);
    if (!ok) return false;
    AssignProcessToJobObject(g_family, p.hProcess);
    ResumeThread(p.hThread);
    CloseHandle(p.hThread);
    g_process = p.hProcess;
    return true;
}

static void random_bytes(uint8_t *out, size_t n) { BCryptGenRandom(NULL, out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG); }
#else
static pid_t g_process;
static bool alive(void) { return g_process > 0 && waitpid(g_process, NULL, WNOHANG) == 0; }

static void end_server(void) {
    if (g_process > 0 && !kill(g_process, SIGKILL)) waitpid(g_process, NULL, 0);
    g_process = 0;
}

static bool begin_server(void) {
    char port[8], room[8];
    snprintf(port, sizeof port, "%u", g_port);
    snprintf(room, sizeof room, "%d", (g_eyes ? 3 : 2) * ROOM);
    char *args[] = { g_server, "-m", g_model, "--host", "127.0.0.1", "--port", port, "-c", room, "-np", g_eyes ? "3" : "2", "-ngl", "99", "--no-webui", "--checkpoint-min-step", "0", "--ctx-checkpoints", "4", "--cache-ram", "0", "-b", "512", g_eyes ? "--mmproj" : NULL, g_eye_file, NULL };
    posix_spawn_file_actions_t quiet;
    posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&quiet, 2, "/dev/null", O_WRONLY, 0);
    setenv("LLAMA_API_KEY", g_key, 1);
    setenv("LLAMA_MEDIA_MARKER", CTL_PICTURE_MARK, 1);
    bool ok = posix_spawn(&g_process, g_server, &quiet, NULL, args, environ) == 0;
    unsetenv("LLAMA_API_KEY");
    posix_spawn_file_actions_destroy(&quiet);
    return ok;
}

static void random_bytes(uint8_t *out, size_t n) {
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) { if (fread(out, 1, n, f) != n) memset(out, 7, n); fclose(f); }
}
#endif

static struct sockaddr_in here(uint16_t port) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return a;
}

static uint16_t free_port(void) {
    Socket s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = here(0);
    socklen_t n = sizeof a;
    uint16_t port = 0;
    if (s != NO_SOCKET && !bind(s, (struct sockaddr *)&a, sizeof a) && !getsockname(s, (struct sockaddr *)&a, &n)) port = ntohs(a.sin_port);
    if (s != NO_SOCKET) close_socket(s);
    return port;
}

static bool send_all(Socket s, const char *data, size_t n) {
    while (n) {
        int sent = (int)send(s, data, n > 65536 ? 65536 : (int)n, 0);
        if (sent <= 0) return false;
        data += sent;
        n -= (size_t)sent;
    }
    return true;
}

// An answer that comes piece by piece: chunks of HTTP, and in them lines like data: {"content":"some more",...,"stop":false}.
typedef struct {
    bool known, streams, chunked, whole; // whether the headers have been read and what they said, and whether the last piece is here
    size_t at, left;                     // how far the reply is read, and how much of this chunk is still to come
    bool in_chunk;
    char *line;
    size_t size, room;
} Pieces;

// Adds to the answer so far, and says so unless that is known. False when there is no memory for it.
static bool grow(Line *l, const char *more, size_t n) {
    lock(&g_lock);
    if (l->so_far_size + n > l->so_far_room) {
        size_t room = (l->so_far_size + n) * 2 + 1024;
        char *all = realloc(l->so_far, room);
        if (!all) { unlock(&g_lock); return false; }
        l->so_far = all;
        l->so_far_room = room;
    }
    memcpy(l->so_far + l->so_far_size, more, n);
    l->so_far_size += n;
    bool tell = n && !l->told && l->number == l->asked;
    if (tell) l->told = true;
    unlock(&g_lock);
    if (tell) ctl_tell(CTL_EV_MIND, CTL_MIND_WRITES);
    return true;
}

static bool take_line(Line *l, Pieces *p) {
    static const char SAYS[] = "\"content\":\"", LAST[] = "\"stop\":true", CHANCE[] = "\"logprob\":";
    if (!p->size || strncmp(p->line, "data: ", 6)) return true;
    const char *part = strstr(p->line, "\"prompt_progress\":{"), *total = part ? strstr(part, "\"total\":") : NULL, *done = part ? strstr(part, "\"processed\":") : NULL;
    if (total && done) { lock(&g_lock); l->left = strtol(total + 8, NULL, 10) - strtol(done + 12, NULL, 10); unlock(&g_lock); }
    char *from = strstr(p->line, SAYS);
    if (!from) return true;
    from += sizeof SAYS - 1;
    char *to = from;
    while (*to && *to != '"') to += *to == '\\' && to[1] ? 2 : 1;
    if (*to && strstr(to, LAST)) p->whole = true;
    // Each piece has its own chance, and that of the likeliest it might have been, which is never less.
    for (char *at = to; (at = strstr(at, CHANCE));) {
        double chance = strtod(at += sizeof CHANCE - 1, NULL);
        if (!l->so_far_size && l->first > 0) l->first = chance;
        if (l->least > 0 || chance < l->least) l->least = chance;
    }
    return grow(l, from, (size_t)(to - from));
}

// Reads on in what has come of the reply. False when that can't be read.
static bool read_on(Line *l, Pieces *p, char *all, size_t have) {
    if (!p->known) {
        all[have] = 0;
        char *end = strstr(all, "\r\n\r\n");
        if (!end) return true;
        *end = 0;
        p->known = true;
        p->streams = !strncmp(all + 8, " 200", 4) && strstr(all, "text/event-stream");
        p->chunked = strstr(all, "chunked") != NULL;
        *end = '\r';
        p->at = (size_t)(end + 4 - all);
    }
    while (p->streams && p->at < have) {
        char c = all[p->at];
        if (p->chunked && !p->in_chunk) {
            // The line with the size, and the empty one before it.
            int digit = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
            if (digit >= 0) p->left = p->left * 16 + (size_t)digit;
            else if (c == '\n') p->in_chunk = p->left > 0;
            else if (c != '\r') return false;
            p->at++;
            continue;
        }
        p->at++;
        if (p->chunked && !--p->left) p->in_chunk = false;
        if (p->size + 2 > p->room) {
            char *more = realloc(p->line, p->room = p->room * 2 + 1024);
            if (!more) return false;
            p->line = more;
        }
        if (c != '\n') { p->line[p->size++] = c; continue; }
        p->line[p->size] = 0;
        if (!take_line(l, p)) return false;
        p->size = 0;
    }
    return true;
}

// The answer so far in the shape the server gives a whole one, for the caller to free. Holds the lock.
static char *in_shape(Line *l, size_t *size) {
    static const char BEFORE[] = "{\"content\":\"";
    char after[96];
    size_t ends = (size_t)snprintf(after, sizeof after, "\",\"first\":%.4f,\"least\":%.4f}", l->first, l->least);
    char *all = malloc(l->so_far_size + sizeof BEFORE + ends);
    if (!all) return NULL;
    memcpy(all, BEFORE, sizeof BEFORE - 1);
    if (l->so_far_size) memcpy(all + sizeof BEFORE - 1, l->so_far, l->so_far_size);
    memcpy(all + sizeof BEFORE - 1 + l->so_far_size, after, ends + 1);
    *size = l->so_far_size + sizeof BEFORE - 1 + ends;
    return all;
}

// Asks the server something and gives back what stands after the headers, for the caller to free. NULL when it didn't answer with 200.
static char *request(Line *l, const char *method, const char *path, const char *body, size_t body_size, size_t *size) {
    char head[512], *all = NULL;
    size_t have = 0, room = 0;
    Pieces pieces = { 0 };
    struct sockaddr_in a = here(g_port);
    Socket s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == NO_SOCKET) return NULL;
    int on = 1, n = snprintf(head, sizeof head, "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", method, path, g_key, body_size);
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on);
    lock(&g_lock);
    l->talking = s;
    l->so_far_size = 0;
    l->told = false;
    l->left = -1;
    l->first = l->least = 1; // not known
    unlock(&g_lock);
    bool ok = !connect(s, (struct sockaddr *)&a, sizeof a) && send_all(s, head, (size_t)n) && send_all(s, body, body_size);
    while (ok) {
        if (room - have < 16384) {
            char *more = realloc(all, room += 65536);
            if (!more) { ok = false; break; }
            all = more;
        }
        int got = (int)recv(s, all + have, 16383, 0);
        if (got < 0) ok = false;
        if (got <= 0) break;
        have += (size_t)got;
        ok = read_on(l, &pieces, all, have);
    }
    lock(&g_lock);
    l->talking = NO_SOCKET;
    unlock(&g_lock);
    close_socket(s);
    free(pieces.line);
    if (pieces.streams) {
        free(all);
        if (!ok || !pieces.whole) return NULL;
        lock(&g_lock);
        all = in_shape(l, size);
        unlock(&g_lock);
        return all;
    }
    if (ok && have) {
        all[have] = 0;
        char *start = strstr(all, "\r\n\r\n");
        if (start && !strncmp(all + 8, " 200", 4)) {
            start += 4;
            *size = have - (size_t)(start - all);
            memmove(all, start, *size + 1);
            return all;
        }
    }
    free(all);
    return NULL;
}

// Puts the last picture into a question, in base64, where CTL_PICTURE_HERE stands. NULL when there is no picture.
static char *with_picture(const char *body, size_t size, size_t *whole) {
    static const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/", HERE[] = CTL_PICTURE_HERE;
    size_t bytes = 0, at = 0, mark = sizeof HERE - 1;
    while (at + mark <= size && memcmp(body + at, HERE, mark)) at++;
    if (at + mark > size) return NULL;
    uint8_t *p = ctl_picture(&bytes);
    char *all = p ? malloc(size + bytes / 3 * 4 + 8) : NULL;
    if (all) {
        memcpy(all, body, at);
        char *to = all + at;
        for (size_t i = 0; i < bytes; i += 3) {
            uint32_t three = (uint32_t)p[i] << 16 | (i + 1 < bytes ? (uint32_t)p[i + 1] << 8 : 0) | (i + 2 < bytes ? p[i + 2] : 0);
            *to++ = LETTERS[three >> 18];
            *to++ = LETTERS[three >> 12 & 63];
            *to++ = i + 1 < bytes ? LETTERS[three >> 6 & 63] : '=';
            *to++ = i + 2 < bytes ? LETTERS[three & 63] : '=';
        }
        memcpy(to, body + at + mark, size - at - mark);
        *whole = (size_t)(to - all) + size - at - mark;
    }
    free(p);
    return all;
}

// Whether a question asks for nothing, and only has the server read what comes before the next one. Within the text the marks would
// have a stroke before them.
static bool only_reads(const char *body, size_t size) {
    static const char NOTHING[] = ",\"n_predict\":0,";
    for (size_t i = size; i >= sizeof NOTHING - 1; i--) if (!memcmp(body + i - (sizeof NOTHING - 1), NOTHING, sizeof NOTHING - 1)) return true;
    return false;
}

// Answers one question after another until the server is gone or this program ends.
static void answer_all(Line *l) {
    for (;;) {
        lock(&g_lock);
        while (!g_quit && g_up && !l->body) cond_wait(&g_wake, &g_lock);
        char *body = l->body;
        size_t size = l->body_size, got = 0;
        uint32_t number = l->asked = l->number;
        l->body = NULL;
        l->reads = body && only_reads(body, size);
        bool quit = g_quit || !g_up;
        unlock(&g_lock);
        if (quit) { free(body); return; }
        if (l == &g_picture) {
            char *full = with_picture(body, size, &size);
            free(body);
            body = full;
        }
        char *answer = body ? request(l, "POST", "/completion", body, size, &got) : NULL;
        lock(&g_lock);
        while (l->rests) {
            while (!answer && !g_quit && g_up && !l->body && number == l->number && (g_words.asked || g_words.body)) cond_wait(&g_wake, &g_lock);
            l->rests = false;
            if (answer || g_quit || !g_up || l->body || number != l->number) break;
            unlock(&g_lock);
            answer = request(l, "POST", "/completion", body, size, &got); // the server goes on where it stopped, so nothing is read twice
            lock(&g_lock);
        }
        bool wanted = number == l->number && !l->body; // nothing newer was asked, and nobody called it off
        l->asked = 0;
        if (l == &g_words) cond_signal(&g_wake); // a reading may be waiting for this
        bool there = wanted && answer;
        if (there) {
            free(l->answer);
            l->answer = answer;
            l->answer_size = got;
            answer = NULL;
        }
        unlock(&g_lock);
        free(answer);
        free(body);
        if (wanted) ctl_tell(CTL_EV_MIND, there ? l->well : l->badly);
        if (!alive()) return;
    }
}

THREAD_FN(look) {
    (void)arg;
    answer_all(&g_picture);
    return 0;
}

THREAD_FN(judge) {
    (void)arg;
    answer_all(&g_words);
    return 0;
}

// Ends the talk of a line with the server, which makes its thread look up. Holds the lock.
static void hang_up(Line *l) { if (l->talking != NO_SOCKET) shutdown(l->talking, SD_BOTH); }

THREAD_FN(think) {
    (void)arg;
    bool up = begin_server();
    double from = now();
    for (bool ready = false; up && !ready && !g_quit;) {
        size_t n;
        char *answer = request(&g_text, "GET", "/health", "", 0, &n);
        ready = answer != NULL;
        free(answer);
        if (!ready) pause_ms(100);
        up = alive() && now() - from < START_S;
    }
    g_up = up;
    g_words.running = up && THREAD_START(g_words.thread, judge);
    g_picture.running = up && g_eyes && THREAD_START(g_picture.thread, look);
    ctl_tell(CTL_EV_MIND, !up ? CTL_MIND_MISSING : g_picture.running ? CTL_MIND_READY_TO_SEE : CTL_MIND_READY);
    if (up) answer_all(&g_text);
    lock(&g_lock);
    bool lost = up && !g_quit;
    g_up = false;
    hang_up(&g_words);
    hang_up(&g_picture);
    cond_signal(&g_wake);
    unlock(&g_lock);
    if (g_words.running) THREAD_JOIN(g_words.thread);
    if (g_picture.running) THREAD_JOIN(g_picture.thread);
    g_words.running = g_picture.running = false;
    if (lost) ctl_tell(CTL_EV_MIND, CTL_MIND_MISSING);
    end_server();
    return 0;
}

void ctl_mind(const uint8_t *server, size_t server_size, const uint8_t *model, size_t model_size) {
    if (g_text.running || server_size >= sizeof g_server || model_size >= sizeof g_model) return;
    if (!g_made) {
        locks_init(&g_lock, &g_wake);
#ifdef _WIN32
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
#endif
        g_made = true;
    }
    memcpy(g_server, server, server_size);
    memcpy(g_model, model, model_size);
    g_server[server_size] = g_model[model_size] = 0;
    // What the model sees with lies beside it.
    snprintf(g_eye_file, sizeof g_eye_file, "%s", g_model);
    char *slash = strrchr(g_eye_file, '/');
    snprintf(slash ? slash + 1 : g_eye_file, 16, "eyes.gguf");
    uint8_t dice[16];
    random_bytes(dice, sizeof dice);
    for (int i = 0; i < 16; i++) snprintf(g_key + i * 2, 3, "%02x", dice[i]);
    g_port = free_port();
    FILE *f = open_file(g_model), *p = open_file(g_server), *e = open_file(g_eye_file);
    bool there = f && p && g_port;
    g_eyes = e != NULL;
    if (f) fclose(f);
    if (p) fclose(p);
    if (e) fclose(e);
    g_quit = g_up = false;
    g_text.running = there && THREAD_START(g_text.thread, think);
    if (!g_text.running) ctl_tell(CTL_EV_MIND, CTL_MIND_MISSING);
}

static void ask(Line *l, const uint8_t *body, size_t size) {
    if (!g_text.running) return;
    char *copy = size ? malloc(size) : NULL;
    if (copy) memcpy(copy, body, size);
    lock(&g_lock);
    free(l->body);
    l->body = copy;
    l->body_size = size;
    l->number++;
    if (l->asked && l->talking != NO_SOCKET) shutdown(l->talking, SD_BOTH); // the server stops when nobody listens any more
    // Whom the words are meant for is asked in a moment, and a long page can take seconds to read. The reading goes on after it. Its
    // last portion is being read already and can't be stopped.
    if (l == &g_words && copy && !only_reads(copy, size) && g_text.asked && g_text.reads && !g_text.rests && (g_text.left < 0 || g_text.left > PORTION) && g_text.talking != NO_SOCKET) {
        g_text.rests = true;
        shutdown(g_text.talking, SD_BOTH);
    }
    cond_signal(&g_wake);
    unlock(&g_lock);
}

static uint64_t answer_of(Line *l, uint8_t *out, size_t cap) {
    if (!g_made) return 0;
    lock(&g_lock);
    size_t n = l->answer_size;
    if (n <= cap && l->answer) memcpy(out, l->answer, n);
    unlock(&g_lock);
    return n;
}

// What there is of the answer that is being written. Nothing of one that nobody waits for any more.
uint64_t ctl_thinks(uint8_t *out, size_t cap) {
    if (!g_made) return 0;
    lock(&g_lock);
    size_t n = 0;
    char *all = g_text.asked && g_text.asked == g_text.number ? in_shape(&g_text, &n) : NULL;
    if (all && n <= cap) { memcpy(out, all, n); g_text.told = false; }
    unlock(&g_lock);
    free(all);
    return n;
}

void ctl_think(const uint8_t *body, size_t size) { ask(&g_text, body, size); }
void ctl_judge(const uint8_t *body, size_t size) { ask(&g_words, body, size); }
uint64_t ctl_judged(uint8_t *out, size_t cap) { return answer_of(&g_words, out, cap); }
void ctl_point(const uint8_t *body, size_t size) { ask(&g_picture, body, size); }
uint64_t ctl_thought(uint8_t *out, size_t cap) { return answer_of(&g_text, out, cap); }
uint64_t ctl_pointed(uint8_t *out, size_t cap) { return answer_of(&g_picture, out, cap); }

void ctl_mind_quit(void) {
    if (!g_text.running) return;
    lock(&g_lock);
    g_quit = true;
    hang_up(&g_text);
    hang_up(&g_words);
    hang_up(&g_picture);
    cond_signal(&g_wake);
    unlock(&g_lock);
    THREAD_JOIN(g_text.thread);
    g_text.running = false;
}
