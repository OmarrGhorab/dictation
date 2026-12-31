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
