# tools/MoPaq: Blizzard's Mopaq-API, the MPQ archive writer, as BNUpdate 2.72 (2003-10-16) links it
# statically (0x420a00-0x42436c; the binary names C:\Src\Tools\MoPaq\src\MPQAPI.cpp and SIGN.CPP).
# The library only: src/ (MPQAPI.cpp, Encrypt.cpp, md5c.cpp, CRC.cpp, SIGN.CPP) and h/ (mpqapi.h,
# md5.h). The other revisions in the tree are listed in README.md.
#
# The library has no Storm of its own. Its Storm and PKWARE calls (src/mpqimports.h) are declared by
# the host's compat/storm.h and its list templates are the host's common/stpl.h, both found under
# MOPAQ_HOST_DIR; the target that links MoPaqApi supplies their implementation and the implode. The
# only host is the patcher, so MOPAQ_HOST_DIR defaults to tools/Battle.net/Patcher.
#
# Standalone:  cmake -S tools/MoPaq -B build-mopaq -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
# From root:   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
#
# i686 only, as its host.
cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(MoPaq LANGUAGES C CXX)
endif()
if(NOT WIN32 OR MSVC)
    message(FATAL_ERROR "tools/MoPaq targets Windows with mingw-w64. Configure with cmake/mingw-i686.cmake.")
endif()
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(STATUS "tools/MoPaq is 32-bit only, as the patcher that links it; skipped in this 64-bit build (MoPaqApi).")
    return()
endif()
if(TARGET MoPaqApi)
    return()
endif()
set(MOPAQ_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT DEFINED MOPAQ_HOST_DIR)
    get_filename_component(MOPAQ_HOST_DIR "${MOPAQ_DIR}/../Battle.net/Patcher" ABSOLUTE)
endif()

# __FILE__ is the bare name, as the lines passed to SMemAlloc are the binary's.
add_library(MoPaqApi STATIC
    "${MOPAQ_DIR}/src/MPQAPI.cpp"
    "${MOPAQ_DIR}/src/Encrypt.cpp"
    "${MOPAQ_DIR}/src/md5c.cpp"
    "${MOPAQ_DIR}/src/CRC.cpp"
    "${MOPAQ_DIR}/src/SIGN.CPP")
set_source_files_properties("${MOPAQ_DIR}/src/SIGN.CPP" PROPERTIES LANGUAGE CXX)
target_compile_features(MoPaqApi PRIVATE cxx_std_17)
target_include_directories(MoPaqApi
    PUBLIC "${MOPAQ_DIR}/h"
    PRIVATE "${MOPAQ_HOST_DIR}")
target_compile_options(MoPaqApi PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:-g;-Wall;-Wextra;-Werror;-fmacro-prefix-map=${MOPAQ_DIR}/src/=>")
# GetSectorSize bounds its strncpy by the whole buffer, as the original does.
set_source_files_properties("${MOPAQ_DIR}/src/SIGN.CPP" PROPERTIES COMPILE_OPTIONS "-Wno-stringop-truncation")
# md5c.cpp is the RFC 1321 reference MD5, the same functions in the same order as the 2024 tree's copy,
# compiled as that tree compiles it.
set_source_files_properties("${MOPAQ_DIR}/src/md5c.cpp" PROPERTIES COMPILE_OPTIONS "-w")
