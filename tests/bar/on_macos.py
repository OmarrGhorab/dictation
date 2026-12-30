"""The hands and eyes of bar_test.py on a Mac. mouse.m does what Python can't."""
import pathlib, subprocess, tempfile

HANDS = pathlib.Path(tempfile.mkdtemp()) / "mouse"
subprocess.run(["clang", "-std=c23", "-fobjc-arc", "-Wall", "-Wextra", "-Werror", str(pathlib.Path(__file__).with_name("mouse.m")), "-o", str(HANDS),
                "-framework", "AppKit", "-framework", "ApplicationServices"], check=True)


def ask(*words): return tuple(map(int, subprocess.run([HANDS, *map(str, words)], capture_output=True, encoding="utf-8", check=True).stdout.split()))
def screen(): return ask("screen")
def mouse(what, x, y): ask(what, x, y)
def middle_of_bar(pid): return ask("bar", pid) or None
def picture(path): subprocess.run(["screencapture", "-x", path])
