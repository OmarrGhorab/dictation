"""The hands and eyes of bar_test.py on Windows."""
import ctypes
from ctypes import wintypes as w

user32 = ctypes.WinDLL("user32")
user32.SetProcessDPIAware()
FLAGS = {"down": 2, "up": 4}


def scale(): return user32.GetDpiForSystem() / 96
def screen(): return round(user32.GetSystemMetrics(0) / scale()), round(user32.GetSystemMetrics(1) / scale())


def mouse(what, x, y):
    user32.SetCursorPos(round(x * scale()), round(y * scale()))
    # Setting the place tells nobody that the mouse moved. A move by nothing does.
    user32.mouse_event(1, 0, 0, 0, 0)
    if what in FLAGS: user32.mouse_event(FLAGS[what], 0, 0, 0, 0)


def window(title):
    """The app's window with this title while it can be seen."""
    found = user32.FindWindowW(None, title)
    return found if found and user32.IsWindowVisible(found) else None


def middle_of_bar(pid):
    window, box = user32.FindWindowW(None, "Dictation bar"), w.RECT()
    if not window or not user32.IsWindowVisible(window): return None
    user32.GetWindowRect(window, ctypes.byref(box))
    return round((box.left + box.right) / 2 / scale()), round((box.top + box.bottom) / 2 / scale())

