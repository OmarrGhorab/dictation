# For one run only: makes the app say what asks for each drawing. Changes the source before it is built.
import re, pathlib
p = pathlib.Path(__file__).resolve().parent.parent / 'app/main.blood'; s = p.read_text(encoding='utf-8')
names = []
def count(name, cond):
    if name not in names: names.append(name)
    return 'if %s { n_%s += 1u64 }' % (cond, name)
def swap(a, b):
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b)
def tell(line, name):
    cond = re.fullmatch(r'if (.*) \{ changed = true \}', line).group(1)
    swap(line, 'if %s { changed = true; n_%s += 1u64 }' % (cond, name)); names.append(name)
swap('let changed = g.state.pulse(dictation.platform.System.now(), ms)', 'let changed = g.state.pulse(dictation.platform.System.now(), ms)\n        n_loops += 1u64\n        ' + count('pulse', 'changed'))
names.append('loops')
tell('if work.listen(mut g.state) { changed = true }', 'listen')
tell('if work.control(mut g.state) { changed = true }', 'control')
tell('if news { changed = true }', 'news')
tell('if dictation.follow_pointer(mut g, dictation.kit.bar_place(mut r, .Bar), passed) { changed = true }', 'pointer')
tell('if g.bar.turn(g.state.bar().is_some(), ms) { changed = true }', 'barturn')
tell('if g.menu.turn(g.state.menu, ms) { changed = true }', 'menuturn')
for w, n in (('dress(mut g, mut r, work.assets) { r.invalidate(.Main) }', 'dress'), ('dress_bar(mut g, mut r, work.assets) { r.invalidate(.Bar) }', 'dressbar')):
    swap('if dictation.' + w, 'if dictation.' + w[:-2] + '; n_%s += 1u64 }' % n); names.append(n)
swap('        if changed { behind = true }\n', '        ' + '\n        '.join([count('changed', 'changed'), count('barmoves', 'g.bar_moves'), count('face', 'g.state.face_moves()'), count('looks', 'g.looks'), count('leads', 'leads')]) + '\n        if changed { behind = true }\n')
swap('r.set_idle_wait_ms(dictation.pause(g))', '''r.set_idle_wait_ms(dictation.pause(g))
        if ms - n_at > 4000u64 {
            std.sys.Stdio.eprintln("%s pause=${dictation.pause(g)} focused=${g.state.focused} frame=${g.frame} scene=${g.scene} ms=${g.state.scene_ms}")
            n_at = ms
%s
        }''' % (' '.join('%s=$n_%s' % (n, n) for n in names), '\n'.join('            n_%s = 0u64' % n for n in names)))
swap('    let measured = 0u64\n', '    let measured = 0u64\n    let n_at = 0u64\n' + ''.join('    let n_%s = 0u64\n' % n for n in names))
p.write_text(s, encoding='utf-8')
