#!/bin/bash
# run.sh: the Mopaq-API inside BNUpdate-2003.exe against the rebuild (PatcherMopaq2003), byte for byte,
# on the Patch_D2.mpq builds BNUpdate makes from real patches.
#
#   test/run.sh --bnupdate <BNUpdate-2003.exe> --patch <D2Patch.mpq> [--patch <D2Patch.mpq> ...]
#               --mopaq-build <dir> --mpqcat <mpqcat> --out <dir>
#
#   --bnupdate     BNUpdate 2.72 (2003-10-16), the one whose MoPaq functions the rebuild follows
#   --patch        a patch archive (D2Patch_110.mpq, ...): its patch.lst lines with a locale field are
#                  the members BNUpdate puts into Patch_D2.mpq, its members their data. The first
#                  patch builds a fresh archive; each further one is applied to the result before it
#   --mopaq-build  the build directory of tools/MoPaq2024 (libMoPaqCompat114.a, libMoPaqStorm.a,
#                  libMoPaqStormSupport.a: the tree's 1.14d Storm and PKWARE implode), under the
#                  patcher's compat (compat/Storm.cpp, compat/storm114), which is built here
#   --mpqcat       an MPQ extractor taking <archive> <member> <outfile>
#   --out          a directory for the stage and the results
#
# Each chain runs three times: the original functions, the rebuild with the tree's implode, and the
# rebuild with the 2003 implode; with flags 0 (as shipped) and 0x80 (BNUpdate -l, the list file
# kept). Every archive of the rebuild must equal the original's. Runs under wine with the caller's
# WINEPREFIX; set WINEDEBUG=-all and Graphics=null in that prefix.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
LIB=$(cd "$HERE/.." && pwd)
PATCHER=$(cd "$LIB/.." && pwd)
ROOT=$(cd "$LIB/../../../.." && pwd)
BN= BUILD= MPQCAT= OUT=
PATCHES=()
while [ $# -gt 0 ]; do
  case "$1" in
    --bnupdate) BN=$2; shift 2 ;;
    --patch) PATCHES+=("$2"); shift 2 ;;
    --mopaq-build) BUILD=$2; shift 2 ;;
    --mpqcat) MPQCAT=$2; shift 2 ;;
    --out) OUT=$2; shift 2 ;;
    *) echo "unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$BN" ] && [ -n "$BUILD" ] && [ -n "$MPQCAT" ] && [ -n "$OUT" ] && [ ${#PATCHES[@]} -gt 0 ] || { sed -n '2,21p' "$0"; exit 2; }
[ -n "${WINEPREFIX:-}" ] || { echo "set WINEPREFIX" >&2; exit 2; }

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
rm -rf "$OUT/stage"
mkdir -p "$OUT/stage/obj"
ST=$OUT/stage

# The rebuild, -Wall -Wextra -Werror as the library target; the driver linked around a hole for BNUpdate's image.
CXX=${CXX:-i686-w64-mingw32-g++}
FLAGS=(-std=c++17 -g -O2 -Wall -Wextra -Werror)
for f in MPQAPI.cpp Encrypt.cpp CRC.cpp SIGN.CPP; do
  "$CXX" "${FLAGS[@]}" -Wno-stringop-truncation -fmacro-prefix-map="$LIB/"= -x c++ -I"$LIB" -I"$PATCHER" -I"$ROOT/tools/MoPaq2024/h" \
    -c "$LIB/$f" -o "$ST/obj/$f.o"
done
"$CXX" -std=c++17 -g -O2 -w -I"$ROOT/tools/MoPaq2024/compat" -I"$ROOT/tools/MoPaq2024/h" -c "$ROOT/tools/MoPaq2024/src/md5c.cpp" -o "$ST/obj/md5c.o"
# The patcher's compat as its target builds it: Storm.cpp plain, storm114 under the game's flags.
"$CXX" -std=c++17 -g -O2 -I"$PATCHER/compat" -I"$ROOT" -c "$PATCHER/compat/Storm.cpp" -o "$ST/obj/compat-Storm.o"
for f in "$PATCHER/compat/storm114/"*.cpp; do
  "$CXX" -std=c++17 -g -O2 -w -fms-extensions -fwrapv -include "$ROOT/Source/D2Headers/d2_platform.h" \
    -include "$ROOT/Redivivus/d2_hand.h" -DD2_OS_WIN=1 -DD2_TARGET_CLIENT=1 -DD2_ARCH_X86=1 -I"$ROOT" \
    -c "$f" -o "$ST/obj/compat114-$(basename "$f" .cpp).o"
done
"$CXX" "${FLAGS[@]}" -I"$LIB" -I"$PATCHER" -c "$HERE/implode.cpp" -o "$ST/obj/implode.o"
"$CXX" "${FLAGS[@]}" -I"$LIB" -I"$PATCHER" -c "$HERE/mopaq2003test.cpp" -o "$ST/obj/mopaq2003test.o"
"$CXX" -o "$ST/mopaq2003test.exe" "$ST/obj/"*.o -Wl,--image-base,0x400000 -Wl,--section-start=.bnimg=0x401000 -Wl,-Ttext=0x448000 -Wl,--disable-dynamicbase -static -static-libgcc -static-libstdc++ \
  -Wl,--start-group "$BUILD/libMoPaqCompat114.a" "$BUILD/libMoPaqStorm.a" "$BUILD/libMoPaqStormSupport.a" -Wl,--end-group \
  -lwinmm -lgdi32 -luser32 -ladvapi32 -lversion -lole32 -lcomctl32 -lshlwapi
cp "$BN" "$ST/BNUpdate-2003.exe"

# The members: per patch, every patch.lst line with a locale (name;member;lcid), in list order.
i=0
for p in "${PATCHES[@]}"; do
  i=$((i + 1))
  d=$ST/p$i
  mkdir -p "$d/m"
  "$MPQCAT" "$p" patch.lst "$d/patch.lst" > /dev/null 2>&1
  n=0
  : > "$d/members.lst"
  while IFS=';' read -r name member lcid; do
    lcid=${lcid%$'\r'}
    [ -n "$lcid" ] || continue
    n=$((n + 1))
    "$MPQCAT" "$p" "$member" "$d/m/$n" > /dev/null 2>&1
    printf '%s\t%s\tp%d\\m\\%d\n' "$name" "$lcid" "$i" "$n" >> "$d/members.lst"
  done < "$d/patch.lst"
  echo "patch $i: $n members"
done

run() {
  (cd "$ST" && WINEDEBUG=-all WINEDLLOVERRIDES="winedbg.exe=d;winemenubuilder.exe=d;winebrowser.exe=d" \
    wine mopaq2003test.exe "$@")
}

fail=0
for flags in 0x0 0x80; do
  for side in orig new new-origimplode; do
    base=-
    for ((k = 1; k <= ${#PATCHES[@]}; k++)); do
      outname=$side-$flags-$k.mpq
      case $side in
        orig) run orig BNUpdate-2003.exe "$base" "$outname" $flags "p$k\\members.lst" ;;
        new) run new BNUpdate-2003.exe "$base" "$outname" $flags "p$k\\members.lst" ;;
        new-origimplode) run new BNUpdate-2003.exe "$base" "$outname" $flags "p$k\\members.lst" orig-implode ;;
      esac
      # Every chain continues from the original's archive, so each step is compared on equal input.
      base=orig-$flags-$k.mpq
    done
  done
  for ((k = 1; k <= ${#PATCHES[@]}; k++)); do
    for side in new new-origimplode; do
      a=$ST/orig-$flags-$k.mpq b=$ST/$side-$flags-$k.mpq
      if cmp -s "$a" "$b"; then
        echo "SAME   flags $flags patch $k $side ($(wc -c < "$a" | tr -d ' ') bytes)"
      else
        echo "DIFFER flags $flags patch $k $side: $(cmp "$a" "$b" 2>&1 | head -1)"
        fail=1
      fi
    done
  done
done
exit $fail
