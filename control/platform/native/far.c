// Talks with the makers' own programs on this computer: OpenAI's Codex, which people sign in to with their ChatGPT account, and
// Anthropic's Claude Code, which gets their API key (`key.c`) or, when they chose that, uses the Claude plan they signed
// in to. "codex app-server" and "claude -p" are made for that: they take one JSON message per line and answer the same way. What the
// messages say is decided in `control/cloud`. Both keep their sign-in to themselves, and nothing here reads it. "--bare" makes Claude
// Code take the key and leave its sign-in alone.
#include "control.h"
#include "threads.h"
#include "far.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#ifdef _WIN32
#include <malloc.h>
#include <shlwapi.h>
#else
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
enum { PATH = FAR_PATH };

#ifdef _WIN32
typedef HANDLE Pipe;
#define NO_PIPE NULL
#else
typedef int Pipe;
#define NO_PIPE (-1)
#endif

// A program that runs. Codex has the first place, and every talk with Claude has one of its own.
typedef struct {
    uint32_t who, state;
    bool quit, writes, over; // `over`: its threads are done
    bool app;                // Codex as the ChatGPT app has it
    bool plan, spoke;        // Claude Code uses its own sign-in, and it has said something
    Queue out, in;           // lines for it, and lines from it
    Thread writer;
    Pipe to, from;
#ifdef _WIN32
    HANDLE process, family;
#else
    pid_t process;
#endif
    char folder[PATH], model[64];
} Way;

static Way g_ways[CTL_WAYS];
static Lock g_lock;
static Cond g_wake;
static bool g_made;
static Lock g_starts; // one is started at a time
static Cond g_unused;

// Claude Code answers and does nothing else: no tools, none of the person's settings, commands or hooks, and no record.
#define CLAUDE_ARGS "-p --input-format stream-json --output-format stream-json --verbose --include-partial-messages --tools \"\" --no-session-persistence --strict-mcp-config --disable-slash-commands --setting-sources \"\" --effort low --model"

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
static bool there(const wchar_t *path) { DWORD a = GetFileAttributesW(path); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }

// What a program is called and where it lies. npm puts a small script in its folder that starts the real program, and the program
// itself further down.
typedef struct { const wchar_t *test, *places[4], *script, *usual[7]; } Program;
static const Program PROGRAMS[] = {
    [CTL_CODEX] = {
        L"DICTATION_CODEX",
        { L"codex.exe", L"node_modules\\@openai\\codex\\node_modules\\@openai\\codex-win32-x64\\vendor\\x86_64-pc-windows-msvc\\bin\\codex.exe",
          L"node_modules\\@openai\\codex-win32-x64\\vendor\\x86_64-pc-windows-msvc\\bin\\codex.exe" },
        L"codex.cmd",
        { L"%LOCALAPPDATA%\\Programs\\OpenAI\\Codex\\bin", L"%APPDATA%\\npm", L"%LOCALAPPDATA%\\Microsoft\\WinGet\\Links", L"%USERPROFILE%\\.bun\\bin", L"%LOCALAPPDATA%\\pnpm", L"%USERPROFILE%\\scoop\\shims" },
    },
    [CTL_CLAUDE] = {
        L"DICTATION_CLAUDE",
        { L"claude.exe", L"node_modules\\@anthropic-ai\\claude-code\\bin\\claude.exe",
          L"node_modules\\@anthropic-ai\\claude-code\\node_modules\\@anthropic-ai\\claude-code-win32-x64\\claude.exe" },
        L"claude.cmd",
        { L"%USERPROFILE%\\.local\\bin", L"%APPDATA%\\npm", L"%LOCALAPPDATA%\\Microsoft\\WinGet\\Links", L"%USERPROFILE%\\.bun\\bin", L"%LOCALAPPDATA%\\pnpm", L"%USERPROFILE%\\scoop\\shims" },
    },
};

static bool in_folder(const Program *p, const wchar_t *folder, wchar_t *out, bool *script) {
    size_t n = wcslen(folder);
    if (n < 3 || folder[1] != L':') return false; // only whole paths: never whatever lies in the folder this program was started from
    // The Claude app has a claude.exe too, which opens a window.
    if (p == &PROGRAMS[CTL_CLAUDE] && (StrStrIW(folder, L"\\WindowsApps") || StrStrIW(folder, L"\\AnthropicClaude"))) return false;
    const wchar_t *between = folder[n - 1] == L'\\' ? L"" : L"\\";
    *script = false;
    for (int i = 0; i < 4 && p->places[i]; i++) if (swprintf_s(out, PATH, L"%ls%ls%ls", folder, between, p->places[i]) > 0 && there(out)) return true;
    *script = true;
    return swprintf_s(out, PATH, L"%ls%ls%ls", folder, between, p->script) > 0 && there(out);
}

static bool find(uint32_t who, wchar_t *out, bool *script) {
    const Program *p = &PROGRAMS[who];
    static wchar_t all[32768], one[PATH]; // under g_starts
    DWORD n = GetEnvironmentVariableW(p->test, out, PATH); // for tests
    if (n && n < PATH) { *script = false; return there(out); }
    // The one that answers to its name in a terminal comes first.
    n = GetEnvironmentVariableW(L"PATH", all, 32768);
    if (n && n < 32768) {
        for (wchar_t *from = all; *from;) {
            wchar_t *to = wcschr(from, L';');
            size_t size = to ? (size_t)(to - from) : wcslen(from);
            wchar_t *next = to ? to + 1 : from + size;
            if (size > 1 && from[0] == L'"' && from[size - 1] == L'"') { from++; size -= 2; }
            if (size && size < PATH) {
                wmemcpy(one, from, size);
                one[size] = 0;
                if (in_folder(p, one, out, script)) return true;
            }
            from = next;
        }
    }
    // Windows gives a program the PATH from when it was started, and what is looked for may be newer than that.
    for (int i = 0; i < 7 && p->usual[i]; i++) if (ExpandEnvironmentStringsW(p->usual[i], one, PATH) && in_folder(p, one, out, script)) return true;
    return false;
}

// The Codex that OpenAI's ChatGPT app brings along. It is newer than the one in the PATH for whoever never updates that. Nobody may
// look through the folder of such apps, but Windows says where one of them lies. Not every compiler's headers know these two.
static bool find_in_app(wchar_t *out) {
    typedef LONG(WINAPI *Packages)(const wchar_t *, UINT32 *, wchar_t **, UINT32 *, wchar_t *);
    typedef LONG(WINAPI *Folder)(const wchar_t *, UINT32 *, wchar_t *);
    if (GetEnvironmentVariableW(L"DICTATION_CODEX", out, PATH)) return false; // a test has its own
    HMODULE system = GetModuleHandleW(L"kernel32.dll");
    Packages packages = system ? (Packages)(void *)GetProcAddress(system, "GetPackagesByPackageFamily") : NULL;
    Folder folder = system ? (Folder)(void *)GetProcAddress(system, "GetPackagePathByFullName") : NULL;
    static wchar_t names[2048], path[PATH]; // under g_starts
    wchar_t *all[8];
    UINT32 count = 8, size = 2048;
    if (!packages || !folder || packages(L"OpenAI.Codex_2p2nqsd0c76g0", &count, all, &size, names)) return false;
    for (UINT32 i = 0; i < count; i++) {
        UINT32 length = PATH;
        if (!folder(all[i], &length, path) && swprintf_s(out, PATH, L"%ls\\app\\resources\\codex.exe", path) > 0 && there(out)) return true;
    }
    return false;
}

// What this program was started with, but with this key and nothing that would come before it. For a plan there is no key, also none
// that was set outside: that would be billed instead. To be freed.
static wchar_t *with_key(const char *key, bool plan) {
    static const wchar_t *const DROPPED[] = { L"ANTHROPIC_API_KEY=", L"ANTHROPIC_AUTH_TOKEN=", L"CLAUDE_CODE_OAUTH_TOKEN=" };
    wchar_t *old = GetEnvironmentStringsW(), *end = old;
    if (!old) return NULL;
    while (*end) end += wcslen(end) + 1;
    wchar_t *all = malloc(((size_t)(end - old) + CTL_KEY + 32) * sizeof *all), *to = all;
    for (const wchar_t *one = old; all && *one; one += wcslen(one) + 1) {
        bool keep = true;
        for (int i = 0; i < (plan ? 2 : 3); i++) if (!_wcsnicmp(one, DROPPED[i], wcslen(DROPPED[i]))) keep = false;
        if (keep) { wcscpy(to, one); to += wcslen(one) + 1; }
    }
    FreeEnvironmentStringsW(old);
    if (all && *key) to += swprintf(to, CTL_KEY + 24, L"ANTHROPIC_API_KEY=%hs", key) + 1;
    if (all) { to[0] = 0; to[1] = 0; }
    return all;
}

static void end_process(Way *w) {
    if (w->family) CloseHandle(w->family); // ends what is in it
    if (w->process) { WaitForSingleObject(w->process, 2000); CloseHandle(w->process); }
    w->process = w->family = NULL;
}

// 0: it runs, 1: it isn't here, 2: it doesn't start.
static int begin_process(Way *w, const char *key) {
    static wchar_t program[PATH], line[PATH * 2], folder[PATH], shell[MAX_PATH + 16], args[512]; // under g_starts
    bool script = false;
    if (w->app ? !find_in_app(program) : !find(w->who, program, &script)) return 1;
    if (w->who == CTL_CODEX) wcscpy_s(args, 512, L"app-server"); else swprintf_s(args, 512, L"%hs%hs %hs", w->plan ? "" : "--bare ", CLAUDE_ARGS, w->model);
    UINT n = GetSystemDirectoryW(shell, MAX_PATH);
    if (script) wcscpy_s(shell + n, 16, L"\\cmd.exe");
    swprintf_s(line, PATH * 2, script ? L"\"%ls\" /d /s /c \"\"%ls\" %ls\"" : L"\"%ls\" %.0ls%ls", script ? shell : program, program, args);
    MultiByteToWideChar(CP_UTF8, 0, w->folder, -1, folder, PATH);
    for (wchar_t *c = folder; *c; c++) if (*c == L'/') *c = L'\\';
    SECURITY_ATTRIBUTES both = { .nLength = sizeof both, .bInheritHandle = TRUE };
    HANDLE in = NULL, out = NULL, nothing = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, &both, OPEN_EXISTING, 0, NULL);
    bool ok = CreatePipe(&in, &w->to, &both, 1 << 20) && CreatePipe(&w->from, &out, &both, 1 << 16);
    if (ok) ok = SetHandleInformation(w->to, HANDLE_FLAG_INHERIT, 0) && SetHandleInformation(w->from, HANDLE_FLAG_INHERIT, 0);
    // It gets these three and nothing else that this program has open.
    SIZE_T size = 0;
    HANDLE theirs[3] = { in, out, nothing };
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    LPPROC_THREAD_ATTRIBUTE_LIST list = malloc(size);
    ok = ok && list && InitializeProcThreadAttributeList(list, 1, 0, &size);
    ok = ok && UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, theirs, sizeof theirs, NULL, NULL);
    STARTUPINFOEXW s = { .StartupInfo = { .cb = sizeof s, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = in, .hStdOutput = out, .hStdError = nothing }, .lpAttributeList = list };
    PROCESS_INFORMATION p = { 0 };
    wchar_t *names = w->who == CTL_CLAUDE ? with_key(key, w->plan) : NULL; // Codex gets what this program has
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = { .BasicLimitInformation = { .LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE } };
    w->family = CreateJobObjectW(NULL, NULL); // so that it never outlives this program
    ok = ok && w->family && SetInformationJobObject(w->family, JobObjectExtendedLimitInformation, &limit, sizeof limit);
    if (w->who == CTL_CLAUDE) ok = ok && names;
    ok = ok && CreateProcessW(script ? shell : program, line, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, names, folder, &s.StartupInfo, &p);
    if (ok) {
        AssignProcessToJobObject(w->family, p.hProcess);
        ResumeThread(p.hThread);
        CloseHandle(p.hThread);
        w->process = p.hProcess;
    }
    if (names) { SecureZeroMemory(names, _msize(names)); free(names); }
    if (list) DeleteProcThreadAttributeList(list);
    free(list);
    if (in) CloseHandle(in);
    if (out) CloseHandle(out);
    if (nothing != INVALID_HANDLE_VALUE) CloseHandle(nothing);
    if (ok) return 0;
    if (w->to) CloseHandle(w->to);
    if (w->from) CloseHandle(w->from);
    w->to = w->from = NULL;
    end_process(w);
    return 2;
}

static bool write_some(Way *w, const char *bytes, size_t size, size_t *did) {
    DWORD n = 0;
    bool ok = WriteFile(w->to, bytes, size > 65536 ? 65536 : (DWORD)size, &n, NULL);
    *did = n;
    return ok;
}

static bool read_some(Way *w, char *bytes, size_t size, size_t *did) {
    DWORD n = 0;
    bool ok = ReadFile(w->from, bytes, (DWORD)size, &n, NULL);
    *did = n;
    return ok && n;
}

static void close_to(Way *w) { if (w->to) CloseHandle(w->to); w->to = NULL; }
static void close_from(Way *w) { if (w->from) CloseHandle(w->from); w->from = NULL; }
#else
static bool find(uint32_t who, char *out) {
    const char *name = who == CTL_CODEX ? "codex" : "claude", *test = getenv(who == CTL_CODEX ? "DICTATION_CODEX" : "DICTATION_CLAUDE"), *path = getenv("PATH"), *home = getenv("HOME");
    struct stat s;
    if (test) return snprintf(out, PATH, "%s", test) < PATH && !access(out, X_OK);
    for (const char *from = path; from && *from;) {
        const char *to = strchr(from, ':');
        int n = to ? (int)(to - from) : (int)strlen(from);
        if (*from == '/' && snprintf(out, PATH, "%.*s/%s", n, from, name) < PATH && !access(out, X_OK) && !stat(out, &s) && S_ISREG(s.st_mode)) return true;
        from = to ? to + 1 : NULL;
    }
    // A program that wasn't started in a terminal often doesn't have these in its PATH.
    static const char *const USUAL[] = { "/.local/bin", "/opt/homebrew/bin", "/usr/local/bin" };
    for (int i = 0; home && i < 3; i++) if (snprintf(out, PATH, "%s%s/%s", i ? "" : home, USUAL[i], name) < PATH && !access(out, X_OK) && !stat(out, &s) && S_ISREG(s.st_mode)) return true;
    return false;
}

// The Codex that OpenAI's app for the Mac brings along. It is newer than the one in the PATH for whoever never updates that. There is
// no such app for Linux, where nothing is found.
static bool find_in_app(char *out) {
    static const char *const APPS[] = { "/Applications/ChatGPT.app", "/Applications/Codex.app" };
    if (getenv("DICTATION_CODEX")) return false; // a test has its own
    for (int i = 0; i < 2; i++) if (snprintf(out, PATH, "%s/Contents/Resources/codex", APPS[i]) < PATH && !access(out, X_OK)) return true;
    return false;
}

// What this program was started with, but with this key and nothing that would come before it. For a plan there is no key, also none
// that was set outside: that would be billed instead. To be freed.
static char **with_key(char *key, bool plan) {
    static const char *const DROPPED[] = { "ANTHROPIC_API_KEY=", "ANTHROPIC_AUTH_TOKEN=", "CLAUDE_CODE_OAUTH_TOKEN=" };
    size_t n = 0, to = 0;
    while (environ[n]) n++;
    char **all = malloc((n + 2) * sizeof *all);
    for (size_t i = 0; all && i < n; i++) {
        bool keep = true;
        for (int k = 0; k < (plan ? 2 : 3); k++) if (!strncmp(environ[i], DROPPED[k], strlen(DROPPED[k]))) keep = false;
        if (keep) all[to++] = environ[i];
    }
    if (all && *key) all[to++] = key;
    if (all) all[to] = NULL;
    return all;
}

static void end_process(Way *w) {
    if (w->process > 0 && !kill(w->process, SIGKILL)) waitpid(w->process, NULL, 0);
    w->process = 0;
}

static int begin_process(Way *w, const char *key) {
    static char program[PATH];
    int in[2], out[2];
    if (w->app ? !find_in_app(program) : !find(w->who, program)) return 1;
    if (pipe(in)) return 2;
    if (pipe(out)) { close(in[0]); close(in[1]); return 2; }
    for (int i = 0; i < 2; i++) { fcntl(in[i], F_SETFD, FD_CLOEXEC); fcntl(out[i], F_SETFD, FD_CLOEXEC); }
    signal(SIGPIPE, SIG_IGN);
    char words[512], named[CTL_KEY + 24], *args[32] = { program }, *rest = NULL;
    if (w->who == CTL_CODEX) strcpy(words, "app-server"); else snprintf(words, sizeof words, "%s" CLAUDE_ARGS " %s", w->plan ? "" : "--bare ", w->model);
    int n = 1;
    for (char *one = strtok_r(words, " ", &rest); one && n < 31; one = strtok_r(NULL, " ", &rest)) args[n++] = strcmp(one, "\"\"") ? one : "";
    snprintf(named, sizeof named, *key ? "ANTHROPIC_API_KEY=%s" : "%s", key);
    char **names = w->who == CTL_CLAUDE ? with_key(named, w->plan) : environ;
    posix_spawn_file_actions_t to;
    posix_spawn_file_actions_init(&to);
    posix_spawn_file_actions_adddup2(&to, in[0], 0);
    posix_spawn_file_actions_adddup2(&to, out[1], 1);
    posix_spawn_file_actions_addopen(&to, 2, "/dev/null", O_WRONLY, 0);
    // It has to look for what is there by itself: this program's folder isn't its business.
    posix_spawn_file_actions_addchdir_np(&to, w->folder);
    bool ok = names && posix_spawn(&w->process, program, &to, NULL, args, names) == 0;
    posix_spawn_file_actions_destroy(&to);
    if (names != environ) free(names);
    memset(named, 0, sizeof named);
    close(in[0]);
    close(out[1]);
    w->to = in[1];
    w->from = out[0];
    if (ok) return 0;
    close(w->to);
    close(w->from);
    w->to = w->from = -1;
    w->process = 0;
    return 2;
}

static bool write_some(Way *w, const char *bytes, size_t size, size_t *did) {
    ssize_t n = write(w->to, bytes, size);
    *did = n > 0 ? (size_t)n : 0;
    return n > 0 || errno == EINTR;
}

static bool read_some(Way *w, char *bytes, size_t size, size_t *did) {
    ssize_t n;
    do n = read(w->from, bytes, size); while (n < 0 && errno == EINTR);
    *did = n > 0 ? (size_t)n : 0;
    return n > 0;
}

static void close_to(Way *w) { if (w->to >= 0) close(w->to); w->to = -1; }
static void close_from(Way *w) { if (w->from >= 0) close(w->from); w->from = -1; }
#endif

// Takes in lines until the program ends.
THREAD_FN(listen_to_it) {
    Way *w = arg;
    size_t have = 0, room = 1 << 16, did;
    char *all = malloc(room);
    while (all && read_some(w, all + have, room - have, &did)) {
        size_t from = 0;
        have += did;
        for (size_t i = have - did; i < have; i++) {
            if (all[i] != '\n') continue;
            Text *t = i > from ? text_of(all + from, i - from) : NULL;
            from = i + 1;
            if (!t) continue;
            lock(&g_lock);
            push(&w->in, t);
            w->spoke = true;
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
    if (w->state == CTL_CLOUD_UP) w->state = CTL_CLOUD_ENDED;
    cond_signal(&g_wake);
    unlock(&g_lock);
    return 0;
}

// Puts the last picture where CTL_PICTURE_HERE stands. NULL when there is no picture.
static Text *with_picture(Text *t, uint32_t who) {
    static const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/", HERE[] = "\"" CTL_PICTURE_HERE "\"", LINK[] = "\"data:image/jpeg;base64,";
    const char *head = who == CTL_CODEX ? LINK : "\""; // Claude wants the picture alone
    char *at = strstr(t->bytes, HERE); // with its quotation marks it can't be a part of somebody's words
    if (!at) return t;
    size_t bytes = 0, before = (size_t)(at - t->bytes), after = t->size - before - (sizeof HERE - 1);
    uint8_t *p = ctl_picture_small(&bytes);
    Text *all = p ? malloc(sizeof *all + t->size + sizeof LINK + bytes / 3 * 4 + 8) : NULL;
    if (all) {
        memcpy(all->bytes, t->bytes, before);
        memcpy(all->bytes + before, head, strlen(head));
        char *to = all->bytes + before + strlen(head);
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

// Starts the program and gives it what there is to say, one line after another.
THREAD_FN(talk_to_it) {
    Way *w = arg;
    char key[CTL_KEY] = "";
    if (w->who == CTL_CLAUDE && !w->plan) ctl_key(key);
    lock(&g_starts);
    int how = begin_process(w, key);
    unlock(&g_starts);
    memset(key, 0, sizeof key);
    Thread reader;
    bool reads = false;
    lock(&g_lock);
    w->state = how == 0 ? CTL_CLOUD_UP : how == 1 ? CTL_CLOUD_MISSING : CTL_CLOUD_ENDED;
    unlock(&g_lock);
    if (!how) reads = THREAD_START_WITH(reader, listen_to_it, w);
    for (bool up = reads; up;) {
        lock(&g_lock);
        while (!w->quit && w->state == CTL_CLOUD_UP && !w->out.first) cond_wait(&g_wake, &g_lock);
        up = !w->quit && w->state == CTL_CLOUD_UP;
        Text *t = up ? pull(&w->out) : NULL;
        unlock(&g_lock);
        if (t) t = with_picture(t, w->who);
        if (!t) continue;
        t->bytes[t->size] = '\n';
        for (size_t at = 0, did; up && at <= t->size; at += did) up = write_some(w, t->bytes + at, t->size + 1 - at, &did);
        free(t);
    }
    // Its input ends first, then what it runs in, and with that its output, which the other thread waits for.
    close_to(w);
    // Claude Code renews its sign-in before it says anything. Ended in the middle of that, it could lose it, and the person would have
    // to sign in again.
    for (double until = now() + 2.5; reads && w->plan && now() < until; pause_ms(10)) {
        lock(&g_lock);
        bool done = w->spoke || w->state != CTL_CLOUD_UP;
        unlock(&g_lock);
        if (done) break;
    }
    end_process(w);
    if (reads) THREAD_JOIN(reader);
    close_from(w);
    lock(&g_lock);
    if (w->state == CTL_CLOUD_UP) w->state = CTL_CLOUD_ENDED;
    w->over = true;
    unlock(&g_lock);
    return 0;
}

void far_ready(void) {
    if (!g_made) { locks_init(&g_lock, &g_wake); locks_init(&g_starts, &g_unused); g_made = true; }
}

#ifdef _WIN32
bool far_find(uint32_t who, wchar_t out[FAR_PATH], bool *script) {
    if (GetEnvironmentVariableW(PROGRAMS[who].test, out, PATH)) return false;
    lock(&g_starts);
    bool found = find(who, out, script);
#else
bool far_find(uint32_t who, char out[FAR_PATH]) {
    if (getenv(who == CTL_CODEX ? "DICTATION_CODEX" : "DICTATION_CLAUDE")) return false;
    lock(&g_starts);
    bool found = find(who, out);
#endif
    unlock(&g_starts);
    return found;
}

// Asks the program to end. Its threads see to that, and nobody waits for them here.
void ctl_cloud_quit(uint32_t way) {
    if (way >= CTL_WAYS || !g_ways[way].writes) return;
    lock(&g_lock);
    g_ways[way].quit = true;
    empty(&g_ways[way].in);
    cond_signal(&g_wake);
    unlock(&g_lock);
}

void ctl_cloud(uint32_t way, uint32_t who, const uint8_t *folder, size_t size, const uint8_t *model, size_t model_size) {
    if (way >= CTL_WAYS || who > CTL_CODEX_APP || size >= PATH || model_size >= sizeof g_ways->model) return;
    // The model's name stands in a command line, where nothing but a name may come from outside.
    for (size_t i = 0; i < model_size; i++) if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._[]", model[i]) || !model[i] || (!i && model[i] == '-')) return;
    far_ready();
    Way *w = &g_ways[way];
    if (w->writes) { ctl_cloud_quit(way); THREAD_JOIN(w->writer); w->writes = false; }
    empty(&w->in);
    empty(&w->out);
    memcpy(w->folder, folder, size);
    w->folder[size] = 0;
    memcpy(w->model, model, model_size);
    w->model[model_size] = 0;
    w->who = who == CTL_CLAUDE_PLAN ? CTL_CLAUDE : who == CTL_CODEX_APP ? CTL_CODEX : who;
    w->app = who == CTL_CODEX_APP;
    w->plan = who == CTL_CLAUDE_PLAN;
    w->to = w->from = NO_PIPE;
    w->quit = w->over = w->spoke = false;
    w->state = CTL_CLOUD_STARTING;
    w->writes = THREAD_START_WITH(w->writer, talk_to_it, w);
    if (!w->writes) w->state = CTL_CLOUD_ENDED;
}

uint32_t ctl_cloud_state(uint32_t way) {
    if (!g_made || way >= CTL_WAYS) return CTL_CLOUD_OFF;
    Way *w = &g_ways[way];
    lock(&g_lock);
    uint32_t state = w->quit ? CTL_CLOUD_OFF : w->in.first ? CTL_CLOUD_SAID : w->state;
    unlock(&g_lock);
    return state;
}

void ctl_cloud_say(uint32_t way, const uint8_t *line, size_t size) {
    if (way >= CTL_WAYS || !g_ways[way].writes) return;
    Text *t = text_of((const char *)line, size);
    if (!t) return;
    lock(&g_lock);
    push(&g_ways[way].out, t);
    cond_signal(&g_wake);
    unlock(&g_lock);
}

uint64_t ctl_cloud_said(uint32_t way, uint8_t *out, size_t cap) {
    if (!g_made || way >= CTL_WAYS) return 0;
    Way *w = &g_ways[way];
    lock(&g_lock);
    size_t n = w->in.first ? w->in.first->size : 0;
    if (n && n <= cap) {
        Text *t = pull(&w->in);
        memcpy(out, t->bytes, n);
        free(t);
    }
    unlock(&g_lock);
    return n;
}

// Ends all of them and waits for that, so that none outlives this program.
void ctl_cloud_over(void) {
    for (uint32_t i = 0; i < CTL_WAYS; i++) ctl_cloud_quit(i);
    for (uint32_t i = 0; i < CTL_WAYS; i++) if (g_ways[i].writes) { THREAD_JOIN(g_ways[i].writer); g_ways[i].writes = false; }
}
