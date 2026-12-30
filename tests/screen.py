"""Takes a picture of the screen, for looking at what a check saw on a computer that nobody sits at."""
import pathlib, subprocess, sys

WINDOWS = ("Add-Type -AssemblyName System.Windows.Forms,System.Drawing; $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; "
           "$p = New-Object System.Drawing.Bitmap $b.Width, $b.Height; [System.Drawing.Graphics]::FromImage($p).CopyFromScreen(0, 0, 0, 0, $p.Size); $p.Save($args[0])")


def picture(folder, name):
    """Saves it as folder/name.png. Without a folder there is no picture."""
    if not folder: return
    pathlib.Path(folder).mkdir(parents=True, exist_ok=True)
    path = str(pathlib.Path(folder).resolve() / f"{name}.png")
    if sys.platform == "win32": command = ["powershell", "-NoProfile", "-Command", f"& {{ {WINDOWS} }} '{path}'"]
    elif sys.platform == "darwin": command = ["screencapture", "-x", path]
    else: command = ["import", "-window", "root", path]
    subprocess.run(command, check=True)
