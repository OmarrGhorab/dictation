import ctypes, os, subprocess, sys, threading, time, pathlib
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
    y = (r.t + r.b) // 2 - 6; dc = user.GetDC(None); x = r.r - 1
    while x > r.l and gdi.GetPixel(dc, x, y) != 0xFFFFFF: x -= 1
    # the page behind is white too, so look for the button inside of the dark pill
    dark = [i for i in range(r.l, r.r) if (lambda c: (c & 255) < 70 and (c >> 8 & 255) < 70 and (c >> 16) < 90)(gdi.GetPixel(dc, i, y))]
    x = dark[-1] - 14 if dark else 0
    print('stop at', x, y, 'bar', r.l, r.t, r.r, r.b, 'style', hex(user.GetWindowLongW(ctypes.c_void_p(w), -20) & 0xffffffff), flush=True)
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
