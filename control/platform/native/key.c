// The person's Claude API key. It goes from the clipboard to Windows' own store for passwords, and from there only to Claude Code.
#include "control.h"
#include "threads.h"
#include <stdlib.h>
#include <string.h>

// Whether this is a key for the API. One that belongs to the sign-in of a Claude plan isn't: other programs aren't allowed to use that.
static uint32_t judge(const char *key) {
    size_t n = strlen(key);
    if (!strncmp(key, "sk-ant-oat", 10) || !strncmp(key, "sk-ant-ort", 10)) return CTL_KEY_OF_A_PLAN;
    if (n < 24 || n >= CTL_KEY || strncmp(key, "sk-ant-api", 10)) return CTL_KEY_NOT_ONE;
    for (size_t i = 0; i < n; i++) if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_", key[i])) return CTL_KEY_NOT_ONE;
    return CTL_KEY_TAKEN;
}

#ifdef _WIN32
#include <wincred.h>
#define NAME L"Dictation: Claude API key"

static void set_outside(char out[CTL_KEY]) {
    wchar_t w[CTL_KEY] = L"";
    DWORD size = sizeof w;
    // A program has the variables from when it was started. What was set since then is in the registry.
    if (RegGetValueW(HKEY_CURRENT_USER, L"Environment", L"ANTHROPIC_API_KEY", RRF_RT_REG_SZ, NULL, w, &size) != ERROR_SUCCESS) {
        DWORD n = GetEnvironmentVariableW(L"ANTHROPIC_API_KEY", w, CTL_KEY);
        if (!n || n >= CTL_KEY) return;
    }
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, CTL_KEY, NULL, NULL)) out[0] = 0;
    SecureZeroMemory(w, sizeof w);
}

static bool kept(char out[CTL_KEY]) {
    CREDENTIALW *c = NULL;
    if (!CredReadW(NAME, CRED_TYPE_GENERIC, 0, &c)) return false;
    bool ok = c->CredentialBlobSize && c->CredentialBlobSize < CTL_KEY;
    if (ok) { memcpy(out, c->CredentialBlob, c->CredentialBlobSize); out[c->CredentialBlobSize] = 0; }
    if (c->CredentialBlob) SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
    CredFree(c);
    return ok;
}

uint32_t ctl_key_take(void) {
    char key[CTL_KEY] = "";
    // Another program may have the clipboard open for a moment.
    bool open = false;
    for (int i = 0; i < 10 && !(open = OpenClipboard(NULL)); i++) Sleep(5);
    if (!open) return CTL_KEY_NOT_ONE;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *w = h ? GlobalLock(h) : NULL;
    if (w) {
        size_t from = 0, n;
        while (w[from] == L' ' || w[from] == L'\t' || w[from] == L'\r' || w[from] == L'\n') from++;
        n = wcsnlen(w + from, CTL_KEY);
        while (n && (w[from + n - 1] == L' ' || w[from + n - 1] == L'\t' || w[from + n - 1] == L'\r' || w[from + n - 1] == L'\n')) n--;
        if (n && n < CTL_KEY) { int size = WideCharToMultiByte(CP_UTF8, 0, w + from, (int)n, key, CTL_KEY - 1, NULL, NULL); key[size > 0 ? size : 0] = 0; }
        GlobalUnlock(h);
    }
    CloseClipboard();
    uint32_t how = judge(key);
    if (how == CTL_KEY_TAKEN) {
        CREDENTIALW c = { .Type = CRED_TYPE_GENERIC, .TargetName = (wchar_t *)NAME, .UserName = (wchar_t *)L"Claude", .CredentialBlobSize = (DWORD)strlen(key), .CredentialBlob = (BYTE *)key, .Persist = CRED_PERSIST_LOCAL_MACHINE };
        if (!CredWriteW(&c, 0)) how = CTL_KEY_NOT_KEPT;
    }
    SecureZeroMemory(key, sizeof key);
    return how;
}

void ctl_key_forget(void) { CredDeleteW(NAME, CRED_TYPE_GENERIC, 0); }
#else
// Voice control works no other system yet, so there is no place for a key here. One that was set outside counts.
static void set_outside(char out[CTL_KEY]) {
    const char *key = getenv("ANTHROPIC_API_KEY");
    if (key && strlen(key) < CTL_KEY) strcpy(out, key);
}
static bool kept(char out[CTL_KEY]) { (void)out; return false; }
uint32_t ctl_key_take(void) { return CTL_KEY_NOT_KEPT; }
void ctl_key_forget(void) {}
#endif

void ctl_key(char out[CTL_KEY]) {
    out[0] = 0;
    if (kept(out)) return;
    set_outside(out);
    if (judge(out) != CTL_KEY_TAKEN) out[0] = 0;
}

uint32_t ctl_key_there(void) {
    char key[CTL_KEY];
    bool own = kept(key);
    if (!own) ctl_key(key);
    uint32_t is = own ? CTL_KEY_KEPT : key[0] ? CTL_KEY_SET : CTL_KEY_NONE;
    memset(key, 0, sizeof key);
    return is;
}
