# GCC on Ubuntu 24.04 for cmake/linux-gcc.cmake: the headless server, its library and the tests,
# built and run inside BuildKit (run.sh), so no container is started. No SDL3: the game
# executable is not defined here, the test programs are.
FROM ubuntu:24.04 AS toolchain
RUN apt-get update -qq \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
      g++-14 gcc-14 cmake ninja-build \
 && rm -rf /var/lib/apt/lists/*

# The build and the tests: the source and the MPQs come in as named contexts (src, data), the
# build directory is a cache keyed by D2_GCC_ID, and the logs leave through the `logs` stage.
FROM toolchain AS test
ARG D2_GCC_ID=default
ARG D2_GCC_CMAKE_ARGS=
ARG D2_GCC_JOBS=4
ARG D2_GCC_TARGETS="d2_tests redivivus_engine_test"
ARG D2_GCC_CTEST="-E redivivus_server_test"
ARG D2_GCC_NONCE=
RUN --mount=type=bind,from=src,target=/src \
    --mount=type=bind,from=data,target=/data \
    --mount=type=cache,id=redivivus-gcc-${D2_GCC_ID},target=/build \
    set -e; echo "$D2_GCC_NONCE" >/dev/null; mkdir -p /build/home /out; export HOME=/build/home XDG_DATA_HOME=/build/home; \
    data=; [ -n "$(ls /data 2>/dev/null)" ] && data=/data; \
    eval "cmake -S /src -B /build/b -G Ninja -DCMAKE_TOOLCHAIN_FILE=/src/cmake/linux-gcc.cmake -DD2_GCC_SUFFIX=-14 \
        -DREDIVIVUS_SERVER=ON -DREDIVIVUS_TEST_DATA_DIR=$data $D2_GCC_CMAKE_ARGS" >/out/configure.log 2>&1 \
      || { echo configure-failed >/out/status; exit 0; }; \
    if ninja -C /build/b -j"$D2_GCC_JOBS" -k 0 $D2_GCC_TARGETS >/out/build.log 2>&1; then \
      rc=0; (cd /build/b && ctest --output-on-failure $D2_GCC_CTEST) >/out/ctest.log 2>&1 || rc=$?; echo "ctest $rc" >/out/status; \
      cp -r /build/b/Testing/Temporary /out/ctest-temp 2>/dev/null || true; \
    else echo build-failed >/out/status; fi

FROM scratch AS logs
COPY --from=test /out/ /
