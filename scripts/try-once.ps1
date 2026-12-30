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
$links = (1..12 | ForEach-Object { "<p><a href='#$_'>Story number $_</a></p>" }) -join ""
@"
<!doctype html><meta charset=utf-8><title>page</title><body style="font:20px sans-serif"><p id=t role=timer tabindex=0></p><input type=range id=r max=1000 aria-label="Seek">
<button onclick="document.title='page subscribed'">Subscribe</button> <button onclick="document.title='page more'">Show more</button> <input id=q aria-label="Search stories" value="some words">$links
<script>let k=0;setInterval(()=>{k++;t.textContent='0:'+k;t.setAttribute('aria-label','0:'+k);r.value=k},250);document.addEventListener('copy',()=>document.title='page copied')
document.addEventListener('keydown',e=>{if(e.key==='Escape')document.title='page escaped'})</script>
"@ | Set-Content "$env:TEMP\clock.html" -Encoding utf8

function Look($name, $exe) {
    $lines = & $exe --screen | Out-String -Stream | Where-Object { $_ }
    Write-Host "== $name (in front: $([Win]::Front()))"
    $lines | Where-Object { $_ -match '\| \d+ ms$|by itself' } | ForEach-Object { Write-Host "   $_" }
    Write-Host "   things: $(@($lines | Where-Object { $_ -match "^\w+\t" }).Count)"
}
function Both($name) { Look "$name, BEFORE" $Before; Look "$name, AFTER" $After; Look "$name, BEFORE again" $Before; Look "$name, AFTER again" $After }
function Say([string[]]$words) { Write-Host "== $($words -join ' / ')"; & $After @words | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }; Write-Host "   exit $LASTEXITCODE, in front: $([Win]::Front())" }

Start-Process notepad; Start-Sleep 3
Both "Notepad"
Say "type hello there", "select all", "copy", "press enter"
Write-Host "   clipboard: $([System.Windows.Forms.Clipboard]::GetText())"
Say "open the calculator", "until: Calculator", "click seven", "click plus", "click eight", "click equals"
Look "Calculator, AFTER" $After
Start-Process "ms-settings:"; Start-Sleep 5
Both "Settings"
Start-Process msedge "--no-first-run", "file:///$("$env:TEMP\clock.html".Replace('\','/'))"; Start-Sleep 6
Both "A page with a clock in Edge"
Say "click subscribe", "until: subscribed", "click show more", "until: page more", "press escape", "until: escaped", "click search stories", "select all", "copy that", "until: copied", "click the thing that is not there"
Say "click story number 7", "zoom in", "close the tab"
exit 0
