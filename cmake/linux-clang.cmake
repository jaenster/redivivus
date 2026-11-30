# The native Linux build: clang (and the LLVM linker when present) on the host's own architecture,
# x86_64 or arm64, against the distribution's libc and an SDL3 found by CMake.
#
#   cmake -S . -B build-linux -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-clang.cmake
#   ninja -C build-linux d2_modern
#
# The target is cmake/linux-modern.cmake: the game on SDL3, the Win32Posix layer and D2OpenGL,
# as the modern macOS build (cmake/mac-modern.cmake) has them. Clang, not GCC: the tree's flags are
# clang's (-fpascal-strings, -Wshorten-64-to-32) and so is the modern macOS build's compiler.
#
# D2_CLANG_SUFFIX  a version suffix for the compiler names ("-18" picks clang-18); default none.

set(D2_LINUX_MODERN ON CACHE BOOL "The native Linux build (cmake/linux-modern.cmake)" FORCE)

set(D2_CLANG_SUFFIX "${D2_CLANG_SUFFIX}" CACHE STRING "Version suffix of clang and clang++ (e.g. -18)")
find_program(_d2_clang NAMES "clang${D2_CLANG_SUFFIX}" REQUIRED)
find_program(_d2_clangxx NAMES "clang++${D2_CLANG_SUFFIX}" REQUIRED)
set(CMAKE_C_COMPILER   "${_d2_clang}")
set(CMAKE_CXX_COMPILER "${_d2_clangxx}")
set(CMAKE_ASM_COMPILER "${_d2_clang}")

find_program(_d2_lld NAMES "ld.lld${D2_CLANG_SUFFIX}" ld.lld)
if(_d2_lld)
    # CMAKE_LINKER_TYPE needs CMake 3.29; Ubuntu 24.04 has 3.28.
    set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
endif()
