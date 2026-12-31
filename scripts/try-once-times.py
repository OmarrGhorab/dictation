# For one run only: writes down when the recording begins, when words are there and when a job begins and ends.
import pathlib
SAYS = '''
#include <sys/timeb.h>
#include <stdio.h>
#include <stdlib.h>
static void try_time(const char *what, long long n) {
    const char *to = getenv("TRY_TIMES");
    FILE *f = to ? fopen(to, "a") : NULL;
    struct __timeb64 t;
    if (!f) return;
    _ftime64(&t);
    fprintf(f, "%.3f %s %lld\\n", (double)t.time + t.millitm / 1e3, what, n);
    fclose(f);
}
'''
def put(path, *pairs):
    p = pathlib.Path(path); s = p.read_text(encoding='utf-8')
    for a, b in pairs:
        assert s.count(a) == 1, (path, a, s.count(a))
        s = s.replace(a, b)
    p.write_text(s, encoding='utf-8', newline='\n')
put('app/platform/native/engine.c',
    ('static float *g_file; ', SAYS + 'static float *g_file; '),
    ('        if (send) for (size_t i = 0; i < SOME;', '        if (send && !at) try_time("sound", 0);\n        if (send) for (size_t i = 0; i < SOME;'),
    ('            if (wanted) dict_post(DICT_EV_TEXT,', '            if (wanted) try_time("words", (long long)((ear.quiet + late) * 1000 / DICT_RATE));\n            if (wanted) dict_post(DICT_EV_TEXT,'))
put('control/platform/native/windows.c',
    ('static ULONGLONG g_job_end; // when the last job was done\n', SAYS + 'static ULONGLONG g_job_end; // when the last job was done\n'),
    ('    if (step) see_step();\n', '    if (step) see_step();\n    if (step) try_time("begins", j->job);\n'),
    ('    g_job_end = GetTickCount64();\n', '    g_job_end = GetTickCount64();\n    if (step) try_time("ends", j->job);\n'))

# When a step is handed over, and whether it goes beside a reading. And what is remembered of a note, to find out why it isn't always written.
put('control/platform/native/windows.c',
    ('        if (beside) { g_beside_job = *j;', '        try_time(beside ? "beside" : g_reads ? "waits" : "comes", j->job);\n        if (beside) { g_beside_job = *j;'),
    ('    hold();\n    bool beside = false;\n', '    if (job == 999) { const char *to = getenv("TRY_TIMES"); char name[512]; snprintf(name, sizeof name, "%s.says", to ? to : "says"); FILE *f = fopen(name, "ab"); if (f) { struct __timeb64 t; _ftime64(&t); fprintf(f, "%.3f ", (double)t.time + t.millitm / 1e3); fwrite(a, 1, a_len, f); fputc(10, f); fclose(f); } return; }\n    hold();\n    bool beside = false;\n'))
put('control/state/state.blood',
    ('    pub look_at: bool = false\n', '    pub look_at: bool = false\n    pub says: str = ""\n'),
    ('    s.noting = .None\n    s.paused = false\n', '    s.noting = .None\n    s.says.push(" [stop $note]")\n    s.paused = false\n'),
    ('    if !s.talking || how == .Changing { return }\n    let last = how == .Last\n', '    if !s.talking || how == .Changing { return }\n    let last = how == .Last\n    s.says.push(" [last $last said $said noting ${s.noting is .Some(_)} noted ${s.noted} errand ${s.errand is .Some(_)}]")\n'))
put('control/state/hear.blood',
    ('    let at = s.noting.take() ?? return false\n', '    let at = s.noting.take() ?? return false\n    s.says.push(" [note $text asking ${s.asking()} ago ${s.ms - at} noted ${s.noted} follows ${s.follows} numbers ${s.about_numbers(text)} certain ${s.certain(s.book.read(text, true), text)} known ${if s.known(text) is .Some(t) { t.goal } else { "no" }} errand ${if s.errand is .Some(e) { "${e.goal} ${e.at} of ${e.steps.len()}" } else { "no" }}]")\n'))
put('control/state/errand.blood',
    ('            if control.mind.empty_note(t) {', '            s.says.push(" [wish $words goal ${t.goal} steps ${t.steps.len()}]")\n            if control.mind.empty_note(t) {'))
put('control/control.blood',
    ('    if s.halt { s.halt = false;', '    if !s.says.is_empty() { control.platform.Computer.work(0u32, 999u32, 0i32, std.bytes.of_str(s.says), []); s.says = "" }\n    if s.halt { s.halt = false;'))
