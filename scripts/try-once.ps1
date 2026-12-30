# For one run only: times how voice control looks at windows before and after the change, and tries what needs no model.
param([Parameter(Mandatory)][string]$Before, [Parameter(Mandatory)][string]$After)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
  public static string Front() { var s = new StringBuilder(512); GetWindowText(GetForegroundWindow(), s, 512); return s.ToString(); }
}
"@
New-Item HKLM:\SOFTWARE\Policies\Microsoft\Edge -Force | New-ItemProperty -Name HideFirstRunExperience -Value 1 -PropertyType DWord -Force | Out-Null
function Look($name, $exe) {
    $lines = & $exe --screen | Out-String -Stream | Where-Object { $_ }
    Write-Host "== $name (in front: $([Win]::Front()))"
    $lines | Where-Object { $_ -match '\| \d+ ms$|by itself' } | ForEach-Object { Write-Host "   $_" }
    Write-Host "   things: $(@($lines | Where-Object { $_ -match "^\w+\t" }).Count)"
}
function Both($name) { Look "$name, BEFORE" $Before; Look "$name, AFTER" $After; Look "$name, BEFORE again" $Before; Look "$name, AFTER again" $After }
function Say([string[]]$words) { Write-Host "== $($words -join ' / ')"; & $After @words | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }; Write-Host "   exit $LASTEXITCODE, in front: $([Win]::Front())" }


function Run($name, $exe, [string[]]$words) {
    Write-Host "== $name | $($words -join ' / ')"
    & $exe @words 2>&1 | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
}
function List($exe) { & $exe --screen | Out-String -Stream | Where-Object { $_ -match "`t" } | ForEach-Object { Write-Host "      $_" } }

# Which wait takes ten seconds?
Start-Process notepad; Start-Sleep 3
Run "Notepad" $After "type hello there", "select all", "copy", "press enter", "press enter"
Run "Notepad, once more" $After "type hello again", "press enter"
Look "Notepad, AFTER" $After
Look "Notepad, BEFORE" $Before
Start-Process calc; Start-Sleep 6
Run "Calculator" $After "click seven", "click plus", "click eight", "click equals"
List $After
Get-Process *calc* | Stop-Process -Force -ErrorAction SilentlyContinue; Start-Sleep 1
Run "Calculator from nothing" $After "open the calculator", "until: Calculator", "click equals"
Start-Process "ms-settings:"; Start-Sleep 5
Look "Settings, BEFORE" $Before
Look "Settings, AFTER" $After

# A whole request on a site, with a stand-in for ChatGPT that is as fast as published.
$codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\try-once-codex.py`" %*"
$env:PATH = "$codex;$env:PATH"
$env:DICTATION_CHATGPT = "1"
Start-Process python "$PSScriptRoot\try-once-site.py" -WindowStyle Hidden; Start-Sleep 2
$log = "$env:TEMP\standin.log"
foreach ($round in 1, 2) {
    foreach ($one in @("BEFORE", $Before), @("AFTER", $After)) {
        Start-Process msedge "--no-first-run", "http://127.0.0.1:8123/"; Start-Sleep 5
        Set-Content $log ""
        Run "$($one[0]), whole request" $one[1] "play the story about northern whales", "until: Playing"
        Get-Content $log | Where-Object { $_ } | ForEach-Object { Write-Host $_ }
        Start-Process msedge "http://127.0.0.1:8123/"; Start-Sleep 4
        Run "$($one[0]), one button" $one[1] "click subscribe", "until: subscribed"
    }
}
exit 0
