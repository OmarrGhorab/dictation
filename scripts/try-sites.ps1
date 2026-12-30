# Asks voice control for things on real websites, on a real Windows desktop: YouTube with its tabs, videos and player, Wikipedia,
# GitHub, a shop, a forum and the news. What a page shows changes every day, so this tells how well it does and only fails when
# most of it goes wrong. Nothing here signs in, writes, buys or sends anything.
# Usage: scripts/try-sites.ps1 -Program dist\trycontrol\trycontrol.exe -Mind dist\mind -Out dist\sites
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Mind,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet("Everything", "YouTube", "Wikipedia and GitHub", "News and shops")][string]$Part = "Everything"
)
$ErrorActionPreference = "Stop"
$Program = (Resolve-Path $Program).Path
New-Item -ItemType Directory "$Out\questions" -Force | Out-Null
$Out = (Resolve-Path $Out).Path
$env:DICTATION_MIND = (Resolve-Path $Mind).Path.Replace('\', '/')
$env:DICTATION_QUESTIONS = "$Out\questions".Replace('\', '/')
$script:right = 0
$script:asked = 0
$script:rows = @()
$mine = @{ "Everything" = "."; "YouTube" = "^(yt|tab)-"; "Wikipedia and GitHub" = "^(wiki|gh)-"; "News and shops" = "^(hn|bbc|shop)-|^map" }[$Part]

Add-Type -AssemblyName System.Windows.Forms, System.Drawing, UIAutomationClient, UIAutomationTypes
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr w, int how);
  public static string Front() { var s = new StringBuilder(1024); GetWindowText(GetForegroundWindow(), s, 1024); return s.ToString(); }
}
"@
Set-DisplayResolution -Width 1920 -Height 1080 -Force -ErrorAction SilentlyContinue
[Win]::SetProcessDPIAware() | Out-Null
$rules = New-Item HKLM:\SOFTWARE\Policies\Microsoft\Edge -Force
foreach ($rule in "HideFirstRunExperience", "PersonalizationReportingEnabled") { $rules | New-ItemProperty -Name $rule -Value ([int]($rule -eq "HideFirstRunExperience")) -PropertyType DWord -Force | Out-Null }

function Picture($name) {
    $size = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $b = New-Object System.Drawing.Bitmap $size.Width, $size.Height
    [System.Drawing.Graphics]::FromImage($b).CopyFromScreen(0, 0, 0, 0, $b.Size)
    $b.Save("$Out\$name.png")
    $b.Dispose()
}

# The address of the page in front.
function Address {
    $window = [System.Windows.Automation.AutomationElement]::FromHandle([Win]::GetForegroundWindow())
    $edit = New-Object System.Windows.Automation.PropertyCondition ([System.Windows.Automation.AutomationElement]::ControlTypeProperty), ([System.Windows.Automation.ControlType]::Edit)
    foreach ($e in $window.FindAll("Descendants", $edit)) {
        if ($e.Current.Name -match "[Aa]ddress") { return $e.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value }
    }
    ""
}

# How many things with a name like this can be seen in the window in front.
function Sees($pattern) {
    $window = [System.Windows.Automation.AutomationElement]::FromHandle([Win]::GetForegroundWindow())
    @($window.FindAll("Descendants", [System.Windows.Automation.Condition]::TrueCondition) | Where-Object { $_.Current.Name -match $pattern -and -not $_.Current.IsOffscreen }).Count
}

function Go($name, $url) { if ($name -notmatch $mine) { return }; Start-Process msedge $url; Start-Sleep 7; [Win]::ShowWindow([Win]::GetForegroundWindow(), 3) | Out-Null; Start-Sleep 1 }

# Asks for something and looks at the title and the address afterwards. `$was` in a check is how they were before.
function Ask($name, [string[]]$words, $check) {
    if ($name -notmatch $mine) { return }
    Write-Host "== $name"
    $was = @{ Title = [Win]::Front(); Address = (Address) }
    $lines = & $Program @words | Out-String -Stream | Where-Object { $_ }
    $lines | ForEach-Object { Write-Host "   $_" }
    $took = if ("$lines" -match '\| (\d+) ms(?!.*\| \d+ ms)') { [int]$Matches[1] } else { 0 }
    $read = if ("$lines" -match 'read ahead in (\d+) ms') { "$([Math]::Round([int]$Matches[1] / 1000, 1)) s" } else { "" }
    Start-Sleep 3
    $now = @{ Title = [Win]::Front(); Address = (Address) }
    $ok = [bool](& $check $was $now)
    # A slow page gets a little longer.
    if (-not $ok) { Start-Sleep 4; $now = @{ Title = [Win]::Front(); Address = (Address) }; $ok = [bool](& $check $was $now) }
    # Some sites turn the machines of a cloud away. What can't be done there by anybody says nothing about voice control.
    if (-not $ok -and (Sees "not a bot|Too many requests")) {
        Write-Host "   NOT COUNTED, the site turns this machine away: $name"
        $script:rows += "| $($words -join ', ') | the site turns this machine away | $read | |"
        Picture $name
        return
    }
    $script:asked++
    if ($ok) { $script:right++ }
    Write-Host "$(if ($ok) { '   RIGHT' } else { '::warning::WRONG' }): $name | $($now.Title) | $($now.Address)"
    $script:rows += "| $($words -join ', ') | $(if ($ok) { 'yes' } else { 'no' }) | $read | $([Math]::Round($took / 1000, 1)) s |"
    Picture $name
}
$newVideo = { param($was, $now) $now.Address -like "*/watch?v=*" -and $now.Address -ne $was.Address }

# ---- YouTube ----

Ask "yt-open" @("open youtube") { param($was, $now) $now.Title -like "*YouTube*" }
[Win]::ShowWindow([Win]::GetForegroundWindow(), 3) | Out-Null
Ask "yt-search" @("search youtube for minecraft redstone") { param($was, $now) $now.Address -like "*search_query=minecraft*" }
Ask "yt-second" @("play the second video") $newVideo
Ask "yt-pause" @("pause the video") { (Sees "^Play( \(k\)| keyboard shortcut k)?$") -gt 0 }
Ask "yt-subtitles" @("turn on the subtitles") { "$lines" -match "ubtitles|aptions" -and "$lines" -notmatch "FAIL" -and (Sees "not a bot") -eq 0 }
Ask "yt-other" @("open another video from the list on the right") $newVideo
Ask "yt-back" @("go back to the search results") { param($was, $now) $now.Address -like "*search_query=*" }
Ask "yt-shorts" @("show me only the shorts") { param($was, $now) $now.Address -like "*search_query=*" -and (Sees "Shorts") -gt 0 }
Ask "yt-other-search" @("look for lofi music instead") { param($was, $now) $now.Address -like "*search_query=lofi*" }
Ask "yt-longest" @("play the one that is live") $newVideo
Ask "yt-channel" @("go to the channel that made this video") { param($was, $now) $now.Address -match "/(@|channel/|c/)" }

# ---- Tabs ----

Ask "tab-wikipedia" @("open wikipedia in a new tab") { param($was, $now) $now.Address -like "*wikipedia.org*" }
Ask "tab-back" @("switch to the youtube tab") { param($was, $now) $now.Address -like "*youtube.com*" }
Ask "tab-again" @("go back to the wikipedia tab") { param($was, $now) $now.Address -like "*wikipedia.org*" }

# ---- Wikipedia ----

Ask "wiki-find" @("find red pandas on wikipedia") { param($was, $now) $now.Address -match "wikipedia.org/wiki/Red_panda" }
# Wikipedia turns searches from the machines of a cloud away. The article itself comes.
if ([Win]::Front() -notlike "*Red panda*") { Go "wiki-" "https://en.wikipedia.org/wiki/Red_panda" }
Ask "wiki-section" @("jump to the part about their diet") { param($was, $now) $now.Address -like "*#Diet*" }
Ask "wiki-link" @("open the article about giant pandas") { param($was, $now) $now.Address -like "*iant_panda*" }
Ask "wiki-history" @("who edited this page last, show me the history") { param($was, $now) $now.Address -like "*action=history*" }

# ---- GitHub ----

Go "gh-" "https://github.com/ggml-org/llama.cpp"
Ask "gh-issues" @("show me the issues") { param($was, $now) $now.Address -like "*/issues*" }
Ask "gh-first" @("open the newest one") { param($was, $now) $now.Address -match "/issues/(\d+)" -and [int]$Matches[1] -gt 15000 } # older ones are only pinned to the top
Ask "gh-releases" @("where can I download the latest release") { param($was, $now) $now.Address -like "*/releases*" }

# ---- News, a forum, a shop and a map ----

Go "hn-" "https://news.ycombinator.com"
Ask "hn-third" @("open the third story") { param($was, $now) $now.Address -ne $was.Address }
Go "hn-" "https://news.ycombinator.com"
Ask "hn-comments" @("show me the comments of the first story") { param($was, $now) $now.Address -like "*item?id=*" }
Go "bbc-" "https://www.bbc.com"
Ask "bbc-sport" @("take me to the sport section") { param($was, $now) $now.Address -like "*/sport*" }
Ask "bbc-first" @("open the main story") { param($was, $now) $now.Address -match "/(articles|live|videos)/" }
Go "shop-" "https://books.toscrape.com"
Ask "shop-travel" @("show me the travel books") { param($was, $now) $now.Address -like "*travel*" }
Ask "shop-cheapest" @("open the cheapest one on this page") { param($was, $now) $now.Address -like "*little-dribbling*" }
Go "shop-" "https://books.toscrape.com"
Ask "shop-next" @("show me the next page") { param($was, $now) $now.Address -like "*page-2*" }
Ask "map" @("how do I get from Cairo to Alexandria by car") { param($was, $now) $now.Address -match "maps|dir" -or $now.Title -match "Maps" }

$say = "$script:right of $script:asked right"
Write-Host "==== $say"
if ($env:GITHUB_STEP_SUMMARY) { @("### Real websites, ${Part}: $say", "", "| Asked for | Right | Read while they talk | Took after the last word |", "|---|---|---|---|") + $script:rows | Add-Content $env:GITHUB_STEP_SUMMARY }
if ($script:right -lt $script:asked / 2) { exit 1 }
