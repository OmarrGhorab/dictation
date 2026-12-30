# Shows what voice control sees of some windows on a real Windows desktop, and how long each look takes.
# Usage: scripts/try-screen.ps1 -Program dist\trycontrol\trycontrol.exe -Out dist\pictures
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Out
)
$ErrorActionPreference = "Stop"
$Program = (Resolve-Path $Program).Path
New-Item -ItemType Directory $Out -Force | Out-Null
$Out = (Resolve-Path $Out).Path
[Console]::OutputEncoding = [Text.Encoding]::UTF8
New-Item HKLM:\SOFTWARE\Policies\Microsoft\Edge -Force | New-ItemProperty -Name HideFirstRunExperience -Value 1 -PropertyType DWord -Force | Out-Null
Set-DisplayResolution -Width 1920 -Height 1080 -Force -ErrorAction SilentlyContinue

$languages = Get-WindowsCapability -Online -Name "Language.OCR*" | Where-Object State -eq Installed
Write-Host "Windows can read: $($languages.Name -join ', ')"
if (-not $languages) { Add-WindowsCapability -Online -Name "Language.OCR~~~en-US~0.0.1.0" | Out-Null }

$script:rows = @()
function Look($name) {
    Write-Host "== $name"
    $lines = & $Program --screen | Out-String -Stream | Where-Object { $_ }
    $lines | ForEach-Object { Write-Host "   $_" }
    $ms = $lines | Where-Object { $_ -match '^(first look|look|picture).*\| (\d+) ms$' } | ForEach-Object { ($_ -split '\| ')[-1] }
    $script:rows += "| $name | $($ms -join ' | ') |"
    $lines -join "`n"
}
$bad = 0
function Must($text, $what, $why) { if ($text -notmatch $what) { Write-Host "::error::$why"; $script:bad++ } }

Start-Process notepad
Start-Sleep 3
$seen = Look "Notepad"
# A website may still change by itself after seconds, and then looking again is right.
Must $seen "look when it is known \| \S*Done \| ([0-9]|[1-9][0-9]) ms" "It looked again though nothing had changed"
Must $seen "picture when it is known \| \S*Same" "It took the same picture twice"

@'
<!doctype html><meta charset=utf-8><title>Drawing</title><canvas id=c width=1400 height=700></canvas>
<script>let g=c.getContext('2d');g.fillStyle='#234';g.fillRect(0,0,1400,700);g.font='30px Segoe UI';g.fillStyle='#fff'
g.fillText('Start game',120,120);g.fillText('Options',120,200);g.fillText('Leave the castle',120,280);g.fillStyle='#d22';g.beginPath();g.arc(900,300,80,0,7);g.fill()
let k=0;setInterval(()=>{document.title='Drawing '+(++k)},2500)</script>
'@ | Set-Content "$env:TEMP\drawing.html" -Encoding utf8
Start-Process "file:///$("$env:TEMP\drawing.html".Replace('\','/'))"
Start-Sleep 5
$seen = Look "A drawing in Edge"
Must $seen "words\tStart game" "The words in the drawing weren't read"
Must $seen "words\tLeave the castle" "Words that belong together weren't kept together"
Must $seen "looked again by itself" "It didn't notice that the title changed"

Start-Process msedge "https://en.wikipedia.org/wiki/Red_panda"
Start-Sleep 8
Look "Wikipedia in Edge" | Out-Null
Start-Process msedge "https://www.youtube.com/results?search_query=red+pandas"
Start-Sleep 10
Look "YouTube in Edge" | Out-Null

if ($env:GITHUB_STEP_SUMMARY) { @("### Looking at the screen", "", "| Window | First look | Look | Known already | After something was done | Picture | Picture, known already |", "|---|---|---|---|---|---|---|") + $script:rows | Add-Content $env:GITHUB_STEP_SUMMARY }
exit $bad
