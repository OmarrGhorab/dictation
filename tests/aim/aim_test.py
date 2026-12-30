"""Checks on a real desktop, with a real browser, that words land in the box where dictation started,
and that the keys to talk don't bother other apps. Usage: python aim_test.py <program> edge|chrome [check ...]
The program is windows.c or macos.m, compiled. What each system does its own way is in on_windows.py and on_macos.py.
When a check fails, a picture of the screen goes into the folder that the environment names in PICTURES."""
import html, json, os, pathlib, queue, subprocess, sys, tempfile, threading, time, urllib.request

if sys.platform == "win32": import on_windows as desk
else: import on_macos as desk
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from screen import picture

PAGE = (pathlib.Path(__file__).resolve().parent / "box.html").as_uri()
WORDS = "Hello from far away, this is a test."
MODS = {"ctrl": 1, "alt": 2, "shift": 4, "meta": 8}
HOLD, HANDS_FREE, PASTE, LANGUAGE, CANCEL, OPEN = range(6)
VK_ESC, VK_SPACE, VK_F9, VK_RCTRL, VK_RALT = 0x1B, 0x20, 0x78, 0xA3, 0xA5
KEY_DOWN, KEY_UP, TYPED, CHORD_PART, CHORD = 1, 2, 10, 11, 12
TALK = sum(MODS[m] for m in desk.TALK)
key, front = desk.key, desk.front


def tap(*names):
    for n in names: key(n)
    for n in reversed(names): key(n, up=True)


def wait(true, what, seconds=8):
    end = time.time() + seconds
    while time.time() < end:
        got = true()
        if got: return got
        time.sleep(0.03)
    raise AssertionError("waited for " + what)


def equal(got, wanted, what):
    if got != wanted: raise AssertionError(f"{what}: wanted {wanted!r}, got {got!r}")


class App:
    """The app's layer over the system."""

    def __init__(self, exe):
        self.p = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, encoding="utf-8", bufsize=1)
        self.lines, self.events, self.lock = queue.Queue(), [], ""
        threading.Thread(target=self.read, daemon=True).start()
        self.answer("ready")

    def read(self):
        for line in self.p.stdout:
            line = line.rstrip()
            if line.startswith("event "): self.events.append(tuple(map(int, line.split()[1:])))
            else: self.lines.put(line)

    def answer(self, last="done"):
        out = []
        while not out or out[-1] != last: out.append(self.lines.get(timeout=10))
        return out[0]

    def do(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()
        return self.answer()

    def event(self, kind, seconds=8):
        found = wait(lambda: [e for e in self.events if e[0] == kind], f"event {kind}, got {self.events}", seconds)[0]
        self.events.remove(found)
        return found[1:]

    def aim(self):
        self.events.clear()
        self.do("aim")
        wait(lambda: self.do("state").split("app=")[1], "a box to lock onto: " + self.do("focus"), 4)
        self.lock = self.do("lock")

    def away(self):
        try: wait(lambda: "away=1" in self.do("state"), "the app to notice that the person left")
        except AssertionError as e: raise AssertionError(f"{e}: {self.do('state')} {self.do('focus')}")

    def insert(self, text=WORDS):
        start = time.time()
        self.do("insert " + text.replace("\n", "|"))
        how = self.event(TYPED)[0]
        return ["typed", "no box", "box gone"][how], time.time() - start


class Browser:
    def __init__(self, name):
        self.port = 9300
        self.p = subprocess.Popen([desk.PROGRAMS[name], "--user-data-dir=" + tempfile.mkdtemp(), f"--remote-debugging-port={self.port}", "--no-first-run",
                                   "--no-default-browser-check", "--use-mock-keychain", "--disable-features=msEdgeWelcomePage", "--window-size=1000,700", "--window-position=20,20", PAGE + "?focus=input"], stderr=subprocess.DEVNULL)
        wait(self.up, "the browser", 40)
        # A window doesn't always open in front, and the keys and the app go by what is there.
        window = wait(lambda: desk.window_of(self.p), "the browser's window", 20)
        desk.bring_front(window)
        wait(lambda: front() == window, "the browser to be in front")

    def call(self, path, method="GET"):
        return urllib.request.urlopen(urllib.request.Request(f"http://127.0.0.1:{self.port}{path}", method=method)).read().decode()

    def up(self):
        try: return self.pages()
        except OSError: return None

    def pages(self):
        return {t["id"]: t for t in json.loads(self.call("/json")) if t["type"] == "page"}

    def open(self, box):
        tab = json.loads(self.call(f"/json/new?{PAGE}?focus={box}".replace("&", "%26"), "PUT"))["id"]
        wait(lambda: self.pages()[tab]["title"].startswith("["), "the page")
        time.sleep(0.4)
        return tab

    def show(self, tab):
        self.call("/json/activate/" + tab)
        time.sleep(0.4)

    def close(self, *tabs):
        for tab in tabs: self.call("/json/close/" + tab)

    def read(self, tab):
        got = json.loads(html.unescape(self.pages()[tab]["title"]))
        return dict(zip(["input", "textarea", "editable", "textbox", "combo", "stray", "ctrl"], got))

    def expect(self, tab, **wanted):
        full = {"input": "", "textarea": "", "editable": "", "textbox": "", "combo": "", "stray": 0, "ctrl": 0} | wanted
        try: wait(lambda: self.read(tab) == full, "the page", 2)
        except AssertionError: equal(self.read(tab), full, "in the page")


def check_just_opened(app, b):
    """The first words in a browser that has just opened. It describes its page only once somebody has asked for it."""
    start, other = b.open("input"), b.open("textarea")
    b.show(start)
    app.aim()
    b.show(other)
    app.away()
    equal(app.insert()[0], "typed", "in a browser that has just opened")
    b.expect(start, input=WORDS)
    b.expect(other)
    b.close(start, other)


def check_focus(app, b):
    """What counts as a box."""
    wait(lambda: "takes=2" in app.do("focus"), "the browser to describe its page")
    for box, takes in dict(input=1, textarea=1, editable=1, textbox=1, combo=1, fixed=0, button=0, select=0, link=0, nowhere=0).items():
        tab = b.open(box)
        said = app.do("focus")
        equal(f"takes={2 if takes else 0}" in said, True, f"{box}: {said}")
        b.close(tab)


def check_other_tab(app, b):
    """The words go to the tab where dictation started, and the person stays where they are."""
    for box in ("input", "textarea", "editable", "textbox", "combo"):
        start, other = b.open(box), b.open("textarea")
        b.show(start)
        app.aim()
        b.show(other)
        app.away()
        how, took = app.insert()
        print(f"    {box}: {how} in {took:.2f} s")
        equal(how, "typed", box)
        b.expect(start, **{box: WORDS})
        b.expect(other)
        tap("k")
        b.expect(other, textarea="k")
        b.close(start, other)


def check_same_box(app, b):
    tab = b.open("textarea")
    app.aim()
    equal(app.insert("One\nTwo")[0], "typed", "two lines")
    b.expect(tab, textarea="One\nTwo")
    b.close(tab)


def check_later_box(app, b):
    """Nothing was clicked when the person began to talk: the first box they click gets the words."""
    nowhere = b.open("button")
    app.events.clear()
    app.do("aim")
    time.sleep(0.4)
    box, other = b.open("input"), None
    wait(lambda: app.do("state").split("app=")[1], "the box to be noticed")
    other = b.open("textarea")
    equal(app.insert()[0], "typed", "the box clicked first")
    b.expect(box, input=WORDS)
    b.expect(other)
    b.expect(nowhere)
    b.close(nowhere, box, other)


def check_nowhere(app, b):
    """No box at all: nothing is typed, because the page would take the letters for shortcuts."""
    tab = b.open("button")
    app.events.clear()
    app.do("aim")
    equal(app.insert()[0], "no box", "without a box")
    b.expect(tab)
    equal(desk.clipboard(), WORDS, "on the clipboard")
    b.close(tab)


def check_closed(app, b):
    start, other = b.open("input"), b.open("textarea")
    b.show(start)
    app.aim()
    b.close(start)
    b.show(other)
    how, took = app.insert("Closed.")
    print(f"    {took:.2f} s")
    equal(how, "box gone", "a closed tab")
    b.expect(other)
    equal(desk.clipboard(), "Closed.", "on the clipboard")
    b.close(other)


def check_moved_on(app, b):
    """The box is still there, but the page shows something else now, such as another conversation."""
    start, other = b.open("input&moves"), b.open("textarea")
    b.show(start)
    app.aim()
    tap("f8")
    b.show(other)
    app.away()
    equal(app.insert("For someone else")[0], "box gone", "another conversation")
    b.expect(start)
    b.expect(other)
    equal(desk.clipboard(), "For someone else", "on the clipboard")
    tap("k")
    b.expect(other, textarea="k")
    b.close(start, other)


def check_address_bar(app, b):
    """The person is in the same tab, but typing an address. That is where they go on typing, from the first key."""
    for _ in range(3):
        tab = b.open("input")
        app.aim()
        tap(desk.MAIN, "l")
        app.away()
        how, took = app.insert()
        tap("z")
        print(f"    address bar: {how} in {took:.2f} s")
        equal(how, "typed", "from the address bar")
        time.sleep(0.3)
        b.expect(tab, input=WORDS)
        b.close(tab)


def check_folded(app, b):
    """A window that was put away comes back for a moment, and goes away again."""
    tab = b.open("input")
    window = front()
    app.aim()
    desk.fold(window)
    app.away()
    how, took = app.insert()
    print(f"    {took:.2f} s")
    equal(how, "typed", "a minimized window")
    b.expect(tab, input=WORDS)
    wait(lambda: desk.is_folded(window), "the window to be put away again", 2)
    desk.unfold(window)
    wait(lambda: front() == window, "the window to be back")
    b.close(tab)


def check_other_window(app, b):
    """Two windows: a page in the back gets the words, and so does one of the system's own text boxes."""
    tab = b.open("input")
    browser = front()
    app.aim()
    plain = desk.open_plain()
    time.sleep(0.6)
    app.away()
    how, took = app.insert()
    print(f"    page: {how} in {took:.2f} s")
    equal(how, "typed", "a page behind another window")
    b.expect(tab, input=WORDS)
    equal(front(), plain, "the window in front")
    app.aim()
    desk.bring_front(browser)
    app.away()
    how, took = app.insert("Dear diary\nDone")
    print(f"    plain: {how} in {took:.2f} s")
    equal(how, "typed", "a plain box behind a page")
    equal(front(), browser, "the window in front")
    equal(desk.plain_text(plain).replace("\n", " "), "Dear diary Done", "in the plain box")
    b.expect(tab, input=WORDS)
    desk.close_plain(plain)
    b.close(tab)


def check_typing_meanwhile(app, b):
    """What the person types while the words go elsewhere stays in their box, whole and in order."""
    start, other = b.open("input"), b.open("textarea")
    b.show(start)
    app.aim()
    b.show(other)
    app.do("insert " + WORDS)
    for c in "abcdefghijklmnop": tap(c)
    equal(app.event(TYPED)[0], 0, "typed")
    b.expect(start, input=WORDS)
    b.expect(other, textarea="abcdefghijklmnop")
    b.close(start, other)


def check_talk_keys(app, b):
    """Holding the keys to talk must not turn clicks into Ctrl+clicks, and typing goes on as if it was not held."""
    tab = b.open("textarea")
    app.do(f"chord {HOLD} {TALK} 0")
    app.do(f"chord {CANCEL} 0 {VK_ESC}")
    app.events.clear()
    for k in desk.TALK: key(k)
    equal(app.event(KEY_DOWN), (HOLD, 0), "the keys to talk")
    desk.click_page(front())
    time.sleep(0.8)
    equal(app.events, [], "a click changes nothing")
    tap("esc")
    equal(app.event(KEY_DOWN), (CANCEL, 0), "Cancel while the keys are held")
    for k in reversed(desk.TALK): key(k, up=True)
    equal(app.event(KEY_UP), (HOLD, 0), "letting go")
    equal(app.do("held"), "held 0", "keys held")
    b.expect(tab)
    b.close(tab)
    # Pressed at once with another key, it is somebody else's shortcut.
    tab = b.open("textarea")
    app.do(f"chord {HOLD} {MODS[desk.MAIN]} 0")
    tap("a", "b")
    app.events.clear()
    tap(desk.MAIN, "a")
    equal(app.event(KEY_DOWN), (HOLD, 0), "the key alone")
    equal(app.event(KEY_UP), (HOLD, 1), "with A it is not for talking")
    tap("c")
    b.expect(tab, textarea="c")
    b.close(tab)
    app.do(f"chord {HOLD} {TALK} 0")


def check_other_chords(app, b):
    tab = b.open("textarea")
    app.do(f"chord {LANGUAGE} {MODS['ctrl'] | MODS['alt']} {ord('L')}")
    app.do(f"chord {HOLD} 0 {VK_RCTRL}")
    app.events.clear()
    tap("ctrl", "alt", "l")
    equal(app.event(KEY_DOWN), (LANGUAGE, 0), "Ctrl+Alt+L")
    equal(app.events, [], "only that")
    key("rctrl")
    equal(app.event(KEY_DOWN), (HOLD, 0), "right Ctrl")
    key("rctrl", up=True)
    equal(app.event(KEY_UP), (HOLD, 0), "right Ctrl up")
    app.do(f"chord {HOLD} 0 {VK_F9}")
    key("f9"), key("f9")
    equal(app.event(KEY_DOWN), (HOLD, 0), "F9")
    key("f9", up=True)
    equal(app.event(KEY_UP), (HOLD, 0), "F9 up")
    equal(app.events, [], "nothing twice")
    tap("x")
    b.expect(tab, textarea="x")
    app.do(f"chord {HOLD} {TALK} 0")
    app.do(f"chord {LANGUAGE} 0 0")
    b.close(tab)


def check_one_key(app, b):
    """A key that is a shortcut by itself types nothing, and all the others still do."""
    tab = b.open("textarea")
    app.do(f"chord {HOLD} 0 {ord('K')}")
    app.do(f"chord {LANGUAGE} 0 {ord('J')}")
    app.events.clear()
    key("k"), key("k")
    equal(app.event(KEY_DOWN), (HOLD, 0), "K")
    tap("x")
    key("k", up=True)
    equal(app.event(KEY_UP), (HOLD, 0), "K up")
    tap("j")
    equal(app.event(KEY_DOWN), (LANGUAGE, 0), "J")
    tap("shift", "y")
    time.sleep(0.3)
    equal(app.events, [], "nothing twice")
    app.do(f"chord {HOLD} {TALK} 0")
    app.do(f"chord {LANGUAGE} 0 0")
    tap("k")
    b.expect(tab, textarea="xYk")
    b.close(tab)


def check_tapped_modifier(app, b):
    """A modifier alone does its work when it is let go, unless it was part of something else."""
    tab, window = b.open("textarea"), front()
    app.do(f"chord {HOLD} 0 0")
    for name in ("ctrl", "alt", "meta", "rctrl"):
        app.do(f"chord {LANGUAGE} " + (f"0 {VK_RCTRL}" if name == "rctrl" else f"{MODS[name]} 0"))
        app.events.clear()
        tap(name)
        equal(app.event(KEY_DOWN), (LANGUAGE, 0), name)
        time.sleep(1) # Control twice in a row makes a Mac ask about its own dictation, and that takes the keys
        key(name), time.sleep(0.6), key(name, up=True)
        time.sleep(0.2)
        equal(app.events, [], name + " held longer")
        equal(front(), window, "the window in front")
        equal(app.do("held"), "held 0", "keys held")
    app.do(f"chord {LANGUAGE} {MODS[desk.MAIN]} 0")
    tap("a", "b")
    tap(desk.MAIN, "a")
    tap("c")
    equal(app.events, [], "with A it is no tap")
    b.expect(tab, textarea="c")
    key(desk.MAIN), desk.click_page(window), key(desk.MAIN, up=True)
    time.sleep(0.2)
    equal(app.events, [], "with a click it is no tap")
    # Held to talk, a click soon after it takes it back too.
    app.do(f"chord {LANGUAGE} 0 0")
    app.do(f"chord {HOLD} {MODS[desk.MAIN]} 0")
    key(desk.MAIN), desk.click_page(window), key(desk.MAIN, up=True)
    equal((app.event(KEY_DOWN), app.event(KEY_UP)), ((HOLD, 0), (HOLD, 1)), "held to talk, with a click")
    app.do(f"chord {HOLD} {TALK} 0")
    b.close(tab)


def check_recording(app, b):
    """The keys of a new shortcut go nowhere but to Settings."""
    tab = b.open("textarea")
    for keys, chord in [(("ctrl", "shift", "k"), (MODS["ctrl"] | MODS["shift"], ord("K"))), (("ctrl", "meta"), (MODS["ctrl"] | MODS["meta"], 0)), (("ralt",), (0, VK_RALT)),
                        (("meta", "space"), (MODS["meta"], VK_SPACE)), (("f9",), (0, VK_F9)), (("k",), (0, ord("K"))), (("alt",), (MODS["alt"], 0))]:
        app.events.clear()
        app.do("record 1")
        tap(*keys)
        equal(app.event(CHORD), chord, "+".join(keys))
        equal(app.do("held"), "held 0", "keys held")
    app.do("record 0")
    time.sleep(0.3)
    tap("y")
    b.expect(tab, textarea="y")
    b.close(tab)


def main():
    app = desk.app = App(sys.argv[1])
    browser, failed = Browser(sys.argv[2]), 0
    checks = [(n, f) for n, f in globals().items() if n.startswith("check_") and (len(sys.argv) < 4 or n in sys.argv[3:])]
    for name, check in checks:
        start = time.time()
        try:
            check(app, browser)
            print(f"ok      {name} ({time.time() - start:.1f} s)", flush=True)
        except Exception as e:
            failed += 1
            print(f"FAILED  {name}: {type(e).__name__} {e}", flush=True)
            picture(os.environ.get("PICTURES"), f"{sys.argv[2]} {name}")
            for k in ("ctrl", "meta", "alt", "shift", "rctrl", "ralt"): key(k, up=True)
            app.do("record 0")
            print("       ", app.lock)
            print("       ", app.do("focus"))
            for t in browser.pages().values(): print("       ", t["url"][-20:], t["title"])
    desk.stop(browser.p)
    app.p.kill()
    print(f"{len(checks) - failed} passed, {failed} failed")
    sys.exit(failed > 0)


main()
