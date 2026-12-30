import pathlib, subprocess, sys, time
sys.path.insert(0, "tests")
import screen
subprocess.Popen(["explorer", "C:\\"]); subprocess.Popen(["notepad", "README.md"]); time.sleep(4)
def show(name, *args, wait=4.0, frames=1):
    p = subprocess.Popen(["look.exe", *args]); time.sleep(wait)
    for i in range(frames): screen.picture("seen", name if frames == 1 else f"{name}-{i}")
    p.kill(); p.wait(); time.sleep(.4)
for a in ["rest", "hears-more", "thinks", "press", "drag", "yours", "asking", "done", "shows", "answer", "writing"]: show(a, a)
show("page", "page", "said", wait=6); show("page-busy", "page", "press", "dark", wait=6); show("page-ideas", "page", wait=6)
