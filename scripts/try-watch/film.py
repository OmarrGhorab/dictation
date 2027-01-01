import ctypes, os, traceback, subprocess, sys, threading, time, pathlib
import imageio_ffmpeg
user, gdi = ctypes.windll.user32, ctypes.windll.gdi32
user.SetProcessDPIAware()
out = pathlib.Path('seen'); out.mkdir(exist_ok=True)
user.SetCursorPos(1500, 900)
film = subprocess.Popen([imageio_ffmpeg.get_ffmpeg_exe(), '-y', '-loglevel', 'error', '-use_wallclock_as_timestamps', '1', '-f', 'gdigrab', '-framerate', '30', '-i', 'desktop', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '20', '-pix_fmt', 'yuv420p', str(out / 'film.mkv')], stdin=subprocess.PIPE)
class R(ctypes.Structure): _fields_ = [('l', ctypes.c_long), ('t', ctypes.c_long), ('r', ctypes.c_long), ('b', ctypes.c_long)]
def press_stop():
    while not (out / 'stop.txt').exists(): time.sleep(.05)
    time.sleep(4)
    user.FindWindowW.restype = ctypes.c_void_p
    w = user.FindWindowW(None, 'Agent bar'); r = R(); user.GetWindowRect(ctypes.c_void_p(w), ctypes.byref(r))
    from PIL import ImageGrab
    shot = ImageGrab.grab(bbox=(r.l, r.t, r.r, r.b)); shot.save(out / 'bar.png')
    print('bar', r.l, r.t, r.r, r.b, flush=True)
    # The stop button is the white dot at the right end of the dark pill.
    best = (0, 0)
    for v in range(0, shot.height, 2):
        dark = [u for u in range(shot.width) if max(shot.getpixel((u, v))[:3]) < 60]
        if len(dark) > 60: best = max(best, (dark[-1], v))
    rows = [v for v in range(shot.height) if sum(max(shot.getpixel((u, v))[:3]) < 60 for u in range(shot.width)) > 60]
    x, y = r.l + best[0] - 14, r.t + (rows[0] + rows[-1]) // 2 if rows else 0
    print('stop at', x, y, 'style', hex(user.GetWindowLongW(ctypes.c_void_p(w), -20) & 0xffffffff), flush=True)
    user.SetCursorPos(x, y); time.sleep(.3)
    print('style', hex(user.GetWindowLongW(ctypes.c_void_p(w), -20) & 0xffffffff), flush=True)
    user.mouse_event(2, 0, 0, 0, 0); time.sleep(.05); user.mouse_event(4, 0, 0, 0, 0)
threading.Thread(target=press_stop, daemon=True).start()
env = dict(os.environ, HARNESS_FILMED='1')
p = subprocess.Popen(['node', 'scripts/try-watch/show.mjs'], env=env)
code = 1
try: code = p.wait(200)
except subprocess.TimeoutExpired: p.kill(); print('too long')
film.communicate(b'q', timeout=30)
sys.exit(code)
