#!/usr/bin/env bash
# Line and function coverage of the server library's game modules by the test programs.
#
#   Redivivus/tools/coverage.sh <build-dir> [ctest -R regex] [ctest -E regex]
#
# The third argument is the tests to leave out (ctest -E). It defaults to redivivus_server_test,
# which binds TCP port 4000; pass an empty string ('') to run every test the -R regex selects:
#
#   coverage.sh build                                   every test but redivivus_server_test
#   coverage.sh build '^redivivus_engine_test$'         the engine test alone
#   coverage.sh build . 'drlg'                          every test but those matching drlg
#   coverage.sh build . ''                              every test, the server test too
#
# The build directory is a clang build configured with -DREDIVIVUS_COVERAGE=ON and
# -DREDIVIVUS_SERVER=ON whose test programs are built (ninja d2_tests). The script runs ctest,
# merges the profiles and prints one row per module (Source/<module>), plus the total. The
# cases that need the game's tables count only when the build has RD_TEST_DATA_DIR set.
# Needs llvm-profdata and llvm-cov on PATH, or xcrun on macOS. Writes into <build>/coverage.
set -euo pipefail

build=${1:?usage: coverage.sh <build-dir> [ctest -R regex] [ctest -E regex]}
filter=${2:-.}
exclude=${3-^redivivus_server_test\$}
build=$(cd "$build" && pwd)
source_dir=$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$build/CMakeCache.txt")
out="$build/coverage"

if command -v llvm-profdata >/dev/null 2>&1; then
    profdata=(llvm-profdata); cov=(llvm-cov)
elif command -v xcrun >/dev/null 2>&1; then
    profdata=(xcrun llvm-profdata); cov=(xcrun llvm-cov)
else
    echo "coverage.sh: llvm-profdata and llvm-cov not found" >&2; exit 1
fi

rm -rf "$out" && mkdir -p "$out"
status=0
exclude_args=()
if [ -n "$exclude" ]; then exclude_args=(-E "$exclude"); fi
(cd "$build" && LLVM_PROFILE_FILE="$out/%p-%m.profraw" ctest -R "$filter" ${exclude_args[@]+"${exclude_args[@]}"} --output-on-failure) \
    > "$out/ctest.log" 2>&1 || status=$?
tail -n 3 "$out/ctest.log"
"${profdata[@]}" merge -sparse "$out"/*.profraw -o "$out/all.profdata"

objects=()
for t in redivivus_engine_test redivivus_drlg_test redivivus_server_test; do
    if [ -x "$build/$t" ]; then
        if [ ${#objects[@]} -eq 0 ]; then objects+=("$build/$t"); else objects+=(-object "$build/$t"); fi
    fi
done
"${cov[@]}" report "${objects[@]}" -instr-profile="$out/all.profdata" > "$out/report.txt" 2>/dev/null

python3 - "$out/report.txt" "$source_dir" <<'PY'
import collections, re, sys
report, root = sys.argv[1], sys.argv[2].rstrip('/') + '/'
modules = ('D2CMP', 'D2Common', 'D2Game', 'D2Hell', 'D2Lang', 'D2Net', 'Fog', 'Storm')
total = collections.defaultdict(lambda: [0, 0, 0, 0])
for row in open(report):
    cols = row.split()
    if len(cols) < 10:
        continue
    m = re.match(r'Source/([^/]+)/', cols[0].replace(root, ''))
    if not m or m.group(1) not in modules:
        continue
    try:
        funcs, funcs_missed, lines, lines_missed = int(cols[4]), int(cols[5]), int(cols[7]), int(cols[8])
    except ValueError:
        continue
    t = total[m.group(1)]
    t[0] += lines; t[1] += lines - lines_missed; t[2] += funcs; t[3] += funcs - funcs_missed
pct = lambda a, b: 100.0 * a / b if b else 0.0
print('|module|lines|hit|line %|functions|hit|function %|')
print('|-|-|-|-|-|-|-|')
sums = [0, 0, 0, 0]
for name in sorted(total):
    t = total[name]
    sums = [a + b for a, b in zip(sums, t)]
    print(f'|{name}|{t[0]}|{t[1]}|{pct(t[1], t[0]):.2f}|{t[2]}|{t[3]}|{pct(t[3], t[2]):.2f}|')
print(f'|total|{sums[0]}|{sums[1]}|{pct(sums[1], sums[0]):.2f}|{sums[2]}|{sums[3]}|{pct(sums[3], sums[2]):.2f}|')
mean = sum(pct(t[1], t[0]) for t in total.values()) / max(len(total), 1)
print(f'\nmean of the module line percentages: {mean:.2f}')
PY
exit $status
