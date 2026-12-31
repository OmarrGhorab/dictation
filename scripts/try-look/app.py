# For one run only: speaks to the installed app with a recording, films it, and writes down when what happened.
import ctypes, gzip, json, os, pathlib, subprocess, sys, tempfile, time, urllib.request, wave, array
from ctypes import wintypes as w
app, out = os.path.abspath(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(exist_ok=True)
sys.stdout.reconfigure(encoding='utf-8')
here = pathlib.Path(__file__).resolve().parent
SAY = [(12, 'Work out seven times eight for me.'), (9, 'Look at the red panda and its past.'), (12, 'Show numbers.'), (6, 'Hide numbers.'), (6, 'Press the purple elephant.')]
ssml = '<speak version="1.0" xmlns="http://www.w3.org/2001/10/synthesis" xml:lang="en-US">' + ''.join(f'<break time="{n}s"/>{t}' for n, t in SAY) + '<break time="14s"/></speak>'
wav = str(out / 'said.wav')
subprocess.run(['powershell', '-NoProfile', '-Command', "Add-Type -AssemblyName System.Speech; $f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(16000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono); $s = New-Object System.Speech.Synthesis.SpeechSynthesizer; $s.SetOutputToWaveFile('" + wav + "', $f); $s.SpeakSsml('" + ssml.replace("'", "''") + "'); $s.Dispose()"], check=True)
f = wave.open(wav); a = array.array('h', f.readframes(f.getnframes())); block = 320
loud = [max(map(abs, a[i:i + block]), default=0) > 500 for i in range(0, len(a), block)]
ends, last = [], None
for i, l in enumerate(loud):
    if l: last = i
    elif last is not None and i - last > 100: ends.append((last + 1) * block / 16000); last = None
print('the recording is', len(a) / 16000, 's long, sentences end at', ends, flush=True)
home = pathlib.Path(tempfile.mkdtemp()); data = home / 'Dictation'; (data / 'languages').mkdir(parents=True)
u = 'https://raw.githubusercontent.com/dkaraush/tinyasr/c2e03f26442ab2e4b9e14c3919a85eede2f86d84/models/en-ru-uk.tzf.gz'
(data / 'languages' / 'en-ru-uk.tzf').write_bytes(gzip.decompress(urllib.request.urlopen(u).read()))
(data / 'settings.json').write_text(json.dumps(dict(welcomed=True, autostart=False, language='en', languages=['en'], control=True, chatgpt=True, dark=True, to_control=True)))
mind = home / 'mind'; mind.mkdir()
subprocess.run(['gcc', str(here / 'try-once-llama.c'), '-o', str(mind / 'llama-server.exe')], check=True)
for n in ('model.gguf', 'eyes.gguf'): (mind / n).write_text('x')
codex = home / 'codex'; codex.mkdir(); (codex / 'codex.cmd').write_text(f'@python "{here / "codex.py"}" %*\n')
log = pathlib.Path(tempfile.gettempdir()) / 'standin.log'; log.write_text('')
subprocess.run(['reg', 'add', r'HKLM\SOFTWARE\Policies\Microsoft\Edge', '/v', 'HideFirstRunExperience', '/t', 'REG_DWORD', '/d', '1', '/f'], capture_output=True)
subprocess.Popen(['cmd', '/c', 'start', 'msedge', 'https://en.wikipedia.org/wiki/Main_Page']); time.sleep(6)
import imageio_ffmpeg
film = subprocess.Popen([imageio_ffmpeg.get_ffmpeg_exe(), '-y', '-loglevel', 'error', '-f', 'gdigrab', '-framerate', '30', '-i', 'desktop', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '26', '-pix_fmt', 'yuv420p', str(out / 'film.mp4')], stdin=subprocess.PIPE)
time.sleep(1); t0 = time.time(); print('the film begins at 0', flush=True)
env = os.environ | {'APPDATA': str(home), 'DICTATION_SOUND': wav, 'DICTATION_MIND': str(mind).replace('\\', '/'), 'TRY_LLAMA': str(here / 'try-once-llama.py'), 'PATH': str(codex) + ';' + os.environ['PATH'], 'TRY_T0': str(t0)}
p = subprocess.Popen([app], env=env)
user = ctypes.WinDLL('user32'); seen = ''; end = t0 + len(a) / 16000 + 12; b = ctypes.create_unicode_buffer(256)
def move(x, y): user.SetCursorPos(x, y); time.sleep(.3)
def click(x, y, down=2): move(x, y); user.mouse_event(down, 0, 0, 0, 0); time.sleep(.05); user.mouse_event(down * 2, 0, 0, 0, 0); time.sleep(1.6)
time.sleep(5); r = w.RECT(); h = user.FindWindowW(None, 'Dictation'); user.GetWindowRect(h, ctypes.byref(r)); print('window', r.left, r.top, r.right, r.bottom, flush=True)
click(r.left + 97, r.top + 122)
while time.time() < end and p.poll() is None:
    user.GetWindowTextW(user.GetForegroundWindow(), b, 256)
    if b.value != seen: seen = b.value; print('%7.2f in front: %s' % (time.time() - t0, seen), flush=True)
    time.sleep(.02)
print('%7.2f the bar' % (time.time() - t0))
time.sleep(2); move(959, 1004); time.sleep(2); click(959, 1004, 8); time.sleep(1.5); move(300, 300); click(300, 300)
user.ShowWindow(h, 3); time.sleep(3)
print('the app is', 'still running' if p.poll() is None else 'gone: %s' % p.returncode)
film.communicate(b'q', timeout=20)
print(log.read_text(encoding='utf-8'))
for n in ('learned.json', 'history.json'):
    if (data / n).exists(): print(n, (data / n).read_text(encoding='utf-8')[:3000])
print(sorted(str(x.relative_to(data)) for x in data.rglob('*'))[:40])
p.kill()
