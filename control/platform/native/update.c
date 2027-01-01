// Keeps Codex and Claude Code on their newest version, with nothing to press. Both know how they were installed and update
// themselves with "update". Only Codex from npm is done here: on Windows npm can't replace a program that runs, and "codex update"
// would be one. Nobody ends such an update, also not when this program ends: half of one would leave them with nothing.
#include "control.h"
#include "threads.h"
#include "far.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#ifdef _WIN32
#include <shlwapi.h>
#else
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

enum { LOOK_MS = 30000, LONGEST_MS = 15 * 60 * 1000 };
typedef struct { uint32_t who; bool install, begun; _Atomic uint32_t state; Thread thread; } Job;
static Job g_jobs[2];

// Whether `b` is newer than `a`, by its three numbers. What comes after those doesn't count.
static bool newer(const char *a, const char *b) {
    unsigned x[3] = { 0 }, y[3] = { 0 };
    if (sscanf(a, "%u.%u.%u", &x[0], &x[1], &x[2]) != 3 || sscanf(b, "%u.%u.%u", &y[0], &y[1], &y[2]) != 3) return false;
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return y[i] > x[i];
    return false;
}

// The version in a package.json.
static bool version_in(FILE *f, char out[64]) {
    if (!f) return false;
    char text[8192];
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    const char *at = strstr(text, "\"version\"");
    return at && sscanf(at, "\"version\" : \"%63[0-9A-Za-z.+-]", out) == 1;
}

#ifdef _WIN32
// Runs a program without a window and waits for it. Its first words go to `out`. Gives back how it ended, or -1.
static int run(const wchar_t *program, wchar_t *line, char *out, size_t cap, DWORD longest) {
    wchar_t home[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
    SECURITY_ATTRIBUTES both = { .nLength = sizeof both, .bInheritHandle = TRUE };
    HANDLE from = NULL, to = NULL, nothing = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, &both, OPEN_EXISTING, 0, NULL);
    if (nothing == INVALID_HANDLE_VALUE) return -1;
    bool ok = !out || (CreatePipe(&from, &to, &both, 1 << 16) && SetHandleInformation(from, HANDLE_FLAG_INHERIT, 0));
    // It gets these and nothing else that this program has open.
    HANDLE theirs[2] = { nothing, to };
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    LPPROC_THREAD_ATTRIBUTE_LIST list = malloc(size);
    bool listed = list && InitializeProcThreadAttributeList(list, 1, 0, &size);
    ok = ok && listed && UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, theirs, (out ? 2 : 1) * sizeof *theirs, NULL, NULL);
    STARTUPINFOEXW s = { .StartupInfo = { .cb = sizeof s, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = nothing, .hStdOutput = out ? to : nothing, .hStdError = nothing }, .lpAttributeList = list };
    PROCESS_INFORMATION p = { 0 };
    ok = ok && CreateProcessW(program, line, NULL, NULL, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, NULL, n && n < MAX_PATH ? home : NULL, &s.StartupInfo, &p);
    if (listed) DeleteProcThreadAttributeList(list);
    free(list);
    if (to) CloseHandle(to);
    CloseHandle(nothing);
    DWORD code = (DWORD)-1;
    if (ok) {
        // What it is asked for is one short line, which fits in the pipe.
        if (WaitForSingleObject(p.hProcess, longest) != WAIT_OBJECT_0 || !GetExitCodeProcess(p.hProcess, &code)) code = (DWORD)-1;
        DWORD there = 0, got = 0;
        if (out && PeekNamedPipe(from, NULL, 0, NULL, &there, NULL) && there) ReadFile(from, out, there < cap - 1 ? there : (DWORD)cap - 1, &got, NULL);
        if (out) out[got] = 0;
        CloseHandle(p.hThread);
        CloseHandle(p.hProcess);
    }
    if (from) CloseHandle(from);
    return (int)code;
}

// Whether the program runs somewhere, also in the person's own terminal: nobody can write to it then.
static bool in_use(const wchar_t *program) {
    HANDLE f = CreateFileW(program, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return true;
    CloseHandle(f);
    return false;
}

// Where npm is: in the PATH, or where its installer puts it.
static bool find_npm(wchar_t *out) {
    static const wchar_t *const USUAL[] = { L"%ProgramFiles%\\nodejs\\npm.cmd", L"%LOCALAPPDATA%\\Programs\\nodejs\\npm.cmd" };
    wchar_t *all = malloc(32768 * sizeof *all);
    DWORD n = all ? GetEnvironmentVariableW(L"PATH", all, 32768) : 0;
    bool found = false;
    wchar_t *rest = NULL;
    if (n && n < 32768) for (wchar_t *one = wcstok_s(all, L";\"", &rest); one && !found; one = wcstok_s(NULL, L";\"", &rest)) {
        size_t size = wcslen(one);
        if (size < 3 || size > FAR_PATH - 16 || one[1] != L':') continue; // only whole paths
        swprintf_s(out, FAR_PATH, L"%ls%lsnpm.cmd", one, one[size - 1] == L'\\' ? L"" : L"\\");
        found = PathFileExistsW(out);
    }
    free(all);
    for (int i = 0; i < 2 && !found; i++) found = ExpandEnvironmentStringsW(USUAL[i], out, FAR_PATH) && PathFileExistsW(out);
    return found;
}

static int npm(const wchar_t *words, char *out, size_t cap, DWORD longest) {
    wchar_t program[FAR_PATH], shell[MAX_PATH + 16], *line = malloc(FAR_PATH * 3 * sizeof *line);
    UINT n = GetSystemDirectoryW(shell, MAX_PATH);
    int how = -1;
    if (line && n && n < MAX_PATH && find_npm(program)) {
        wcscpy_s(shell + n, 16, L"\\cmd.exe");
        swprintf_s(line, FAR_PATH * 3, L"\"%ls\" /d /s /c \"\"%ls\" %ls\"", shell, program, words);
        how = run(shell, line, out, cap, longest);
    }
    free(line);
    return how;
}

static uint32_t work_on(const Job *job) {
    wchar_t program[FAR_PATH], words[FAR_PATH * 2], file[FAR_PATH + 64];
    bool script = false;
    if (!far_find(job->who, program, &script)) return CTL_UPDATE_NO;
    wchar_t *at = job->who == CTL_CODEX ? StrStrIW(program, L"\\node_modules\\@openai\\codex") : NULL;
    if (at) {
        *at = 0; // the folder npm put it in
        if (wcspbrk(program, L"%\"")) return CTL_UPDATE_NO;
        char have[64] = "", there[64] = "", path[FAR_PATH * 3];
        swprintf_s(file, FAR_PATH + 64, L"%ls\\node_modules\\@openai\\codex\\package.json", program);
        WideCharToMultiByte(CP_UTF8, 0, file, -1, path, sizeof path, NULL, NULL);
        if (!version_in(open_file(path), have)) return CTL_UPDATE_NO;
        if (!job->install) return npm(L"view @openai/codex version", there, sizeof there, LOOK_MS) ? CTL_UPDATE_NO : newer(have, there) ? CTL_UPDATE_NEWER : CTL_UPDATE_CURRENT;
        *at = L'\\';
        // The one this program used needs a moment to end.
        for (int i = 0; in_use(program); i++) { if (i == 20) return CTL_UPDATE_IN_USE; pause_ms(500); }
        *at = 0;
        swprintf_s(words, FAR_PATH * 2, L"install -g --prefix \"%ls\" --no-fund --no-audit @openai/codex@latest", program);
        return npm(words, NULL, 0, LONGEST_MS) ? CTL_UPDATE_NO : CTL_UPDATE_CURRENT;
    }
    // A script from npm without the program in its usual place: nobody knows what runs then.
    if (script && job->who == CTL_CODEX) return CTL_UPDATE_NO;
    if (script && wcspbrk(program, L"%\"")) return CTL_UPDATE_NO;
    if (!job->install) return CTL_UPDATE_NEWER; // only it can tell
    wchar_t shell[MAX_PATH + 16];
    UINT n = GetSystemDirectoryW(shell, MAX_PATH);
    wcscpy_s(shell + n, 16, L"\\cmd.exe");
    swprintf_s(words, FAR_PATH * 2, script ? L"\"%ls\" /d /s /c \"\"%ls\" update\"" : L"\"%ls\" %.0lsupdate", script ? shell : program, program);
    return run(script ? shell : program, words, NULL, 0, LONGEST_MS) ? CTL_UPDATE_NO : CTL_UPDATE_CURRENT;
}
#else
// Runs a program and waits for it. Its first words go to `out`. Gives back how it ended, or -1.
static int run(char *const args[], char *out, size_t cap, int longest) {
    int ends[2] = { -1, -1 };
    if (out && pipe(ends)) return -1;
    for (int i = 0; i < 2 && out; i++) fcntl(ends[i], F_SETFD, FD_CLOEXEC);
    // A script of npm's looks for node in the PATH, which is short for a program that wasn't started in a terminal.
    size_t n = 0;
    while (environ[n]) n++;
    const char *old = getenv("PATH"), *slash = strrchr(args[0], '/');
    size_t size = strlen(args[0]) + (old ? strlen(old) : 0) + 16;
    char *path = malloc(size), **names = malloc((n + 2) * sizeof *names);
    pid_t process = 0;
    bool ok = path && names && slash;
    if (ok) {
        snprintf(path, size, "PATH=%.*s:%s", (int)(slash - args[0]), args[0], old ? old : "/usr/bin:/bin");
        size_t to = 0;
        for (size_t i = 0; i < n; i++) if (strncmp(environ[i], "PATH=", 5)) names[to++] = environ[i];
        names[to++] = path;
        names[to] = NULL;
        posix_spawn_file_actions_t files;
        posix_spawn_file_actions_init(&files);
        posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
        if (out) posix_spawn_file_actions_adddup2(&files, ends[1], 1); else posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
        ok = !posix_spawn(&process, args[0], &files, NULL, args, names);
        posix_spawn_file_actions_destroy(&files);
    }
    free(path);
    free(names);
    if (ends[1] >= 0) close(ends[1]);
    int how = -1, state = 0;
    for (int waited = 0; ok; waited += 100) {
        pid_t did = waitpid(process, &state, WNOHANG);
        if (did == process) { how = WIFEXITED(state) ? WEXITSTATUS(state) : -1; break; }
        if (did < 0 || waited > longest) break;
        pause_ms(100);
    }
    if (out) {
        struct pollfd there = { .fd = ends[0], .events = POLLIN };
        ssize_t got = ok && poll(&there, 1, 0) > 0 ? read(ends[0], out, cap - 1) : 0;
        out[got > 0 ? got : 0] = 0;
        close(ends[0]);
    }
    return how;
}

static bool find_npm(const char *prefix, char *out) {
    const char *path = getenv("PATH");
    if (snprintf(out, FAR_PATH, "%s/bin/npm", prefix) < FAR_PATH && !access(out, X_OK)) return true;
    for (const char *from = path; from && *from;) {
        const char *to = strchr(from, ':');
        int n = to ? (int)(to - from) : (int)strlen(from);
        if (*from == '/' && snprintf(out, FAR_PATH, "%.*s/npm", n, from) < FAR_PATH && !access(out, X_OK)) return true;
        from = to ? to + 1 : NULL;
    }
    return false;
}

static uint32_t work_on(const Job *job) {
    char program[FAR_PATH], real[PATH_MAX], tool[FAR_PATH], file[PATH_MAX + 64], have[64] = "", there[64] = "";
    if (!far_find(job->who, program)) return CTL_UPDATE_NO;
    char *at = job->who == CTL_CODEX && realpath(program, real) ? strstr(real, "/lib/node_modules/@openai/codex/") : NULL;
    if (at) {
        *at = 0; // the folder npm put it in
        snprintf(file, sizeof file, "%s/lib/node_modules/@openai/codex/package.json", real);
        if (!version_in(open_file(file), have) || !find_npm(real, tool)) return CTL_UPDATE_NO;
        if (!job->install) return run((char *[]){ tool, "view", "@openai/codex", "version", NULL }, there, sizeof there, LOOK_MS) ? CTL_UPDATE_NO : newer(have, there) ? CTL_UPDATE_NEWER : CTL_UPDATE_CURRENT;
        // What an administrator installed is theirs to update.
        snprintf(file, sizeof file, "%s/lib/node_modules/@openai", real);
        if (access(file, W_OK)) return CTL_UPDATE_NO;
        return run((char *[]){ tool, "install", "-g", "--prefix", real, "--no-fund", "--no-audit", "@openai/codex@latest", NULL }, NULL, 0, LONGEST_MS) ? CTL_UPDATE_NO : CTL_UPDATE_CURRENT;
    }
    if (!job->install) return CTL_UPDATE_NEWER; // only it can tell
    return run((char *[]){ program, "update", NULL }, NULL, 0, LONGEST_MS) ? CTL_UPDATE_NO : CTL_UPDATE_CURRENT;
}
#endif

// Who told Claude Code not to update itself doesn't want it from here either.
static bool may(uint32_t who) { return who == CTL_CODEX || (!getenv("DISABLE_AUTOUPDATER") && !getenv("DISABLE_UPDATES")); }

THREAD_FN(update) {
    Job *job = arg;
    job->state = may(job->who) ? work_on(job) : CTL_UPDATE_NO;
    return 0;
}

void ctl_update(uint32_t who, uint32_t install) {
    if (who > CTL_CLAUDE || g_jobs[who].state == CTL_UPDATE_WORKS) return;
    Job *job = &g_jobs[who];
    if (job->begun) THREAD_JOIN(job->thread);
    job->who = who;
    job->install = install != 0;
    far_ready();
    job->state = CTL_UPDATE_WORKS;
    job->begun = THREAD_START_WITH(job->thread, update, job);
    if (!job->begun) job->state = CTL_UPDATE_NO;
}

uint32_t ctl_update_state(uint32_t who) { return who > CTL_CLAUDE ? CTL_UPDATE_NO : g_jobs[who].state; }
