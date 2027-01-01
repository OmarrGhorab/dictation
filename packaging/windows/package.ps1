# Usage: packaging/windows/package.ps1 -Program dist\dictation.exe -Version 0.1.0
# The agent's programs, harness.exe and harness-pointer.exe, have to be in dist\agent.
# Writes dist\Dictation-windows-x64-setup.exe.
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Version
)
$ErrorActionPreference = "Stop"
Set-Location "$PSScriptRoot\..\.."

Remove-Item dist\runtime -Recurse -Force -ErrorAction SilentlyContinue
packaging\windows\runtime.ps1 -Program $Program -To dist\runtime

$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (-not (Test-Path $iscc)) { choco install innosetup --no-progress -y }
& $iscc /Qp "/DVersion=$Version" "/DProgram=$Program" packaging\windows\setup.iss
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed" }
