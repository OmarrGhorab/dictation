# For one run only: speaks to the installed app with a recording, films it, and writes down when what happened.
import ctypes, gzip, json, os, pathlib, subprocess, sys, tempfile, time, urllib.request, wave, array
from ctypes import wintypes as w
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
app, out = os.path.abspath(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(exist_ok=True)
here = pathlib.Path(__file__).resolve().parent
SAY = [(8, 'Open YouTube.'), (7, 'Search for red pandas.'), (9, 'Play the first video.'), (10, 'Full screen.'), (6, 'Exit full screen.'), (6, 'Pause the video.'), (6, 'Take a note.'), (4, 'Call the dentist tomorrow.'), (6, 'Search Google for flights to Rome.'), (7, 'Open the second result.'), (7, 'Go back.'), (6, 'Search for a cheap hotel.'), (7, 'Open Notepad.'), (6, 'Type good morning.'), (6, 'Undo that.'), (6, 'Close this window.'), (6, 'Open File Explorer.'), (6, 'What is seven times eight?'), (6, 'Play twenty forty eight.'), (45, 'Stop.'), (25, 'Stop listening.')]
wav = str(out / 'said.wav')
arabic = bool(os.environ.get('TRY_ARABIC'))
if arabic:
    SAY = [(8, 'افتح يوتيوب.'), (7, 'شغل اغنية عمرو دياب.'), (9, 'وقف الفيديو.'), (5, 'انزل تحت.'), (5, 'ارجع.'), (5, 'افتح تاب جديد.'), (5, 'اقفل التاب.'), (5, 'اكتب ملاحظة.'), (3, 'اشتري لبن وعيش.'), (6, 'صغر كل الشبابيك.'), (5, 'رجع الشبابيك.'), (6, 'الساعة كام؟'), (5, 'كام خمسين في المية من تمانين؟'), (5, 'فين اقرب صيدلية؟'), (7, 'علي الصوت.'), (5, 'افتح الحاسبة.'), (6, 'سجل ملاحظة.'), (3, 'كلم احمد بكرة.'), (6, 'كبر النافذة.'), (6, 'افتح الاعدادات.'), (6, 'وريني صور قطط.'), (5, 'بطل تسمع.')]
    import numpy as np, io
    from piper import PiperVoice
    base = 'https://huggingface.co/rhasspy/piper-voices/resolve/main/ar/ar_JO/kareem/medium/ar_JO-kareem-medium.onnx'
    voice = pathlib.Path(tempfile.gettempdir()) / 'ar.onnx'
    for end in ('', '.json'): pathlib.Path(str(voice) + end).write_bytes(urllib.request.urlopen(base + end).read())
    v = PiperVoice.load(str(voice)); parts = []; rng = np.random.default_rng(3)
    for n, t in SAY:
        b = io.BytesIO()
        with wave.open(b, 'wb') as w1: v.synthesize_wav(t, w1)
        b.seek(0)
        with wave.open(b) as w1: sr = w1.getframerate(); x = np.frombuffer(w1.readframes(w1.getnframes()), np.int16).astype(np.float32) / 32768
        k = int(len(x) * 16000 / sr); y = np.interp(np.arange(k) * sr / 16000, np.arange(len(x)), x).astype(np.float32)
        parts += [np.zeros(n * 16000, np.float32), y * 0.5]
    z = np.concatenate(parts + [np.zeros(160000, np.float32)]); z += rng.normal(0, 0.0012, len(z)).astype(np.float32)
    with wave.open(wav, 'wb') as w1: w1.setnchannels(1); w1.setsampwidth(2); w1.setframerate(16000); w1.writeframes((z * 32767).clip(-32767, 32767).astype(np.int16).tobytes())
else:
    ssml = '<speak version="1.0" xmlns="http://www.w3.org/2001/10/synthesis" xml:lang="en-US">' + ''.join(f'<break time="{n}s"/>{t}' for n, t in SAY) + '<break time="10s"/></speak>'
    subprocess.run(['powershell', '-NoProfile', '-Command', "Add-Type -AssemblyName System.Speech; $f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(16000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono); $s = New-Object System.Speech.Synthesis.SpeechSynthesizer; $s.SetOutputToWaveFile('" + wav + "', $f); $s.SpeakSsml('" + ssml.replace("'", "''") + "'); $s.Dispose()"], check=True)
f = wave.open(wav); a = array.array('h', f.readframes(f.getnframes())); block = 320
loud = [max(map(abs, a[i:i + block]), default=0) > 500 for i in range(0, len(a), block)]
ends, last = [], None
for i, l in enumerate(loud):
    if l: last = i
    elif last is not None and i - last > 100: ends.append((last + 1) * block / 16000); last = None
print('the recording is', len(a) / 16000, 's long, sentences end at', ends, flush=True)
home = pathlib.Path(tempfile.mkdtemp()); data = home / 'Dictation'; (data / 'languages').mkdir(parents=True)
u = 'https://raw.githubusercontent.com/dkaraush/tinyasr/c2e03f26442ab2e4b9e14c3919a85eede2f86d84/models/%s.tzf.gz' % ('ar' if arabic else 'en-ru-uk')
(data / 'languages' / ('ar.tzf' if arabic else 'en-ru-uk.tzf')).write_bytes(gzip.decompress(urllib.request.urlopen(u).read()))
(data / 'settings.json').write_text(json.dumps(dict(welcomed=True, autostart=False, language='ar' if arabic else 'en', languages=['ar'] if arabic else ['en'], control=True, chatgpt=True, to_control=True)))
mind = home / 'mind'; mind.mkdir()
subprocess.run(['gcc', str(here / 'try-once-llama.c'), '-o', str(mind / 'llama-server.exe')], check=True)
for n in ('model.gguf', 'eyes.gguf'): (mind / n).write_text('x')
codex = home / 'codex'; codex.mkdir(); (codex / 'codex.cmd').write_text(f'@python "{here / "try-once-codex.py"}" %*\n')
log = pathlib.Path(tempfile.gettempdir()) / 'standin.log'; log.write_text('')
subprocess.run(['reg', 'add', r'HKLM\SOFTWARE\Policies\Microsoft\Edge', '/v', 'HideFirstRunExperience', '/t', 'REG_DWORD', '/d', '1', '/f'], capture_output=True)
brave = r'C:\Program Files\BraveSoftware\Brave-Browser\Application\brave.exe'
if os.path.exists(brave):
    for kind in ('MSEdgeHTM', 'MSEdgePDF'): print(subprocess.run(['reg', 'add', r'HKLM\SOFTWARE\Classes\%s\shell\open\command' % kind, '/ve', '/d', '"%s" --single-argument %%1' % brave, '/f'], capture_output=True, text=True).stdout.strip())
    subprocess.Popen([brave, '--no-first-run', '--no-default-browser-check', 'https://en.wikipedia.org/wiki/Main_Page'])
else: print('no Brave here'); subprocess.Popen(['cmd', '/c', 'start', 'msedge', 'https://en.wikipedia.org/wiki/Main_Page'])
time.sleep(8)
import imageio_ffmpeg
film = subprocess.Popen([imageio_ffmpeg.get_ffmpeg_exe(), '-y', '-loglevel', 'error', '-f', 'gdigrab', '-framerate', '12', '-i', 'desktop', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '26', '-pix_fmt', 'yuv420p', str(out / 'film.mp4')], stdin=subprocess.PIPE)
time.sleep(1); t0 = time.time(); print('the film begins at 0', flush=True)
env = os.environ | {'APPDATA': str(home), 'DICTATION_SOUND': wav, 'DICTATION_MIND': str(mind).replace('\\', '/'), 'TRY_LLAMA': str(here / 'try-once-llama.py'), 'PATH': str(codex) + ';' + os.environ['PATH'], 'TRY_T0': str(t0), 'TRY_TIMES': str(out / 'times.txt')}
p = subprocess.Popen([app], env=env)
user = ctypes.WinDLL('user32'); seen = ''; end = t0 + len(a) / 16000 + 12; b = ctypes.create_unicode_buffer(256)
class Mem(ctypes.Structure): _fields_ = [('cb', w.DWORD), ('faults', w.DWORD)] + [(n, ctypes.c_size_t) for n in ('peak', 'now', 'a', 'b', 'c', 'd', 'page', 'peakpage', 'own')]
k32, psapi = ctypes.WinDLL('kernel32'), ctypes.WinDLL('psapi'); hp = w.HANDLE(int(p._handle)); was = [time.time(), 0.0, 0.0]; costs = []
def cost():
    m = Mem(); m.cb = ctypes.sizeof(m); psapi.GetProcessMemoryInfo(hp, ctypes.byref(m), m.cb)
    t = [w.FILETIME() for _ in range(4)]; k32.GetProcessTimes(hp, *[ctypes.byref(x) for x in t]); n = w.DWORD(); k32.GetProcessHandleCount(hp, ctypes.byref(n))
    used = sum(x.dwHighDateTime * 2 ** 32 + x.dwLowDateTime for x in t[2:]) / 1e7; now = time.time()
    costs.append('%.0f s: %.0f%% of a core, %.0f MB, own %.0f MB, %d handles' % (now - t0, (used - was[1]) / max(now - was[0], .01) * 100, m.now / 1e6, m.own / 1e6, n.value)); was[0], was[1] = now, used
while time.time() < end and p.poll() is None:
    if time.time() - was[0] > 5: cost()
    user.GetWindowTextW(user.GetForegroundWindow(), b, 256)
    if b.value != seen: seen = b.value; print('%7.2f in front: %s' % (time.time() - t0, seen), flush=True)
    time.sleep(.02)
print('\n'.join(costs))
print('the app is', 'still running' if p.poll() is None else 'gone: %s' % p.returncode)
film.communicate(b'q', timeout=20)
# How long after the last word its text was there, and how long until something began to be done.
rows = [l.split() for l in (out / 'times.txt').read_text().splitlines()] if (out / 'times.txt').exists() else []
start = next((float(r[0]) for r in rows if r[1] == 'sound'), t0); print('the recording begins at %.2f' % (start - t0))
for (_, said), e in zip(SAY, ends):
    after = [(float(r[0]) - start - e, r[1], r[2]) for r in rows if -1 < float(r[0]) - start - e < 5 and r[1] != 'sound']
    print('%-45s' % said, ', '.join('%s %s %d ms' % (w, n, t * 1000) for t, w, n in after[:8]))
print(log.read_text(encoding='utf-8'))
for n in ('learned.json', 'history.json'):
    if (data / n).exists(): print(n, (data / n).read_text(encoding='utf-8')[:3000])
print(sorted(str(x.relative_to(data)) for x in data.rglob('*'))[:40])
p.kill()
