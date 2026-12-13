#!/usr/bin/env bash
# The test programs under AddressSanitizer and UndefinedBehaviorSanitizer.
#
#   Redivivus/tools/sanitize.sh <build-dir> [ctest -R regex] [ctest -E regex]
#
# The build directory is a clang build configured with -DREDIVIVUS_SANITIZE=address,undefined
# and -DREDIVIVUS_SERVER=ON whose test programs are built (ninja d2_tests). The third argument
# is the tests to leave out (ctest -E); it defaults to redivivus_server_test, which binds TCP
# port 4000. Both sanitizers log every report and go on (-fsanitize-recover). The reports land in
# <build>/sanitize/report.<pid> (one log for both), with the UBSan sites 1.14d shares suppressed by
# Redivivus/tools/ubsan.supp. A clean run prints no report file.
set -euo pipefail

build=${1:?usage: sanitize.sh <build-dir> [ctest -R regex] [ctest -E regex]}
filter=${2:-.}
exclude=${3-^redivivus_server_test}
build=$(cd "$build" && pwd)
tools=$(cd "$(dirname "$0")" && pwd)
out="$build/sanitize"

rm -rf "$out" && mkdir -p "$out"
exclude_args=()
if [ -n "$exclude" ]; then exclude_args=(-E "$exclude"); fi
status=0
(cd "$build" &&
    UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=0:suppressions=$tools/ubsan.supp:log_path=$out/report" \
    ASAN_OPTIONS="detect_leaks=0:halt_on_error=0:suppressions=$tools/asan.supp:log_path=$out/report" \
    ctest -R "$filter" ${exclude_args[@]+"${exclude_args[@]}"} --output-on-failure) \
    > "$out/ctest.log" 2>&1 || status=$?
tail -n 3 "$out/ctest.log"
reports=$(find "$out" -name "report.*" | sort)
if [ -n "$reports" ]; then
    echo "sanitizer reports:"
    for f in $reports; do
        echo "  $f: $(grep -c 'runtime error\|ERROR: AddressSanitizer' "$f") report(s)"
    done
    status=1
fi
exit $status
