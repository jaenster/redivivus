#!/bin/bash
# run.sh: the original MoPaq/Signature tools against the rebuilt ones, case for case, byte for byte.
#
#   tools/MoPaq2024/test/run.sh --orig <dir> --ours <dir> --out <dir> [--ours64 <dir>] [--vm <name>] [--real <dir>]
#
#   --orig  the 2024 executables (mopaq.exe modump.exe mocheck.exe moextract.exe mounpaq.exe
#           mpqcmp.exe mpqcrc.exe Signature.exe)
#   --ours  the rebuilt ones: a build directory (its tools/MoPaq2024 and tools/Signature are searched)
#           or a directory holding the eight .exe files
#   --out   a fresh directory for the stage, the results and report.tsv
#   --ours64  an x86_64 build of the rebuilt tools (cmake/mingw-x86_64.cmake), searched as --ours. Its
#           mpqcmp.exe then runs the mpqcmp cases on the rebuilt side, so that the x64 original is
#           compared with an x64 rebuild: the original's defect at mpqcmp.cpp:703 faults only at 64 bits
#   --vm    run on a Parallels Windows VM (prlctl exec, as SYSTEM, nothing on screen) instead of
#           under wine. The out directory must be inside the host directory shared into the guest
#           ($VM_SHARE_HOST, default ~/code, seen as $VM_SHARE_UNC, default \\Mac\code). The cases run
#           in C:\mopaq-cmp-run on the guest, which is removed afterwards.
#   --real  a directory with read-only Blizzard archives (Patch_D2.mpq, d2data.mpq, ver-IX86-1.mpq);
#           they are copied, never written
#
# The inputs come from gen-inputs.ts (fixed seed), the cases from cases.cmd, the comparison from
# compare.ts against known.tsv (every expected difference, with its cause). Needs Node 22.18+.
# Signature MakeKey and Random need the user's default CryptoAPI key container. Under --vm the run
# creates one for SYSTEM when there is none and deletes it again at the end; wine has none, so there
# both builds fail the same way.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ORIG= OURS= OURS64= OUT= VM= REAL=
while [ $# -gt 0 ]; do
  case "$1" in
    --orig) ORIG=$2; shift 2 ;;
    --ours) OURS=$2; shift 2 ;;
    --ours64) OURS64=$2; shift 2 ;;
    --out) OUT=$2; shift 2 ;;
    --vm) VM=$2; shift 2 ;;
    --real) REAL=$2; shift 2 ;;
    *) echo "unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$ORIG" ] && [ -n "$OURS" ] && [ -n "$OUT" ] || { sed -n '2,23p' "$0"; exit 2; }
TOOLS="mopaq modump mocheck moextract mounpaq mpqcmp mpqcrc Signature"

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
ST=$OUT/stage
rm -rf "$ST"
mkdir -p "$ST/bin/orig" "$ST/bin/ours" "$ST/work"
for t in $TOOLS; do
  cp "$ORIG/$t.exe" "$ST/bin/orig/"
  f=$(find "$OURS" -maxdepth 3 -name "$t.exe" | head -1)
  [ -n "$f" ] || { echo "no $t.exe under $OURS" >&2; exit 1; }
  cp "$f" "$ST/bin/ours/"
done
if [ -n "$OURS64" ]; then
  mkdir -p "$ST/bin/ours64"
  f=$(find "$OURS64" -maxdepth 3 -name mpqcmp.exe | head -1)
  [ -n "$f" ] || { echo "no mpqcmp.exe under $OURS64" >&2; exit 1; }
  cp "$f" "$ST/bin/ours64/"
fi
node "$HERE/gen-inputs.ts" "$ST/inputs"
for side in orig ours; do cp -Rp "$ST/inputs" "$ST/work/$side"; done
rm -rf "$ST/inputs"
# cmd.exe finds labels by byte offset and misreads a batch file with LF line ends: give it CRLF
sed $'s/\r*$/\r/' "$HERE/cases.cmd" > "$ST/cases.cmd"
if [ -n "$REAL" ]; then
  mkdir -p "$ST/real"
  for m in Patch_D2 d2data ver-IX86-1; do
    [ -f "$REAL/$m.mpq" ] && cp -p "$REAL/$m.mpq" "$ST/real/"
  done
  chmod a-w "$ST/real/"*.mpq
fi

if [ -z "$VM" ]; then
  # wine: no crash dialog (winedbg disabled), no console noise
  (cd "$ST" && WINEDEBUG=-all WINEDLLOVERRIDES="winedbg.exe=d" wine cmd /c cases.cmd) > "$OUT/run.log" 2>&1 || true
else
  SHARE_HOST=${VM_SHARE_HOST:-$HOME/code}
  SHARE_UNC=${VM_SHARE_UNC:-'\\Mac\code'}
  case "$ST" in "$SHARE_HOST"/*) ;; *) echo "--out must be under $SHARE_HOST for --vm" >&2; exit 1 ;; esac
  UNC="$SHARE_UNC$(echo "${ST#"$SHARE_HOST"}" | tr / '\\')"
  G='C:\mopaq-cmp-run'
  # the default key container for SYSTEM, only when there is none; removed again below
  PS_HAS='try { $p=New-Object Security.Cryptography.CspParameters 1,"Microsoft Enhanced Cryptographic Provider v1.0"; $p.Flags="UseExistingKey,UseDefaultKeyContainer"; $null=New-Object Security.Cryptography.RSACryptoServiceProvider $p; "yes" } catch { "no" }'
  # the key pair is only made, and the container only created, when the key is first used (KeySize)
  PS_MAKE='$p=New-Object Security.Cryptography.CspParameters 1,"Microsoft Enhanced Cryptographic Provider v1.0"; $p.Flags="UseDefaultKeyContainer"; $r=New-Object Security.Cryptography.RSACryptoServiceProvider $p; $null=$r.KeySize'
  PS_DROP='$p=New-Object Security.Cryptography.CspParameters 1,"Microsoft Enhanced Cryptographic Provider v1.0"; $p.Flags="UseDefaultKeyContainer"; $r=New-Object Security.Cryptography.RSACryptoServiceProvider $p; $r.PersistKeyInCsp=$false; $r.Clear()'
  # prlctl exec sometimes fails with "PrlJob_GetRetCode: Invalid argument" before running anything:
  # retry. It also drops quotes, so PowerShell gets its script base64-encoded (UTF-16LE).
  vm() {
    local out try
    for try in 1 2 3 4 5; do
      out=$(prlctl exec "$VM" "$@" 2>&1 | tr -d '\r') || true
      case "$out" in *PrlJob_*) sleep 2 ;; *) printf '%s\n' "$out"; return 0 ;; esac
    done
    echo "prlctl exec failed: $out" >&2
    return 1
  }
  ps() {
    vm powershell -NoProfile -NonInteractive -EncodedCommand \
      "$(printf %s "\$ProgressPreference='SilentlyContinue'; $1" | iconv -t UTF-16LE | base64)" |
      grep -v '^#< CLIXML\|^<Objs' || true
  }
  had=$(ps "$PS_HAS" | grep -x -m1 'yes\|no' || true)
  if [ "$had" != yes ]; then
    ps "$PS_MAKE" >/dev/null
    [ "$(ps "$PS_HAS" | grep -x -m1 'yes\|no')" = yes ] || echo "warning: no default key container; MakeKey and Random will fail on both sides" >&2
  fi
  vm cmd /c "rmdir /s /q $G 2>nul & robocopy $UNC $G /MIR /NFL /NDL /NJH /NJS /NP >nul & call $G\\cases.cmd & robocopy $G\\work $UNC\\work /MIR /NFL /NDL /NJH /NJS /NP >nul & cd /d C:\\ & rmdir /s /q $G" > "$OUT/run.log" 2>&1 || true
  if [ "$had" != yes ]; then
    ps "$PS_DROP" >/dev/null
    [ "$(ps "$PS_HAS" | grep -x -m1 'yes\|no')" = no ] || echo "warning: the default key container made for this run is still there" >&2
  fi
fi

node "$HERE/compare.ts" "$ST" "$HERE/known.tsv" | tee "$OUT/summary.txt"
