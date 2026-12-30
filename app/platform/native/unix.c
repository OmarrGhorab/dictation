// What macOS and Linux do the same way: the wake pipe, one running copy, and downloads through curl.
#include "dict.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include "unix.h"

extern char **environ;
static int g_pipe[2] = { -1, -1 };
static int g_once = -1;
static pid_t g_fetch, g_player;

static void no_wait(int fd) {
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
}

void sys_wake(void) {
    if (g_pipe[1] >= 0) { ssize_t n = write(g_pipe[1], "", 1); (void)n; }
}

int32_t dict_wake_fd(void) { return g_pipe[0]; }

void unix_drained(void) {
    char b[64];
    while (g_pipe[0] >= 0 && read(g_pipe[0], b, sizeof b) > 0) {}
}

static void *reopen_thread(void *arg) {
    (void)arg;
    for (;;) {
        int c = accept(g_once, NULL, NULL);
        if (c < 0) { if (errno == EINTR) continue; return NULL; }
        close(c);
        dict_post(DICT_EV_OPEN, 0, 0);
    }
}

// The first copy listens on a socket in the user's own folder. A second one knocks there and leaves.
bool unix_start(void) {
    if (pipe(g_pipe) == 0) { no_wait(g_pipe[0]); no_wait(g_pipe[1]); }
    struct sockaddr_un at = { .sun_family = AF_UNIX };
    const char *dir = getenv("XDG_RUNTIME_DIR");
    if (!dir) dir = getenv("TMPDIR");
    if (!dir) return true;
    if ((size_t)snprintf(at.sun_path, sizeof at.sun_path, "%s/dictation.sock", dir) >= sizeof at.sun_path) return true;
    int knock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (knock >= 0 && connect(knock, (struct sockaddr *)&at, sizeof at) == 0) { close(knock); return false; }
    if (knock >= 0) close(knock);
    unlink(at.sun_path);
    g_once = socket(AF_UNIX, SOCK_STREAM, 0);
    if (g_once >= 0 && bind(g_once, (struct sockaddr *)&at, sizeof at) == 0 && listen(g_once, 4) == 0) {
        fcntl(g_once, F_SETFD, FD_CLOEXEC);
        pthread_t t;
        if (pthread_create(&t, NULL, reopen_thread, NULL) == 0) pthread_detach(t);
    }
    return true;
}

pid_t unix_run(char *const argv[]) {
    pid_t pid = 0;
    return posix_spawnp(&pid, argv[0], NULL, NULL, argv, environ) == 0 ? pid : 0;
}

uint32_t dict_fetch(const uint8_t *url, size_t url_len, const uint8_t *path, size_t path_len) {
    dict_fetch_stop();
    char *u = strndup((const char *)url, url_len), *p = strndup((const char *)path, path_len);
    char *argv[] = { "curl", "-fsSL", "--retry", "3", "--connect-timeout", "20", "--speed-limit", "1", "--speed-time", "40", "-C", "-", "-o", p, u, NULL };
    g_fetch = u && p ? unix_run(argv) : 0;
    free(u);
    free(p);
    return g_fetch != 0;
}

uint32_t dict_fetch_state(void) {
    int code = 0;
    if (!g_fetch) return 0;
    if (waitpid(g_fetch, &code, WNOHANG) == 0) return 1;
    g_fetch = 0;
    return WIFEXITED(code) && WEXITSTATUS(code) == 0 ? 2 : 3;
}

void dict_fetch_stop(void) {
    if (!g_fetch) return;
    kill(g_fetch, SIGTERM);
    waitpid(g_fetch, NULL, 0);
    g_fetch = 0;
}

void unix_play(char *const argv[]) {
    if (g_player) { kill(g_player, SIGTERM); waitpid(g_player, NULL, 0); g_player = 0; }
    if (argv) g_player = unix_run(argv);
}

static uint64_t give(const char *s, uint8_t *out, size_t cap) {
    size_t n = strlen(s);
    if (n <= cap) memcpy(out, s, n);
    return n;
}

#ifdef __APPLE__
#include <mach-o/dyld.h>
uint32_t dict_system(void) { return 1; }
static bool own_path(char *out, uint32_t cap) { return _NSGetExecutablePath(out, &cap) == 0; }
#else
uint32_t dict_system(void) { return 0; }
static bool own_path(char *out, uint32_t cap) {
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    if (n > 0) out[n] = 0;
    return n > 0;
}
#endif

uint64_t dict_program(uint8_t *out, size_t cap) {
    char exe[1024], real[PATH_MAX];
    if (!own_path(exe, sizeof exe) || !realpath(exe, real)) return 0;
    char *cut = strrchr(real, '/');
    if (cut) *cut = 0;
    size_t n = strlen(real);
    if (n > 6 && !strcmp(real + n - 6, "/MacOS")) snprintf(real + n - 6, 16, "/Resources"); // inside a Mac app
    return give(real, out, cap);
}

uint64_t dict_data(uint8_t *out, size_t cap) {
    char dir[1024];
    const char *home = getenv("HOME"), *data = getenv("XDG_DATA_HOME");
    if (dict_system() == 1) snprintf(dir, sizeof dir, "%s/Library/Application Support/Dictation", home ? home : "");
    else if (data && *data) snprintf(dir, sizeof dir, "%s/dictation", data);
    else snprintf(dir, sizeof dir, "%s/.local/share/dictation", home ? home : "");
    for (char *c = dir + 1; *c; c++)
        if (*c == '/') { *c = 0; mkdir(dir, 0755); *c = '/'; }
    mkdir(dir, 0755);
    return give(dir, out, cap);
}
