# Legende - builds everything and assembles the mod folder build\Legende (installable as a mod in Vortex/MO2).
# Usage: powershell -File Package.ps1
$ErrorActionPreference = 'Stop'
$P = $PSScriptRoot
$Data = 'C:\Steam\steamapps\common\Skyrim Special Edition\Data'

& (Join-Path $P 'Test.ps1'); if ($LASTEXITCODE) { throw 'core tests failed' }
& (Join-Path $P 'native\Build.ps1'); if ($LASTEXITCODE) { throw 'dll build failed' }
Push-Location (Join-Path $P 'esp\EspBuilder')
dotnet build -c Release -nologo -v q | Out-Null
dotnet bin\Release\net8.0\EspBuilder.dll (Join-Path $P 'esp') $Data | Out-Null
dotnet bin\Release\net8.0\EspBuilder.dll --verify (Join-Path $P 'esp\Legende.esp') $Data
# greetings: Skyrim Reputation's voiced lines moved onto Legende (four ESL plugins LegendeStimmen*.esp + renamed voice files)
$V = Join-Path $P 'vendor\SkyrimReputation'
dotnet bin\Release\net8.0\EspBuilder.dll --voices "$V\SkyrimReputation_SSE.esp" "$V\Voice" (Join-Path $P 'esp\voices') "$V\Scripts-Source"; if ($LASTEXITCODE) { Pop-Location; throw 'greetings failed' }
dotnet bin\Release\net8.0\EspBuilder.dll --verify (Join-Path $P 'esp\voices\LegendeStimmen.esp') $Data (Join-Path $P 'esp\Legende.esp') | Select-Object -First 2
dotnet bin\Release\net8.0\EspBuilder.dll --verify (Join-Path $P 'esp\voices\LegendeStimmen2.esp') $Data (Join-Path $P 'esp\Legende.esp') (Join-Path $P 'esp\voices\LegendeStimmen.esp') | Select-Object -First 2
foreach ($n in 'LegendeStimmen3.esp', 'LegendeStimmen4.esp') {
    dotnet bin\Release\net8.0\EspBuilder.dll --verify (Join-Path $P "esp\voices\$n") $Data (Join-Path $P 'esp\Legende.esp') (Join-Path $P 'esp\voices\LegendeStimmen.esp') (Join-Path $P 'esp\voices\LegendeStimmen2.esp') | Select-Object -First 2
}
# LegendeStimmen5.esp: Thalmor / Forsworn comments, Companions reparations and join override (whole quests)
dotnet bin\Release\net8.0\EspBuilder.dll --verify (Join-Path $P 'esp\voices\LegendeStimmen5.esp') $Data (Join-Path $P 'esp\Legende.esp') (Join-Path $P 'esp\voices\LegendeStimmen.esp') | Select-Object -First 2
Pop-Location
# LegendeWelt.esp: town herald (data\herald.json, voices\herald\xwm) + Skyrim Reputation's courier letters (writes data\letters.json)
# + Real Estate's property signs (data\realestate.json -> writes data\estates.json, esp\welt\meshes|textures\Legende)
$W = Join-Path $P 'esp\welt'
Push-Location (Join-Path $P 'esp\WeltBuilder')
dotnet build -c Release -nologo -v q | Out-Null
dotnet bin\Release\net8.0\WeltBuilder.dll $Data $P $W | Out-Null; if ($LASTEXITCODE) { Pop-Location; throw 'LegendeWelt build failed (see esp\welt\LegendeWelt.report.txt)' }
dotnet bin\Release\net8.0\WeltBuilder.dll --verify (Join-Path $W 'LegendeWelt.esp') $Data; if ($LASTEXITCODE) { Pop-Location; throw 'LegendeWelt verify failed' }
Pop-Location
$G = 'C:\Steam\steamapps\common\Skyrim Special Edition'
New-Item -ItemType Directory -Force (Join-Path $P 'build\scripts') | Out-Null
foreach ($psc in Get-ChildItem (Join-Path $P 'source\*.psc')) {
    $r = & "$G\Papyrus Compiler\PapyrusCompiler.exe" $psc.FullName "-f=$G\Data\Source\Scripts\TESV_Papyrus_Flags.flg" "-i=$P\source;$G\Data\Source\Scripts;$P\tools\papyrus-stubs" "-o=$P\build\scripts" 2>&1
    if (-not ($r -match '0 failed')) { $r; throw "papyrus failed: $($psc.Name)" }
}

$out = Join-Path $P 'build\Legende'
if (Test-Path $out) { cmd /c rd /s /q "`"$out`"" | Out-Null; if (Test-Path $out) { throw "could not clear $out" } }
New-Item -ItemType Directory -Force "$out\SKSE\Plugins\Legende\data", "$out\Scripts", "$out\Source\Scripts" | Out-Null
Copy-Item (Join-Path $env:TEMP 'LegendeCoreDll-build\LegendeCore.dll') "$out\SKSE\Plugins\"
# other mods of the load order: data\quests_mods.json + data\modlinks.json (docs\Modliste-Kandidaten.md)
python -I (Join-Path $P 'tools\build_mod_links.py') $P; if ($LASTEXITCODE) { throw 'mod links failed' }
Copy-Item (Join-Path $P 'data\*.json') "$out\SKSE\Plugins\Legende\data\"
Remove-Item "$out\SKSE\Plugins\Legende\data\sr_*.json", "$out\SKSE\Plugins\Legende\data\vanilla_quests.json", "$out\SKSE\Plugins\Legende\data\realestate.json" -ErrorAction SilentlyContinue
# Prisma UI: the book of the legend
New-Item -ItemType Directory -Force "$out\PrismaUI\views\Legende" | Out-Null
Copy-Item (Join-Path $P 'view\Legende\*') "$out\PrismaUI\views\Legende\" -Recurse -Force
Copy-Item (Join-Path $P 'dist\Legende.ini') "$out\SKSE\Plugins\Legende\"
# 1.2.1 translation template of the DLL texts (translation.json, native/src/Translate.cpp), always current
python -I (Join-Path $P 'tools\make_translation_template.py') $P | Out-Null; if ($LASTEXITCODE) { throw 'translation template failed' }
Copy-Item (Join-Path $P 'dist\translation.template.json') "$out\SKSE\Plugins\Legende\"
# 1.3.0 German translation for Polyglot - In-Game Translation Framework (optional; translation.json still wins)
New-Item -ItemType Directory -Force "$out\SKSE\Plugins\Polyglot\Legende" | Out-Null
Copy-Item (Join-Path $P 'SKSE\Plugins\Polyglot\Legende\*.json') "$out\SKSE\Plugins\Polyglot\Legende\"
# 1.3.3 in-game guide for Mod Atlas (optional; harmless without it), built from tools/make_atlas.py
python -I (Join-Path $P 'tools\make_atlas.py') | Out-Null; if ($LASTEXITCODE) { throw 'Mod Atlas pack failed' }
New-Item -ItemType Directory -Force "$out\SKSE\Plugins\SkyrimTutorials\Packs" | Out-Null
Copy-Item (Join-Path $P 'dist\lenceviox-legende.json') "$out\SKSE\Plugins\SkyrimTutorials\Packs\"
Copy-Item (Join-Path $P 'dist\Legende - README.txt'), (Join-Path $P 'dist\Legende - LICENSE.txt') $out   # GPL-3 (Tamriel Renown code) + short readme; own names: other mods ship README.txt too
# overlay textures, aura meshes and textures, Overlays.ini, example kill rules
Copy-Item (Join-Path $P 'dist\Overlays.ini') "$out\SKSE\Plugins\Legende\"
Copy-Item (Join-Path $P 'dist\Alignment') "$out\SKSE\Plugins\Legende\" -Recurse
python -I (Join-Path $P 'tools\take_aura_assets.py') (Join-Path $P 'vendor\ETHOS') $out; if ($LASTEXITCODE) { throw 'aura assets failed' }   # own folder names
Copy-Item (Join-Path $P 'esp\Legende.esp') $out
Copy-Item (Join-Path $P 'esp\voices\*.esp') $out
New-Item -ItemType Directory -Force "$out\Sound\Voice" | Out-Null
Copy-Item (Join-Path $P 'esp\voices\Voice\*') "$out\Sound\Voice\" -Recurse
Copy-Item (Join-Path $W 'LegendeWelt.esp') $out
Copy-Item (Join-Path $W 'Sound\Voice\LegendeWelt.esp') "$out\Sound\Voice\" -Recurse -Force
# voiced remarks (data\voices.json, tools\voices\male_eventoned.py): played by the DLL, not by dialogue records
foreach ($v in (Get-Content (Join-Path $P 'data\voices.json') -Raw | ConvertFrom-Json).voices) {
    $src = Join-Path $P ('voices\' + $v.folder.ToLower() + '\xwm')
    if (-not (Test-Path $src)) { "voice $($v.folder): no recordings"; continue }
    New-Item -ItemType Directory -Force "$out\Sound\Legende\Voice\$($v.folder)" | Out-Null
    Copy-Item "$src\*.xwm" "$out\Sound\Legende\Voice\$($v.folder)\"
}
foreach ($d in 'meshes', 'textures') { Copy-Item (Join-Path $W "$d\actors") "$out\$d\" -Recurse -Force }   # FaceGen of the herald (000008A0.nif / .dds)
foreach ($d in 'meshes', 'textures') { Copy-Item (Join-Path $W "$d\Legende") "$out\$d\" -Recurse -Force }   # estate sign (meshes\Legende\EstateSign.nif, textures\Legende\EstateSign\*.dds)
Copy-Item (Join-Path $P 'build\scripts\*.pex') "$out\Scripts\"
Copy-Item (Join-Path $P 'source\*.psc') "$out\Source\Scripts\"
# SEQ\<plugin>.seq: without it the dialogue of start game enabled quests is never loaded (greetings stayed silent)
python -I (Join-Path $P 'tools\make_seq.py') $out; if ($LASTEXITCODE) { throw 'SEQ files failed' }
Get-ChildItem $out -Recurse -File | Where-Object { $_.FullName -notmatch '\\Sound\\' } | ForEach-Object { $_.FullName.Substring($out.Length + 1) }
$snd = Get-ChildItem "$out\Sound" -Recurse -File
'Sound\Voice: {0} files, {1:N1} MB' -f $snd.Count, (($snd | Measure-Object Length -Sum).Sum / 1MB)
