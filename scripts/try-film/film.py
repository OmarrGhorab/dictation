# For one run only: speaks to the app with a recording, films the desktop, and writes down when what happened.
import array, ctypes, gzip, json, os, pathlib, subprocess, sys, tempfile, time, urllib.request, wave
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
app, out = os.path.abspath(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(exist_ok=True)
here = pathlib.Path(__file__).resolve().parent; wav = str(out.resolve() / 'said.wav')
SAY = [(5, 'Go to the things I bought and then open the newest one so I can see when it arrives.'), (9, 'What day will this chair arrive?'), (8, 'Open Notepad and write a short thank you note to Sara for the birthday cake.'), (10, 'Open my downloads folder and then search YouTube for videos about the pyramids of Giza.')]
ssml = '<speak version="1.0" xmlns="http://www.w3.org/2001/10/synthesis" xml:lang="en-US">' + ''.join(f'<break time="{n}s"/>{t}' for n, t in SAY) + '<break time="12s"/></speak>'
cs = '''using System; using System.IO; using System.Speech.Synthesis; using System.Speech.AudioFormat;
public static class Say { public static void It(string wav, string ssml, string words) { using (var w = new StreamWriter(words)) using (var s = new SpeechSynthesizer()) {
 s.SpeakProgress += (o, e) => { lock (w) w.WriteLine(e.AudioPosition.TotalSeconds.ToString("F3", System.Globalization.CultureInfo.InvariantCulture) + "\\t" + e.Text); };
 s.SetOutputToWaveFile(wav, new SpeechAudioFormatInfo(16000, AudioBitsPerSample.Sixteen, AudioChannel.Mono)); s.SpeakSsml(ssml); } } }'''
ps = here / 'say.ps1'; ps.write_text("Add-Type -ReferencedAssemblies System.Speech -TypeDefinition @'\n" + cs + "\n'@\n[Say]::It('" + wav + "', '" + ssml + "', '" + str(out.resolve() / 'words.txt') + "')\n")
subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(ps)], check=True)
f = wave.open(wav); long = f.getnframes() / 16000; print('recording', long, 's', flush=True)
home = pathlib.Path(tempfile.mkdtemp()); data = home / 'Dictation'; (data / 'languages').mkdir(parents=True)
u = 'https://raw.githubusercontent.com/dkaraush/tinyasr/c2e03f26442ab2e4b9e14c3919a85eede2f86d84/models/en-ru-uk.tzf.gz'
(data / 'languages' / 'en-ru-uk.tzf').write_bytes(gzip.decompress(urllib.request.urlopen(u).read()))
(data / 'settings.json').write_text(json.dumps(dict(welcomed=True, autostart=False, language='en', languages=['en'], control=True, chatgpt=True, dark=True, to_control=True)))
codex = home / 'codex'; codex.mkdir(); (codex / 'codex.cmd').write_text(f'@python "{here / "codex.py"}" %*\n')
log = pathlib.Path(tempfile.gettempdir()) / 'standin.log'; log.write_text('')
subprocess.run(['reg', 'add', r'HKLM\SOFTWARE\Policies\Microsoft\Edge', '/v', 'HideFirstRunExperience', '/t', 'REG_DWORD', '/d', '1', '/f'], capture_output=True)
user = ctypes.WinDLL('user32'); b = ctypes.create_unicode_buffer(256)
user.GetForegroundWindow.restype = user.FindWindowW.restype = ctypes.c_void_p; user.GetWindowTextW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int]; user.ShowWindow.argtypes = [ctypes.c_void_p, ctypes.c_int]
front = lambda: (user.GetWindowTextW(user.GetForegroundWindow(), b, 256), b.value)[1]
subprocess.Popen([sys.executable, '-m', 'http.server', '8099', '--bind', '127.0.0.1', '-d', str(here / 'shop')], stderr=subprocess.DEVNULL)
# Windows has its folders ready on a computer in use.
subprocess.run(['explorer', 'shell:Personal']); time.sleep(12); w = front(); print('folder', w); user.PostMessageW(ctypes.c_void_p(user.GetForegroundWindow()), 0x10, None, None); time.sleep(2)
t0 = time.time()
env = os.environ | {'APPDATA': str(home), 'DICTATION_SOUND': wav, 'PATH': str(codex) + ';' + os.environ['PATH'], 'TRY_T0': str(t0), 'TRY_TIMES': str(out.resolve() / 'times.txt')}
p = subprocess.Popen([app, '--quiet'], env=env); time.sleep(6)
subprocess.Popen(['cmd', '/c', 'start', 'msedge', '--start-maximized', 'http://127.0.0.1:8099/index.html']); time.sleep(8)
user.ShowWindow(user.GetForegroundWindow(), 3); time.sleep(1); print('in front', front(), flush=True)
import imageio_ffmpeg
film = subprocess.Popen([imageio_ffmpeg.get_ffmpeg_exe(), '-y', '-loglevel', 'error', '-use_wallclock_as_timestamps', '1', '-f', 'gdigrab', '-framerate', '20', '-i', 'desktop', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '20', '-pix_fmt', 'yuv420p', '-copyts', str(out / 'film.mkv')], stdin=subprocess.PIPE)
time.sleep(2)
for k in (0x12, 0x10, 0x56): user.keybd_event(k, 0, 0, 0); time.sleep(.03)
for k in (0x56, 0x10, 0x12): user.keybd_event(k, 0, 2, 0); time.sleep(.03)
end = time.time() + long + 5; seen = ''; fronts = open(out / 'fronts.txt', 'w', encoding='utf-8')
while time.time() < end and p.poll() is None:
    if front() != seen: seen = b.value; fronts.write('%.3f\t%s\n' % (time.time(), seen))
    time.sleep(.01)
fronts.close(); print('the app is', 'still running' if p.poll() is None else 'gone: %s' % p.returncode)
film.communicate(b'q', timeout=30)
(out / 'standin.log').write_text(log.read_text(encoding='utf-8'), encoding='utf-8')
if (data / 'history.json').exists(): (out / 'history.json').write_text((data / 'history.json').read_text(encoding='utf-8'), encoding='utf-8')
print((out / 'times.txt').read_text(), (out / 'fronts.txt').read_text(encoding='utf-8'), (out / 'words.txt').read_text())
p.kill()
