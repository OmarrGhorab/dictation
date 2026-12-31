"""Carries the bar of the finished app around with the mouse, as a person would, and checks where it ends up.
On Windows it also types a request to voice control over another app.
Usage: python bar_test.py PROGRAM [FOLDER]   Pictures of what was on the screen go into the folder."""
import importlib.util, json, os, pathlib, subprocess, sys, tempfile, time

if sys.platform == "win32": import on_windows as desk
elif sys.platform == "darwin": import on_macos as desk
else: import on_linux as desk
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from screen import picture

NEAR_EDGE = 28  # the middle of the small bar, from the edge that it is at


def wait(true, what, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        got = true()
        if got: return got
        time.sleep(0.1)
    raise AssertionError(f"waited for {what}")


def close(a, b, by=2): return a and b and abs(a[0] - b[0]) <= by and abs(a[1] - b[1]) <= by


class App:
    def __init__(self, program, pictures):
        self.program, self.pictures = program, pictures
        home = tempfile.mkdtemp()
        self.env = os.environ | {"HOME": home, "APPDATA": home, "XDG_DATA_HOME": home, "XDG_RUNTIME_DIR": home}
        folder = {"win32": "Dictation", "darwin": "Library/Application Support/Dictation"}.get(sys.platform, "dictation")
        self.file = pathlib.Path(home) / folder / "settings.json"
        self.file.parent.mkdir(parents=True)
        self.file.write_text(json.dumps({"welcomed": True, "autostart": False}))
        self.open()

    def open(self):
        self.p = subprocess.Popen([self.program, "--quiet"], env=self.env)
        wait(self.bar, "the bar", 60)
        time.sleep(1)

    def close(self):
        self.p.kill()
        self.p.wait()

    def bar(self):
        if self.p.poll() is not None: raise AssertionError(f"the app closed by itself with {self.p.returncode}")
        return desk.middle_of_bar(self.p.pid)

    def saved(self): return json.loads(self.file.read_text())

    def picture(self, name): picture(self.pictures, name)

    def rests(self):
        """Where the bar is once it stands still."""
        at = [None]
        def still():
            was, at[0] = at[0], self.bar()
            time.sleep(0.2)
            return was == at[0]
        wait(still, "the bar to stop")
        return at[0]

    def carry(self, to, picture=""):
        start = self.bar()
        desk.mouse("move", *start)
        time.sleep(0.5)
        desk.mouse("down", *start)
        time.sleep(0.1)
        for i in range(1, 31):
            desk.mouse("drag", *(round(a + (b - a) * i / 30) for a, b in zip(start, to)))
            time.sleep(0.02)
        time.sleep(0.4)
        if picture: self.picture(picture)
        desk.mouse("up", *to)
        time.sleep(0.4)


def type_a_request(app):
    """Alt+Shift+A opens a field over Notepad. What is asked for in it is done in Notepad, which has the keyboard again after it.
    Voice control is off, as it is at first, and listens to nothing after this either."""
    spec = importlib.util.spec_from_file_location("hands", pathlib.Path(__file__).resolve().parent.parent / "aim" / "on_windows.py")
    hands = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(hands)

    def tap(*names):
        for n in names: hands.key(n)
        for n in reversed(names): hands.key(n, up=True)

    def write(words):
        for c in words: tap("space" if c == " " else c)

    def field(): return desk.window("Dictation request")

    assert not app.saved().get("control"), "voice control is off at first"
    note = hands.open_plain()
    try:
        for word in ("hello", "again"):
            start = time.time()
            tap("alt", "shift", "a")
            wait(lambda: field() and hands.front() == field(), "the field to have the keyboard")
            print(f"The field had the keyboard after {time.time() - start:.2f} s")
            time.sleep(0.4)
            write(f"type {word}")
            time.sleep(0.3)
            app.picture(f"6-request-{word}")
            tap("enter")
            wait(lambda: word in hands.plain_text(note).lower(), f"“{word}” in Notepad")
            there = hands.plain_text(note).lower()
            assert "type" not in there, f"only what was asked for is in Notepad, and not {there!r}"
            wait(lambda: hands.front() == note, "Notepad to have the keyboard again")
        assert app.saved().get("control"), "typing a request switches voice control on"
        # A press elsewhere, or Escape, only closes the field.
        tap("alt", "shift", "a")
        wait(lambda: field() and hands.front() == field(), "the field once more")
        tap("esc")
        wait(lambda: hands.front() == note and not field(), "the field to close")
        print("A request that is typed over Notepad is done there")
    finally:
        hands.close_plain(note)


def main():
    pictures = sys.argv[2] if len(sys.argv) > 2 else ""
    w, h = desk.screen()
    desk.mouse("move", w // 2, h // 3)
    app = App(sys.argv[1], pictures)
    try:
        first = app.rests()
        print(f"The screen is {w} by {h}, and the bar is at {first}")
        assert abs(first[0] - w // 2) <= 2 and h * 0.8 < first[1] < h, "the bar starts in the middle of the lower edge"
        app.picture("1-small")
        desk.mouse("move", *first)
        time.sleep(1)
        app.picture("2-under-the-pointer")

        app.carry((w - 20, round(h * 0.4)), "3-carried")
        desk.mouse("move", w // 2, h // 3)
        side = app.rests()
        assert close(side, (w - NEAR_EDGE, round(h * 0.4)), 4), f"carried to the right edge, it is at {side}"
        assert app.saved()["bar_stands"], "it stands up at the edge"
        app.picture("4-standing")

        app.close()
        app.open()
        again = app.rests()
        assert close(again, side), f"opened again, it is at {again} and not at {side}"

        app.carry((round(w * 0.3), round(h * 0.5)))
        desk.mouse("move", w // 2, h // 3)
        there = app.rests()
        assert close(there, (round(w * 0.3), round(h * 0.5)), 4), f"carried away from the edge, it is at {there}"
        assert not app.saved()["bar_stands"], "it lies down again"
        app.picture("5-lying")
        if sys.platform == "win32": type_a_request(app)
        print("The bar goes where it is carried, and stays there")
    except AssertionError:
        app.picture("failed")
        raise
    finally:
        app.close()


main()
