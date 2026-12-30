# For one run only: how long a request takes the first time and the next time, with a stand-in as fast as published for GPT-6.1 Terra.
param([Parameter(Mandatory)][string]$Exe)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$log = "$env:TEMP\standin.log"
$codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\try-once-codex.py`" %*"
$env:PATH = "$codex;$env:PATH"
$env:DICTATION_CHATGPT = "1"
Start-Process calc; Start-Sleep 4
$sum = "get my calculator up and work out seven times eight", "until: Calculator"
foreach ($round in 1..2) {
    Set-Content $log ""
    Write-Host "== round $round"
    # The calculator is emptied each time, so that only a sum with every press in it says 56.
    $again = foreach ($i in 1..6) { "press escape"; $sum; "tell me what the calculator says now" }
    & $Exe @sum @again 2>&1 | Out-String -Stream | Where-Object { $_ } | ForEach-Object { Write-Host "   $_" }
    Get-Content $log -Encoding utf8 | Where-Object { $_ } | ForEach-Object { Write-Host "      $_" }
}
exit 0
