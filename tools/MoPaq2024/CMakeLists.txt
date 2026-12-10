# tools/MoPaq2024: Blizzard's Mopaq-API (h/, src/) and the MPQ tools built on it or on Storm's SFile
# (mopaq, modump, mocheck, moextract, mounpaq, MpqCmp), linked against Redivivus's own Storm
# (Source/Storm, the 1.14d Storm), never a newer one. compat/ is ours, not original: the 2024
# Storm/OsClient/bc surface the tools were written against, mapped onto that Storm, Win32 and the CRT
# (compat/README.md lists every function and what it stands in for).
#
# Standalone:  cmake -S tools/MoPaq2024 -B build-mopaq -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
# From root:   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
#
# i686 is the target. x86_64 (cmake/mingw-x86_64.cmake) is a compile and smoke check, and gives the
# x64 mpqcmp test/run.sh compares with the x64 original; the 1.14d Storm is not proven at 64 bits.
cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(MoPaq2024 LANGUAGES C CXX)
endif()
if(NOT DEFINED D2_ROOT)
    get_filename_component(D2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
endif()
if(NOT WIN32 OR MSVC)
    message(FATAL_ERROR "The MPQ tools target Windows with mingw-w64. Configure with "
        "cmake/mingw-i686.cmake (the target) or cmake/mingw-x86_64.cmake (compile check).")
endif()
# mocheck carries a resource script (the key SFileAuthenticateArchive reads).
enable_language(RC)
set(MOPAQ2024_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(MOPAQ2024_X64 OFF)
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(MOPAQ2024_X64 ON)
endif()

# Units that see Storm's 1.14d headers (Storm itself, its globals, and compat/storm114) compile with
# the game build's flags. The tools' own units and the rest of compat/ compile without them.
set(MOPAQ_D2_FLAGS -g -w -fms-extensions -fwrapv
    "SHELL:-include ${D2_ROOT}/Source/D2Headers/d2_platform.h"
    "SHELL:-include ${D2_ROOT}/Redivivus/d2_hand.h")
if(MOPAQ2024_X64)
    set(MOPAQ_D2_DEFS D2_OS_WIN=1 D2_TARGET_CLIENT=1 D2_ARCH_X64=1)
    list(APPEND MOPAQ_D2_FLAGS -fpermissive)    # as the 64-bit game build (docs/building-x64.md)
else()
    set(MOPAQ_D2_DEFS D2_OS_WIN=1 D2_TARGET_CLIENT=1 D2_ARCH_X86=1)
endif()
function(mopaq_d2_unit t)
    target_compile_features(${t} PRIVATE cxx_std_17)
    target_include_directories(${t} PRIVATE "${D2_ROOT}")
    target_compile_options(${t} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${MOPAQ_D2_FLAGS}>")
    target_compile_definitions(${t} PRIVATE ${MOPAQ_D2_DEFS})
endfunction()

# The tools' own units: the original was built with UNICODE (the W APIs are called by name, and the
# PDB names mpqapi's static MoveFile as MoveFileW).
set(MOPAQ2024_TOOL_DEFS UNICODE _UNICODE)
set(MOPAQ2024_TOOL_FLAGS -g -w)

# Storm, the 1.14d one. Its globals are in Source/globals (the game's d2_root) and its EH vector
# iterators in Redivivus/d2_crt_impl.cpp, so those units come along.
# Built here with the flags above even inside the root build, so the tools never depend on how the
# game's module libraries are laid out.
file(GLOB_RECURSE _storm CONFIGURE_DEPENDS LIST_DIRECTORIES false "${D2_ROOT}/Source/Storm/*.cpp")
add_library(MoPaqStorm STATIC ${_storm})
mopaq_d2_unit(MoPaqStorm)
set(MOPAQ_STORM MoPaqStorm)
add_library(MoPaqStormSupport STATIC
    "${D2_ROOT}/Source/globals/Storm.cpp"
    "${D2_ROOT}/Source/globals/globals.cpp"
    "${D2_ROOT}/Redivivus/d2_crt_impl.cpp")
mopaq_d2_unit(MoPaqStormSupport)

# compat (ours). storm114/ is the only place that includes Source/Storm headers; it exposes the
# 1.14d calls under neutral names to the rest of compat, which implements the 2024 API.
file(GLOB _compat114 CONFIGURE_DEPENDS LIST_DIRECTORIES false "${MOPAQ2024_DIR}/compat/storm114/*.cpp")
add_library(MoPaqCompat114 STATIC ${_compat114})
mopaq_d2_unit(MoPaqCompat114)
target_link_libraries(MoPaqCompat114 PUBLIC ${MOPAQ_STORM} MoPaqStormSupport)

file(GLOB _compat CONFIGURE_DEPENDS LIST_DIRECTORIES false "${MOPAQ2024_DIR}/compat/*.cpp")
add_library(MoPaq2024Compat STATIC ${_compat} "${D2_ROOT}/3rdparty/blast/blast.c")
target_compile_features(MoPaq2024Compat PUBLIC cxx_std_17)
target_include_directories(MoPaq2024Compat PUBLIC "${MOPAQ2024_DIR}/compat")
target_include_directories(MoPaq2024Compat PRIVATE "${D2_ROOT}/3rdparty/blast")
target_compile_definitions(MoPaq2024Compat PUBLIC ${MOPAQ2024_TOOL_DEFS})
# The release tools (mopaq.exe, ...) have BC_ASSERT compiled out; ON gives the assert-enabled shape of
# mopaqae.exe and friends (compat/bc/debug.h).
option(MOPAQ2024_ASSERTS "Build the MPQ tools with BC_ASSERT and VALIDATE reports enabled" OFF)
if(MOPAQ2024_ASSERTS)
    target_compile_definitions(MoPaq2024Compat PUBLIC MOPAQ_BC_ASSERTS)
endif()
target_compile_options(MoPaq2024Compat PRIVATE -g)
# Storm's units and the support units reference each other and the Win32 libraries in both
# directions; a link group keeps the order out of it.
target_link_libraries(MoPaq2024Compat PUBLIC
    "$<LINK_GROUP:RESCAN,MoPaqCompat114,${MOPAQ_STORM},MoPaqStormSupport>"
    winmm gdi32 user32 advapi32 version ole32 comctl32 shlwapi)

# Mopaq-API (Tools\MoPaq\h + src: MPQAPI.cpp encrypt.cpp sign.cpp WAV.cpp, plus md5c.cpp). MpqImpl.cpp
# lives in src/ but belongs to modump (Mopaq-Dump.dir), not to the library.
file(GLOB _api CONFIGURE_DEPENDS LIST_DIRECTORIES false "${MOPAQ2024_DIR}/src/*.cpp")
list(FILTER _api EXCLUDE REGEX "/MpqImpl\\.cpp$")
add_library(MoPaq2024Api STATIC ${_api})
target_compile_options(MoPaq2024Api PRIVATE ${MOPAQ2024_TOOL_FLAGS})
target_include_directories(MoPaq2024Api PUBLIC "${MOPAQ2024_DIR}/h")
target_link_libraries(MoPaq2024Api PUBLIC MoPaq2024Compat)
# sign.cpp calls CryptoAPI through function pointers declared without a calling convention, which is
# right on x64 (one convention) and wrong on x86, where the APIs are __stdcall: its GetProcAddress
# returns __cdecl trampolines there (compat/pch.h, compat/cdecl_procs.cpp).
set_source_files_properties("${MOPAQ2024_DIR}/src/sign.cpp" PROPERTIES COMPILE_DEFINITIONS MOPAQ_CDECL_PROCS)

# One executable per tool directory that has sources, with the directory's resource script if it has
# one. The tools enter at wmain (bc's main.win32, compat/bc.cpp).
function(mopaq_tool name dir)
    file(GLOB _src CONFIGURE_DEPENDS LIST_DIRECTORIES false "${MOPAQ2024_DIR}/${dir}/*.cpp" "${MOPAQ2024_DIR}/${dir}/*.rc")
    if(NOT _src)
        return()
    endif()
    foreach(_extra IN LISTS ARGN)
        if(NOT EXISTS "${_extra}")
            message(STATUS "MoPaq2024: ${name} waits for ${_extra}")
            return()
        endif()
    endforeach()
    add_executable(${name} ${_src} ${ARGN})
    target_compile_options(${name} PRIVATE ${MOPAQ2024_TOOL_FLAGS})
    target_link_libraries(${name} PRIVATE MoPaq2024Api)
    target_link_options(${name} PRIVATE -static -municode)
endfunction()
mopaq_tool(mopaq     mopaq)
mopaq_tool(modump    modump "${MOPAQ2024_DIR}/src/MpqImpl.cpp")
if(TARGET modump)
    target_include_directories(modump PRIVATE "${MOPAQ2024_DIR}/src")
endif()
mopaq_tool(mocheck   mocheck)
mopaq_tool(moextract moextract)
mopaq_tool(mounpaq   mounpaq)
mopaq_tool(mpqcmp    MpqCmp)
# mpqcrc.exe is the same object as mpqcmp.exe, linked under another name.
mopaq_tool(mpqcrc    MpqCmp)
