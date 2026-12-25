#!/usr/bin/env bash
# Builds the game's AppImage for Linux, in Docker, from this checkout:
#
#   cmake/appimage/build.sh [x86_64|arm64] [output directory]
#
# Default: this machine's architecture, into build-appimage/. The other architecture works where
# Docker can emulate it, slowly. The build and compile cache stay in the output directory's
# .cache, for the next run.
#
#   JOBS=<n>   compile jobs (default 4), and the container's CPU limit
set -euo pipefail

src="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
arch="${1:-$(uname -m)}"
out="${2:-$src/build-appimage}"
jobs="${JOBS:-4}"
case "$arch" in
    x86_64|amd64) arch=x86_64; platform=linux/amd64 ;;
    arm64|aarch64) arch=arm64; platform=linux/arm64 ;;
    *) echo "unknown architecture $arch (x86_64 or arm64)" >&2; exit 2 ;;
esac
mkdir -p "$out/.cache/$arch"
out="$(cd "$out" && pwd)"
image="redivivus-appimage:$arch"
version="$(git -C "$src" describe --tags --always --dirty 2>/dev/null || echo unknown)"
epoch="$(git -C "$src" log -1 --format=%ct 2>/dev/null || date +%s)"

docker build --load --platform "$platform" --build-arg "JOBS=$jobs" -t "$image" "$src/cmake/appimage"
docker run --rm --platform "$platform" --cpus "$jobs" --user "$(id -u):$(id -g)" \
    -v "$src:/src:ro" -v "$out:/out" \
    -e "ARCH=$arch" -e "JOBS=$jobs" -e "VERSION=$version" -e "SOURCE_DATE_EPOCH=$epoch" \
    "$image" /src/cmake/appimage/pack.sh
