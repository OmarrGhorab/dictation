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
Go "search for red pandas and open the first result"; Start-Sleep 1; & $shot "seen\a-first.bmp"
Go "go back a page"; Start-Sleep 1; Go "open the third link"; Start-Sleep 1; & $shot "seen\b-third.bmp"
Go "open youtube", "type Lofi Girl in the search bar and press enter"; Start-Sleep 2; & $shot "seen\c-lofi.bmp"
Go "open the second video"; Start-Sleep 1; Go "pause it", "go back twice"; & $shot "seen\d-back.bmp"
Go "open notepad", "type one two three", "select the last word", "delete that", "undo that", "type مرحبا"; & $shot "seen\e-note.bmp"
Go "new desktop"; Start-Sleep 1; Go "close this desktop"; Start-Sleep 1; & $shot "seen\f-desk.bmp"
Go "open the task manager"; Start-Sleep 2; & $shot "seen\g-task.bmp"
Go "close the task manager", "open a new tab and go to wikipedia", "zoom in", "zoom to 100 percent"; & $shot "seen\h-wiki.bmp"
Go "show the desktop", "show my windows again", "what's on my desktop", "how are you", "thanks"; & $shot "seen\i-end.bmp"
exit 0
