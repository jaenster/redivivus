# The native dedicated server: d2host, the same server the Windows build makes with
# REDIVIVUS_SERVER (CMakeLists.txt), on Linux and the Win32Posix layer. Included from
# cmake/linux-modern.cmake when REDIVIVUS_SERVER is on:
#
#   cmake -S . -B build-linux -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-clang.cmake -DREDIVIVUS_SERVER=ON
#   ninja -C build-linux d2host
#
# The modules a game server runs (the Windows build's D2_SERVER_MODULES, crashy as the POSIX
# stand-in 3rdparty/modernstubs/crashy_posix.cpp) are compiled again here, every unit with
# D2_TARGET_SERVER=1 in place of D2_TARGET_CLIENT, one static library per module, and linked as
# one rescanned group: only what the server reaches is pulled in, as on Windows. The host is
# Redivivus/Server; the Win32 surface is the whole Win32Posix layer (SDL3 is linked for its
# window half but never started). No mods: the Lua runtime is the game's here.

set(D2_LINUX_SERVER_MODULES Fog Game Storm D2Hell D2Lang D2Net D2Game D2CMP D2Common)

function(d2_linux_server_setup _target)
    set_target_properties(${_target} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
    target_include_directories(${_target} PRIVATE ${D2_MODERN_INCLUDE_DIRS})
    target_compile_definitions(${_target} PRIVATE ${D2_LINUX_DEFS} D2_TARGET_SERVER=1)
    target_compile_options(${_target} PRIVATE
        ${_d2_arch_flags}
        -g -fwrapv -fpascal-strings
        -Wno-ignored-attributes -Wno-writable-strings -Wno-deprecated-declarations
        "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h"
        -Werror=implicit-function-declaration -ferror-limit=0)
endfunction()

set(D2_LINUX_SERVER_LIBRARIES)
foreach(m IN LISTS D2_LINUX_SERVER_MODULES)
    file(GLOB_RECURSE _srv_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
        "${CMAKE_SOURCE_DIR}/Source/${m}/*.cpp")
    list(FILTER _srv_sources EXCLUDE REGEX "/Source/(D2gfx|D2Hell)/Mac/")
    if(EXISTS "${CMAKE_SOURCE_DIR}/Source/globals/${m}.cpp")
        list(APPEND _srv_sources "${CMAKE_SOURCE_DIR}/Source/globals/${m}.cpp")
    endif()
    add_library(d2srv_${m} STATIC EXCLUDE_FROM_ALL ${_srv_sources})
    d2_linux_server_setup(d2srv_${m})
    list(APPEND D2_LINUX_SERVER_LIBRARIES d2srv_${m})
endforeach()

file(GLOB _srv_host_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${CMAKE_SOURCE_DIR}/Redivivus/Server/*.cpp")
list(SORT _srv_host_sources)
add_executable(d2host EXCLUDE_FROM_ALL
    ${_srv_host_sources}
    "${CMAKE_SOURCE_DIR}/Source/globals/globals.cpp"
    "${CMAKE_SOURCE_DIR}/3rdparty/modernstubs/crashy_posix.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel> ${_posix_rest_objs})
d2_linux_server_setup(d2host)
string(JOIN "," _srv_group ${D2_LINUX_SERVER_LIBRARIES})
target_link_libraries(d2host PRIVATE "$<LINK_GROUP:RESCAN,${_srv_group}>"
    SDL3::SDL3 Threads::Threads ${CMAKE_DL_LIBS} m)
set_target_properties(d2host PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN" ENABLE_EXPORTS ON)
