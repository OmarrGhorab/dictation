// Runs the language model that works out what somebody wants. It is llama.cpp's own server, a program beside this one that only
// this computer can reach and that needs a key made up at every start. Nothing leaves the computer.
#include "control.h"
#include "hear.h"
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

enum { START_S = 120 };

static Lock g_lock;
static Cond g_wake;
static Thread g_thread;
static bool g_made, g_running, g_quit;
static char g_server[1024], g_model[1024], g_key[33];
static uint16_t g_port;
static char *g_body, *g_thought; // the next question, and the last answer
static size_t g_body_size, g_thought_size;
static uint32_t g_number, g_asked; // the question that waits, and the one being answered
static Socket g_talking = NO_SOCKET;

#ifdef _WIN32
static HANDLE g_process, g_family;
static bool alive(void) { return g_process && WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT; }

static void end_server(void) {
    if (g_family) CloseHandle(g_family); // ends what is in it
    if (g_process) { WaitForSingleObject(g_process, 2000); CloseHandle(g_process); }
    g_process = g_family = NULL;
}

static bool begin_server(void) {
    static wchar_t line[4096], server[1024], model[1024], folder[1024];
    MultiByteToWideChar(CP_UTF8, 0, g_server, -1, server, 1024);
    MultiByteToWideChar(CP_UTF8, 0, g_model, -1, model, 1024);
    for (wchar_t *c = server; *c; c++) if (*c == L'/') *c = L'\\';
    wcscpy_s(folder, 1024, server);
    wchar_t *slash = wcsrchr(folder, L'\\');
    if (slash) *slash = 0;
    // The key goes through the environment, because every program can read another's command line.
    wchar_t key[33];
    MultiByteToWideChar(CP_UTF8, 0, g_key, -1, key, 33);
    SetEnvironmentVariableW(L"LLAMA_API_KEY", key);
    swprintf_s(line, 4096, L"\"%s\" -m \"%s\" --host 127.0.0.1 --port %u -c 8192 -np 1 -ngl 99 --no-webui", server, model, g_port);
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
    char port[8];
    snprintf(port, sizeof port, "%u", g_port);
    char *args[] = { g_server, "-m", g_model, "--host", "127.0.0.1", "--port", port, "-c", "8192", "-np", "1", "-ngl", "99", "--no-webui", NULL };
    posix_spawn_file_actions_t quiet;
    posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&quiet, 2, "/dev/null", O_WRONLY, 0);
    setenv("LLAMA_API_KEY", g_key, 1);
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

// Asks the server something and gives back what stands after the headers, for the caller to free. NULL when it didn't answer with 200.
static char *request(const char *method, const char *path, const char *body, size_t body_size, size_t *size) {
    char head[512], *all = NULL;
    size_t have = 0, room = 0;
    struct sockaddr_in a = here(g_port);
    Socket s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == NO_SOCKET) return NULL;
    int on = 1, n = snprintf(head, sizeof head, "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", method, path, g_key, body_size);
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on);
    lock(&g_lock);
    g_talking = s;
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
    }
    lock(&g_lock);
    g_talking = NO_SOCKET;
    unlock(&g_lock);
    close_socket(s);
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

THREAD_FN(think) {
    (void)arg;
    bool up = begin_server();
    double from = now();
    for (bool ready = false; up && !ready && !g_quit;) {
        size_t n;
        char *answer = request("GET", "/health", "", 0, &n);
        ready = answer != NULL;
        free(answer);
        if (!ready) pause_ms(100);
        up = alive() && now() - from < START_S;
    }
    tell_plain(CTL_EV_MIND, up ? CTL_MIND_READY : CTL_MIND_MISSING);
    while (up) {
        lock(&g_lock);
        while (!g_quit && !g_body) cond_wait(&g_wake, &g_lock);
        char *body = g_body;
        size_t size = g_body_size, got = 0;
        uint32_t number = g_asked = g_number;
        g_body = NULL;
        bool quit = g_quit;
        unlock(&g_lock);
        if (quit) { free(body); break; }
        char *answer = request("POST", "/completion", body, size, &got);
        free(body);
        lock(&g_lock);
        bool wanted = number == g_number && !g_body; // nothing newer was asked, and nobody called it off
        g_asked = 0;
        bool there = wanted && answer;
        if (there) {
            free(g_thought);
            g_thought = answer;
            g_thought_size = got;
            answer = NULL;
        }
        unlock(&g_lock);
        free(answer);
        if (wanted) tell_plain(CTL_EV_MIND, there ? CTL_MIND_THOUGHT : CTL_MIND_FAILED);
        if (!alive()) { tell_plain(CTL_EV_MIND, CTL_MIND_MISSING); break; }
    }
    end_server();
    return 0;
}

void ctl_mind(const uint8_t *server, size_t server_size, const uint8_t *model, size_t model_size) {
    if (g_running || server_size >= sizeof g_server || model_size >= sizeof g_model) return;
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
    uint8_t dice[16];
    random_bytes(dice, sizeof dice);
    for (int i = 0; i < 16; i++) snprintf(g_key + i * 2, 3, "%02x", dice[i]);
    g_port = free_port();
    FILE *f = open_file(g_model), *p = open_file(g_server);
    bool there = f && p && g_port;
    if (f) fclose(f);
    if (p) fclose(p);
    g_quit = false;
    g_running = there && THREAD_START(g_thread, think);
    if (!g_running) tell_plain(CTL_EV_MIND, CTL_MIND_MISSING);
}

void ctl_think(const uint8_t *body, size_t size) {
    if (!g_running) return;
    char *copy = size ? malloc(size) : NULL;
    if (copy) memcpy(copy, body, size);
    lock(&g_lock);
    free(g_body);
    g_body = copy;
    g_body_size = size;
    g_number++;
    if (g_asked && g_talking != NO_SOCKET) shutdown(g_talking, SD_BOTH); // the server stops when nobody listens any more
    cond_signal(&g_wake);
    unlock(&g_lock);
}

uint64_t ctl_thought(uint8_t *out, size_t cap) {
    if (!g_made) return 0;
    lock(&g_lock);
    size_t n = g_thought_size;
    if (n <= cap && g_thought) memcpy(out, g_thought, n);
    unlock(&g_lock);
    return n;
}

void ctl_mind_quit(void) {
    if (!g_running) return;
    lock(&g_lock);
    g_quit = true;
    if (g_talking != NO_SOCKET) shutdown(g_talking, SD_BOTH);
    cond_signal(&g_wake);
    unlock(&g_lock);
    THREAD_JOIN(g_thread);
    g_running = false;
}
