# Tries voice control on a real Windows desktop: Notepad, the browser, scrolling, playing, the window you type in, and
# commands spoken by the computer's own voice.
# Usage: scripts/try-control.ps1 -Program dist\voice-control\voice-control.exe -Out dist\pictures
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Out
)
$ErrorActionPreference = "Stop"
$Program = (Resolve-Path $Program).Path
New-Item -ItemType Directory $Out -Force | Out-Null
$Out = (Resolve-Path $Out).Path
$script:failed = 0

Add-Type -AssemblyName System.Windows.Forms, System.Drawing, System.Speech
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr up, IntPtr after, string kind, string title);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr w, int what, IntPtr n, StringBuilder s);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, int flags, IntPtr extra);
  public static void RightCtrl(bool down) { keybd_event(0xA3, 0x1D, 1 | (down ? 0 : 2), IntPtr.Zero); }
  public static void Tap(byte key) { keybd_event(key, 0, 0, IntPtr.Zero); keybd_event(key, 0, 2, IntPtr.Zero); }
  public static string Front() { var s = new StringBuilder(512); GetWindowText(GetForegroundWindow(), s, 512); return s.ToString(); }
  public static string Notepad() { // what stands in the first Notepad
    var up = FindWindowEx(IntPtr.Zero, IntPtr.Zero, "Notepad", null); var s = new StringBuilder(65536);
    SendMessage(FindWindowEx(up, IntPtr.Zero, "Edit", null), 0x000D, (IntPtr)s.Capacity, s); return s.ToString();
  }
}
"@
[Win]::SetProcessDPIAware() | Out-Null

function Picture($name) {
    $size = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $b = New-Object System.Drawing.Bitmap $size.Width, $size.Height
    [System.Drawing.Graphics]::FromImage($b).CopyFromScreen(0, 0, 0, 0, $b.Size)
    $b.Save("$Out\$name.png")
    $b.Dispose()
}

# Runs commands one after another, and prints what came of each.
function Say($name, [string[]]$words) {
    Write-Host "== $name"
    & $Program --do @words | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
    if ($LASTEXITCODE -ne 0) { Write-Host "::error::$name didn't work"; $script:failed++ }
    Picture $name
}

function Expect($what, $yes) {
    if ($yes) { Write-Host "   ok: $what" } else { Write-Host "::error::Expected: $what"; $script:failed++ }
}

function WaitFront($part) {
    for ($i = 0; $i -lt 600 -and [Win]::Front() -notlike "*$part*"; $i++) { Start-Sleep -Milliseconds 50 }
    [Win]::Front() -like "*$part*"
}

# Makes a recording of a command, the way a microphone gives it, and returns "hear: <file>" for the program.
$voice = New-Object System.Speech.Synthesis.SpeechSynthesizer
$format = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo 16000, Sixteen, Mono
function Spoken($words) {
    $file = "$env:TEMP\$($words.Replace(' ', '-')).wav"
    if (-not (Test-Path $file)) {
        $voice.SetOutputToWaveFile($file, $format)
        $voice.SpeakSsml("<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='en-US'><break time='300ms'/>$words<break time='100ms'/></speak>")
        $voice.SetOutputToNull()
    }
    "hear: $file"
}

# A browser that was never opened shows its welcome in front of everything.
New-Item HKLM:\SOFTWARE\Policies\Microsoft\Edge -Force | New-ItemProperty -Name HideFirstRunExperience -Value 1 -PropertyType DWord -Force | Out-Null

# ---- Programs and typing ----

Say "notepad" "open notepad", "until: Notepad", "type Hello there, how are you?"
Expect "Notepad has the words" ([Win]::Notepad() -like "*Hello there, how are you?*")
Say "notepad-again" "open notepad", "until: Notepad"
Expect "a second 'open' uses the same Notepad" (@(Get-Process notepad).Count -eq 1)
Say "settings-and-calculator" "open the calculator", "until: Calculator"

# ---- A page that says what happens to it ----

$page = "$env:TEMP\try-control.html"
@'
<!doctype html><title>page</title><body style="height:9000px;font:24px sans-serif">A long page<audio id=a loop></audio><script>
const n = 44100 * 8, b = new DataView(new ArrayBuffer(44 + n * 2)), t = (o, s) => [...s].forEach((c, i) => b.setUint8(o + i, c.charCodeAt()));
t(0, 'RIFF'); b.setUint32(4, 36 + n * 2, true); t(8, 'WAVEfmt '); b.setUint32(16, 16, true); b.setUint16(20, 1, true); b.setUint16(22, 1, true);
b.setUint32(24, 44100, true); b.setUint32(28, 88200, true); b.setUint16(32, 2, true); b.setUint16(34, 16, true); t(36, 'data'); b.setUint32(40, n * 2, true);
for (let i = 0; i < n; i++) b.setInt16(44 + i * 2, 3000 * Math.sin(i / 20), true);
a.src = URL.createObjectURL(new Blob([b.buffer], { type: 'audio/wav' })); a.play().catch(e => console.log(e));
setInterval(() => document.title = 'y=' + (scrollY === 0 ? 'top' : scrollY > document.body.scrollHeight - innerHeight - 50 ? 'end' : scrollY > 300 ? 'down' : 'little')
  + ' sound=' + (a.paused ? 'paused' : 'playing') + ' full=' + (innerHeight === screen.height ? 'yes' : 'no'), 100);
</script>
'@ | Set-Content $page
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
$chrome = "$env:ProgramFiles\Google\Chrome\Application\chrome.exe"

foreach ($b in @("chrome", $chrome), @("edge", $edge)) {
    $name, $path = $b
    if (-not (Test-Path $path)) { Write-Host "No $name here"; continue }
    $run = Start-Process $path "--user-data-dir=$env:TEMP\try-$name", "--no-first-run", "--no-default-browser-check", "--autoplay-policy=no-user-gesture-required", "file:///$($page.Replace('\','/'))" -PassThru
    Expect "$name shows the page" (WaitFront "y=top")
    [Win]::SetCursorPos(2, 2) | Out-Null
    Say "$name-scroll-pointer-elsewhere" "scroll down", "until: y=down", "scroll up", "until: y=top"
    [Win]::SetCursorPos(500, 500) | Out-Null
    Say "$name-scroll" "scroll down", "until: y=down", "scroll to the bottom", "until: y=end", "scroll to the top", "until: y=top"
    Say "$name-full-screen" "full screen", "until: full=yes", "exit full screen", "until: full=no"
    Say "$name-sound" "pause", "until: sound=paused", "play", "until: sound=playing"
    Say "$name-tabs" "new tab", "until: ew", "previous tab", "until: y=", "next tab", "until: ew", "close this tab", "until: y="
    Say "$name-spoken" (Spoken "scroll down"), "until: y=down", (Spoken "scroll to the top"), "until: y=top", (Spoken "pause the video"), "until: sound=paused", (Spoken "new tab"), "until: ew", (Spoken "previous tab"), "until: y="
    Get-Process $name.Replace("edge", "msedge") -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep 1
}

# ---- YouTube in the browser Windows opens by itself ----

Say "youtube" "open youtube", "until: YouTube", "search for minecraft redstone", "until: minecraft redstone", "make that stop motion", "until: stop motion", "go back", "until: minecraft redstone", "go forward", "until: stop motion"
Say "google" "search google for blue whales", "until: blue whales", "make that red pandas", "until: red pandas"
# Asked for by its address while YouTube is in front, and a search in a tab of its own, with the one before still there.
Say "google-by-address" "open youtube", "until: YouTube", "search google.com", "until: Google", "search for blue whales", "until: blue whales", "search for green turtles in a new tab", "until: green turtles", "previous tab", "until: blue whales", "open google in new tab", "until: Google"

Say "youtube-spoken" (Spoken "open youtube"), "until: YouTube", (Spoken "search for minecraft redstone"), "until: minecraft redstone", (Spoken "actually, make that stop motion"), "until: stop motion"

# ---- The window, used the way a person does ----

Write-Host "== window"
$app = Start-Process $Program -PassThru
Expect "the window opens in front" (WaitFront "Voice control")
Start-Sleep 1
Picture "window"
[System.Windows.Forms.SendKeys]::SendWait("search for green turtles{ENTER}")
Start-Sleep 4
Expect "the window has the keyboard again" ([Win]::Front() -eq "Voice control")
$titles = (Get-Process msedge | Where-Object MainWindowTitle).MainWindowTitle
Expect "the browser went to the page: $titles" ($titles -like "*green turtles*")
Picture "window-after-search"
[System.Windows.Forms.SendKeys]::SendWait("open notepad{ENTER}")
Start-Sleep 3
$before = [Win]::Notepad().Length
[System.Windows.Forms.SendKeys]::SendWait("type $('This is a long line. ' * 60){ENTER}")
Start-Sleep -Milliseconds 120
[System.Windows.Forms.SendKeys]::SendWait("{ESC}")
Start-Sleep 1
Picture "window-after-esc"
$written = [Win]::Notepad().Length - $before
Write-Host "   Esc stopped it after $written letters"
Expect "Esc stops typing in the middle" ($written -gt 0 -and $written -lt 1200)
$app.CloseMainWindow() | Out-Null
Expect "the window closes" ($app.WaitForExit(5000))

Write-Host "== window-spoken"
$file = (Spoken "open the calculator").Substring(6)
$app = Start-Process $Program "--sound", $file -PassThru
Expect "the window opens in front" (WaitFront "Voice control")
Start-Sleep 3
[Win]::RightCtrl($true)
Start-Sleep -Milliseconds 1100
Picture "window-listening"
Start-Sleep -Milliseconds 900
[Win]::RightCtrl($false)
Start-Sleep 2
Picture "window-after-talking"
$app.CloseMainWindow() | Out-Null
$app.WaitForExit(5000) | Out-Null
Expect "Calculator is in front: $([Win]::Front())" (WaitFront "Calculator")

Write-Host "== right-ctrl-with-another-key"
$app = Start-Process $Program -PassThru
WaitFront "Voice control" | Out-Null
[System.Windows.Forms.SendKeys]::SendWait("open notepad{ENTER}")
Start-Sleep 2
(New-Object -ComObject WScript.Shell).AppActivate("Untitled - Notepad") | Out-Null
Expect "Notepad is in front" (WaitFront "Notepad")
[Win]::RightCtrl($true); Start-Sleep -Milliseconds 150; [Win]::Tap(0x41); Start-Sleep -Milliseconds 150; [Win]::RightCtrl($false)
Start-Sleep -Milliseconds 300
[Win]::Tap(0x5A)
Start-Sleep -Milliseconds 500
Expect "right Ctrl and A still select everything: $([Win]::Notepad().Length) letters left" ([Win]::Notepad() -eq "z")
Picture "right-ctrl-with-another-key"
$app.CloseMainWindow() | Out-Null
$app.WaitForExit(5000) | Out-Null

if ($script:failed) { throw "$script:failed things didn't work" }
