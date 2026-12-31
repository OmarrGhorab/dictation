param([string]$Exe)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$log = "$env:TEMP\standin.log"; $codex = New-Item -ItemType Directory -Force "$env:TEMP\codex"
Set-Content "$codex\codex.cmd" "@python `"$PSScriptRoot\codex.py`" %*"
$env:PATH = "$codex;$env:PATH"; $env:DICTATION_CHATGPT = "1"
New-Item -Force "HKLM:\SOFTWARE\Policies\Microsoft\Edge" | Out-Null
Set-ItemProperty "HKLM:\SOFTWARE\Policies\Microsoft\Edge" HideFirstRunExperience 1
mkdir web | Out-Null; cd web; npm i chess.js 2>&1 | Out-Null; Copy-Item $PSScriptRoot/*.html .
Start-Process python -ArgumentList "-m","http.server","8123" -WindowStyle Hidden; Start-Sleep 2
mkdir chess-tactics | Out-Null; Copy-Item *.html chess-tactics; Copy-Item -Recurse node_modules chess-tactics
$mouse = Join-Path (Split-Path $Exe) mouse.exe; $n = 0
$c = "http://chesstempo.com:8123/chess-tactics"
# again
foreach ($t in @("http://playok.com:8123/chess.html?wait=100", "NONE", "play this chess game against the computer for me", 15), @("http://playok.com:8123/chess.html?wait=100", "NONE", "play a new chess game", 15), @("$c/chess.html?wait=100", "Chess", "play this chess game for me", 80), @("$c/g.html?g=four&wait=100", "Play four", "play this connect four game for me", 50), @("http://127.0.0.1:8123/chess.html?wait=100", "Chess", "play this chess game against the computer for me", 40)) {
  Set-Content $log ""; Write-Host "== $($t[2]) at $($t[0])"; $n++
  Start-Process msedge -ArgumentList "--new-window", "--user-data-dir=$env:TEMP\edge", "--no-first-run", "--start-maximized", "`"--host-resolver-rules=MAP chesstempo.com 127.0.0.1, MAP playok.com 127.0.0.1`"", $t[0]; Start-Sleep 6
  $m = Start-Process $mouse -ArgumentList "mouse$n.txt" -PassThru -WindowStyle Hidden
  $p = Start-Process $Exe -ArgumentList "`"until: $($t[1])`"", "`"$($t[2])`"" -NoNewWindow -PassThru -RedirectStandardOutput out.txt
  $from = Get-Date; if (!$p.WaitForExit($t[3] * 1000)) { Write-Host "TIME WAS UP"; $p.Kill() }
  Write-Host "took $(((Get-Date) - $from).TotalSeconds) s"; $m.Kill(); Get-Content out.txt -Encoding utf8 | ForEach-Object { "   $_" }
  Get-Content "mouse$n.txt" | Select-Object -First 14 | ForEach-Object { "      $_" }
  Get-Process msedge -ErrorAction SilentlyContinue | ? MainWindowTitle | ForEach-Object { "   page: $($_.MainWindowTitle)" }
}
exit 0
