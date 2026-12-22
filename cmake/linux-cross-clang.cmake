# Linux from another host (a Mac): LLVM clang and ld.lld against a Linux sysroot, for the
# headless builds (the server library, d2host) that need no SDL3. Everything else is
# cmake/linux-clang.cmake's native build.
#
#   cmake -S . -B build/linux-x86_64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-cross-clang.cmake \
#       -DD2_LINUX_SYSROOT=<sysroot> -DD2_LINUX_CROSS_ARCH=x86_64 -DREDIVIVUS_SERVER=ON
#   ninja -C build/linux-x86_64 d2host
#
# The sysroot is a Linux system's /usr/include, /usr/lib/<triple>, /usr/lib/gcc/<triple> and
# /usr/lib64 (libc6-dev, libstdc++-dev, libgcc-dev of the
# target architecture: on Debian or Ubuntu the `:amd64` / `:arm64` multiarch packages).
#
# D2_LINUX_SYSROOT     the sysroot (required)
# D2_LINUX_CROSS_ARCH  x86_64 (default) or aarch64
# D2_LLVM_BIN          directory of clang, clang++ and ld.lld (default: Homebrew's llvm and newest lld)

set(D2_LINUX_MODERN ON CACHE BOOL "The native Linux build (cmake/linux-modern.cmake)" FORCE)

set(D2_LINUX_CROSS_ARCH "x86_64" CACHE STRING "Target architecture: x86_64 or aarch64")
set(D2_LINUX_SYSROOT "" CACHE PATH "Linux sysroot")
if(NOT D2_LINUX_SYSROOT OR NOT EXISTS "${D2_LINUX_SYSROOT}/usr/include")
    message(FATAL_ERROR "linux-cross-clang: set D2_LINUX_SYSROOT to a Linux sysroot (has usr/include)")
endif()
# try_compile projects see only these variables of the cache.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES D2_LINUX_CROSS_ARCH D2_LINUX_SYSROOT D2_LLVM_BIN)

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR "${D2_LINUX_CROSS_ARCH}")
set(CMAKE_SYSROOT "${D2_LINUX_SYSROOT}")
set(_d2_triple "${D2_LINUX_CROSS_ARCH}-linux-gnu")

set(D2_LLVM_BIN "" CACHE PATH "Directory of clang, clang++ and ld.lld")
set(_d2_llvm_hints ${D2_LLVM_BIN} /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin
    /opt/homebrew/opt/lld/bin /usr/local/opt/lld/bin)
file(GLOB _d2_lld_dirs /opt/homebrew/opt/lld@*/bin /usr/local/opt/lld@*/bin)
list(SORT _d2_lld_dirs COMPARE NATURAL ORDER DESCENDING)
list(APPEND _d2_llvm_hints ${_d2_lld_dirs})
find_program(_d2_clang NAMES clang HINTS ${_d2_llvm_hints} NO_DEFAULT_PATH)
find_program(_d2_clangxx NAMES clang++ HINTS ${_d2_llvm_hints} NO_DEFAULT_PATH)
find_program(_d2_lld NAMES ld.lld HINTS ${_d2_llvm_hints} NO_DEFAULT_PATH)
foreach(_v _d2_clang _d2_clangxx _d2_lld)
    if(NOT ${_v})
        message(FATAL_ERROR "linux-cross-clang: ${_v} not found (set D2_LLVM_BIN; Apple's clang has no lld)")
    endif()
endforeach()
set(CMAKE_C_COMPILER   "${_d2_clang}")
set(CMAKE_CXX_COMPILER "${_d2_clangxx}")
set(CMAKE_ASM_COMPILER "${_d2_clang}")
set(CMAKE_C_COMPILER_TARGET   "${_d2_triple}")
set(CMAKE_CXX_COMPILER_TARGET "${_d2_triple}")
set(CMAKE_ASM_COMPILER_TARGET "${_d2_triple}")
set(CMAKE_EXE_LINKER_FLAGS_INIT    "--ld-path=${_d2_lld}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "--ld-path=${_d2_lld}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "--ld-path=${_d2_lld}")
# the partial link of the static server library (cmake/server-library.cmake)
set(D2_CROSS_LINK_FLAGS "--ld-path=${_d2_lld}")

set(CMAKE_FIND_ROOT_PATH "${D2_LINUX_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
