"""The hands and eyes of aim_test.py on Windows."""
import ctypes, subprocess, time
from ctypes import wintypes as w

PROGRAMS = {"edge": r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", "chrome": r"C:\Program Files\Google\Chrome\Application\chrome.exe"}
CODES = {"ctrl": 0xA2, "meta": 0x5B, "alt": 0xA4, "shift": 0xA0, "rctrl": 0xA3, "ralt": 0xA5, "esc": 0x1B, "space": 0x20, "enter": 0x0D, "f8": 0x77, "f9": 0x78}
EXTENDED = {0x5B, 0xA3, 0xA5}
TALK, MAIN = ("ctrl", "meta"), "ctrl"
user32 = ctypes.WinDLL("user32")
app = None  # aim_test.py sets it


class Mouse(ctypes.Structure):
    _fields_ = [("dx", w.LONG), ("dy", w.LONG), ("data", w.DWORD), ("flags", w.DWORD), ("time", w.DWORD), ("extra", ctypes.c_size_t)]


class Key(ctypes.Structure):
    _fields_ = [("vk", w.WORD), ("scan", w.WORD), ("flags", w.DWORD), ("time", w.DWORD), ("extra", ctypes.c_size_t)]


class Either(ctypes.Union):
    _fields_ = [("mouse", Mouse), ("key", Key)]


class Input(ctypes.Structure):
    _fields_ = [("kind", w.DWORD), ("u", Either)]


def send(kind, **parts):
    i = Input(kind)
    if kind: i.u.key = Key(**parts)
    else: i.u.mouse = Mouse(**parts)
    user32.SendInput(1, ctypes.byref(i), ctypes.sizeof(i))


def key(name, up=False):
    vk = CODES.get(name) or ord(name.upper())
    send(1, vk=vk, scan=user32.MapVirtualKeyW(vk, 0), flags=(2 if up else 0) | (1 if vk in EXTENDED else 0))
    time.sleep(0.02)


def click_page(window):
    box = w.RECT()
    user32.GetWindowRect(window, ctypes.byref(box))
    user32.SetCursorPos(box.right - 200, box.bottom - 60)
    for flags in (2, 4):
        send(0, flags=flags)
        time.sleep(0.02)


def front(): return user32.GetForegroundWindow()


def window_of(program):
    """The window a program shows, or None until there is one."""
    found = []

    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def look(window, _):
        pid = w.DWORD()
        user32.GetWindowThreadProcessId(window, ctypes.byref(pid))
        if pid.value == program.pid and user32.IsWindowVisible(window) and user32.GetWindowTextLengthW(window): found.append(window)
        return True

    user32.EnumWindows(look, 0)
    return found[0] if found else None


def bring_front(window):
    send(0)
    user32.SetForegroundWindow(window)
    time.sleep(0.4)


def clipboard(): return subprocess.run(["powershell", "-NoProfile", "-Command", "Get-Clipboard -Raw"], capture_output=True, encoding="utf-8").stdout.strip()
def fold(window): user32.ShowWindow(window, 6)
def unfold(window): user32.ShowWindow(window, 9)
def is_folded(window): return bool(user32.IsIconic(window))
def stop(program): subprocess.run(["taskkill", "/F", "/T", "/PID", str(program.pid)], capture_output=True)


def open_plain():
    """Windows' own text box, in Notepad."""
    subprocess.Popen(["notepad.exe"])
    for _ in range(100):
        window = user32.FindWindowW("Notepad", None)
        if window:
            bring_front(window)
            return window
        time.sleep(0.1)
    raise AssertionError("Notepad did not open")


def plain_text(window):
    edit = user32.FindWindowExW(window, None, "Edit", None) or user32.FindWindowExW(window, None, "RichEditD2DPT", None)
    text = ctypes.create_unicode_buffer(200)
    user32.SendMessageW(w.HWND(edit), 0x0D, w.WPARAM(200), ctypes.byref(text))
    return text.value.replace("\r\n", "\n")


def close_plain(window):
    pid = w.DWORD()
    user32.GetWindowThreadProcessId(window, ctypes.byref(pid))
    subprocess.run(["taskkill", "/F", "/PID", str(pid.value)], capture_output=True)
