# For one run only: how long whole requests take with a stand-in that writes as fast as published for GPT-6.1 Terra.
param([Parameter(Mandatory)][string]$Exe)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$log = "$env:TEMP\standin.log"
$codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\try-once-codex.py`" %*"
$env:PATH = "$codex;$env:PATH"
$env:DICTATION_CHATGPT = "1"
New-Item -Force "HKLM:\SOFTWARE\Policies\Microsoft\Edge" | Out-Null
Set-ItemProperty "HKLM:\SOFTWARE\Policies\Microsoft\Edge" HideFirstRunExperience 1
Start-Process calc; Start-Process notepad; Start-Process msedge "https://en.wikipedia.org/wiki/Main_Page"; Start-Sleep 8
function Go([string[]]$say) {
    Set-Content $log ""
    & $Exe @say 2>&1 | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
    Get-Content $log -Encoding utf8 | Where-Object { $_ } | ForEach-Object { Write-Host "      $_" }
}
Write-Host "== the sum"; Go "work out seven times eight for me", "press escape", "now what is seven times eight", "press escape", "tell me seven times eight again"
Write-Host "== the note"; Go "start a shopping note", "press ctrl a", "begin a new shopping note"
Write-Host "== the web"; Go "look at the red panda and its past", "look at the panda page and its past once more"
Write-Host "== somebody takes the mouse"
$move = Start-Job { Add-Type -MemberDefinition '[DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);' -Name M -Namespace W
    while (!(Test-Path "$env:TEMP\standin.log") -or (Get-Content "$env:TEMP\standin.log" -Raw) -notmatch 'long') { Start-Sleep -Milliseconds 30 }
    Start-Sleep -Milliseconds 1750
    foreach ($i in 1..40) { [W.M]::mouse_event(1, 6, 3, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 20 } }
Go "open calculator", "press the long row of buttons here"
Receive-Job $move -Wait
exit 0
