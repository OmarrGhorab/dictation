"""The hands and eyes of aim_test.py on a Mac. The program under test presses the keys, because Python can't."""
import pathlib, subprocess, tempfile, time

PROGRAMS = {"edge": "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge", "chrome": "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
CODES = dict(zip("asdfhgzxcv", range(10))) | {"b": 11, "q": 12, "w": 13, "e": 14, "r": 15, "y": 16, "t": 17, "o": 31, "u": 32, "i": 34, "p": 35, "l": 37, "j": 38, "k": 40, "n": 45, "m": 46,
         "ctrl": 59, "alt": 58, "shift": 56, "meta": 55, "rctrl": 62, "ralt": 61, "esc": 53, "space": 49, "f8": 100, "f9": 101}
# Control+Option is what the app starts with here, and Command is in most other shortcuts.
TALK, MAIN = ("ctrl", "alt"), "meta"
app = None  # aim_test.py sets it


def key(name, up=False):
    app.do(f"key {CODES[name]} {0 if up else 1}")
    time.sleep(0.02)


def click_page(window):
    right, bottom = map(int, app.do(f"frame {window}").split()[1:])
    app.do(f"click {right - 200} {bottom - 60}")


# A window is known by its program here.
def front(): return int(app.do("front").split()[1])
def window_of(program): return program.pid
def bring_front(window): app.do(f"raise {window}"); time.sleep(0.4)
def clipboard(): return subprocess.run(["pbpaste"], capture_output=True, encoding="utf-8").stdout.strip()
def fold(window): app.do(f"fold {window} 1")
def unfold(window): app.do(f"fold {window} 0"); bring_front(window)
def is_folded(window): return app.do(f"folded {window}") == "folded 1"
def stop(program): program.kill()


def open_plain():
    """The Mac's own text box, in TextEdit."""
    note = pathlib.Path(tempfile.mkdtemp()) / "note.txt"
    note.write_text("")
    subprocess.run(["open", "-a", "TextEdit", str(note)], check=True)
    for _ in range(100):
        pid = subprocess.run(["pgrep", "-x", "TextEdit"], capture_output=True, encoding="utf-8").stdout.split()
        if pid and front() == int(pid[0]): return int(pid[0])
        time.sleep(0.1)
    raise AssertionError("TextEdit did not open")


def plain_text(window): return app.do(f"value {window}")[6:].strip()
def close_plain(window): subprocess.run(["kill", "-9", str(window)])
