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
$plain = "open youtube and search for red pandas", "search red pandas on youtube and play the first video", "open wikipedia", "copy the link of this page", "go to the previous tab", "open notepad", "select all and copy", "what is 15% of 80", "open the calculator", "close the calculator", "open my downloads"
Write-Host "== nothing to think about"; Go $plain
$shot = "$env:TEMP\panels.exe"
Go "minimize everything"; Start-Sleep 1; Go "show my windows again"; Start-Sleep 1; & $shot "seen\a-again.bmp"
Go "make this window full screen", "play chess"; Start-Sleep 1; & $shot "seen\b-chess.bmp"
Go "play despacito"; Start-Sleep 1; & $shot "seen\c-song.bmp"
Go "show me videos about space"; Start-Sleep 1; & $shot "seen\d-videos.bmp"
Go "i'm looking for a cheap hotel in dubai"; Start-Sleep 1; & $shot "seen\e-hotel.bmp"
Go "play tic tac toe"; Start-Sleep 1; & $shot "seen\g-three.bmp"
exit 0
