# For one run only: says commands for mouse and keys to the app and writes down what a window got, and when.
import array, ctypes, gzip, io, json, os, pathlib, subprocess, sys, tempfile, time, urllib.request, wave
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
app, out = os.path.abspath(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(exist_ok=True); arabic = sys.argv[3] == 'ar'
here = pathlib.Path(__file__).resolve().parent; wav = str(out / 'said.wav')
SAY = ['Click.', 'Double click.', 'Right click.', 'Move the mouse left.', 'Move the mouse down twice.', 'Center the mouse.', 'Scroll down.', 'Scroll.', 'Scroll up.', 'Scroll down three times.', 'Tap.', 'Press enter.', 'Undo.', 'Press the down arrow three times.', 'Banana split.', 'Hold the mouse.', 'Move the mouse right.', 'Let go.', 'Select all.', 'Copy that.', 'Go to the bottom.', 'I told him to click on it yesterday.', 'Take over.']
if arabic: SAY = ['كليك.', 'دبل كليك.', 'كليك يمين.', 'حرك الماوس شمال.', 'حرك الماوس تحت.', 'انزل تحت.', 'سكرول.', 'اطلع فوق.', 'اضغط هنا.', 'حدد الكل.', 'انسخ.', 'دوس انتر.', 'تراجع.', 'امسك الماوس.', 'سيب الماوس.', 'انزل لاخر الصفحة.']
GAP = 2.6
if arabic:
    import numpy as np
    from piper import PiperVoice
    base = 'https://huggingface.co/rhasspy/piper-voices/resolve/main/ar/ar_JO/kareem/medium/ar_JO-kareem-medium.onnx'
    voice = pathlib.Path(tempfile.gettempdir()) / 'ar.onnx'
    for end in ('', '.json'): pathlib.Path(str(voice) + end).write_bytes(urllib.request.urlopen(base + end).read())
    v = PiperVoice.load(str(voice)); parts = [np.zeros(5 * 16000, np.float32)]; rng = np.random.default_rng(3)
    for t in SAY:
        b = io.BytesIO()
        with wave.open(b, 'wb') as w1: v.synthesize_wav(t, w1)
        b.seek(0)
        with wave.open(b) as w1: sr = w1.getframerate(); x = np.frombuffer(w1.readframes(w1.getnframes()), np.int16).astype(np.float32) / 32768
        k = int(len(x) * 16000 / sr); parts += [np.interp(np.arange(k) * sr / 16000, np.arange(len(x)), x).astype(np.float32) * .5, np.zeros(int(GAP * 16000), np.float32)]
    z = np.concatenate(parts); z += rng.normal(0, 0.0012, len(z)).astype(np.float32)
    with wave.open(wav, 'wb') as w1: w1.setnchannels(1); w1.setsampwidth(2); w1.setframerate(16000); w1.writeframes((z * 32767).clip(-32767, 32767).astype(np.int16).tobytes())
else:
    ssml = '<speak version="1.0" xmlns="http://www.w3.org/2001/10/synthesis" xml:lang="en-US"><break time="5s"/>' + ''.join(f'{t}<break time="{GAP}s"/>' for t in SAY) + '<break time="6s"/></speak>'
    subprocess.run(['powershell', '-NoProfile', '-Command', "Add-Type -AssemblyName System.Speech; $f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(16000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono); $s = New-Object System.Speech.Synthesis.SpeechSynthesizer; $s.SetOutputToWaveFile('" + wav + "', $f); $s.SpeakSsml('" + ssml + "'); $s.Dispose()"], check=True)
f = wave.open(wav); a = array.array('h', f.readframes(f.getnframes())); block = 320
loud = [max(map(abs, a[i:i + block]), default=0) > 500 for i in range(0, len(a), block)]
ends, last = [], None
for i, l in enumerate(loud):
    if l: last = i
    elif last is not None and i - last > 75: ends.append((last + 1) * block / 16000); last = None
SHOTS = [(e + d, n + '.png') for e, d, n in [(ends[1], .75, '2-double'), (ends[3], .7, '3-move'), (ends[6], .4, '4-scroll')] + ([(ends[-2], 1.2, '5-asks'), (ends[-1], 1.0, '6-pilot'), (ends[-1], 4.0, '7-pilot')] if not arabic else [])] if len(ends) == len(SAY) else []
print(len(SAY), 'sentences,', len(ends), 'heard in the recording', flush=True)
home = pathlib.Path(tempfile.mkdtemp()); data = home / 'Dictation'; (data / 'languages').mkdir(parents=True)
u = 'https://raw.githubusercontent.com/dkaraush/tinyasr/c2e03f26442ab2e4b9e14c3919a85eede2f86d84/models/%s.tzf.gz' % ('ar' if arabic else 'en-ru-uk')
(data / 'languages' / ('ar.tzf' if arabic else 'en-ru-uk.tzf')).write_bytes(gzip.decompress(urllib.request.urlopen(u).read()))
(data / 'settings.json').write_text(json.dumps(dict(welcomed=True, autostart=False, language='ar' if arabic else 'en', languages=['ar'] if arabic else ['en'], control=True, chatgpt=True, to_control=True,
    triggers=[dict(say='take over', text='Write a shopping list')], hands=[dict(id='click', say='tap'), dict(say='banana split', keys='ctrl+shift+p')])))
mind = home / 'mind'; mind.mkdir(); subprocess.run(['gcc', str(here / 'try-once-llama.c'), '-o', str(mind / 'llama-server.exe')], check=True)
for n in ('model.gguf', 'eyes.gguf'): (mind / n).write_text('x')
codex = home / 'codex'; codex.mkdir(); (codex / 'codex.cmd').write_text(f'@python "{here / "try-once-codex.py"}" %*\n')
log = pathlib.Path(tempfile.gettempdir()) / 'standin.log'; log.write_text('')
pad = subprocess.Popen([sys.executable, str(here / 'pad.py'), str(out / 'pad.txt')]); time.sleep(3)
user = ctypes.WinDLL('user32'); user.SetCursorPos(900, 500); time.sleep(.3)
t0 = time.time()
env = os.environ | {'APPDATA': str(home), 'DICTATION_SOUND': wav, 'DICTATION_MIND': str(mind).replace('\\', '/'), 'TRY_LLAMA': str(here / 'try-once-llama.py'), 'PATH': str(codex) + ';' + os.environ['PATH'], 'TRY_T0': str(t0), 'TRY_TIMES': str(out / 'times.txt')}
p = subprocess.Popen([app], env=env); time.sleep(2)
user.GetWindowTextW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int]; user.GetForegroundWindow.restype = ctypes.c_void_p; user.FindWindowW.restype = ctypes.c_void_p; user.SetForegroundWindow.argtypes = [ctypes.c_void_p]
b = ctypes.create_unicode_buffer(256); front = lambda: (user.GetWindowTextW(user.GetForegroundWindow(), b, 256), b.value)[1]
w = user.FindWindowW(None, 'Dictation'); print('in front', front())
if front() != 'Pad': # the app's own window comes up over it
    user.ShowWindow(ctypes.c_void_p(w), 6); time.sleep(.3); user.SetForegroundWindow(user.FindWindowW(None, 'Pad')); print('in front', front())
from PIL import ImageGrab
def keys(*k):
    for x in k: user.keybd_event(x, 0, 0, 0)
    time.sleep(.12)
    for x in reversed(k): user.keybd_event(x, 0, 2, 0)
ImageGrab.grab().save(out / '0-off.png'); keys(0x12, 0x10, 0x56); print('turned on at %.2f' % (time.time() - t0)); time.sleep(.5); ImageGrab.grab().save(out / '1-on.png')
shots = [(t, n) for t, n in SHOTS]
end = t0 + len(a) / 16000 + 6; seen = ''; fronts = []
while time.time() < end and p.poll() is None:
    if front() != seen: seen = b.value; fronts.append((time.time(), seen))
    if shots and time.time() - t0 > shots[0][0]: ImageGrab.grab().save(out / shots.pop(0)[1])
    time.sleep(.02)
keys(0x12, 0x10, 0x56); time.sleep(.6); ImageGrab.grab().save(out / '9-off.png')
print('the app is', 'still running' if p.poll() is None else 'gone: %s' % p.returncode)
rows = [l.split(' ', 1) for l in (out / 'times.txt').read_text().splitlines()]; start = next((float(t) for t, w in rows if w.startswith('sound')), t0)
rows += [(t, '[' + w + ']') for t, w in (l.split(' ', 1) for l in (out / 'pad.txt').read_text(encoding='utf-8').splitlines())] + [(t, '{front ' + n + '}') for t, n in fronts]
rows = sorted((float(t) - start, w) for t, w in rows)
for i, (said, e) in enumerate(zip(SAY, ends)):
    until = ends[i + 1] - 1.2 if i + 1 < len(ends) else e + 12
    print('%-38s' % said, '  '.join('%d %s' % ((t - e) * 1000, w) for t, w in rows if (ends[i - 1] + GAP - .6 if i else 0) < t < until and not w.startswith('sound'))[:900])
print(log.read_text(encoding='utf-8')[:3000])
h = data / 'history.json'
if h.exists(): print(h.read_text(encoding='utf-8')[:2500])
says = out / 'times.txt.says'
if says.exists(): print(says.read_text(encoding='utf-8')[:9000])
p.kill(); pad.kill()
