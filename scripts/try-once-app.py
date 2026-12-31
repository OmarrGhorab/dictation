# For one run only: speaks to the installed app with a recording, films it, and writes down when what happened.
import ctypes, gzip, json, os, pathlib, subprocess, sys, tempfile, time, urllib.request, wave, array
from ctypes import wintypes as w
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
app, out = os.path.abspath(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(exist_ok=True)
here = pathlib.Path(__file__).resolve().parent
SAY = [(8, 'Open YouTube.'), (3, 'Play Despacito.'), (12, 'Pause the video.'), (5, 'Full screen.'), (5, 'Exit full screen.'), (5, 'Take a note.'), (4, 'Call the dentist tomorrow.'), (5, 'Search Google for flights to Rome.'), (3, 'Open the second result.'), (10, 'Go back.'), (5, 'Open my downloads.'), (6, 'Maximize this window.'), (5, 'Put this window on the left.'), (5, 'Minimize everything.'), (5, 'Show my windows again.'), (5, 'Set the volume to thirty.'), (5, 'What is seven times eight?'), (5, 'Play twenty forty eight.'), (50, 'Stop.'), (25, 'Stop listening.')]
wav = str(out / 'said.wav')
kind = os.environ.get('TRY_ARABIC'); arabic = kind in ('1', '3', '5', '9'); others = kind in ('2', '3', '4', '5', '6', '7', '9')
if others and not arabic:
    SAY = [(8, 'Open Wikipedia.'), (5, 'Search for red pandas.'), (6, 'Scroll down.'), (4, 'Go to the top.'), (4, 'Click on talk.'), (6, 'Go back.'), (4, 'Zoom in.'), (3, 'Zoom out.'), (4, 'Copy the link of this page.'), (4, 'Open Notepad.'), (4, 'Paste it here.'), (4, 'Switch to the browser.'), (4, 'Open a new tab and go to GitHub.'), (7, 'Close this tab.'), (4, 'Search Amazon for headphones.'), (8, 'Go to the first tab.'), (4, 'What time is it?'), (4, 'Open the calculator.'), (4, 'Close the calculator.'), (4, 'Open settings.'), (5, 'Close this window.'), (4, 'Search YouTube for lofi and play the first video.'), (14, 'Pause.'), (4, 'Mute the video.'), (4, 'Go forward thirty seconds.'), (4, 'Show numbers.'), (4, 'Hide the numbers.'), (4, 'Stop listening.')]
if kind == '4':
    SAY = [(8, 'Open Google Maps.'), (7, 'How do I get from Cairo to Alexandria?'), (8, 'Open a new tab.'), (4, 'Search for the weather in Cairo.'), (7, 'Find the word humidity on this page.'), (4, 'Press escape.'), (4, 'Duplicate this tab.'), (5, 'Go to the previous tab.'), (4, 'Refresh the page.'), (5, 'Open my documents.'), (5, 'Create a new folder.'), (5, 'Close this window.'), (4, 'Open Paint.'), (6, 'Switch to the last window.'), (4, 'Take a screenshot of this window.'), (4, 'What day is it tomorrow?'), (4, 'What is fifteen percent of two hundred and forty?'), (4, 'Convert ten miles to kilometers.'), (4, 'Turn the volume up.'), (4, 'Mute the sound.'), (4, 'Open bluetooth settings.'), (5, 'Close settings.'), (4, 'Play chess.'), (45, 'Stop.'), (4, 'Go to the first tab.'), (4, 'Play tic tac toe.'), (15, 'Stop listening.')]
if kind == '6':
    SAY = [(8, 'Pull up YouTube.'), (7, 'Play Despacito.'), (14, 'Play it faster.'), (4, 'Turn it down a bit.'), (4, 'Pause the video.'), (4, 'When is Ramadan?'), (7, 'Who won the match yesterday?'), (7, 'Yeah, close this tab.'), (4, 'Play chess.'), (14, 'Turn it up.'), (6, 'Open Gmail.'), (8, 'Would you mind opening Notepad?'), (5, 'Type good morning everyone.'), (4, 'Select all and copy.'), (4, 'Uh, open a new tab.'), (4, 'Get me to Wikipedia.'), (7, 'Search for Cairo.'), (7, 'Scroll all the way down.'), (4, 'Go back.'), (6, 'What is twelve times twelve?'), (4, 'Open the calculator and put it on the left.'), (6, 'Show me what is in my downloads.'), (5, 'Hide all windows.'), (4, 'Show my windows again.'), (5, 'Mute everything.'), (4, 'Play twenty forty eight.'), (15, 'Stop.'), (4, 'Close this window.'), (5, 'Stop listening.')]
if kind == '7':
    SAY = [(8, 'Can you open for me YouTube?'), (7, 'Search about cats in YouTube.'), (8, 'Make the sound higher.'), (4, 'Low the volume.'), (4, 'Open another tab.'), (4, 'Search in Google about the best laptop.'), (7, 'Go down a little.'), (4, 'Return back.'), (5, 'Change the tab.'), (4, 'I need to open Gmail.'), (7, 'Close me this tab.'), (4, 'Go inside the settings.'), (7, 'Change the window.'), (4, 'Put Notepad on the left.'), (6, 'Write good morning everyone.'), (5, 'Open Notepad and write hello world.'), (7, 'Open Google and search for the pyramids.'), (8, 'Open YouTube on the right.'), (8, 'Make the video big.'), (4, 'Exit full screen.'), (4, 'Go to the first tab.'), (4, 'Open my downloads.'), (6, 'Make this window smaller.'), (4, 'Close this window.'), (5, 'Play chess.'), (100, 'Stop the sound.'), (5, 'Stop listening.')]
if arabic:
    B = [(8, 'افتح ويكيبيديا.'), (5, 'دور على الباندا الحمراء.'), (6, 'انزل تحت.'), (4, 'اطلع فوق.'), (4, 'كبر الصفحة.'), (4, 'صغر الصفحة.'), (4, 'افتح المفكرة.'), (4, 'اكتب مرحبا يا صديقي.'), (4, 'امسح اخر كلمة.'), (4, 'اقفل النافذة.'), (4, 'الساعة كام.'), (4, 'النهاردة ايه.'), (4, 'افتح الحاسبة.'), (4, 'اقفل الحاسبة.'), (4, 'خمسة في سبعة بكام.'), (4, 'افتح الاعدادات.'), (5, 'اقفل النافذة.'), (4, 'دور في جوجل على مطاعم في القاهرة.'), (7, 'روح اول تاب.'), (4, 'وطي الصوت.'), (4, 'افتح يوتيوب وشغل ام كلثوم.'), (14, 'وقف.'), (4, 'كمل.'), (4, 'اكتم الفيديو.'), (4, 'خد سكرين شوت.'), (5, 'بطل تسمع.')]
    SAY = [(8, 'افتح يوتيوب.'), (4, 'شغل سورة البقرة.'), (12, 'وقف الفيديو.'), (5, 'كبر الشاشة.'), (5, 'صغر الشاشة.'), (5, 'افتح التنزيلات.'), (6, 'كبر النافذة.'), (5, 'صغر كل الشبابيك.'), (5, 'رجع الشبابيك.'), (5, 'اكتب ملاحظة.'), (4, 'اشتري لبن وعيش.'), (6, 'امتى اذان المغرب.'), (8, 'خلي الصوت خمسين.'), (5, 'اقفل التاب.'), (5, 'افتح تاب جديد.'), (5, 'الدولار بكام النهاردة.'), (7, 'افتح اول نتيجة.'), (8, 'ارجع.'), (5, 'العب شطرنج.'), (40, 'وقف.'), (5, 'بطل تسمع.')]
    if others: SAY = B
    if kind == '5':
        SAY = [(8, 'افتح خرايط جوجل.'), (7, 'ازاي اروح المعادي.'), (8, 'افتح تاب جديد.'), (4, 'دور على سماعات.'), (7, 'انزل لاخر الصفحة.'), (4, 'اطلع لاول الصفحة.'), (4, 'حدث الصفحة.'), (5, 'التاب اللي قبله.'), (4, 'افتح المستندات.'), (5, 'اقفل الشباك.'), (4, 'افتح الرسام.'), (6, 'بدل الشباك.'), (4, 'بكرة ايه.'), (4, 'خمستاشر في المية من ميتين.'), (4, 'علي الصوت.'), (4, 'اكتم الصوت.'), (4, 'افتح اعدادات البلوتوث.'), (5, 'اقفل الشباك.'), (4, 'العب الفين وتمانية واربعين.'), (40, 'وقف.'), (4, 'افتح جيميل.'), (7, 'اقفل التاب ده.'), (4, 'رجع التاب اللي قفلته.'), (5, 'العب اكس او.'), (15, 'بطل تسمع.')]
    if kind == '9':
        SAY = [(8, 'افتح يوتيوب ودور على ماتش الاهلي.'), (9, 'شغل اول فيديو.'), (9, 'خلي الفيديو فول سكرين.'), (4, 'اطلع من الفول سكرين.'), (4, 'وطي الصوت.'), (4, 'وقف الفيديو.'), (4, 'افتح فيسبوك في تاب جديد.'), (8, 'اقفل التاب ده.'), (4, 'افتح جوجل ودور على اسعار الدهب.'), (8, 'وديني لاخر الصفحة.'), (4, 'حدث الصفحة.'), (6, 'ضيف الصفحة للمفضلة.'), (5, 'افتح النوت باد على الشمال.'), (6, 'اكتب صباح الخير.'), (5, 'امسح الكلمة دي.'), (4, 'روح على الشباك التاني.'), (4, 'روح للتاب الاول.'), (4, 'افتح جيميل وواتساب.'), (8, 'افتح التحميلات.'), (5, 'كبر الشباك.'), (4, 'صغر الشباك.'), (4, 'وريني سطح المكتب.'), (4, 'الساعة كام.'), (5, 'العب شطرنج.'), (60, 'علي الصوت.'), (5, 'وقف.'), (4, 'بطل تسمع.')]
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
