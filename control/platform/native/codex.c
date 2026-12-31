// Talks with OpenAI's Codex, the program on this computer that people sign in to with their ChatGPT account. "codex app-server"
// is made for that: it takes one JSON message per line and answers the same way. What the messages say is decided in
// `control/cloud`. Codex keeps the sign-in to itself. This program never sees a password or a token.
#include "control.h"
#include "threads.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
extern char **environ;
#endif

typedef struct Text { struct Text *next; size_t size; char bytes[]; } Text;
typedef struct { Text *first, *last; } Queue;
enum { PATH = 2048 };

static Lock g_lock;
static Cond g_wake;
static bool g_made, g_quit;
static uint32_t g_state;
static Queue g_out, g_in; // lines for Codex, and lines from it
static Thread g_writer;
static bool g_writes;
static char g_folder[PATH];

// Both hold the lock.
static void push(Queue *q, Text *t) {
    t->next = NULL;
    if (q->last) q->last->next = t; else q->first = t;
    q->last = t;
}

static Text *pull(Queue *q) {
    Text *t = q->first;
    if (t && !(q->first = t->next)) q->last = NULL;
    return t;
}

static void empty(Queue *q) { for (Text *t; (t = pull(q));) free(t); }

static Text *text_of(const char *bytes, size_t size) {
    Text *t = malloc(sizeof *t + size + 1);
    if (!t) return NULL;
    memcpy(t->bytes, bytes, size);
    t->bytes[size] = 0;
    t->size = size;
    return t;
}

#ifdef _WIN32
static HANDLE g_process, g_family, g_to, g_from;

static bool there(const wchar_t *path) { DWORD a = GetFileAttributesW(path); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }

// Codex in this folder. npm puts a small script there that starts the real program with Node, and the program itself further down.
static bool codex_in(const wchar_t *folder, wchar_t *out, bool *script) {
    static const wchar_t *const PLACES[] = {
        L"codex.exe",
        L"node_modules\\@openai\\codex\\node_modules\\@openai\\codex-win32-x64\\vendor\\x86_64-pc-windows-msvc\\bin\\codex.exe",
        L"node_modules\\@openai\\codex-win32-x64\\vendor\\x86_64-pc-windows-msvc\\bin\\codex.exe",
        L"codex.cmd",
    };
    size_t n = wcslen(folder);
    if (n < 3 || folder[1] != L':') return false; // only whole paths: never whatever lies in the folder this program was started from
    for (size_t i = 0; i < sizeof PLACES / sizeof *PLACES; i++) {
        if (swprintf_s(out, PATH, L"%ls%ls%ls", folder, folder[n - 1] == L'\\' ? L"" : L"\\", PLACES[i]) > 0 && there(out)) { *script = i == 3; return true; }
    }
    return false;
}

static bool find_codex(wchar_t *out, bool *script) {
    static const wchar_t *const USUAL[] = { L"%LOCALAPPDATA%\\Programs\\OpenAI\\Codex\\bin", L"%APPDATA%\\npm", L"%LOCALAPPDATA%\\Microsoft\\WinGet\\Links", L"%USERPROFILE%\\.bun\\bin", L"%LOCALAPPDATA%\\pnpm", L"%USERPROFILE%\\scoop\\shims" };
    static wchar_t all[32768], one[PATH];
    DWORD n = GetEnvironmentVariableW(L"DICTATION_CODEX", out, PATH); // for tests
    if (n && n < PATH) { *script = false; return there(out); }
    // The one that answers to "codex" in a terminal comes first.
    n = GetEnvironmentVariableW(L"PATH", all, 32768);
    if (n && n < 32768) {
        for (wchar_t *from = all; *from;) {
            wchar_t *to = wcschr(from, L';');
            size_t size = to ? (size_t)(to - from) : wcslen(from);
            if (size > 1 && from[0] == L'"' && from[size - 1] == L'"') { from++; size -= 2; }
            if (size && size < PATH) {
                wmemcpy(one, from, size);
                one[size] = 0;
                if (codex_in(one, out, script)) return true;
            }
            if (!to) break;
            from = to + 1;
        }
    }
    // Windows gives a program the PATH from when it was started, and Codex may be newer than that.
    for (size_t i = 0; i < sizeof USUAL / sizeof *USUAL; i++) if (ExpandEnvironmentStringsW(USUAL[i], one, PATH) && codex_in(one, out, script)) return true;
    return false;
}

static void end_codex(void) {
    if (g_family) CloseHandle(g_family); // ends what is in it
    if (g_process) { WaitForSingleObject(g_process, 2000); CloseHandle(g_process); }
    g_process = g_family = NULL;
}

// 0: it runs, 1: there is no Codex, 2: it doesn't start.
static int begin_codex(void) {
    static wchar_t program[PATH], line[PATH * 2], folder[PATH], shell[MAX_PATH + 16];
    bool script = false;
    if (!find_codex(program, &script)) return 1;
    UINT n = GetSystemDirectoryW(shell, MAX_PATH);
    if (script) wcscpy_s(shell + n, 16, L"\\cmd.exe");
    swprintf_s(line, PATH * 2, script ? L"\"%ls\" /d /s /c \"\"%ls\" app-server\"" : L"\"%ls\" app-server", script ? shell : program, program);
    MultiByteToWideChar(CP_UTF8, 0, g_folder, -1, folder, PATH);
    for (wchar_t *c = folder; *c; c++) if (*c == L'/') *c = L'\\';
    SECURITY_ATTRIBUTES both = { .nLength = sizeof both, .bInheritHandle = TRUE };
    HANDLE in = NULL, out = NULL, nothing = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, &both, OPEN_EXISTING, 0, NULL);
    bool ok = CreatePipe(&in, &g_to, &both, 1 << 20) && CreatePipe(&g_from, &out, &both, 1 << 16);
    if (ok) ok = SetHandleInformation(g_to, HANDLE_FLAG_INHERIT, 0) && SetHandleInformation(g_from, HANDLE_FLAG_INHERIT, 0);
    // It gets these three and nothing else that this program has open.
    SIZE_T size = 0;
    HANDLE theirs[3] = { in, out, nothing };
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    LPPROC_THREAD_ATTRIBUTE_LIST list = malloc(size);
    ok = ok && list && InitializeProcThreadAttributeList(list, 1, 0, &size);
    ok = ok && UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, theirs, sizeof theirs, NULL, NULL);
    STARTUPINFOEXW s = { .StartupInfo = { .cb = sizeof s, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = in, .hStdOutput = out, .hStdError = nothing }, .lpAttributeList = list };
    PROCESS_INFORMATION p = { 0 };
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = { .BasicLimitInformation = { .LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE } };
    g_family = CreateJobObjectW(NULL, NULL); // so that it never outlives this program
    ok = ok && g_family && SetInformationJobObject(g_family, JobObjectExtendedLimitInformation, &limit, sizeof limit);
    ok = ok && CreateProcessW(script ? shell : program, line, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, NULL, folder, &s.StartupInfo, &p);
    if (ok) {
        AssignProcessToJobObject(g_family, p.hProcess);
        ResumeThread(p.hThread);
        CloseHandle(p.hThread);
        g_process = p.hProcess;
    }
    if (list) DeleteProcThreadAttributeList(list);
    free(list);
    if (in) CloseHandle(in);
    if (out) CloseHandle(out);
    if (nothing != INVALID_HANDLE_VALUE) CloseHandle(nothing);
    if (ok) return 0;
    if (g_to) CloseHandle(g_to);
    if (g_from) CloseHandle(g_from);
    g_to = g_from = NULL;
    end_codex();
    return 2;
}

static bool write_some(const char *bytes, size_t size, size_t *did) {
    DWORD n = 0;
    bool ok = WriteFile(g_to, bytes, size > 65536 ? 65536 : (DWORD)size, &n, NULL);
    *did = n;
    return ok;
}

static bool read_some(char *bytes, size_t size, size_t *did) {
    DWORD n = 0;
    bool ok = ReadFile(g_from, bytes, (DWORD)size, &n, NULL);
    *did = n;
    return ok && n;
}

static void close_to(void) { if (g_to) CloseHandle(g_to); g_to = NULL; }
static void close_from(void) { if (g_from) CloseHandle(g_from); g_from = NULL; }
#else
static pid_t g_process;
static int g_to = -1, g_from = -1;

static bool find_codex(char *out) {
    const char *test = getenv("DICTATION_CODEX"), *path = getenv("PATH");
    if (test) return snprintf(out, PATH, "%s", test) < PATH && !access(out, X_OK);
    for (const char *from = path; from && *from;) {
        const char *to = strchr(from, ':');
        int n = to ? (int)(to - from) : (int)strlen(from);
        struct stat s;
        if (*from == '/' && snprintf(out, PATH, "%.*s/codex", n, from) < PATH && !access(out, X_OK) && !stat(out, &s) && S_ISREG(s.st_mode)) return true;
        from = to ? to + 1 : NULL;
    }
    return false;
}

static void end_codex(void) {
    if (g_process > 0 && !kill(g_process, SIGKILL)) waitpid(g_process, NULL, 0);
    g_process = 0;
}

static int begin_codex(void) {
    static char program[PATH];
    int in[2], out[2];
    if (!find_codex(program)) return 1;
    if (pipe(in)) return 2;
    if (pipe(out)) { close(in[0]); close(in[1]); return 2; }
    for (int i = 0; i < 2; i++) { fcntl(in[i], F_SETFD, FD_CLOEXEC); fcntl(out[i], F_SETFD, FD_CLOEXEC); }
    signal(SIGPIPE, SIG_IGN);
    char *args[] = { program, "app-server", NULL };
    posix_spawn_file_actions_t to;
    posix_spawn_file_actions_init(&to);
    posix_spawn_file_actions_adddup2(&to, in[0], 0);
    posix_spawn_file_actions_adddup2(&to, out[1], 1);
    posix_spawn_file_actions_addopen(&to, 2, "/dev/null", O_WRONLY, 0);
    bool ok = posix_spawn(&g_process, program, &to, NULL, args, environ) == 0;
    posix_spawn_file_actions_destroy(&to);
    close(in[0]);
    close(out[1]);
    g_to = in[1];
    g_from = out[0];
    if (ok) return 0;
    close(g_to);
    close(g_from);
    g_to = g_from = -1;
    g_process = 0;
    return 2;
}

static bool write_some(const char *bytes, size_t size, size_t *did) {
    ssize_t n = write(g_to, bytes, size);
    *did = n > 0 ? (size_t)n : 0;
    return n > 0 || errno == EINTR;
}

static bool read_some(char *bytes, size_t size, size_t *did) {
    ssize_t n;
    do n = read(g_from, bytes, size); while (n < 0 && errno == EINTR);
    *did = n > 0 ? (size_t)n : 0;
    return n > 0;
}

static void close_to(void) { if (g_to >= 0) close(g_to); g_to = -1; }
static void close_from(void) { if (g_from >= 0) close(g_from); g_from = -1; }
#endif

// Takes in lines until Codex ends.
THREAD_FN(listen_to_codex) {
    (void)arg;
    size_t have = 0, room = 1 << 16, did;
    char *all = malloc(room);
    while (all && read_some(all + have, room - have, &did)) {
        size_t from = 0;
        have += did;
        for (size_t i = have - did; i < have; i++) {
            if (all[i] != '\n') continue;
            Text *t = i > from ? text_of(all + from, i - from) : NULL;
            from = i + 1;
            if (!t) continue;
            lock(&g_lock);
            push(&g_in, t);
            unlock(&g_lock);
            ctl_wake();
        }
        memmove(all, all + from, have -= from);
        if (have == room) {
            char *more = realloc(all, room *= 2);
            if (!more) break;
            all = more;
        }
    }
    free(all);
    lock(&g_lock);
    if (g_state == CTL_CLOUD_UP) g_state = CTL_CLOUD_ENDED;
    cond_signal(&g_wake);
    unlock(&g_lock);
    return 0;
}

// Puts the last picture where CTL_PICTURE_HERE stands. NULL when there is no picture.
static Text *with_picture(Text *t) {
    static const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/", HERE[] = "\"" CTL_PICTURE_HERE "\"", HEAD[] = "\"data:image/jpeg;base64,";
    char *at = strstr(t->bytes, HERE); // with its quotation marks it can't be a part of somebody's words
    if (!at) return t;
    size_t bytes = 0, before = (size_t)(at - t->bytes), after = t->size - before - (sizeof HERE - 1);
    uint8_t *p = ctl_picture_small(&bytes);
    Text *all = p ? malloc(sizeof *all + t->size + sizeof HEAD + bytes / 3 * 4 + 8) : NULL;
    if (all) {
        memcpy(all->bytes, t->bytes, before);
        memcpy(all->bytes + before, HEAD, sizeof HEAD - 1);
        char *to = all->bytes + before + sizeof HEAD - 1;
        for (size_t i = 0; i < bytes; i += 3) {
            uint32_t three = (uint32_t)p[i] << 16 | (i + 1 < bytes ? (uint32_t)p[i + 1] << 8 : 0) | (i + 2 < bytes ? p[i + 2] : 0);
            *to++ = LETTERS[three >> 18];
            *to++ = LETTERS[three >> 12 & 63];
            *to++ = i + 1 < bytes ? LETTERS[three >> 6 & 63] : '=';
            *to++ = i + 2 < bytes ? LETTERS[three & 63] : '=';
        }
        *to++ = '"';
        memcpy(to, at + sizeof HERE - 1, after);
        all->size = (size_t)(to - all->bytes) + after;
        all->bytes[all->size] = 0;
    }
    free(p);
    free(t);
    return all;
}

// Starts Codex and gives it what there is to say, one line after another.
THREAD_FN(talk_to_codex) {
    (void)arg;
    int how = begin_codex();
    Thread reader;
    bool reads = false;
    lock(&g_lock);
    g_state = how == 0 ? CTL_CLOUD_UP : how == 1 ? CTL_CLOUD_MISSING : CTL_CLOUD_ENDED;
    unlock(&g_lock);
    if (!how) reads = THREAD_START(reader, listen_to_codex);
    for (bool up = reads; up;) {
        lock(&g_lock);
        while (!g_quit && g_state == CTL_CLOUD_UP && !g_out.first) cond_wait(&g_wake, &g_lock);
        up = !g_quit && g_state == CTL_CLOUD_UP;
        Text *t = up ? pull(&g_out) : NULL;
        unlock(&g_lock);
        if (t) t = with_picture(t);
        if (!t) continue;
        t->bytes[t->size] = '\n';
        for (size_t at = 0, did; up && at <= t->size; at += did) up = write_some(t->bytes + at, t->size + 1 - at, &did);
        free(t);
    }
    // Its input ends first, then what it runs in, and with that its output, which the other thread waits for.
    close_to();
    end_codex();
    if (reads) THREAD_JOIN(reader);
    close_from();
    lock(&g_lock);
    if (g_state == CTL_CLOUD_UP) g_state = CTL_CLOUD_ENDED;
    unlock(&g_lock);
    return 0;
}

void ctl_cloud(const uint8_t *folder, size_t size) {
    if (g_writes || size >= sizeof g_folder) return;
    if (!g_made) { locks_init(&g_lock, &g_wake); g_made = true; }
    memcpy(g_folder, folder, size);
    g_folder[size] = 0;
    empty(&g_in);
    empty(&g_out);
    g_quit = false;
    g_state = CTL_CLOUD_STARTING;
    g_writes = THREAD_START(g_writer, talk_to_codex);
    if (!g_writes) g_state = CTL_CLOUD_ENDED;
}

void ctl_cloud_quit(void) {
    if (!g_writes) return;
    lock(&g_lock);
    g_quit = true;
    cond_signal(&g_wake);
    unlock(&g_lock);
    THREAD_JOIN(g_writer);
    g_writes = false;
    g_state = CTL_CLOUD_OFF;
}

uint32_t ctl_cloud_state(void) {
    if (!g_made) return CTL_CLOUD_OFF;
    lock(&g_lock);
    uint32_t state = g_in.first ? CTL_CLOUD_SAID : g_state;
    unlock(&g_lock);
    return state;
}

void ctl_cloud_say(const uint8_t *line, size_t size) {
    if (!g_writes) return;
    Text *t = text_of((const char *)line, size);
    if (!t) return;
    lock(&g_lock);
    push(&g_out, t);
    cond_signal(&g_wake);
    unlock(&g_lock);
}

uint64_t ctl_cloud_said(uint8_t *out, size_t cap) {
    if (!g_made) return 0;
    lock(&g_lock);
    size_t n = g_in.first ? g_in.first->size : 0;
    if (n && n <= cap) {
        Text *t = pull(&g_in);
        memcpy(out, t->bytes, n);
        free(t);
    }
    unlock(&g_lock);
    return n;
}
