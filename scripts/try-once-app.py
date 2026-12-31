# For one run only: speaks to the installed app with a recording, films it, and writes down when what happened.
import ctypes, gzip, json, os, pathlib, subprocess, sys, tempfile, time, urllib.request, wave, array
from ctypes import wintypes as w
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
app, out = os.path.abspath(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(exist_ok=True)
here = pathlib.Path(__file__).resolve().parent
SAY = [(8, 'Play chess.'), (40, 'Stop.'), (6, 'Take a note.'), (3, 'Buy milk and call Ahmed.'), (7, 'Open my downloads.'), (6, 'Minimize everything.'), (5, 'Show my windows again.'), (6, 'Open Wikipedia.'), (6, 'Scroll down.'), (5, 'Scroll down.'), (5, 'Go to the top.'), (5, 'Open a new tab.'), (5, 'Close this tab.'), (5, 'Go back.'), (6, 'I am looking for a cheap hotel in Dubai.'), (8, 'Search YouTube for red pandas.'), (8, 'Play the first video.'), (8, 'What is fifteen percent of eighty?'), (6, 'Play tic tac toe.'), (20, 'Where is the nearest pharmacy?'), (7, 'Turn the volume up.'), (5, 'Stop listening.')]
ssml = '<speak version="1.0" xmlns="http://www.w3.org/2001/10/synthesis" xml:lang="en-US">' + ''.join(f'<break time="{n}s"/>{t}' for n, t in SAY) + '<break time="10s"/></speak>'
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
(data / 'settings.json').write_text(json.dumps(dict(welcomed=True, autostart=False, language='en', languages=['en'], control=True, chatgpt=True, to_control=True)))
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
while time.time() < end and p.poll() is None:
    user.GetWindowTextW(user.GetForegroundWindow(), b, 256)
    if b.value != seen: seen = b.value; print('%7.2f in front: %s' % (time.time() - t0, seen), flush=True)
    time.sleep(.02)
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
