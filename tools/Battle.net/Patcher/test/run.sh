#!/bin/bash
# run.sh: the original Battle.net patcher (Prepatch stub v2.70 + BNUpdate v2.72) against a rebuilt one,
# case by case, under headless wine, on a real Diablo II 1.00 install.
#
#   run.sh --ours-stub <Prepatch.exe> --ours-stub-lod <PrepatchLoD.exe> --ours-bnupdate <BNUpdate.exe> --out <dir>
#          [--orig-stub <Prepatch.exe>] [--orig-stub-lod <Prepatch.exe>] [--orig-bnupdate <BNUpdate.exe>]
#          [--cases a,b,...]
#
#   --*-stub       the Prepatch stub (the 0x29000 bytes before the archive in D2Patch_1xx.exe); the
#                  patch executable is the stub, zeros up to a 512-byte boundary, then the archive
#   --*-stub-lod   the Lord of Destruction stub (the 0x29000 bytes before the archive in LODPatch_1xx.exe),
#                  for the lod-* cases
#   --*-bnupdate   the BNUpdate.exe the `-bnupdate` cases run on its own
#   --orig-*       default: the originals in $PATCHER_BIN (Prepatch-2003-classic.exe, Prepatch-2003-lod.exe,
#                  BNUpdate-2003.exe)
#   --out          a directory for the stage, both sides' results and report.tsv
#   --cases        a subset of the cases in cases.ts (default: all)
# The originals on both sides measure the noise floor.
#
# Needs: PATCHER, a work directory outside the repo (prefixes go there); wine 11 (headless: own
# prefixes, null graphics driver, no z: drive, no desktop integration); Node 22.18+ (type stripping);
# i686-w64-mingw32-gcc (the driver); the inputs below. The comparison is compare.ts against known.tsv
# (every expected difference, with its cause).
#   PATCHER_INPUTS   D2Patch_110.mpq, D2Patch_114d.mpq, LODPatch_110.mpq, LODPatch_114d.mpq (the
#                    archives carved from the patch executables; LODPatch_114d.mpq only with PATCHER_LOD107)
#                    default $PATCHER/../scratch
#   PATCHER_BIN      the original binaries, default $PATCHER/../bin
#   PATCHER_GAME107  a Game.exe of version 1.07 (the game107 cases)
#   PATCHER_LOD107   the Lord of Destruction 1.07 fixture (files/, registry.tsv, MANIFEST.tsv; README.md);
#                    unset or missing: the lod107 cases are skipped
#   DIABINST_DISCS   the extracted 1.00 discs (tools/DiabInst/test/README.md), read only
#   MOEXTRACT        moextract.exe from tools/MoPaq2024
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
W=${PATCHER:?set PATCHER to the work directory (README.md)}
export PATCHER=$W
INPUTS=${PATCHER_INPUTS:-$W/../scratch}
BIN=${PATCHER_BIN:-$W/../bin}
: "${DIABINST_DISCS:?set DIABINST_DISCS to the extracted 1.00 discs (README.md)}"
: "${MOEXTRACT:?set MOEXTRACT to tools/MoPaq2024 moextract.exe (README.md)}"
export DIABINST_DISCS PATCHER_GAME107=${PATCHER_GAME107:-}
OS="$BIN/Prepatch-2003-classic.exe" OL="$BIN/Prepatch-2003-lod.exe" OB="$BIN/BNUpdate-2003.exe" RS= RL= RB= OUT= CASES=
while [ $# -gt 0 ]; do
  case "$1" in
    --orig-stub) OS=$2; shift 2 ;;
    --orig-stub-lod) OL=$2; shift 2 ;;
    --orig-bnupdate) OB=$2; shift 2 ;;
    --ours-stub) RS=$2; shift 2 ;;
    --ours-stub-lod) RL=$2; shift 2 ;;
    --ours-bnupdate) RB=$2; shift 2 ;;
    --out) OUT=$2; shift 2 ;;
    --cases) CASES=$2; shift 2 ;;
    *) echo "unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$RS" ] && [ -n "$RL" ] && [ -n "$RB" ] && [ -n "$OUT" ] || { sed -n '2,30p' "$0"; exit 2; }
for f in "$OS" "$OL" "$OB" "$RS" "$RL" "$RB" "$INPUTS/D2Patch_110.mpq" "$INPUTS/D2Patch_114d.mpq" "$INPUTS/LODPatch_110.mpq" "$MOEXTRACT"; do
  [ -f "$f" ] || { echo "missing $f" >&2; exit 1; }
done
export PATCHER_ORIG_STUB=$(cd "$(dirname "$OS")" && pwd)/$(basename "$OS")
export PATCHER_ORIG_STUB_LOD=$(cd "$(dirname "$OL")" && pwd)/$(basename "$OL")
LOD107=${PATCHER_LOD107:-}
if [ -n "$LOD107" ] && [ ! -f "$LOD107/MANIFEST.tsv" ]; then echo "PATCHER_LOD107=$LOD107 has no MANIFEST.tsv: the lod107 cases are skipped" >&2; LOD107=; fi
[ -z "$LOD107" ] || [ -f "$INPUTS/LODPatch_114d.mpq" ] || { echo "missing $INPUTS/LODPatch_114d.mpq (needed with PATCHER_LOD107)" >&2; exit 1; }

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
ST=$OUT/stage
rm -rf "$ST"
mkdir -p "$ST"
# wine sees only this environment (run.ts does the same): nothing of the caller's leaks into the
# programs' environment blocks, and the locale is fixed
WINEDIR=$(dirname "$(command -v wine)")
wenv() { env -i PATH="$WINEDIR:/usr/bin:/bin" HOME="$HOME" USER="$USER" LANG=en_US.UTF-8 WINEDEBUG=-all \
  WINEDLLOVERRIDES='winemenubuilder.exe,winebrowser.exe=d;mscoree,mshtml=' MVK_CONFIG_LOG_LEVEL=0 "$@"; }

# the drivers: ours, and the DiabInst one for the 1.00 install
i686-w64-mingw32-gcc -O1 -Wall -Wextra -Werror -o "$ST/drive.exe" "$HERE/drive.c" -luser32 -ladvapi32
cp "$MOEXTRACT" "$ST/moextract.exe"

# the template prefix (once): null graphics driver, no sound device
TPL=${WINE_TEMPLATE:-$W/wineprefix}
if [ ! -d "$TPL" ]; then
  wenv WINEPREFIX="$TPL" timeout 300 wineboot -i >/dev/null 2>&1
  wenv WINEPREFIX="$TPL" timeout 120 wine reg add 'HKCU\Software\Wine\Drivers' /v Graphics /d null /f >/dev/null 2>&1
  wenv WINEPREFIX="$TPL" timeout 120 wine reg add 'HKCU\Software\Wine\Drivers' /v Audio /d '' /f >/dev/null 2>&1
  wenv WINEPREFIX="$TPL" timeout 120 wineserver -w
fi
grep -q '"Graphics"="null"' "$TPL/user.reg" || { echo "$TPL has no null graphics driver" >&2; exit 1; }

# the base prefix (once), made safe: no z: drive (nothing outside the prefix is visible), the shell
# folders the template links to the owner's home (Desktop, Documents...) become plain folders, D: is
# a CD-ROM (the installer's)
BASE=$W/wineprefix-p-base
if [ ! -d "$BASE" ]; then
  wenv WINEPREFIX="$TPL" wineserver -k 2>/dev/null || true
  cp -cRp "$TPL" "$BASE"
  rm -f "$BASE/dosdevices/z:"
  for u in "$BASE"/drive_c/users/*/; do
    for l in "$u"*; do [ -L "$l" ] && rm "$l" && mkdir "$l"; done
  done
  mkdir -p "$BASE/discs/install"
  ln -s ../discs/install "$BASE/dosdevices/d:"
  wenv WINEPREFIX="$BASE" timeout 120 wine reg add 'HKLM\Software\Wine\Drives' /v 'd:' /d cdrom /f >/dev/null 2>&1
  wenv WINEPREFIX="$BASE" timeout 120 wineserver -w
  rm -rf "$BASE/discs" "$BASE/dosdevices/d:"
fi

# the 1.00 install (once): the retail INSTALL.EXE, the DiabInst way (install100.ts)
if [ ! -d "$W/wineprefix-p-d2100" ]; then
  i686-w64-mingw32-gcc -O1 -Wall -Wextra -Werror -o "$ST/diabinst-drive.exe" "$HERE/../../../DiabInst/test/drive.c" -luser32
  sed 's/^Prompt CDKey DiabloIICDName DiabloIICDKey;/String DiabloIICDName = "TESTNAME"; String DiabloIICDKey = "AAAAAAAAAAAAAAAA";/' \
    "$DIABINST_DISCS/setupmpq/SetupDat/InstFirst.ins" > "$ST/instfirst.ins"
  grep -q 'AAAAAAAAAAAAAAAA' "$ST/instfirst.ins" || { echo "InstFirst.ins: the CD-key line was not found" >&2; exit 1; }
  node "$HERE/../../../DiabInst/test/mpq-patch.ts" "$DIABINST_DISCS/disc-install/SETUP.MPQ" "$ST/SETUP-test.MPQ" 'SetupDat\instfirst.ins' "$ST/instfirst.ins" > "$ST/mpq-patch.log"
  node "$HERE/install100.ts" --stage "$ST"
fi

# the Lord of Destruction 1.07 install (rebuilt when the fixture's manifest changes): the base prefix,
# the fixture's files under C:\ with their times, and its registry values in the 32-bit view
LP=$W/wineprefix-p-lod107
if [ -z "$LOD107" ]; then
  rm -rf "$LP"
elif ! cmp -s "$LOD107/MANIFEST.tsv" "$LP/fixture-MANIFEST.tsv"; then
  rm -rf "$LP" "$LP.tmp"
  cp -cRp "$BASE" "$LP.tmp"
  cp -cRp "$LOD107/files/." "$LP.tmp/drive_c/"
  tail -n +2 "$LOD107/registry.tsv" | while IFS=$'\t' read -r key value type data why; do
    wenv WINEPREFIX="$LP.tmp" timeout 120 wine reg add "$key" /v "$value" /t "$type" /d "$data" /reg:32 /f >/dev/null 2>&1 \
      || { echo "cannot set $key\\$value" >&2; exit 1; }
  done
  wenv WINEPREFIX="$LP.tmp" timeout 120 wineserver -w
  # every file of the manifest is in place
  tail -n +2 "$LOD107/MANIFEST.tsv" | while IFS=$'\t' read -r path size sha src; do
    f="$LP.tmp/drive_c/$(printf '%s' "${path#C:\\}" | tr '\\' /)"
    [ "$(shasum -a 256 "$f" | cut -d' ' -f1)" = "$sha" ] || { echo "fixture: $path does not match MANIFEST.tsv" >&2; exit 1; }
  done
  cp "$LOD107/MANIFEST.tsv" "$LP.tmp/fixture-MANIFEST.tsv"
  mv "$LP.tmp" "$LP"
fi

# the archives, and the files the cases need from them (control files, BNUpdate.exe, Patch.txt),
# extracted with moextract in a throwaway clone of the base prefix
L114=() A=(110 114d lod110)
[ -n "$LOD107" ] && L114=("$INPUTS/LODPatch_114d.mpq") A+=(lod114d)
node "$HERE/archives.ts" "$ST" "$INPUTS/D2Patch_110.mpq" "$INPUTS/D2Patch_114d.mpq" "$INPUTS/LODPatch_110.mpq" ${L114[@]+"${L114[@]}"} | tee "$ST/archives.log"
XP=$W/wineprefix-p-stage
wenv WINEPREFIX="$XP" wineserver -k 2>/dev/null || true
rm -rf "$XP"
cp -cRp "$BASE" "$XP"
printf '%s\r\n' prepatch.lst patch.cmd hdfiles.lst patch.lst delete.lst revert.lst BNUpdate.exe Patch.txt > "$XP/drive_c/names.lst"
cp "$MOEXTRACT" "$XP/drive_c/moextract.exe"
for a in "${A[@]}"; do
  mkdir -p "$XP/drive_c/x$a"
  cp "$ST/archives/$a.mpq" "$XP/drive_c/$a.mpq"
  (cd "$XP/drive_c/x$a" && wenv WINEPREFIX="$XP" timeout 300 wine 'C:\moextract.exe' "C:\\$a.mpq" 'C:\names.lst' > "$ST/extract-$a.log" 2>&1)
  mv "$XP/drive_c/x$a" "$ST/x/$a" 2>/dev/null || { mkdir -p "$ST/x"; mv "$XP/drive_c/x$a" "$ST/x/$a"; }
  [ -s "$ST/x/$a/patch.lst" ] && [ -s "$ST/x/$a/Patch.txt" ] || { echo "moextract did not extract $a's control files" >&2; exit 1; }
done
wenv WINEPREFIX="$XP" timeout 120 wineserver -w || wenv WINEPREFIX="$XP" wineserver -k
rm -rf "$XP"

C=()
[ -n "$CASES" ] && C=(--cases "$CASES")
node "$HERE/run.ts" --side orig --stub "$OS" --stub-lod "$OL" --bnupdate "$OB" --stage "$ST" --out "$OUT/orig" ${C[@]+"${C[@]}"} | tee "$OUT/run-orig.log"
node "$HERE/run.ts" --side ours --stub "$RS" --stub-lod "$RL" --bnupdate "$RB" --stage "$ST" --out "$OUT/ours" ${C[@]+"${C[@]}"} | tee "$OUT/run-ours.log"
node "$HERE/compare.ts" "$OUT/orig" "$OUT/ours" "$HERE/known.tsv" "$OUT/report.tsv" | tee "$OUT/summary.txt"
