# Usage: packaging/windows/runtime.ps1 -Program dist\dictation.exe -To dist\runtime
# Copies the parts of Microsoft's C++ runtime that a program needs, and those that voice control's language model needs: the program
# hands them on when it fetches that.
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$To
)
$ErrorActionPreference = "Stop"

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$dumpbin = Get-ChildItem "$vs\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -Last 1
$imports = & $dumpbin /nologo /dependents $Program | Select-String '^\s+(\S+\.dll)$' | ForEach-Object { $_.Matches[0].Groups[1].Value }
if (-not $imports) { throw "Could not read which DLLs $Program needs" }
Write-Host "Needs: $($imports -join ', ')"

# Windows doesn't come with Microsoft's C++ runtime, so ship the parts the program needs beside it.
New-Item -ItemType Directory $To -Force | Out-Null
$needed = @($imports | Where-Object { $_ -match '^(vcruntime|msvcp|concrt|vcomp)' }) + "msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"
foreach ($dll in $needed | ForEach-Object { $_.ToLower() } | Sort-Object -Unique) {
    $source = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*\$dll" | Select-Object -Last 1
    if (-not $source) { throw "$dll is needed but Visual Studio has no copy to ship" }
    Copy-Item $source $To
    Write-Host "Ships: $dll"
}
