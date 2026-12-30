# Films the whole app on a real Windows desktop while a computer voice tells it what to do with voice control's own key.
# It writes the films it is asked for as .mkv, and what happened when beside each, in seconds since the green flash at its start.
# Usage: scripts/film-control.ps1 -Program dist\dictation.exe -Mind dist\mind -Speech dist\speech\en.tzf -Out dist\film -Films sites
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Mind,
    [Parameter(Mandatory)][string]$Speech,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet("pictures", "always", "commands", "requests", "sites")][string[]]$Films = @("commands", "requests", "sites")
)
$ErrorActionPreference = "Stop"
$Program = (Resolve-Path $Program).Path
New-Item -ItemType Directory $Out -Force | Out-Null
$Out = (Resolve-Path $Out).Path

Add-Type -AssemblyName System.Windows.Forms, System.Drawing, System.Speech
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
  [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr w, int how);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr w);
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr w, out Room r);
  [DllImport("user32.dll")] static extern void mouse_event(uint how, int x, int y, uint n, UIntPtr extra);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string kind, string title);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr up, IntPtr after, string kind, string title);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr w, int what, IntPtr n, StringBuilder s);
  public struct Room { public int Left, Top, Right, Bottom; }
  public static Room Of(IntPtr w) { Room r; GetWindowRect(w, out r); return r; }
  // Presses and lets go slowly enough for a program that asks for the buttons now and then.
  public static void Click(int x, int y, bool right) {
    SetCursorPos(x, y); System.Threading.Thread.Sleep(250);
    mouse_event(right ? 8u : 2u, 0, 0, 0, UIntPtr.Zero); System.Threading.Thread.Sleep(120); mouse_event(right ? 16u : 4u, 0, 0, 0, UIntPtr.Zero);
    System.Threading.Thread.Sleep(900);
  }
  public static string Front() { var s = new StringBuilder(512); GetWindowText(GetForegroundWindow(), s, 512); return s.ToString(); }
  public static string Notepad() {
    var up = FindWindowEx(IntPtr.Zero, IntPtr.Zero, "Notepad", null); var s = new StringBuilder(65536);
    SendMessage(FindWindowEx(up, IntPtr.Zero, "Edit", null), 0x000D, (IntPtr)s.Capacity, s); return s.ToString();
  }
  public static void Key(bool down) { keybd_event(0xA3, 0x1D, down ? 1u : 3u, UIntPtr.Zero); } // the right Ctrl
}
"@
Set-DisplayResolution -Width 1920 -Height 1080 -Force -ErrorAction SilentlyContinue
[Win]::SetProcessDPIAware() | Out-Null
New-Item HKLM:\SOFTWARE\Policies\Microsoft\Edge -Force | New-ItemProperty -Name HideFirstRunExperience -Value 1 -PropertyType DWord -Force | Out-Null
if (-not (Get-Command ffmpeg -ErrorAction SilentlyContinue)) { choco install ffmpeg --no-progress -y | Select-Object -Last 3 }

# ---- The app, as someone has it who is past the welcome ----

$data = "$env:APPDATA\Dictation"
New-Item -ItemType Directory "$data\languages" -Force | Out-Null
Copy-Item $Speech "$data\languages\en-ru-uk.tzf"
'{"welcomed":true,"language":"en","languages":["en"],"autostart":false,"control":true,"by_key":true}' | Set-Content "$data\settings.json" -Encoding utf8NoBOM
$env:DICTATION_MIND = (Resolve-Path $Mind).Path.Replace('\', '/')
$env:DICTATION_SOUND = "$env:TEMP\said.wav".Replace('\', '/')

$voice = New-Object System.Speech.Synthesis.SpeechSynthesizer
$format = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo 16000, Sixteen, Mono

# Writes the words as sound, and returns when the last one ends, in seconds.
function Speak($words, $file) {
    $voice.SetOutputToWaveFile($file, $format)
    $voice.SpeakSsml("<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='en-US'><break time='250ms'/>$words<break time='500ms'/></speak>")
    $voice.SetOutputToNull()
    $b = [IO.File]::ReadAllBytes($file)
    for ($i = $b.Length - 2; $i -gt 44; $i -= 2) { if ([Math]::Abs([int][BitConverter]::ToInt16($b, $i)) -gt 400) { break } }
    ($i - 44) / 32000
}
Speak "Hello" "$env:TEMP\said.wav" | Out-Null
$app = Start-Process $Program -WorkingDirectory (Get-Location) -PassThru

# Waits until the language model has had nothing to do for a while.
function Idle($seconds, $atMost) {
    $quiet = [Diagnostics.Stopwatch]::StartNew(); $all = [Diagnostics.Stopwatch]::StartNew(); $was = -1
    while ($quiet.Elapsed.TotalSeconds -lt $seconds -and $all.Elapsed.TotalSeconds -lt $atMost) {
        Start-Sleep -Milliseconds 100
        $used = (Get-Process llama-server -ErrorAction SilentlyContinue | Measure-Object -Property CPU -Sum).Sum
        if ($used -gt $was + 0.02) { $was = $used; $quiet.Restart() }
    }
}

# ---- Filming ----

# `rate`: pictures a second. A model that thinks on the processor needs most of it, so those films have fewer.
function Film($name, $rate = 30) {
    $start = New-Object Diagnostics.ProcessStartInfo "ffmpeg"
    $start.Arguments = "-y -loglevel warning -f gdigrab -framerate $rate -draw_mouse 1 -i desktop -c:v libx264 -preset ultrafast -crf 20 -pix_fmt yuv420p `"$Out\$name.mkv`""
    $start.RedirectStandardInput = $true
    $start.UseShellExecute = $false
    $script:camera = [Diagnostics.Process]::Start($start)
    if ($rate -lt 30) { $script:camera.PriorityClass = 'BelowNormal' }
    Start-Sleep 3
    $flash = New-Object Windows.Forms.Form -Property @{ FormBorderStyle = "None"; BackColor = "Lime"; TopMost = $true; WindowState = "Maximized"; ShowInTaskbar = $false }
    $flash.Show()
    [Windows.Forms.Application]::DoEvents()
    $script:clock = [Diagnostics.Stopwatch]::StartNew()
    Start-Sleep -Milliseconds 400
    $flash.Close()
    [Windows.Forms.Application]::DoEvents()
    $script:log = "$Out\$name.tsv"
    $script:part = 0
    $script:film = $name
    Set-Content $script:log $null
    Start-Sleep 1
}
function Note($what, $more) { "{0:f3}`t{1}`t{2}" -f $clock.Elapsed.TotalSeconds, $what, $more | Tee-Object $log -Append | Write-Host }
function Cut { Start-Sleep 2; $camera.StandardInput.Write("q"); if (-not $camera.WaitForExit(20000)) { $camera.Kill() } }

# Says something while the key is held, the way a person does.
function Say($words, $atMost = 6) {
    $script:part++
    $kept = "$Out\$film-$part.wav"
    $end = Speak $words $kept
    Copy-Item $kept "$env:TEMP\said.wav" -Force
    [Win]::Key($true)
    Note "say" $words
    $from = $clock.Elapsed.TotalSeconds
    while ($clock.Elapsed.TotalSeconds -lt $from + $end) { Start-Sleep -Milliseconds 5 }
    Note "last word"
    Start-Sleep -Milliseconds 150
    [Win]::Key($false)
    Note "let go"
    if ($atMost -gt 10) { Start-Sleep 1; Idle 2 $atMost; Note "nothing left to do" ([Win]::Front()) }
    else { Start-Sleep $atMost; Note "went on" ([Win]::Front()) }
}

# ---- Pictures of the app ----

function Picture($name, $of) {
    $r = if ($of) { [Win]::Of($of) } else { $s = [Windows.Forms.Screen]::PrimaryScreen.Bounds; @{ Left = 0; Top = 0; Right = $s.Width; Bottom = $s.Height } }
    $b = New-Object Drawing.Bitmap ($r.Right - $r.Left), ($r.Bottom - $r.Top)
    [Drawing.Graphics]::FromImage($b).CopyFromScreen($r.Left, $r.Top, 0, 0, $b.Size)
    $b.Save("$Out\$name.png")
    $b.Dispose()
}
function Forward { [Win]::ShowWindow($main, 9) | Out-Null; [Win]::SetForegroundWindow($main) | Out-Null; Start-Sleep 1 }
function TheApp {
    $w = [Win]::FindWindow([NullString]::Value, "Dictation") # PowerShell passes $null on as an empty name
    if ($w -eq 0) { throw "The app has no window" }
    $w
}

if ($Films -contains "pictures") {
    $script:clock = [Diagnostics.Stopwatch]::StartNew()
    $script:log = "$Out\pictures.tsv"; $script:part = 0; $script:film = "pictures"
    Set-Content $log $null
    Idle 4 150
    $main = TheApp
    $r = [Win]::Of($main)
    Write-Host "The window is $($r.Right - $r.Left) by $($r.Bottom - $r.Top)"
    Picture "1-start" $main
    [Win]::Click($r.Left + 98, $r.Top + 123, $false)
    [Win]::SetCursorPos(1700, 300) | Out-Null
    Picture "2-voice-control" $main
    Say "Open Notepad" 3
    Say "Type hello there, how are you?" 3
    Say "Search YouTube for Minecraft redstone" 8
    Say "Scroll down" 2
    Say "Open my downloads" 4
    Forward
    Picture "3-after-some-requests" $main
    [Win]::ShowWindow($main, 6) | Out-Null
    Start-Sleep 1
    # In the middle of a sentence.
    Speak "Find red pandas on Wikipedia" "$env:TEMP\said.wav" | Out-Null
    [Win]::Key($true); Start-Sleep -Milliseconds 1700; Picture "4-listening"; Start-Sleep -Milliseconds 900; [Win]::Key($false)
    Start-Sleep 6
    Picture "5-done"
    [Win]::Click(960, 1010, $true)
    Picture "6-menu-of-the-bar"
    [Win]::Click(1700, 300, $false)
    Forward
    [Win]::ShowWindow($main, 3) | Out-Null
    Start-Sleep 2
    Picture "7-large" $main
}

# Listening without a key: talk that isn't for the computer, a command, more talk, and a request for the language model.
if ($Films -contains "always") {
    $script:clock = [Diagnostics.Stopwatch]::StartNew()
    $script:log = "$Out\always.tsv"
    Set-Content $log $null
    Idle 4 150
    $main = TheApp
    $r = [Win]::Of($main)
    Speak ("<break time='4s'/>So I told her we would come on Sunday.<break time='6s'/>Open Notepad.<break time='8s'/>What are you doing tonight?<break time='6s'/>" +
        "Add a line that says good morning to everybody.") "$env:TEMP\said.wav" | Out-Null
    Copy-Item "$env:TEMP\said.wav" "$Out\always.wav"
    [Win]::Click($r.Left + 98, $r.Top + 123, $false)
    [Win]::Click($r.Right - 147, $r.Top + 364, $false) # "Always on"
    [Win]::SetCursorPos(1700, 300) | Out-Null
    Note "always on"
    Picture "1-always-on" $main
    while ($clock.Elapsed.TotalSeconds -lt 240 -and [Win]::Front() -notmatch "Notepad") { Start-Sleep -Milliseconds 50 }
    Note "in front" ([Win]::Front())
    Picture "2-after-the-command"
    Start-Sleep 18
    Idle 6 240
    Note "nothing left to do" ([Win]::Front())
    Picture "3-after-the-request"
    $text = [Win]::Notepad()
    Note "Notepad says" $text
    Forward
    Picture "4-what-it-did" $main
    if ($text -notmatch "good morning" -or $text -match "tonight|Sunday") { throw "It didn't do what was asked, or did what wasn't" }
}

[Win]::SetCursorPos(1700, 300) | Out-Null
if ($Films.Count -gt 1 -or $Films[0] -notin "pictures", "always") { Idle 4 120 }
(New-Object -ComObject Shell.Application).MinimizeAll()
Start-Sleep 1

# What it knows by itself.
if ($Films -contains "commands") {
Film "commands"
Say "Open Notepad" 3
Say "Type hello there, how are you?" 3
Say "Open YouTube" 7
Say "Search YouTube for Minecraft redstone" 7
Say "Scroll down" 2
Say "Scroll down" 2
Say "Scroll up" 2
Say "Open the calculator" 4
Cut
}

# What the language model has to understand.
if ($Films -contains "requests") {
Get-Process notepad, msedge, CalculatorApp, win32calc -ErrorAction SilentlyContinue | Stop-Process -Force
@'
<!doctype html><meta charset=utf-8><title>Book shop</title><body style="font:22px Segoe UI;margin:40px"><h1>Book shop</h1><p>Basket: <b id=n>0</b> items</p>
<div><h3><a href="#a">The Long Winter</a></h3><p>$24.00</p><button onclick="add('The Long Winter')">Add to basket</button></div>
<div><h3><a href="#b">A Short Trip</a></h3><p>$9.50</p><button onclick="add('A Short Trip')">Add to basket</button></div>
<div><h3><a href="#c">Sailing Alone</a></h3><p>$17.25</p><button onclick="add('Sailing Alone')">Add to basket</button></div>
<p id=what></p><button onclick="document.title='Bought - Book shop';what.textContent='Thank you, it is on its way.'">Buy now</button>
<style>button{font:20px Segoe UI;padding:8px 18px}</style><script>let k=0;function add(x){n.textContent=++k;what.textContent='In your basket: '+x}</script>
'@ | Set-Content "$env:TEMP\shop.html" -Encoding utf8
Start-Sleep 1
Film "requests" 8
Say "Open Notepad and write buy milk and eggs" 150
Say "Show me what I downloaded" 150
Say "I want to change my wallpaper" 150
Start-Process "file:///$("$env:TEMP\shop.html".Replace('\','/'))"
Start-Sleep 4
Say "Put the cheapest book in the basket" 150
Say "Buy what is in the basket" 150
Say "Yes" 150
Cut
}

# Real websites: YouTube with its videos, player and tabs, Wikipedia, GitHub and a shop.
if ($Films -contains "sites") {
Get-Process notepad, msedge -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 1
Film "sites" 8
Say "Search YouTube for Minecraft redstone" 8
Say "Play the second video" 90
Say "Pause the video" 4
Say "Open another video from the list on the right" 90
Say "Find red pandas on Wikipedia" 8
Say "Jump to the part about their diet" 90
Say "Go back to the YouTube tab" 90
Say "Look for lo-fi music instead" 90
Say "Open the llama dot C P P project on GitHub" 90
Say "Show me the issues" 90
Cut
}

if ($app.HasExited) { throw "The app closed by itself" }
Stop-Process $app
Get-ChildItem $Out | Format-Table Name, Length
