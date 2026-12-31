param([string]$Exe)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$log = "$env:TEMP\standin.log"; $codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\codex.py`" %*"
$env:PATH = "$codex;$env:PATH"; $env:DICTATION_CHATGPT = "1"
New-Item -Force "HKLM:\SOFTWARE\Policies\Microsoft\Edge" | Out-Null
Set-ItemProperty "HKLM:\SOFTWARE\Policies\Microsoft\Edge" HideFirstRunExperience 1
mkdir web | Out-Null; cd web; npm i chess.js 2>&1 | Out-Null; Copy-Item $PSScriptRoot/*.html .
Start-Process python -ArgumentList "-m","http.server","8123" -WindowStyle Hidden; Start-Sleep 2
foreach ($t in @("chess.html?wait=100", "Chess", "play this chess game against the computer for me"), @("g.html?g=three&wait=100", "Play three", "play tic tac toe against the computer for me"), @("g.html?g=four&wait=100", "Play four", "play connect four against the computer for me")) {
  Set-Content $log ""; Write-Host "== $($t[2])"
  Start-Process msedge -ArgumentList "--new-window", "--app=http://127.0.0.1:8123/$($t[0])"; Start-Sleep 4
  $p = Start-Process $Exe -ArgumentList "`"until: $($t[1])`"", "`"$($t[2])`"" -NoNewWindow -PassThru -RedirectStandardOutput out.txt
  $from = Get-Date; if (!$p.WaitForExit(75000)) { Write-Host "TIME WAS UP"; $p.Kill() }
  Write-Host "took $(((Get-Date) - $from).TotalSeconds) s"; Get-Content out.txt -Encoding utf8 | ForEach-Object { "   $_" }
  Get-Content $log -Encoding utf8 | ? { $_ } | ForEach-Object { "      $_" }
  Get-Process msedge -ErrorAction SilentlyContinue | ? MainWindowTitle | ForEach-Object { "   page: $($_.MainWindowTitle)" }
}
exit 0
