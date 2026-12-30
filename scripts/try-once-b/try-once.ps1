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
function Go([string[]]$say) {
    Set-Content $log ""
    & $Exe @say 2>&1 | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
    Get-Content $log -Encoding utf8 | Where-Object { $_ } | ForEach-Object { Write-Host "      $_" }
}
$all = "work out seven times eight for me", "press escape", "now what is seven times eight", "press escape", "start a shopping note", "press ctrl a", "begin a new shopping note", "look at the red panda and its past"
$env:DICTATION_CHATGPT = "1"
Write-Host "== ChatGPT alone"; Go $all
$env:DICTATION_MIND = "$mind"
Write-Host "== ChatGPT and the model here"; Go $all
Remove-Item env:DICTATION_CHATGPT
Write-Host "== the model here alone"; Go $all
$env:DICTATION_CHATGPT = "1"; Remove-Item env:DICTATION_MIND
$env:TRY_LATE = "1"
Write-Host "== ChatGPT alone, and the first answer to everything takes 6 s to begin"; Go $all
exit 0
