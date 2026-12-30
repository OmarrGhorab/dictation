# Asks voice control for things in free words on a real Windows desktop, and checks what became of them: in Notepad, in Explorer,
# in Windows' settings, and on pages of a shop, a chat and a video site. The pages are made here, so that they stay the same.
# Usage: scripts/try-mind.ps1 -Program dist\trycontrol\trycontrol.exe -Mind dist\mind -Out dist\pictures
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Mind,
    [Parameter(Mandatory)][string]$Out
)
$ErrorActionPreference = "Stop"
$Program = (Resolve-Path $Program).Path
$env:DICTATION_MIND = (Resolve-Path $Mind).Path.Replace('\', '/')
New-Item -ItemType Directory "$Out\questions" -Force | Out-Null
$env:DICTATION_QUESTIONS = "$((Resolve-Path $Out).Path)\questions".Replace('\', '/')
New-Item -ItemType Directory $Out -Force | Out-Null
$Out = (Resolve-Path $Out).Path
$script:right = 0
$script:asked = 0

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr w, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr up, IntPtr after, string kind, string title);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr w, int what, IntPtr n, StringBuilder s);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  public static string Front() { var s = new StringBuilder(512); GetWindowText(GetForegroundWindow(), s, 512); return s.ToString(); }
  public static string Notepad() {
    var up = FindWindowEx(IntPtr.Zero, IntPtr.Zero, "Notepad", null); var s = new StringBuilder(65536);
    SendMessage(FindWindowEx(up, IntPtr.Zero, "Edit", null), 0x000D, (IntPtr)s.Capacity, s); return s.ToString();
  }
}
"@
[Win]::SetProcessDPIAware() | Out-Null
New-Item HKLM:\SOFTWARE\Policies\Microsoft\Edge -Force | New-ItemProperty -Name HideFirstRunExperience -Value 1 -PropertyType DWord -Force | Out-Null

function Picture($name) {
    $size = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $b = New-Object System.Drawing.Bitmap $size.Width, $size.Height
    [System.Drawing.Graphics]::FromImage($b).CopyFromScreen(0, 0, 0, 0, $b.Size)
    $b.Save("$Out\$name.png")
    $b.Dispose()
}

# Asks for something and checks the outcome. A miss is counted and doesn't end the run: a model is never right every time.
function Ask($name, [string[]]$words, $check) {
    Write-Host "== $name"
    & $Program @words | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
    Start-Sleep -Milliseconds 700
    $ok = [bool](& $check)
    $script:asked++
    if ($ok) { $script:right++; Write-Host "   RIGHT: $name" } else { Write-Host "::warning::WRONG: $name (in front: $([Win]::Front()))" }
    Picture $name
}

function Page($name, $html) {
    $file = "$env:TEMP\$name.html"
    "<!doctype html><meta charset=utf-8><body style='font:18px sans-serif;margin:30px'>$html" | Set-Content $file -Encoding utf8
    Start-Process "file:///$($file.Replace('\','/'))"
    for ($i = 0; $i -lt 200 -and [Win]::Front() -notlike "*$name*"; $i++) { Start-Sleep -Milliseconds 50 }
    Start-Sleep 1
}
function Front($part) { [Win]::Front() -like "*$part*" }

# ---- Programs, folders and settings ----

$home1 = "$env:USERPROFILE\Desktop\Homework"
New-Item -ItemType Directory $home1 -Force | Out-Null
"chapter four" | Set-Content "$home1\Chapter 4.txt"

Ask "note" @("open notepad and write buy milk and eggs") { [Win]::Notepad() -like "*buy milk and eggs*" }
Ask "note-more" @("add call the doctor on Sunday on a new line") { ([Win]::Notepad() -like "*milk and eggs*") -and ([Win]::Notepad() -match "\n.*doctor on Sunday") }
Ask "downloads" @("show me what I downloaded") { Front "Downloads" }
Ask "wallpaper" @("I want to change my wallpaper") { Front "Settings" }
Ask "headphones" @("I can't hear anything, my headphones are not the ones playing") { Front "Settings" }

# ---- Pages ----

Page "Book shop" @'
<title>Book shop</title><h1>Book shop</h1><p>Basket: <span id=n>0</span> items</p>
<div><h3><a href="#a">The Long Winter</a></h3><p>$24.00</p><button onclick="add('winter')">Add to basket</button></div>
<div><h3><a href="#b">A Short Trip</a></h3><p>$9.50</p><button onclick="add('trip')">Add to basket</button></div>
<div><h3><a href="#c">Sailing Alone</a></h3><p>$17.25</p><button onclick="add('sailing')">Add to basket</button></div>
<button onclick="document.title='BOUGHT - Book shop'">Buy now</button>
<script>let k=0;function add(x){n.textContent=++k;document.title='basket '+x+' - Book shop'}</script>
'@
Ask "cheapest-book" @("put the cheapest book in the basket") { Front "basket trip" }
Ask "buying-asks" @("okay now buy it") { -not (Front "BOUGHT") }
Ask "buying-after-yes" @("buy what is in the basket", "yes") { Front "BOUGHT" }

Page "Chat" @'
<title>Chat</title><h2>Chats</h2><button onclick="go('Karim')">Karim</button> <button onclick="go('Sara Adel')">Sara Adel</button> <button onclick="go('Mona')">Mona</button>
<h2 id=who>Karim</h2><p id=log>Karim: when are you coming?</p><div contenteditable role=textbox aria-label="Type a message" id=box style="border:1px solid;padding:8px;min-height:24px"></div><button onclick="send()">Send</button>
<script>let w='Karim';function go(x){w=x;who.textContent=x;log.textContent='';document.title='with '+x+' - Chat'}
function send(){document.title='sent to '+w+': '+box.innerText.trim()+' - Chat';box.innerText=''}
box.addEventListener('keydown',e=>{if(e.key==='Enter'&&!e.shiftKey){e.preventDefault();send()}})</script>
'@
Ask "message-asks" @("tell Karim I will be there at nine") { (-not (Front "sent to")) }
Ask "message-after-yes" @("tell Karim I will be there at nine", "yes") { (Front "sent to Karim") -and (Front "nine") }
Ask "message-to-another" @("ask sarah if she is free on Friday", "yes") { (Front "sent to Sara Adel") -and (Front "Friday") }

Page "Videos" @'
<title>Videos</title><input aria-label=Search id=q><button onclick="find()">Search</button><div id=list>
<h3><a href="#1" onclick="see('castle')">How to build a castle</a></h3><p>Nora, 2 million views</p><h3><a href="#2" onclick="see('farm')">My farm tour</a></h3><p>Ben, 40 thousand views</p>
<h3><a href="#3" onclick="see('boat')">Fastest boat ever</a></h3><p>Lina, 900 thousand views</p></div>
<script>function see(x){document.title='playing '+x+' - Videos'}function find(){document.title='results '+q.value+' - Videos'}q.addEventListener('keydown',e=>{if(e.key==='Enter')find()})</script>
'@
Ask "second-video" @("play the second one") { Front "playing farm" }
Ask "video-by-maker" @("open the one that Lina made") { Front "playing boat" }
Ask "search-here" @("look for tree houses on this site") { Front "results tree house" }

# ---- What only a picture shows ----

Page "Drawing" @'
<title>Drawing</title><canvas id=c width=1000 height=480 style="border:1px solid #999"></canvas>
<script>let g=c.getContext('2d');g.font='26px sans-serif'
g.fillStyle='#d22';g.beginPath();g.arc(180,160,60,0,7);g.fill()
g.fillStyle='#28f';g.fillRect(420,100,120,120)
g.fillStyle='#2a4';g.beginPath();g.moveTo(780,90);g.lineTo(850,220);g.lineTo(710,220);g.fill()
g.fillStyle='#333';g.fillRect(400,350,220,64);g.fillStyle='#fff';g.fillText('Start game',444,391)
c.onclick=e=>{let x=e.offsetX,y=e.offsetY;let hit=y>345&&y<420&&x>395&&x<625?'started':y>90&&y<230?(x<250&&x>110?'red':x>410&&x<550?'blue':x>700&&x<860?'green':'nothing'):'nothing';document.title='hit '+hit+' - Drawing'}</script>
'@
Ask "picture-shape" @("click on the green triangle") { Front "hit green" }
Ask "picture-round" @("now the red circle") { Front "hit red" }
Ask "picture-button" @("start the game") { Front "hit started" }
# This time it is known, and nobody has to look for it in the picture.
Ask "picture-again" @("click the green triangle once more") { Front "hit green" }
Get-Content "$env:DICTATION_MIND\icons.txt" -ErrorAction SilentlyContinue | ForEach-Object { Write-Host "   remembered: $($_.Substring(0, [Math]::Min(80, $_.Length)))" }

# ---- The web ----

Ask "wikipedia" @("find red pandas on wikipedia") { Front "red panda" }
Ask "google" @("search google.com") { Front "Google" }
Ask "homework" @("open my homework folder on the desktop") { Front "Homework" }

Write-Host "==== $script:right of $script:asked right"
if ($env:GITHUB_STEP_SUMMARY) { "Free requests: $script:right of $script:asked right" | Add-Content $env:GITHUB_STEP_SUMMARY }
if ($script:right -lt $script:asked / 2) { exit 1 }
