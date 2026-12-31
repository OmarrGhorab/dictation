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
    ('    if (step) see_step();\n', '    if (step) see_step();\n    if (step) try_time("begins", j->job);\n'))

put('control/platform/native/windows.c',
    ('    hold();\n    bool beside = false;\n', '    if (job == 999) { const char *to = getenv("TRY_TIMES"); char name[512]; snprintf(name, sizeof name, "%s.says", to ? to : "says"); FILE *f = fopen(name, "ab"); if (f) { struct __timeb64 t; _ftime64(&t); fprintf(f, "%.3f ", (double)t.time + t.millitm / 1e3); fwrite(a, 1, a_len, f); fputc(10, f); fclose(f); } return; }\n    hold();\n    bool beside = false;\n'))
put('control/state/state.blood',
    ('    pub look_at: bool = false\n', '    pub look_at: bool = false\n    pub says: str = ""\n'),
    ('    let last = how == .Last\n', '    let last = how == .Last\n    s.says.push(" [last $last said $said meant ${s.meant} clause ${s.clause} known ${s.sight_known()}]")\n'))
put('control/state/errand.blood',
    ('fn State.wish(mut s: control.state.State, said: str, done: Vec<str>) {\n', 'fn State.wish(mut s: control.state.State, said: str, done: Vec<str>) {\n    s.says.push(" [wish $said guess ${s.guess} known ${s.sight_known()}]")\n'),
    ('    let list = control.mind.without_places(text)\n', '    let list = control.mind.without_places(text)\n    s.says.push(" [saw ${list != s.saw} due ${s.due} guess ${s.guess}]")\n'))
put('control/state/state.blood', ('pub fn State.judge_said(mut s: control.state.State, body: Option<str>) {\n', 'pub fn State.judge_said(mut s: control.state.State, body: Option<str>) {\n    s.says.push(" [judged ${s.judged}]")\n'))
put('control/state/hear.blood', ('        s.revision += 1u64\n', '        s.revision += 1u64\n        s.says.push(" [hears $text]")\n'))
put('control/control.blood',
    ('    if s.halt { s.halt = false;', '    if !s.says.is_empty() { control.platform.Computer.work(0u32, 999u32, 0i32, std.bytes.of_str(s.says), []); s.says = "" }\n    if s.halt { s.halt = false;'))
