# The native Linux build with GCC in place of clang: the same targets as cmake/linux-clang.cmake
# (cmake/linux-modern.cmake), for checking the tree against a second compiler and optimiser.
#
#   cmake -S . -B build-gcc -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-gcc.cmake -DREDIVIVUS_SERVER=ON
#   ninja -C build-gcc d2_tests
#
# Redivivus/tools/linux-gcc/run.sh builds and runs the tests this way in a container. Not a
# release build: the clang-only flags (-fpascal-strings, -Wshorten-64-to-32) are left out, and
# char stays signed as with clang (-fsigned-char in cmake/linux-modern.cmake), as VC8 had it.
#
# D2_GCC_SUFFIX  a version suffix for the compiler names ("-14" picks gcc-14); default none.

set(D2_LINUX_MODERN ON CACHE BOOL "The native Linux build (cmake/linux-modern.cmake)" FORCE)

set(D2_GCC_SUFFIX "${D2_GCC_SUFFIX}" CACHE STRING "Version suffix of gcc and g++ (e.g. -14)")
# try_compile projects read this file again and see only the variables named here.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES D2_GCC_SUFFIX)
find_program(_d2_gcc NAMES "gcc${D2_GCC_SUFFIX}" REQUIRED)
find_program(_d2_gxx NAMES "g++${D2_GCC_SUFFIX}" REQUIRED)
set(CMAKE_C_COMPILER   "${_d2_gcc}")
set(CMAKE_CXX_COMPILER "${_d2_gxx}")
set(CMAKE_ASM_COMPILER "${_d2_gcc}")
