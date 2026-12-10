# Compile StarInstaller for 32-bit big-endian PowerPC with clang, the original's byte order and
# word size. Object files only: there is no classic Mac OS linker or runtime here.
#
#   cmake -S tools/StarInstaller -B build-starinstaller-ppc \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/powerpc-clang.cmake   (relative to the source directory)
#
# Needs an LLVM clang with the PowerPC target (Homebrew: llvm). Override with -DSI_CLANG=<path>.

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR powerpc)

if(NOT SI_CLANG)
    find_program(SI_CLANG NAMES clang++ PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin
        NO_DEFAULT_PATH)
    if(NOT SI_CLANG)
        find_program(SI_CLANG NAMES clang++ REQUIRED)
    endif()
endif()
set(CMAKE_CXX_COMPILER "${SI_CLANG}")
set(CMAKE_CXX_COMPILER_TARGET powerpc-unknown-linux-gnu)
# Metrowerks treats plain char as signed; the PowerPC SysV default is unsigned.
set(CMAKE_CXX_FLAGS_INIT "-fsigned-char")
# Nothing is linked, so the compiler check must not try to.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
