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
Write-Host "== somebody takes the mouse"
Set-Content $log ""
$move = Start-Job { Add-Type -MemberDefinition '[DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);' -Name M -Namespace W
    Set-Content "$env:TEMP\mouse-ready" "x"
    $until = (Get-Date).AddSeconds(60)
    while ((Get-Date) -lt $until) { if (Select-String -Quiet -Path "$env:TEMP\standin.log" -Pattern 'asked:.*long row' -ErrorAction SilentlyContinue) { break }; Start-Sleep -Milliseconds 10 }
    Start-Sleep -Milliseconds 1500
    foreach ($i in 1..40) { [W.M]::mouse_event(1, 6, 3, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 20 }
    "moved" }
while (!(Test-Path "$env:TEMP\mouse-ready")) { Start-Sleep -Milliseconds 100 }
Go "open calculator", "press the long row of buttons here"
Receive-Job $move -Wait
exit 0
