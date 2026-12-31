# For one run only: how long whole requests take with stand-ins for ChatGPT and for the model on this computer.
param([Parameter(Mandatory)][string]$Exe)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$log = "$env:TEMP\standin.log"
$codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\try-once-codex.py`" %*"
$env:PATH = "$codex;$env:PATH"
$mind = New-Item -ItemType Directory -Force "$env:TEMP\mind"
gcc "$PSScriptRoot\try-once-llama.c" -o "$mind\llama-server.exe"; Set-Content "$mind\model.gguf" "x"
$env:TRY_LLAMA = "$PSScriptRoot\try-once-llama.py"
New-Item -Force "HKLM:\SOFTWARE\Policies\Microsoft\Edge" | Out-Null
Set-ItemProperty "HKLM:\SOFTWARE\Policies\Microsoft\Edge" HideFirstRunExperience 1
Start-Process calc; Start-Process notepad; Start-Process msedge "https://en.wikipedia.org/wiki/Main_Page"; Start-Sleep 8
New-Item -ItemType Directory -Force seen | Out-Null
gcc "$PSScriptRoot\panels.c" -o "$env:TEMP\panels.exe" -ldwmapi -lgdi32; & "$env:TEMP\panels.exe"
function Go([string[]]$say) {
    Set-Content $log ""
    & $Exe @say 2>&1 | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
    Get-Content $log -Encoding utf8 | Where-Object { $_ } | ForEach-Object { Write-Host "      $_" }
}
$all = "work out seven times eight with the calculator", "press escape", "now seven times eight with the calculator", "press escape", "start a shopping note", "press ctrl a", "begin a new shopping note", "get me the red panda and its past"
$env:DICTATION_CHATGPT = "1"
Write-Host "== ChatGPT alone"; Go $all
$env:DICTATION_MIND = "$mind"
Write-Host "== ChatGPT and the model here"; Go $all
Remove-Item env:DICTATION_CHATGPT
Write-Host "== the model here alone"; Go $all
$env:DICTATION_CHATGPT = "1"
$plain = "open youtube and search for red pandas", "search red pandas on youtube and play the first video", "go forward 30 seconds", "pause the video", "play some lofi on youtube", "turn on subtitles", "go to youtube and play the second video", "open wikipedia", "copy the link of this page", "go to the previous tab", "go to tab 2", "find the word panda on this page", "put this window on the left", "open notepad", "open notepad", "select all and copy", "make it bold", "open the calculator and notepad", "minimize this window", "what is seven times eight", "what is 15% of 80", "how many kilometers in 10 miles", "close the calculator", "what's the weather in Cairo", "show me pictures of cats", "search amazon for headphones", "go to reddit and search for dictation apps", "open the start menu", "click settings", "open the start menu", "press escape", "search my computer for notepad", "close the search", "show all windows", "press escape", "open my downloads", "create a new folder", "press escape", "turn on dark mode", "turn on light mode", "open notepad"
Write-Host "== nothing to think about"; Go $plain
$shot = "$env:TEMP\panels.exe"
Go "open en.wikipedia.org"; Start-Sleep 2; Go "search here for Red pandas"; & $shot "seen\a-wiki.bmp"
Go "open youtube", "type Lofi Girl in the search bar and press enter"; Start-Sleep 2; & $shot "seen\b-lofi.bmp"
Go "close youtube", "scroll down a little"; & $shot "seen\c-closed.bmp"
Go "go to the search bar and type bread and butter"; & $shot "seen\d-typed.bmp"
Go "check for updates", "change my wallpaper", "open display settings"; & $shot "seen\e-display.bmp"
Go "open notepad and type one line then select all and copy"; & $shot "seen\f-notepad.bmp"
Go "open the calculator and close it.", "open my downloads"; Start-Sleep 1; Go "create a new folder"; & $shot "seen\g-folder.bmp"
Go "press escape", "open youtube and play the second video"; Start-Sleep 4; Go "turn on subtitles", "put it in full screen", "what is the square root of 144", "press escape"; & $shot "seen\h-video.bmp"
exit 0
