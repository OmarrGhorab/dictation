# For one run only: text for the person goes into the box where they began to talk, or on the clipboard.
param([Parameter(Mandatory)][string]$App)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type -AssemblyName System.Windows.Forms, System.Drawing, UIAutomationClient, UIAutomationTypes
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr w);
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
  public static void Front(IntPtr w) { keybd_event(0x12,0,0,UIntPtr.Zero); keybd_event(0x12,0,2,UIntPtr.Zero); SetForegroundWindow(w); }
  public static string Title() { var s = new StringBuilder(512); GetWindowText(GetForegroundWindow(), s, 512); return s.ToString(); }
}
"@
$dir = "$env:RUNNER_TEMP\seen"; New-Item -ItemType Directory -Force $dir | Out-Null
$env:TRY_DIR = $dir -replace '\\', '/'
$codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\try-once-codex.py`" %*"
$env:PATH = "$codex;$env:PATH"
$data = New-Item -ItemType Directory -Force "$env:APPDATA\Dictation"
[IO.File]::WriteAllText("$data\settings.json", '{"welcomed":true,"control":true,"chatgpt":true,"by_key":true}')
function State { if (Test-Path "$dir\state.txt") { Get-Content "$dir\state.txt" -Raw -Encoding utf8 } }
function Tell($words) { [IO.File]::WriteAllText("$dir\do.tmp", "$words`n"); Move-Item "$dir\do.tmp" "$dir\do.txt" -Force; while (Test-Path "$dir\do.txt") { Start-Sleep -Milliseconds 20 } }
function Settle($s) { Start-Sleep -Milliseconds 700; $end = (Get-Date).AddSeconds($s); while ((Get-Date) -lt $end -and (State) -match 'busy=true') { Start-Sleep -Milliseconds 50 }; Start-Sleep -Milliseconds 500 }
function Shot($name) { $b = [Windows.Forms.Screen]::PrimaryScreen.Bounds; $i = New-Object Drawing.Bitmap $b.Width, $b.Height; [Drawing.Graphics]::FromImage($i).CopyFromScreen(0, 0, 0, 0, $i.Size); $i.Save("$dir\$name.png") }
function Note { Get-Process notepad -ErrorAction Ignore | Stop-Process -Force; Start-Sleep -Milliseconds 500; Start-Process notepad; $p = $null; for ($i = 0; $i -lt 100 -and !$p; $i++) { Start-Sleep -Milliseconds 100; $p = Get-Process notepad -ErrorAction Ignore | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1 }; Start-Sleep 2; [Win]::Front($p.MainWindowHandle); Start-Sleep 1; Write-Host "front: $([Win]::Title())"; $p }
function Box($p) { $e = [Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle); foreach ($c in 'Edit', 'RichEditD2DPT') { $x = $e.FindFirst('Descendants', (New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::ClassNameProperty), $c)); if ($x) { return $x } } }
function Text($p) { $b = Box $p; if (!$b) { return '(no box found)' }; $v = $null; if ($b.TryGetCurrentPattern([Windows.Automation.ValuePattern]::Pattern, [ref]$v)) { $v.Current.Value } elseif ($b.TryGetCurrentPattern([Windows.Automation.TextPattern]::Pattern, [ref]$v)) { $v.DocumentRange.GetText(-1) } }
$a = Start-Process $App -ArgumentList '--quiet' -PassThru
for ($i = 0; $i -lt 200 -and (State) -notmatch 'cloud=(\S*)Ready'; $i++) { Start-Sleep -Milliseconds 100 }
Write-Host "start: $(State)"

$c = Get-Process | Where-Object { $_.MainWindowTitle -match 'hosted-compute' } | Select-Object -First 1
Write-Host "`n== 0. In a terminal, front: $([Win]::Title())"
Set-Clipboard 'old'; Tell 'talk'; Start-Sleep 1; Tell 'write a thank you note to Mia'; Settle 15; Write-Host "$(State)`n--- the clipboard has:`n$(Get-Clipboard -Raw)`n---"; Shot 'terminal'

Write-Host "`n== 1. Written into Notepad"
$n = Note
Tell 'talk'; Start-Sleep 1; Tell 'write a thank you note to Mia'
Start-Sleep 3; Shot 'one-growing'; Write-Host "meanwhile: $(State)"
Settle 15; Write-Host "$(State)`n--- Notepad has:`n$(Text $n)`n---"; Shot 'one'

Write-Host "`n== 2. Another window comes in front meanwhile"
Stop-Process $n; $n = Note; $other = Start-Process mspaint -PassThru; Start-Sleep 4; $other.Refresh(); [Win]::Front($n.MainWindowHandle); Start-Sleep 1
Tell 'talk'; Start-Sleep 1; Tell 'write a thank you note to Mia'; Start-Sleep 1; [Win]::Front($other.MainWindowHandle); Start-Sleep -Milliseconds 300; Write-Host "front meanwhile: $([Win]::Title())"
Settle 15; Write-Host "$(State)`nfront after: $([Win]::Title())`n--- Notepad has:`n$(Text $n)`n---"

Write-Host "`n== 3. The box is gone"
Set-Clipboard 'old'; [Win]::Front($n.MainWindowHandle); Start-Sleep 1
Tell 'talk'; Start-Sleep 1; Tell 'write a thank you note to Mia'; Start-Sleep 1; Stop-Process $n
Settle 15; Write-Host "$(State)`nfront: $([Win]::Title())`n--- the clipboard has:`n$(Get-Clipboard -Raw)`n---"
Stop-Process $other

Write-Host "`n== 4. Shown where it is"
$n = Note
Tell 'talk'; Start-Sleep 1; Tell 'how do I print this'
Settle 15; Write-Host (State); Shot 'shown'
$all = [Windows.Automation.AutomationElement]::FromHandle($n.MainWindowHandle).FindFirst('Descendants', (New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::NameProperty), 'File'))
Write-Host "File is at $($all.Current.BoundingRectangle)"

Write-Host "`n== 5. An answer, then `"type it here`""
Tell 'talk'; Start-Sleep 1; Tell 'how tall is the eiffel tower'
Settle 15; Write-Host (State); Shot 'answer'
Tell 'talk'; Start-Sleep 1; Tell 'type it here'; Start-Sleep 3
Write-Host "$(State)`n--- Notepad has:`n$(Text $n)`n---"
Tell 'talk'; Start-Sleep 1; Tell 'close that'; Start-Sleep 1; Write-Host "closed: $(State)"
Stop-Process $n; Stop-Process $a
Write-Host "`n== what the model was asked"; Get-Content "$dir\codex.txt" -Encoding utf8 | Select-Object -First 60
exit 0
