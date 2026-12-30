# For one run only: what the list of the screen has and how long a look takes, and requests that need a picture or the taskbar.
param([Parameter(Mandatory)][string]$Before, [Parameter(Mandatory)][string]$After)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type -AssemblyName System.Windows.Forms, UIAutomationClient, UIAutomationTypes
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr w, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t);
  public static string Front() { var s = new StringBuilder(512); GetWindowText(GetForegroundWindow(), s, 512); var c = new StringBuilder(128); GetClassName(GetForegroundWindow(), c, 128); return s + " [" + c + "]"; }
}
"@
$seen = New-Item -ItemType Directory -Force "$env:RUNNER_TEMP\seen"
$env:SEEN = $seen
New-Item HKLM:\SOFTWARE\Policies\Microsoft\Edge -Force | New-ItemProperty -Name HideFirstRunExperience -Value 1 -PropertyType DWord -Force | Out-Null
function Look($name, $exe, [switch]$List) {
    $lines = & $exe --screen | Out-String -Stream | Where-Object { $_ }
    Write-Host "== $name (in front: $([Win]::Front())), $(@($lines | Where-Object { $_ -match "^\w+\t" }).Count) things"
    $lines | Where-Object { $_ -match '\| \d+ ms$|by itself' } | ForEach-Object { Write-Host "   $_" }
    if ($List) { $lines | Where-Object { $_ -match "`t" } | ForEach-Object { Write-Host "      $_" } }
}
function Run([string[]]$words) {
    Write-Host "== $($words -join ' / ')"
    Set-Content "$seen\log.txt" ""
    & $After @words 2>&1 | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
    Get-Content "$seen\log.txt" -Encoding utf8 | Where-Object { $_ } | ForEach-Object { Write-Host "      $_" }
    Write-Host "   in front: $([Win]::Front())"
}
Start-Process notepad; Start-Sleep 3
foreach ($i in 1..3) { Look "Notepad, BEFORE" $Before; Look "Notepad, AFTER" $After -List:($i -eq 1) }
Start-Process calc; Start-Sleep 5
Look "Calculator, BEFORE" $Before; Look "Calculator, AFTER" $After

# What needs no model.
Run "open notepad desktop app", "until: Notepad"
Run "افتح كالكيوليتر", "until: Calculator"
Run "افتح برنامج نوت باد", "until: Notepad"

# Where the Start button is, for the stand-in to say.
$bar = [Windows.Automation.AutomationElement]::FromHandle([Win]::FindWindow("Shell_TrayWnd", [NullString]::Value))
$named = New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::NameProperty), "Start"
$r = $bar.FindFirst("Descendants", $named).Current.BoundingRectangle
$s = [Windows.Forms.Screen]::PrimaryScreen.Bounds
Write-Host "Start is at $r on $s"
Set-Content "$seen\spot.txt" "$([int]($r.X + $r.Width / 2)) $([int]($r.Y + $r.Height / 2)) $($s.Width) $($s.Height)"

$codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\try-once-codex.py`" %*"
$env:PATH = "$codex;$env:PATH"
$env:DICTATION_CHATGPT = "1"
Run "open calculator", "until: Calculator"
Run "switch to the notepad thing in the taskbar", "until: Notepad"
Run "take me to the hidden thing"
Run "press the leftmost blue icon"
Start-Sleep 1
$all = New-Object Drawing.Bitmap $s.Width, $s.Height
[Drawing.Graphics]::FromImage($all).CopyFromScreen(0, 0, 0, 0, $all.Size)
$all.Save("$seen\end.png")
exit 0
