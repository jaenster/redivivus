#!/bin/bash
# run.sh: the original Diablo II 1.00 INSTALL.EXE against a rebuilt one, case by case, under headless wine.
#
#   run.sh --orig <INSTALL.EXE> --ours <INSTALL.EXE> --out <dir> [--unin-orig <DIIUnin.exe>]
#          [--unin-ours <DIIUnin.exe>] [--cases a,b,...]
#
#   --orig, --ours   the two installers; the same file twice measures the noise floor
#   --out            a directory for the stage, both sides' results and report.tsv
#   --unin-orig/-ours  the uninstaller the cross-check runs on that side's install (default: the
#                    DIIUnin.exe the install itself put in C:\windows, i.e. the original)
#   --cases          a subset of the cases in cases.ts (default: all)
#
# Needs: DIABINST, a work directory outside the repo (prefixes go there); wine (headless: each side
# gets its own prefix cloned from $DIABINST/wineprefix-h-base, null graphics driver, no z: drive, no
# desktop integration); Node 22.18+ (type stripping); i686-w64-mingw32-gcc (the driver); the extracted
# discs in $DIABINST_DISCS (default $DIABINST/disc100): disc-{install,play,cinematics} and
# setupmpq/SetupDat; and moextract.exe from tools/MoPaq2024 (MOEXTRACT, README.md). The comparison is
# compare.ts against known.tsv (every expected difference, with its cause).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
DIAB=${DIABINST:?set DIABINST to the work directory (README.md)}
DISCS=${DIABINST_DISCS:-$DIAB/disc100}
export DIABINST=$DIAB DIABINST_DISCS=$DISCS
ORIG= OURS= OUT= UO= UR= CASES=
while [ $# -gt 0 ]; do
  case "$1" in
    --orig) ORIG=$2; shift 2 ;;
    --ours) OURS=$2; shift 2 ;;
    --out) OUT=$2; shift 2 ;;
    --unin-orig) UO=$2; shift 2 ;;
    --unin-ours) UR=$2; shift 2 ;;
    --cases) CASES=$2; shift 2 ;;
    *) echo "unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$ORIG" ] && [ -n "$OURS" ] && [ -n "$OUT" ] || { sed -n '2,18p' "$0"; exit 2; }
for d in disc-install disc-play disc-cinematics; do
  [ -d "$DISCS/$d" ] || { echo "missing $DISCS/$d (extract the ISO, see README.md)" >&2; exit 1; }
done

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
ST=$OUT/stage
rm -rf "$ST"
mkdir -p "$ST"

# the driver
i686-w64-mingw32-gcc -O1 -Wall -Wextra -Werror -o "$ST/drive.exe" "$HERE/drive.c" -luser32

# the base prefix, made once from the configured template prefix (diabinst/wineprefix: null graphics
# driver). Made safe here: no z: drive (nothing outside the prefix is visible), the shell folders the
# template links to the owner's home (Desktop, Documents...) become plain folders, D: is a CD-ROM.
BASE=$DIAB/wineprefix-h-base
if [ ! -d "$BASE" ]; then
  TPL=${WINE_TEMPLATE:-$DIAB/wineprefix}
  grep -q '"Graphics"="null"' "$TPL/user.reg" || { echo "$TPL has no null graphics driver" >&2; exit 1; }
  WINEPREFIX=$TPL wineserver -k 2>/dev/null || true
  cp -cRp "$TPL" "$BASE"
  rm -f "$BASE/dosdevices/z:"
  for u in "$BASE"/drive_c/users/*/; do
    for l in "$u"*; do [ -L "$l" ] && rm "$l" && mkdir "$l"; done
  done
  mkdir -p "$BASE/discs/install"
  ln -s ../discs/install "$BASE/dosdevices/d:"
  WINEPREFIX=$BASE WINEDEBUG=-all WINEDLLOVERRIDES='winemenubuilder.exe=d;mscoree,mshtml=' \
    timeout 120 wine reg add 'HKLM\Software\Wine\Drives' /v 'd:' /d cdrom /f >/dev/null 2>&1
  # no sound device: the installer plays its .wav files, which must not reach the owner's speakers
  WINEPREFIX=$BASE WINEDEBUG=-all WINEDLLOVERRIDES='winemenubuilder.exe=d;mscoree,mshtml=' \
    timeout 120 wine reg add 'HKCU\Software\Wine\Drivers' /v Audio /d '' /f >/dev/null 2>&1
  WINEPREFIX=$BASE wineserver -w
  rm -rf "$BASE/discs" "$BASE/dosdevices/d:"
fi

# the test disc's SETUP.MPQ: InstFirst.ins with the CD-key prompt replaced by fixed fake values
# (README.md, "The CD key"); everything else in the archive is byte for byte the shipped one
sed 's/^Prompt CDKey DiabloIICDName DiabloIICDKey;/String DiabloIICDName = "TESTNAME"; String DiabloIICDKey = "AAAAAAAAAAAAAAAA";/' \
  "$DISCS/setupmpq/SetupDat/InstFirst.ins" > "$ST/instfirst.ins"
grep -q 'AAAAAAAAAAAAAAAA' "$ST/instfirst.ins" || { echo "InstFirst.ins: the CD-key line was not found" >&2; exit 1; }
node "$HERE/mpq-patch.ts" "$DISCS/disc-install/SETUP.MPQ" "$ST/SETUP-test.MPQ" 'SetupDat\instfirst.ins' "$ST/instfirst.ins" > "$ST/mpq-patch.log"

U1=() U2=() C=()
[ -n "$UO" ] && U1=(--unin "$UO")
[ -n "$UR" ] && U2=(--unin "$UR")
[ -n "$CASES" ] && C=(--cases "$CASES")
node "$HERE/run.ts" --side orig --exe "$ORIG" --stage "$ST" --out "$OUT/orig" ${U1[@]+"${U1[@]}"} ${C[@]+"${C[@]}"} | tee "$OUT/run-orig.log"
node "$HERE/run.ts" --side ours --exe "$OURS" --stage "$ST" --out "$OUT/ours" ${U2[@]+"${U2[@]}"} ${C[@]+"${C[@]}"} | tee "$OUT/run-ours.log"
node "$HERE/compare.ts" "$OUT/orig" "$OUT/ours" "$HERE/known.tsv" "$OUT/report.tsv" | tee "$OUT/summary.txt"
