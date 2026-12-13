#!/bin/sh
# Builds the tree with GCC (cmake/linux-gcc.cmake) on Linux and runs the tests, all inside a
# BuildKit build (Dockerfile here): no container is started and nothing is published.
#
#   Redivivus/tools/linux-gcc/run.sh <id> <out-dir> [cmake args...]
#
#   <id>              names the cached build directory; reuse it for an incremental rebuild
#   <out-dir>         receives configure.log, build.log, ctest.log and status
#   D2_GCC_PLATFORM   docker platform, default the host's. linux/arm64 has an unsigned plain char
#                     (-fsigned-char in cmake/linux-modern.cmake overrides it); linux/amd64 runs
#                     x86_64 GCC under emulation.
#   RD_TEST_DATA_DIR  a directory holding the 1.14d MPQs for the `data` tests (empty: they skip).
#                     It is sent as a build context: point it at a folder with only the MPQs.
#   D2_GCC_JOBS       build jobs, default 4
#   D2_GCC_TARGETS    ninja targets, default "d2_tests redivivus_engine_test"
#   D2_GCC_CTEST      ctest arguments (default -E redivivus_server_test, which binds port 4000)
#   D2_GCC_ADD_HOSTS  extra --add-host entries ("host:ip ..."), for a Docker whose DNS is broken
#
# Example, optimised, with gcc's warnings:
#   run.sh o2 /tmp/gcc-o2 "-DCMAKE_CXX_FLAGS='-O2 -Wall -Wextra'"
set -eu
[ $# -ge 2 ] || { sed -n '2,22p' "$0"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../../.." && pwd)
id=$1; out=$2; shift 2
data=${RD_TEST_DATA_DIR:-}
if [ -z "$data" ]; then data=$(mktemp -d); fi
platform=${D2_GCC_PLATFORM:-}
hosts=
for h in ${D2_GCC_ADD_HOSTS:-}; do hosts="$hosts --add-host $h"; done
# shellcheck disable=SC2086
docker build ${platform:+--platform "$platform"} $hosts \
    --build-context src="$src" --build-context data="$data" \
    --build-arg D2_GCC_ID="$id${platform:+-$(echo "$platform" | tr / -)}" \
    --build-arg D2_GCC_CMAKE_ARGS="$*" \
    --build-arg D2_GCC_JOBS="${D2_GCC_JOBS:-4}" \
    --build-arg D2_GCC_TARGETS="${D2_GCC_TARGETS:-d2_tests redivivus_engine_test}" \
    --build-arg D2_GCC_CTEST="${D2_GCC_CTEST:--E redivivus_server_test}" \
    --build-arg D2_GCC_NONCE="$(date +%s)" \
    --target logs --output type=local,dest="$out" "$here"
cat "$out/status"
