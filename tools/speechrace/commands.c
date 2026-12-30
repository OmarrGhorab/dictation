// The 40 commands, and the small grammar that turns words into a goal. Every model goes through the same one.
#include "race.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

// The word that decides is always the last one, so the end of the speech is the end of that word.
const Command g_commands[COMMANDS] = {
    { "Open YouTube", "open youtube" },
    { "Open Chrome", "open chrome" },
    { "Open Spotify", "open spotify" },
    { "Open Discord", "open discord" },
    { "Open Steam", "open steam" },
    { "Open Notepad", "open notepad" },
    { "Open Settings", "open setting" },
    { "Open the calculator", "open calculator" },
    { "Search for Minecraft building tutorials", "search: minecraft building tutorial" },
    { "Search for redstone tutorials", "search: redstone tutorial" },
    { "Search YouTube for Minecraft redstone", "search: minecraft redstone" },
    { "Search for stop motion videos", "search: stop motion video" },
    { "Search for relaxing piano music", "search: relaxing piano music" },
    { "Search for football highlights", "search: football highlight" },
    { "Search for the weather tomorrow", "search: weather tomorrow" },
    { "Actually, make that redstone tutorials", "change: redstone tutorial" },
    { "No, make that stop motion", "change: stop motion" },
    { "Make that Minecraft castles", "change: minecraft castle" },
    { "I mean Minecraft houses", "change: minecraft house" },
    { "Open the first result", "result 1" },
    { "Open the second result", "result 2" },
    { "Open the third result", "result 3" },
    { "Click the fourth video", "result 4" },
    { "Scroll down", "scroll down" },
    { "Scroll up", "scroll up" },
    { "Pause", "pause" },
    { "Play", "play" },
    { "Stop", "stop" },
    { "Mute", "mute" },
    { "Go back", "go back" },
    { "Go forward", "go forward" },
    { "Next tab", "next tab" },
    { "Previous tab", "previous tab" },
    { "New tab", "new tab" },
    { "Close this tab", "close tab" },
    { "Refresh the page", "refresh" },
    { "Full screen", "full screen" },
    { "Volume up", "volume up" },
    { "Volume down", "volume down" },
    { "Type hello, how are you", "type: hello how are you" },
};

enum { WORDS = 48 };

// Two spellings of one thing. The left side is what a model may write.
static const char *const SAME[][2] = {
    { "you tube", "youtube" }, { "mine craft", "minecraft" }, { "red stone", "redstone" }, { "note pad", "notepad" },
    { "fullscreen", "full screen" }, { "foot ball", "football" }, { "1st", "first" }, { "2nd", "second" },
    { "3rd", "third" }, { "4th", "fourth" }, { "forth", "fourth" }, { "paws", "pause" }, { "google chrome", "chrome" },
};

static const char *const DROP[] = { "the", "a", "an", "this", "please", "um", "uh", "okay", "ok" };

static const char *const AT_ONCE[] = {
    "open youtube", "open chrome", "open spotify", "open discord", "open steam", "open notepad", "open setting",
    "open calculator", "scroll down", "scroll up", "pause", "play", "stop", "mute", "go back", "go forward", "next tab",
    "previous tab", "new tab", "close tab", "refresh", "full screen", "volume up", "volume down",
};

static bool starts(const char *s, const char *with) { return !strncmp(s, with, strlen(with)); }

static void replace_all(char *s, const char *from, const char *to) { // both between spaces
    char a[64], b[64], out[TEXT];
    snprintf(a, sizeof a, " %s ", from);
    snprintf(b, sizeof b, " %s ", to);
    for (char *at; (at = strstr(s, a));) {
        *at = 0;
        if (snprintf(out, sizeof out, "%s%s%s", s, b, at + strlen(a)) >= TEXT) return;
        strcpy(s, out);
    }
}

// Small letters, no punctuation, no filler words, no plural s: " open second result ".
static void plain(const char *heard, char out[TEXT]) {
    size_t n = 0;
    out[n++] = ' ';
    for (const unsigned char *p = (const unsigned char *)heard; *p && n < TEXT - 2; p++) {
        if (isalnum(*p) || *p >= 128) out[n++] = (char)tolower(*p);
        else if (*p != '\'' && out[n - 1] != ' ') out[n++] = ' ';
    }
    if (out[n - 1] != ' ') out[n++] = ' ';
    out[n] = 0;
    for (size_t i = 0; i < sizeof SAME / sizeof *SAME; i++) replace_all(out, SAME[i][0], SAME[i][1]);
    for (size_t i = 0; i < sizeof DROP / sizeof *DROP; i++) replace_all(out, DROP[i], "");
    char clean[TEXT];
    size_t m = 0;
    for (size_t i = 0; out[i]; i++) {
        if (out[i] == ' ' && m && clean[m - 1] == ' ') continue;
        if (out[i] == ' ' && m > 4 && clean[m - 1] == 's' && clean[m - 2] != 's' && clean[m - 2] != 'u' && clean[m - 4] != ' ') m--;
        clean[m++] = out[i];
    }
    clean[m] = 0;
    strcpy(out, clean);
}

static void set(char goal[TEXT], const char *kind, const char *rest) {
    snprintf(goal, TEXT, "%s%s", kind, rest);
    size_t n = strlen(goal);
    while (n && goal[n - 1] == ' ') goal[--n] = 0;
}

void goal_of(const char *heard, char goal[TEXT]) {
    static const char *const SEARCH[] = { "search youtube for ", "search on youtube for ", "search for ", "search ", "look up ", "find " };
    static const char *const CHANGE[] = { "make that ", "make it ", "i mean " };
    static const char *const OPEN[] = { "open ", "click ", "play ", "click on " };
    static const char *const ORDER[] = { "first ", "second ", "third ", "fourth ", "fifth " };
    static const char *const THING[] = { "result ", "video ", "one " };
    char buf[TEXT];
    plain(heard, buf);
    goal[0] = 0;
    const char *s = buf + 1;
    while (starts(s, "actually ") || starts(s, "no ") || starts(s, "sorry ")) s = strchr(s, ' ') + 1;
    for (size_t i = 0; i < sizeof CHANGE / sizeof *CHANGE; i++)
        if (starts(s, CHANGE[i])) { if (s[strlen(CHANGE[i])]) set(goal, "change: ", s + strlen(CHANGE[i])); return; }
    for (size_t i = 0; i < sizeof SEARCH / sizeof *SEARCH; i++)
        if (starts(s, SEARCH[i])) { if (s[strlen(SEARCH[i])]) set(goal, "search: ", s + strlen(SEARCH[i])); return; }
    if (starts(s, "type ")) { if (s[5]) set(goal, "type: ", s + 5); return; }
    for (size_t i = 0; i < sizeof OPEN / sizeof *OPEN; i++) {
        if (!starts(s, OPEN[i])) continue;
        const char *r = s + strlen(OPEN[i]);
        for (size_t k = 0; k < sizeof ORDER / sizeof *ORDER; k++)
            for (size_t t = 0; starts(r, ORDER[k]) && t < sizeof THING / sizeof *THING; t++)
                if (!strcmp(r + strlen(ORDER[k]), THING[t])) { snprintf(goal, TEXT, "result %zu", k + 1); return; }
    }
    if (starts(s, "refresh page ")) s = "refresh ";
    for (size_t i = 0; i < sizeof AT_ONCE / sizeof *AT_ONCE; i++) {
        size_t n = strlen(AT_ONCE[i]);
        if (starts(s, AT_ONCE[i]) && !strcmp(s + n, " ")) { strcpy(goal, AT_ONCE[i]); return; }
    }
}

bool goal_runs_at_once(const char *goal) {
    for (size_t i = 0; i < sizeof AT_ONCE / sizeof *AT_ONCE; i++) if (!strcmp(goal, AT_ONCE[i])) return true;
    return starts(goal, "result ");
}
