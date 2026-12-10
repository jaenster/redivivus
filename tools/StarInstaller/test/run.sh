#!/bin/bash
# run.sh: the native behaviour test of the reconstructed Mac installer (README.md, "Native behaviour
# test"), and on request the structural check.
#
#   run.sh [--binary <Diablo_II_Installer_Fork0>] [--rsrc <resource fork>] [--work <dir>]
#          [--structural <launcher>]
#
#   --binary      the original installer (its data fork: the installer PEF, then the Storm
#                 fragment); default $STARINSTALLER_BINARY
#   --rsrc        the installer's resource fork (the page STR#s, its 'vers'); default
#                 $STARINSTALLER_RSRC, else <binary> with Fork0 -> Fork1, else Fork_1 two folders above
#                 the media folder (the survey). Without it the tests that need it are skipped
#   --work        scratch space outside the repo (default: a new temporary directory, removed at
#                 the end); the build, the archives and the wine prefix go there
#   --structural  also run structural.ts (with its data check), with this launcher: the disc
#                 application Diablo_II_Installer, whose data fork is the launcher PEF. The survey's
#                 globals.tsv two folders above the media folder, when there, gives the data
#                 check's extents
#
# Needs: STARINSTALLER_MEDIA, the disc's media folder (DiabloIISounds.mpq, InstallerResources.mpq,
# InstallerTome.mpq); a host C++17 compiler
# (CXX); Node 22.18+ (type stripping). For the Windows comparison of test 4:
# i686-w64-mingw32-g++ and wine, run headless in a throwaway clone of STARINSTALLER_WINEPREFIX
# (default .../d2-surveys/diabinst/wineprefix-h-base, else .../diabinst/wineprefix: null graphics
# driver, no sound, no z: drive): WINEDEBUG=-all, no menu builder, and its wineserver is stopped and
# the clone deleted at the end. Without them the Windows comparison is skipped and said so.
#
# Exit status: 0 when every test passes, 1 otherwise.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BINARY=${STARINSTALLER_BINARY:-}
MEDIA=${STARINSTALLER_MEDIA:?set STARINSTALLER_MEDIA to the folder with DiabloIISounds.mpq}
WORK= LAUNCHER= RSRC=${STARINSTALLER_RSRC:-}
while [ $# -gt 0 ]; do
  case "$1" in
    --binary) BINARY=$2; shift 2 ;;
    --work) WORK=$2; shift 2 ;;
    --structural) LAUNCHER=$2; shift 2 ;;
    --rsrc) RSRC=$2; shift 2 ;;
    *) echo "unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$BINARY" ] && [ -f "$BINARY" ] || { echo "no installer binary (--binary or STARINSTALLER_BINARY)" >&2; exit 2; }
[ -f "$MEDIA/DiabloIISounds.mpq" ] || { echo "no $MEDIA/DiabloIISounds.mpq" >&2; exit 2; }
NODE=${NODE:-node}
SURVEY=$(cd "$MEDIA/../.." 2>/dev/null && pwd || true)
if [ -z "$RSRC" ]; then
  for c in "${BINARY%Fork0}Fork1" "$SURVEY/Fork_1"; do
    [ -z "$RSRC" ] && [ -f "$c" ] && [ "$c" != "$BINARY" ] && RSRC=$c
  done
fi

CLEAN_WORK=
if [ -z "$WORK" ]; then
  WORK=$(mktemp -d "${TMPDIR:-/tmp}/starinstaller-test.XXXXXX")
  CLEAN_WORK=1
fi
mkdir -p "$WORK"
WORK=$(cd "$WORK" && pwd)
case "$WORK/" in "$(cd "$HERE/../../.." && pwd)/"*) echo "--work must be outside the repo" >&2; exit 2 ;; esac

PFX=
cleanup() {
  if [ -n "$PFX" ] && [ -d "$PFX" ]; then
    WINEPREFIX=$PFX wineserver -k 2>/dev/null || true
    rm -rf "$PFX"
  fi
  [ -n "$CLEAN_WORK" ] && rm -rf "$WORK"
  return 0
}
trap cleanup EXIT

status=0
step() { # <label> <command...>
  echo
  if ! "${@:2}"; then
    echo "FAILED: $1"
    status=1
  fi
}

echo "== build"
"$HERE/native/build.sh" "$WORK/build"
B=$WORK/build

step "test 1: Crypt" "$B/native_test" crypt
step "test 2: CD key" "$B/native_test" cdkey
step "test 3: MPQ hash and cipher" "$B/native_test" hash
step "PKWARE implode/explode (the shims' DCL)" "$B/native_test" pkware
step "vc_rand from the binary" "$NODE" "$HERE/native/vcrand.ts" "$BINARY" "$B/native_test"

# the wine prefix for test 4b
WINE_ARGS=()
if [ -f "$B/mpq_win.exe" ] && command -v wine > /dev/null && command -v wineserver > /dev/null; then
  SURVEYS=$(cd "$HERE/../../../../../.." 2>/dev/null && pwd || true)
  TPL=${STARINSTALLER_WINEPREFIX:-}
  for c in "$SURVEYS/diabinst/wineprefix-h-base" "$SURVEYS/diabinst/wineprefix"; do
    [ -z "$TPL" ] && [ -d "$c/drive_c" ] && TPL=$c
  done
  if [ -n "$TPL" ] && [ -d "$TPL/drive_c" ]; then
    PFX=$WORK/wineprefix
    rm -rf "$PFX"
    if [ "$(uname)" = Darwin ]; then cp -cR "$TPL" "$PFX"; else cp -R --reflink=auto "$TPL" "$PFX"; fi
    rm -f "$PFX/dosdevices/z:"   # nothing outside the prefix is visible to the Windows side
    WINE_ARGS=(--wine-prefix "$PFX")
    echo
    echo "wine prefix: a clone of $TPL"
  else
    echo
    echo "no wine prefix template (STARINSTALLER_WINEPREFIX): the Windows comparison is skipped"
  fi
else
  echo
  echo "no wine or no mpq_win.exe: the Windows comparison is skipped"
fi
RSRC_ARGS=()
if [ -n "$RSRC" ]; then RSRC_ARGS=(--rsrc "$RSRC"); else echo; echo "no resource fork (--rsrc): its tests are skipped"; fi
step "tests on real data" "$NODE" "$HERE/native/test_data.ts" --bin "$B" --media "$MEDIA" --binary "$BINARY" \
  --work "$WORK/data" ${RSRC_ARGS[@]+"${RSRC_ARGS[@]}"}
step "test 4: MPQ writer" "$NODE" "$HERE/native/test_mpq.ts" --bin "$B" --media "$MEDIA" --work "$WORK/mpq" ${WINE_ARGS[@]+"${WINE_ARGS[@]}"}

if [ -n "$LAUNCHER" ]; then
  GLOBALS_ARGS=()
  [ -f "$SURVEY/globals.tsv" ] && GLOBALS_ARGS=(--globals "$SURVEY/globals.tsv")
  step "structural check and data check" "$NODE" "$HERE/structural.ts" --installer "$BINARY" --launcher "$LAUNCHER" \
    --out "$WORK/structural.tsv" ${GLOBALS_ARGS[@]+"${GLOBALS_ARGS[@]}"}
fi

echo
[ $status = 0 ] && echo "run.sh: all passed" || echo "run.sh: FAILED"
exit $status
