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
foreach ($at in "https://www.youtube.com/results?search_query=lofi&sp=EgIQAQ%253D%253D", "https://www.youtube.com/results?search_query=amr+diab&sp=EgIQAQ%253D%253D") {
    Start-Process msedge $at; Start-Sleep 9
    Write-Host "== list of $at"; & $Exe --screen 2>&1 | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
}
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
$plain = "open youtube and search for red pandas", "search red pandas on youtube and play the first video", "pause the video", "play some lofi on youtube", "go to youtube and play the second video", "open wikipedia", "go to the previous tab", "open notepad", "open notepad", "select all and copy", "open the calculator and notepad", "minimize this window", "what is seven times eight", "what is 15% of 80", "turn off the sound"
Write-Host "== nothing to think about"; Go $plain
exit 0
