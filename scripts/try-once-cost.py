# For one run only: what the app costs while nobody speaks, thread by thread.
import ctypes, gzip, json, os, pathlib, subprocess, sys, tempfile, time, urllib.request, wave, array, random, bisect
from ctypes import wintypes as w
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
app = os.path.abspath(sys.argv[1]); here = pathlib.Path(__file__).resolve().parent
k32, psapi, user, nt = (ctypes.WinDLL(n) for n in ('kernel32', 'psapi', 'user32', 'ntdll'))
k32.OpenThread.restype = k32.CreateToolhelp32Snapshot.restype = k32.OpenProcess.restype = w.HANDLE
class TE(ctypes.Structure): _fields_ = [(n, w.DWORD) for n in ('size', 'use', 'tid', 'pid', 'pri', 'dpri', 'flags')]
def modules(h):
    a = (ctypes.c_void_p * 1024)(); n = w.DWORD(); psapi.EnumProcessModulesEx(h, a, ctypes.sizeof(a), ctypes.byref(n), 3); out = []
    for m in a[:n.value // 8]:
        b = ctypes.create_unicode_buffer(260); psapi.GetModuleBaseNameW(h, ctypes.c_void_p(m), b, 260); out.append((m, b.value))
    return sorted(out)
def threads(pid):
    s = k32.CreateToolhelp32Snapshot(4, 0); e = TE(); e.size = ctypes.sizeof(e); out = {}; ok = k32.Thread32First(w.HANDLE(s), ctypes.byref(e))
    while ok:
        if e.pid == pid:
            t = k32.OpenThread(0x0040, False, e.tid)
            if t:
                f = [w.FILETIME() for _ in range(4)]; k32.GetThreadTimes(w.HANDLE(t), *[ctypes.byref(x) for x in f])
                at = ctypes.c_void_p(); nt.NtQueryInformationThread(w.HANDLE(t), 9, ctypes.byref(at), 8, None)
                name = w.LPWSTR(); k32.GetThreadDescription(w.HANDLE(t), ctypes.byref(name))
                out[e.tid] = (sum(x.dwHighDateTime * 2 ** 32 + x.dwLowDateTime for x in f[2:]) / 1e7, at.value or 0, name.value or '', e.pri); k32.CloseHandle(w.HANDLE(t))
        ok = k32.Thread32Next(w.HANDLE(s), ctypes.byref(e))
    k32.CloseHandle(w.HANDLE(s)); return out
syms = []
for l in subprocess.run(['nm', '-n', '--defined-only', app], capture_output=True, text=True, errors='replace').stdout.splitlines():
    p = l.split()
    if len(p) == 3 and p[1] in 'tT': syms.append((int(p[0], 16), p[2]))
print(len(syms), 'names in the program')
def where(mods, at):
    i = bisect.bisect([m for m, _ in mods], at) - 1
    if i < 0: return hex(at)
    base, name = mods[i]; off = at - base
    if name.lower().endswith('.exe') and syms:
        for b in (0x140000000, 0x400000, 0):
            j = bisect.bisect([a for a, _ in syms], off + b) - 1
            if j >= 0 and off + b - syms[j][0] < 0x4000: return '%s %s+%x' % (name, syms[j][1], off + b - syms[j][0])
    return '%s+%x' % (name, off)
def windows(pid):
    out = []
    def each(h, _):
        p = w.DWORD(); user.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid:
            t, c, r = ctypes.create_unicode_buffer(200), ctypes.create_unicode_buffer(200), w.RECT(); user.GetWindowTextW(h, t, 200); user.GetClassNameW(h, c, 200); user.GetWindowRect(h, ctypes.byref(r))
            out.append((h, t.value, c.value, bool(user.IsWindowVisible(h)), r.right - r.left, r.bottom - r.top))
        return True
    user.EnumWindows(ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)(each), 0); return out
def measure(p, what, secs=12):
    h = k32.OpenProcess(0x0410, False, p.pid); mods = modules(w.HANDLE(h)); a = threads(p.pid); t = time.time(); time.sleep(secs); b = threads(p.pid); t = time.time() - t
    rows = sorted(((v[0] - a.get(k, (0,))[0]) / t * 100, v) for k, v in b.items())[::-1]
    print('\n== %s: %.0f%% of a core in %d threads' % (what, sum(r[0] for r in rows), len(rows)))
    for r, v in rows[:9]:
        if r > .3: print('  %6.1f%%  %s  %s  priority %d' % (r, where(mods, v[1]), v[2], v[3]))
    print('  windows:', [x[1:] for x in windows(p.pid) if x[3]], flush=True)
random.seed(1); wav = str(pathlib.Path(tempfile.mkdtemp()) / 'still.wav')
with wave.open(wav, 'wb') as f: f.setnchannels(1); f.setsampwidth(2); f.setframerate(16000); f.writeframes(array.array('h', [random.randint(-30, 30) for _ in range(16000 * 100)]).tobytes())
def start(**more):
    home = pathlib.Path(tempfile.mkdtemp()); data = home / 'Dictation'; (data / 'languages').mkdir(parents=True)
    (data / 'languages' / 'en-ru-uk.tzf').write_bytes(model)
    (data / 'settings.json').write_text(json.dumps(dict(welcomed=True, autostart=False, language='en', languages=['en']) | more))
    return subprocess.Popen([app], env=os.environ | {'APPDATA': str(home), 'DICTATION_SOUND': wav})
model = gzip.decompress(urllib.request.urlopen('https://raw.githubusercontent.com/dkaraush/tinyasr/c2e03f26442ab2e4b9e14c3919a85eede2f86d84/models/en-ru-uk.tzf.gz').read())
for name, more in (('always listening', dict(control=True, to_control=True)), ('dictation only', dict(control=False, to_control=False))):
    p = start(**more); time.sleep(8); measure(p, name + ', window open')
    for h, t, c, vis, ww, hh in windows(p.pid):
        if vis and hh > 500 and ww < 1900: user.ShowWindow(h, 6)
    time.sleep(2); measure(p, name + ', window minimized')
    for h, t, c, vis, ww, hh in windows(p.pid):
        if vis and hh > 500 and ww < 1900: user.PostMessageW(h, 0x0010, 0, 0)
    time.sleep(2); print('still there' if p.poll() is None else 'gone')
    if p.poll() is None: measure(p, name + ', window closed'); p.kill()
