# Usage: packaging/windows/package.ps1 -Program dist\dictation.exe -Version 0.1.0
# Writes dist\Dictation-windows-x64-setup.exe.
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Version
)
$ErrorActionPreference = "Stop"
Set-Location "$PSScriptRoot\..\.."

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$dumpbin = Get-ChildItem "$vs\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -Last 1
$imports = & $dumpbin /nologo /dependents $Program | Select-String '^\s+(\S+\.dll)$' | ForEach-Object { $_.Matches[0].Groups[1].Value }
if (-not $imports) { throw "Could not read which DLLs $Program needs" }
Write-Host "Needs: $($imports -join ', ')"

# Windows doesn't come with Microsoft's C++ runtime, so ship the parts the app needs beside it.
Remove-Item dist\runtime -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory dist\runtime | Out-Null
foreach ($dll in $imports | Where-Object { $_ -match '^(vcruntime|msvcp|concrt|vcomp)' }) {
    $source = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*\$dll" | Select-Object -Last 1
    if (-not $source) { throw "$dll is needed but Visual Studio has no copy to ship" }
    Copy-Item $source dist\runtime
    Write-Host "Ships: $dll"
}

$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (-not (Test-Path $iscc)) { choco install innosetup --no-progress -y }
& $iscc /Qp "/DVersion=$Version" "/DProgram=$Program" packaging\windows\setup.iss
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed" }
