"""The hands and eyes of bar_test.py on Linux, with xdotool."""
import re, subprocess


def run(*command): return subprocess.run(command, capture_output=True, encoding="utf-8").stdout
def screen(): return tuple(map(int, run("xdotool", "getdisplaygeometry").split()))


def mouse(what, x, y):
    run("xdotool", "mousemove", str(x), str(y))
    if what in ("down", "up"): run("xdotool", "mouse" + what, "1")


def middle_of_bar(pid):
    # Before its first picture it is hidden, and not in its place yet.
    for window in run("xdotool", "search", "--onlyvisible", "--name", "^Dictation bar$").split():
        x, y, w, h = map(int, re.findall(r"(?:X|Y|WIDTH|HEIGHT)=(-?\d+)", run("xdotool", "getwindowgeometry", "--shell", window)))
        return x + w // 2, y + h // 2
    return None

