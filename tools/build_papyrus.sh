#!/bin/bash
# Legende - compiles source/*.psc into build/scripts (same setup as Heartbound's build_papyrus.sh)
P="$(cd "$(dirname "$0")/.." && pwd)"
G="C:/Steam/steamapps/common/Skyrim Special Edition"
cd "$P"
mkdir -p build/scripts
rm -f build/scripts/*.pex
fail=0
for f in source/*.psc; do
  out=$("$G/Papyrus Compiler/PapyrusCompiler.exe" "$f" -f="$G/Data/Source/Scripts/TESV_Papyrus_Flags.flg" -i="source;$G/Data/Source/Scripts;tools/papyrus-stubs" -o=build/scripts 2>&1)
  echo "$out" | grep -q "0 failed" || { echo "$out" | grep -E "\.psc\(|error" ; fail=1; }
done
ls build/scripts
exit $fail
