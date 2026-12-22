# Builds the Legende core and runs the scenario tests (no Skyrim needed).
# Usage: powershell -File Test.ps1
param([string]$BuildDir = (Join-Path $env:TEMP 'LegendeCore-build'))
$ErrorActionPreference = 'Stop'
$env:SKYRIM_DIAG = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
& 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\Launch-VsDevShell.ps1' -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
$ninja = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
python -I (Join-Path $PSScriptRoot 'tools\validate_data.py') $PSScriptRoot
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& 'C:\Program Files\CMake\bin\cmake.exe' -S (Join-Path $PSScriptRoot 'core') -B $BuildDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" '-DCMAKE_BUILD_TYPE=Release' "-DDIAG=$env:SKYRIM_DIAG" | Out-Null
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& 'C:\Program Files\CMake\bin\cmake.exe' --build $BuildDir --parallel 6
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& (Join-Path $BuildDir 'LegendeTests.exe') (Join-Path $PSScriptRoot 'data')
exit $LASTEXITCODE
