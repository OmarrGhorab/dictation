// Runs the app's Windows layer without its window, driven by lines on standard input. Used by aim_test.py.
#include "../../app/platform/native/win_aim.c"
#include <stdio.h>

struct dict_chord g_chords[DICT_KEYS];
volatile uint32_t g_keys_on = 1;

bool sys_start(void);
void sys_stop(void);

// What the app itself has and this program doesn't need.
void blood_win_wake_ui(void) {}
uint32_t blood_win_set_titlebar(void *w, float h, uint32_t f, const float *r, uint32_t n) { (void)w; (void)h; (void)f; (void)r; (void)n; return 0; }
void dict_audio(const float *pcm, size_t n) { (void)pcm; (void)n; }

static CRITICAL_SECTION g_say;

static void say(const wchar_t *f, ...) {
    wchar_t w[2000];
    char u[6000];
    va_list a;
    va_start(a, f);
    _vsnwprintf_s(w, 2000, _TRUNCATE, f, a);
    va_end(a);
    for (wchar_t *c = w; *c; c++) if (*c == L'\n' || *c == L'\r') *c = L' ';
    WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, NULL, NULL);
    EnterCriticalSection(&g_say);
    printf("%s\n", u);
    fflush(stdout);
    LeaveCriticalSection(&g_say);
}

void dict_post(uint32_t kind, int32_t a, int32_t b) { say(L"event %u %d %d", kind, a, b); }

// Tells everything about what has the focus, to see how an app describes its text boxes.
static void tell(void) {
    Element *el = focused();
    HWND w = GetForegroundWindow();
    wchar_t cls[64] = L"";
    GetClassNameW(w, cls, 64);
    if (!el) { say(L"focus none window=%s", cls); return; }
    BSTR kit = NULL, name = NULL, own = NULL;
    Element *bar = NULL, *tab = open_tab(w, &bar, BROWSER_MS);
    BSTR page = page_of(el, bar);
    BOOL fixed = TRUE;
    BSTR value = value_of(el, &fixed);
    IUIAutomationElement_get_CurrentFrameworkId(el, &kit);
    IUIAutomationElement_get_CurrentName(el, &name);
    IUIAutomationElement_get_CurrentClassName(el, &own);
    void *text = pattern(el, UIA_TextPatternId, &IS_TEXT);
    say(L"focus window=%s type=%d kit=%s class=%s name=[%s] value=%s fixed=%d text=%d takes=%d page=%s", cls, type_of(el), kit, own, name, value ? value : L"(none)", fixed, text != NULL, takes_text(el), page ? page : L"(none)");
    if (text) IUIAutomationTextPattern_Release((IUIAutomationTextPattern *)text);
    IUIAutomationElement_Release(el);
    DROP_REF(IUIAutomationElement, bar);
    DROP_REF(IUIAutomationElement, tab);
}

// Tells what the app remembers about the box it is locked onto.
static void tell_lock(void) {
    say(L"lock box=%d tab=%d bar=%d left=%d name=[%s] page=[%s]", g_aim.box != NULL, g_aim.tab != NULL, g_aim.bar != NULL, g_aim.left, g_aim.name, g_aim.page);
}

int main(void) {
    char line[4000];
    InitializeCriticalSection(&g_say);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (!sys_start()) { say(L"failed"); return 1; }
    Sleep(300);
    say(L"ready");
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        char *rest = strchr(line, ' ');
        if (rest) *rest++ = 0;
        ULONGLONG at = GetTickCount64();
        unsigned a = 0, b = 0, c = 0;
        if (rest) sscanf_s(rest, "%u %u %u", &a, &b, &c);
        if (!strcmp(line, "focus")) tell();
        else if (!strcmp(line, "aim")) dict_aim();
        else if (!strcmp(line, "drop")) dict_aim_drop();
        else if (!strcmp(line, "insert") && rest) { for (char *p = rest; *p; p++) if (*p == '|') *p = '\n'; dict_insert((const uint8_t *)rest, strlen(rest)); }
        else if (!strcmp(line, "state")) { uint8_t app[300] = { 0 }; dict_aim_app(app, 299); say(L"state away=%u app=%S", dict_aim_away(), app); }
        else if (!strcmp(line, "lock")) { tell_lock(); }
        else if (!strcmp(line, "tab")) { Element *t = open_tab(GetForegroundWindow(), NULL, BROWSER_MS); BSTR n = NULL; if (t) IUIAutomationElement_get_CurrentName(t, &n); say(L"tab [%s] %llu ms", n, GetTickCount64() - at); }
        else if (!strcmp(line, "chord")) { g_chords[a].mods = b; g_chords[a].key = c; }
        else if (!strcmp(line, "record")) dict_record(a);
        else if (!strcmp(line, "held")) say(L"held %u", dict_keys_down());
        else if (!strcmp(line, "quit")) break;
        say(L"done");
    }
    sys_stop();
    return 0;
}
