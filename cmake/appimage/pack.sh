#!/usr/bin/env bash
# Runs in the image of cmake/appimage/Dockerfile (build.sh starts it): compiles the game from
# /src and packs /out/redivivus-<arch>.AppImage.
#
# In the AppImage: the game, SDL3 beside it, gluOrtho2D from libGLU's static library, the icon,
# the desktop file and the licences. From the player's system: glibc, libstdc++, libgcc_s, libGL
# (it has to be the driver's) and what SDL3 opens at run time (X11, Wayland, PulseAudio,
# PipeWire, ALSA, D-Bus).
set -euo pipefail

export HOME=/tmp CCACHE_DIR="/out/.cache/$ARCH/ccache" CCACHE_MAXSIZE=1G CCACHE_COMPRESS=true
build=/tmp/build
app=/tmp/AppDir

glu="$(find /usr/lib -name libGLU.a)"
cmake -G Ninja -S /src -B "$build" \
    -DCMAKE_TOOLCHAIN_FILE=/src/cmake/linux-clang.cmake -DCMAKE_PREFIX_PATH=/opt/sdl3 \
    -DOPENGL_glu_LIBRARY="$glu" \
    -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache
ninja -C "$build" -j "$JOBS" d2_modern

lib="$app/usr/lib/redivivus"
doc="$app/usr/share/doc/redivivus"
icons="$app/usr/share/icons/hicolor"
mkdir -p "$lib" "$doc" "$app/usr/share/applications" "$icons/scalable/apps" "$icons/256x256/apps"
cp "$build/diablo2" "$lib/"
cp -L /opt/sdl3/lib/libSDL3.so.0 "$lib/"
strip --strip-debug "$lib/diablo2" "$lib/libSDL3.so.0"
# The program itself, not a script: its rpath ($ORIGIN) finds SDL3, and no LD_LIBRARY_PATH
# reaches the programs it starts (the desktop's folder picker).
ln -s usr/lib/redivivus/diablo2 "$app/AppRun"

cp /src/cmake/appimage/redivivus.desktop "$app/usr/share/applications/"
desktop-file-validate "$app/usr/share/applications/redivivus.desktop"
ln -s usr/share/applications/redivivus.desktop "$app/redivivus.desktop"
cp /src/cmake/appimage/redivivus.svg "$icons/scalable/apps/"
rsvg-convert -w 256 -h 256 /src/cmake/appimage/redivivus.svg -o "$icons/256x256/apps/redivivus.png"
cp "$icons/256x256/apps/redivivus.png" "$app/redivivus.png"
ln -s redivivus.png "$app/.DirIcon"

cp /src/LICENSE "$doc/LICENSE.txt"
cp -r /opt/notices "$doc/third-party"
mkdir -p "$doc/third-party/zlib"
cp /src/3rdparty/zlib/LICENSE "$doc/third-party/zlib/LICENSE.txt"
echo "$VERSION" > "$doc/VERSION.txt"

# What the game links is what the header above says, and nothing newer than glibc 2.35.
needed="$(readelf -d "$lib/diablo2" "$lib/libSDL3.so.0" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort -u)"
echo "links: $(echo $needed)"
for l in $needed; do
    case "$l" in
        libSDL3.so.0|libGL.so.1|libc.so.6|libm.so.6|libstdc++.so.6|libgcc_s.so.1|ld-linux*) ;;
        *) echo "the AppImage needs $l, which it neither carries nor expects" >&2; exit 1 ;;
    esac
done
glibc="$(objdump -T "$lib/diablo2" "$lib/libSDL3.so.0" | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1)"
glibcxx="$(objdump -T "$lib/diablo2" | grep -oE 'GLIBCXX_[0-9.]+' | sort -uV | tail -1)"
echo "needs: $glibc $glibcxx"
if [ "$(printf '%s\nGLIBC_2.35\n' "$glibc" | sort -V | tail -1)" != GLIBC_2.35 ]; then
    echo "the AppImage needs $glibc, more than GLIBC_2.35" >&2; exit 1
fi
# Some arm64 kernels have 16 KB or 64 KB pages (Asahi Linux: 16): a segment aligned to less does not load there.
if [ "$ARCH" = arm64 ]; then
    for f in "$lib/diablo2" "$lib/libSDL3.so.0" /opt/appimage/runtime; do
        for align in $(readelf -lW "$f" | awk '$1 == "LOAD" {print $NF}'); do
            if [ $((align)) -lt 65536 ]; then
                echo "$f has a segment aligned to $align, less than 64 KB" >&2; exit 1
            fi
        done
    done
    echo "segments aligned to 64 KB: the game, SDL3 and the runtime"
fi
# No game data, whatever the checkout holds.
if find "$app" -iname '*.mpq' | grep .; then
    echo "game data in the AppImage" >&2; exit 1
fi

# An AppImage is the runtime with a squashfs image behind it. SOURCE_DATE_EPOCH dates the files.
mksquashfs "$app" /tmp/app.squashfs -root-owned -noappend -no-progress -quiet -comp zstd -Xcompression-level 19
name="redivivus-linux-$ARCH.AppImage"
cat /opt/appimage/runtime /tmp/app.squashfs > "/out/$name"
chmod 755 "/out/$name"
ls -l "/out/$name"
