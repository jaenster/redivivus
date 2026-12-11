# The native dedicated server on macOS: the server library (redivivus_server, the C API of
# Redivivus/Server/include/redivivus/server.h) and d2host, the same server the Linux build makes
# (cmake/linux-server.cmake), on the Win32Posix layer. Included from cmake/mac-modern.cmake when
# REDIVIVUS_SERVER is on:
#
#   cmake -S . -B build-mac -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mac-appleclang.cmake \
#       -DD2_XCODE="$(xcode-select -p)" -DREDIVIVUS_SERVER=ON
#   ninja -C build-mac d2host redivivus_server redivivus_server_static
#
# The modules a game server runs are compiled again with D2_TARGET_SERVER=1 in place of
# D2_TARGET_CLIENT, one static library per module, as on Linux. D2_OS_MAC stays: the server
# keeps the Mac build's behaviour where the tree has one. The layer is headless: no SDL3 and no
# AppKit, so the library and d2host need only the system's libraries.

set(D2_MAC_SERVER_MODULES Fog Game Storm D2Hell D2Lang D2Net D2Game D2CMP D2Common)

function(d2_mac_server_setup _target)
    set_target_properties(${_target} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON
        POSITION_INDEPENDENT_CODE ON)
    target_include_directories(${_target} PRIVATE ${D2_MODERN_INCLUDE_DIRS})
    target_compile_definitions(${_target} PRIVATE
        D2_OS_MAC=1 D2_BACKEND_POSIX=1 D2_MAC_CARBON=0 D2_TARGET_SERVER=1)
    target_compile_options(${_target} PRIVATE
        ${_d2_arch_flags}
        -g -fwrapv -fpascal-strings
        -Wno-ignored-attributes -Wno-writable-strings -Wno-deprecated-declarations
        "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h"
        -Werror=implicit-function-declaration -ferror-limit=0)
endfunction()

set(D2_MAC_SERVER_LIBRARIES)
foreach(m IN LISTS D2_MAC_SERVER_MODULES)
    file(GLOB_RECURSE _srv_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
        "${CMAKE_SOURCE_DIR}/Source/${m}/*.cpp")
    list(FILTER _srv_sources EXCLUDE REGEX "/Source/(D2gfx|D2Hell)/Mac/")
    if(EXISTS "${CMAKE_SOURCE_DIR}/Source/globals/${m}.cpp")
        list(APPEND _srv_sources "${CMAKE_SOURCE_DIR}/Source/globals/${m}.cpp")
    endif()
    if(m STREQUAL "Fog")
        # crashy's source files (3rdparty/crashy/src): its report file and process calls (Windows only;
        # 3rdparty/modernstubs stands in) and the Fog crash, symbol and file helpers that sit among them,
        # which every build needs.
        foreach(_crashy_unit inspectorreport win/BlizzardError BlizzardError win/DebugHelp win/Logging win/Exception Utils win/Utils win/Context win/Module win/StackTrace)
            list(APPEND _srv_sources "${CMAKE_SOURCE_DIR}/3rdparty/crashy/src/${_crashy_unit}.cpp")
        endforeach()
    endif()
    add_library(d2srv_${m} STATIC EXCLUDE_FROM_ALL ${_srv_sources})
    d2_mac_server_setup(d2srv_${m})
    list(APPEND D2_MAC_SERVER_LIBRARIES d2srv_${m})
endforeach()

# The layer headless, as on Linux (cmake/linux-server.cmake): UserHeadless.cpp in place of the
# SDL3 units and the AppKit menu bar. No SDL and no AppKit at build or run time.
set(D2_SERVER_POSIX_SDL_UNITS UserWindow UserMessages UserKeys UserMouse UserDisplay UserScript
    UserClipboard UserGDI UserString UserMac GameData DirectSound)
set(_srv_posix ${_posix_kernel} ${_posix_rest})
foreach(_unit IN LISTS D2_SERVER_POSIX_SDL_UNITS)
    list(FILTER _srv_posix EXCLUDE REGEX "/Win32Posix/${_unit}\\.cpp$")
endforeach()
list(FILTER _srv_posix EXCLUDE REGEX "/Win32Posix/[^/]*\\.mm$")
# crashy's POSIX stand-in reads the system's headers, not the Win32 surface: it goes with the layer.
add_library(d2srv_win32posix STATIC EXCLUDE_FROM_ALL ${_srv_posix}
    "${CMAKE_SOURCE_DIR}/3rdparty/modernstubs/crashy_posix.cpp")
d2_win32posix_setup(d2srv_win32posix)
set_target_properties(d2srv_win32posix PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(d2srv_win32posix PRIVATE D2_WIN32POSIX_HEADLESS=1)

find_package(Threads REQUIRED)
set(D2_SERVER_LIB_PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/Source/globals/globals.cpp")
set(D2_SERVER_LIB_GROUP ${D2_MAC_SERVER_LIBRARIES} d2srv_win32posix)
set(D2_SERVER_LIB_SYSTEM_LIBS Threads::Threads)
set(D2_SERVER_LIB_SETUP d2_mac_server_setup)
include("${CMAKE_SOURCE_DIR}/cmake/server-library.cmake")
# The records' unaligned pointers (see d2_modern): no chained fixups.
target_link_options(redivivus_server PRIVATE "LINKER:-no_fixup_chains")
target_link_options(d2host PRIVATE "LINKER:-no_fixup_chains")
target_link_options(redivivus_server_test PRIVATE "LINKER:-no_fixup_chains")
target_link_options(redivivus_server_test_shared PRIVATE "LINKER:-no_fixup_chains")
