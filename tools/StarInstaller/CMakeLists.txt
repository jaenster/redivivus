# tools/StarInstaller: Blizzard's classic Mac OS installer for Diablo II, reconstructed from the Mac
# 1.00 Install disc's "Diablo II Installer" (README.md).
#
# This is classic Mac OS Toolbox code. Nothing here can link or run it: the target `starinstaller`
# compiles every unit to an object file against our own Toolbox and Storm declarations in compat/,
# with strict warnings. The behaviour and structure checks are in test/ (test/README.md).
#
# From root:   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
#              (the repo's own i686 toolchain)
# Standalone:  cmake -S tools/StarInstaller -B build-starinstaller-ppc \
#                  -DCMAKE_TOOLCHAIN_FILE=cmake/powerpc-clang.cmake
#              (32-bit big-endian PowerPC, the original's byte order; any other C++17 compiler works too;
#              CMake looks up a relative toolchain path in the build, then the source directory)
cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(StarInstaller LANGUAGES CXX)
endif()

set(STARINSTALLER_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
file(GLOB _starinstaller CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${STARINSTALLER_DIR}/Source/*.cpp"
    "${STARINSTALLER_DIR}/Mopaq/*.cpp" "${STARINSTALLER_DIR}/Mopaq/*.CPP"
    "${STARINSTALLER_DIR}/Launcher/*.cpp")
# ENCRYPT.CPP keeps the original's upper-case name.
set_source_files_properties("${STARINSTALLER_DIR}/Mopaq/ENCRYPT.CPP" PROPERTIES LANGUAGE CXX)

add_library(starinstaller OBJECT ${_starinstaller})
target_compile_features(starinstaller PRIVATE cxx_std_17)
target_include_directories(starinstaller PRIVATE
    "${STARINSTALLER_DIR}/Source" "${STARINSTALLER_DIR}/Mopaq" "${STARINSTALLER_DIR}/compat")
# The bare PowerPC target has no C library headers; compat/libc declares the pieces of MSL the
# installer uses.
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "powerpc")
    target_include_directories(starinstaller SYSTEM PRIVATE "${STARINSTALLER_DIR}/compat/libc")
endif()
# Metrowerks treats plain char as signed. __FILE__ is the bare file name, as the original passes it
# to SMemAlloc and SMemFree.
target_compile_options(starinstaller PRIVATE
    -Wall -Wextra -Werror -fsigned-char
    "-fmacro-prefix-map=${STARINSTALLER_DIR}/Source/="
    "-fmacro-prefix-map=${STARINSTALLER_DIR}/Mopaq/="
    "-fmacro-prefix-map=${STARINSTALLER_DIR}/Launcher/=")
