# The image cmake/appimage/build.sh packs the AppImage in. Ubuntu 22.04: a program linked there
# needs glibc 2.35, against 2.39 for one from Ubuntu 24.04 (the release tarball). It holds the
# toolchain, SDL3, the AppImage runtime and the notices of what goes in; no game data.
FROM ubuntu:22.04

ARG SDL_VERSION=3.4.12
ARG SDL_SHA256=f07b958a9ac5020fb7a44cadb957f658b2149c3c8abb4f63145fac9303249db7
# https://github.com/AppImage/type2-runtime: static, so the player needs no libfuse2.
ARG RUNTIME_VERSION=20251108
ARG RUNTIME_SHA256_x86_64=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
ARG RUNTIME_SHA256_aarch64=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444
ARG RUNTIME_LICENSE_SHA256=aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1
ARG JOBS=4

# squashfuse, libfuse3, musl and libmimalloc are here for their copyright files: the runtime
# has them linked in.
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
        clang lld ninja-build ccache pkg-config python3-pip curl ca-certificates \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev \
        libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev libegl-dev libgl-dev libglu1-mesa-dev \
        libdrm-dev libgbm-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev \
        squashfs-tools librsvg2-bin desktop-file-utils file \
        squashfuse libfuse3-3 musl libmimalloc2.0 libzstd1 zlib1g \
    && rm -rf /var/lib/apt/lists/* \
    && pip3 install --no-cache-dir cmake==3.31.6

# SDL3, and its notices: its own, and those of the code it carries.
RUN set -eu; cd /tmp; \
    curl -fsSL -o sdl.tar.gz "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL3-${SDL_VERSION}.tar.gz"; \
    echo "$SDL_SHA256  sdl.tar.gz" | sha256sum -c -; \
    tar xzf sdl.tar.gz; s="SDL3-${SDL_VERSION}"; \
    cmake -G Ninja -S "$s" -B sdl-build -DCMAKE_BUILD_TYPE=Release -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
        -DCMAKE_INSTALL_PREFIX=/opt/sdl3 -DCMAKE_INSTALL_LIBDIR=lib; \
    ninja -C sdl-build -j "$JOBS" install; \
    mkdir -p /opt/notices/SDL3; \
    cp "$s/LICENSE.txt" /opt/notices/SDL3/LICENSE.txt; \
    cp "$s/src/hidapi/LICENSE-bsd.txt" /opt/notices/SDL3/hidapi.txt; \
    cp "$s/src/video/yuv2rgb/LICENSE" /opt/notices/SDL3/yuv2rgb.txt; \
    sed -n '1,/\*\//p' "$s/src/libm/e_pow.c" > /opt/notices/SDL3/libm.txt; \
    sed -n '1,/\*\//p' "$s/src/video/x11/edid-parse.c" > /opt/notices/SDL3/edid-parse.txt; \
    for f in "$s"/wayland-protocols/*.xml; do \
        echo "$(basename "$f"):"; sed -n '/<copyright>/,/<\/copyright>/p' "$f"; echo; \
    done > /opt/notices/SDL3/wayland-protocols.txt; \
    rm -rf /tmp/*

RUN set -eu; arch="$(uname -m)"; mkdir -p /opt/appimage /opt/notices/appimage-runtime; cd /opt/appimage; \
    base=https://github.com/AppImage/type2-runtime; \
    curl -fsSL -o runtime "$base/releases/download/${RUNTIME_VERSION}/runtime-$arch"; \
    curl -fsSL -o /opt/notices/appimage-runtime/LICENSE.txt \
        "https://raw.githubusercontent.com/AppImage/type2-runtime/${RUNTIME_VERSION}/LICENSE"; \
    case "$arch" in x86_64) sum="$RUNTIME_SHA256_x86_64" ;; aarch64) sum="$RUNTIME_SHA256_aarch64" ;; esac; \
    echo "$sum  runtime" | sha256sum -c -; \
    echo "$RUNTIME_LICENSE_SHA256  /opt/notices/appimage-runtime/LICENSE.txt" | sha256sum -c -; \
    for p in squashfuse libfuse3-3 musl libmimalloc2.0 libzstd1 zlib1g; do \
        cp "/usr/share/doc/$p/copyright" "/opt/notices/appimage-runtime/$p.txt"; \
    done; \
    cp /usr/share/common-licenses/LGPL-2.1 /opt/notices/appimage-runtime/LGPL-2.1.txt; \
    mkdir -p /opt/notices/libGLU; cp /usr/share/doc/libglu1-mesa-dev/copyright /opt/notices/libGLU/copyright.txt
