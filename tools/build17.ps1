# Builds the Skyrim 1.7 beta of Legende: the same sources against alandtse's CommonLibSSE-NG (22.x, knows 1.7.104 and the
# format-5 Address Library), in its own build17 folder so the normal SE/AE build stays untouched, then packs
# <release>\Legende-<version>-Skyrim-1.7-beta.zip (the normal archive with the 1.7 DLL and a note). Run Package.ps1 first.
#   COMMONLIB17_PATH   CommonLibSSE-NG checkout (default C:/SkyrimMods/lib/commonlibsse-ng-alandtse)
param([string]$Zip = "$PSScriptRoot\..\..\Legende-Release\Legende-1.0.0-SE-AE.zip", [switch]$BuildOnly)
$ErrorActionPreference = 'Stop'
$proj = (Resolve-Path "$PSScriptRoot\..").Path
$lib = if ($env:COMMONLIB17_PATH) { $env:COMMONLIB17_PATH } else { 'C:/SkyrimMods/lib/commonlibsse-ng-alandtse' }
if (-not (Test-Path "$lib\xmake.lua")) { throw "CommonLibSSE-NG for 1.7 not found: $lib" }
$work = "$proj\build17"
New-Item -ItemType Directory -Force $work | Out-Null
Copy-Item "$proj\native\build17\xmake.lua" "$work\xmake.lua" -Force
$env:PATH = "C:\SkyrimMods\tools\xmake;$env:PATH"
if (-not $env:CURL_CA_BUNDLE -and (Test-Path 'G:\HeartboundVoice\ca-bundle.pem')) { $env:CURL_CA_BUNDLE = 'G:\HeartboundVoice\ca-bundle.pem' }  # xmake package downloads
$env:COMMONLIB_PATH = $lib
$env:LEGENDE_ROOT = $proj -replace '\\', '/'
$env:XSE_TES5_MODS_PATH = "$work\install"   # the library's rule installs after every build: keep it out of the mods folder
Push-Location $work
try {
    xmake f -P . -p windows -a x64 -m release --skyrim_vr=n -y *> "$work\build.log"
    xmake -P . -y *>> "$work\build.log"
    if ($LASTEXITCODE -ne 0) { Get-Content "$work\build.log" | Where-Object { $_ -match 'error' } | Select-Object -First 30; throw 'BUILD FAILED' }
} finally { Pop-Location }
$dll = "$work\build\windows\x64\release\LegendeCore.dll"
if ($BuildOnly) { Get-Item $dll | Select-Object Name, Length, LastWriteTime; return }
if (-not (Test-Path $Zip)) { throw "release zip not found: $Zip (build it first)" }
$out = $Zip -replace '-SE-AE\.zip$', '-Skyrim-1.7-beta.zip'
if (Test-Path $out) { Remove-Item $out -Force }  # Copy-Item -Force over the old archive is refused here
Copy-Item $Zip $out
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$z = [IO.Compression.ZipFile]::Open($out, 'Update')
try {
    foreach ($e in @($z.Entries | Where-Object { $_.FullName -match 'LegendeCore\.dll$' })) { $e.Delete() }
    [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $dll, 'SKSE/Plugins/LegendeCore.dll') | Out-Null
    [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, "$proj\dist\Legende - SKYRIM 1.7 BETA.txt", 'Legende - SKYRIM 1.7 BETA.txt') | Out-Null
} finally { $z.Dispose() }
Get-Item $out | Select-Object Name, Length
