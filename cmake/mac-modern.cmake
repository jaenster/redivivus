# The modern macOS build: the shared game code and the D2Uni software renderer on SDL3, compiled
# with Apple clang for arm64 (or x86_64) on the current SDK, against the Win32Posix layer
# (Source/StormMac/Win32Posix) in place of Blizzard's Carbon one. Included from
# CMakeLists.txt when the toolchain is cmake/mac-appleclang.cmake.
#
# d2_modern_objs         compile only, outside `all`: `ninja -k 0 d2_modern_objs` measures it
#                        (and builds d2_modern_opengl_objs with it).
# d2_modern_opengl_objs  the D2OpenGL renderer, compiled with the same flags. Its window, context
#                        and swap are oglSdl.cpp's: an OpenGL 2.1 compatibility context on the
#                        game window through SDL3 and the system OpenGL.framework, no display mode
#                        switching. Its other Mac SDK calls (Core Graphics, Carbon) are
#                        MacSdkOnPosix.cpp's, on Win32Posix. Linked into d2_modern with
#                        REDIVIVUS_OPENGL.
# d2_uni_objs            the D2Uni renderer's shared slots and its SDL3 back end (sdlCore.cpp),
#                        D2gfx's video mode 2.
#
# What it leaves out, and why:
#   Source/StormMac        Storm's Mac project: SOURCE is the Carbon Storm, Win32Mac the
#                          Win32-on-Carbon layer. The shared Source/Storm units (SFile, SMem,
#                          SReg ...) are built instead, on Win32Posix.
#   Source/MacSpecific/Source/MacShell, Source/D2gfx/Mac, Source/D2Hell/Mac
#                          the Carbon shell, the Carbon D2gfx and the Mac copy protection.
#   Source/D2Rave, and D2Uni's DrawSprocket and QuickDraw back ends   the classic Mac PowerPC
#                          renderers (D2Uni's shared slots build here, in d2_uni_objs).
#   Source/D2DDraw, D2Direct3D, D2Gdi, D2Glide   the Windows renderers (not in the module list).
#   Source/D2OpenGL/Src/MacSdkOnWin32.cpp        the renderer's Mac SDK on Win32/WGL.
#   3rdparty/macstubs and the other Mac link dependencies (cmake/mac.cmake).
# What it keeps beside the shared modules: D2OpenGL, and the texture manager it builds on
# (Source/MacSpecific/Source/CD2Textures, no Carbon), as the Windows d2opengl_objs does - compiled
# in d2_modern_opengl_objs.
#
# REDIVIVUS_OPENGL (on by default here; off on Windows) links D2OpenGL into d2_modern and defines
# D2_RENDERER_OPENGL=1: D2GFX_Initialize gets the mode-5 row, and -opengl on the command line
# selects it (ApplicationMain), as in the Windows build with the same option. Without -opengl
# the game renders through D2Uni (mode 2) on the Mac; Linux (cmake/linux-modern.cmake) opens
# OpenGL by default instead.
#
# The target axes: D2_OS_MAC (macOS behaviour, shared with the 1.14d Mac build),
# D2_BACKEND_POSIX (the Win32Posix layer), D2_MAC_CARBON=0 (no Carbon layer), and one
# architecture macro per slice: -Xarch_ keeps a universal build to one compile per unit.

option(REDIVIVUS_OPENGL
    "Link the D2OpenGL renderer into d2_modern as video mode 5 (-opengl), defining D2_RENDERER_OPENGL=1." ON)
# REDIVIVUS_MODS: the mod runtime (Redivivus/Lua on LuaJIT, 3rdparty/luajit) linked into d2_modern,
# every game unit compiled with D2_FEATURE_MODS=1, each Source unit that has an override table
# compiled through it (Redivivus/Lua/generated/override/<unit>.ov.cpp, which #includes the unit),
# and one nop at every function entry of the game's units (-fpatchable-function-entry=1,0): the
# instruction an override replaces with a branch to its thunk (Redivivus/Lua/d2_lua_override.h).
# Off, nothing of it is built and every object is what it is without the option.
option(REDIVIVUS_MODS
    "Mods: the mod runtime (Redivivus/Lua, on LuaJIT from 3rdparty/luajit) in d2_modern, every game unit compiled with D2_FEATURE_MODS=1." OFF)
option(REDIVIVUS_MODS_PATCHABLE "Mods: patchable function entries, which function overrides need." ON)
option(REDIVIVUS_SERVER
    "Also build the dedicated server: the server library (redivivus_server) and d2host, every unit of it compiled with D2_TARGET_SERVER=1 (cmake/mac-server.cmake)." OFF)

set(D2_MODERN_MODULES
    D2Common D2CMP D2Lang D2Game D2Client Fog Storm D2Win D2gfx D2Sound D2Net D2Launch D2Hell
    D2Multi D2MCPClient Bnclient Game)
set(D2_MODERN_SOURCES)
foreach(m IN LISTS D2_MODERN_MODULES)
    file(GLOB_RECURSE _m_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
        "${CMAKE_SOURCE_DIR}/Source/${m}/*.cpp")
    list(APPEND D2_MODERN_SOURCES ${_m_sources})
    if(EXISTS "${CMAKE_SOURCE_DIR}/Source/globals/${m}.cpp")
        list(APPEND D2_MODERN_SOURCES "${CMAKE_SOURCE_DIR}/Source/globals/${m}.cpp")
    endif()
endforeach()
list(APPEND D2_MODERN_SOURCES "${CMAKE_SOURCE_DIR}/Source/globals/globals.cpp")
# 3rdparty/crashy/crashyRoot.cpp is one 1.14d object: crashy's report file and process calls
# (Windows only; 3rdparty/modernstubs stands in) and the Fog crash, symbol and file helpers that
# share the object with them, which every build needs.
list(APPEND D2_MODERN_SOURCES "${CMAKE_SOURCE_DIR}/3rdparty/crashy/crashyRoot.cpp")
# The game's C++ static initialisers in the binary's table order (the log queue and its locks,
# Storm's lists ...), run from a constructor before main, as in the Windows build.
list(APPEND D2_MODERN_SOURCES "${CMAKE_SOURCE_DIR}/Redivivus/d2_static_init.cpp")
list(FILTER D2_MODERN_SOURCES EXCLUDE REGEX "/Source/(D2gfx|D2Hell)/Mac/")
# As in the 1.14d Mac build: the Windows LNG resource loader and the Warden client are not
# Mac code (cmake/mac.cmake); WardenMac.cpp carries the Mac's stubs.
list(FILTER D2_MODERN_SOURCES EXCLUDE REGEX "/Source/D2Client/Core/Lng\\.cpp$")
list(FILTER D2_MODERN_SOURCES EXCLUDE REGEX "/Source/D2Client/Warden/(WardenClient\\.cpp|NWardenClient/.*)$")

file(GLOB _ogl_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${CMAKE_SOURCE_DIR}/Source/D2OpenGL/Src/*.cpp"
    "${CMAKE_SOURCE_DIR}/Source/MacSpecific/Source/CD2Textures/*.cpp")
list(FILTER _ogl_sources EXCLUDE REGEX "/Source/D2OpenGL/Src/MacSdkOnWin32\\.cpp$")
list(REMOVE_DUPLICATES D2_MODERN_SOURCES)
list(SORT D2_MODERN_SOURCES)
if(REDIVIVUS_MODS)
    # Each Source unit with an override table is compiled through it, in its place.
    set(_mapped)
    foreach(_src IN LISTS D2_MODERN_SOURCES)
        set(_ov "")
        if(_src MATCHES "^${CMAKE_SOURCE_DIR}/(Source/.*|3rdparty/crashy/crashyRoot)\\.cpp$")
            set(_ov "${CMAKE_SOURCE_DIR}/Redivivus/Lua/generated/override/${CMAKE_MATCH_1}.ov.cpp")
        endif()
        if(_ov AND EXISTS "${_ov}")
            list(APPEND _mapped "${_ov}")
        else()
            list(APPEND _mapped "${_src}")
        endif()
    endforeach()
    set(D2_MODERN_SOURCES ${_mapped})
endif()

# Every directory of the shared tree that holds headers, as in the Windows build, less the
# Mac-only and renderer trees whose globals.h would shadow (the renderer's units find their
# own headers beside them).
file(GLOB_RECURSE _modern_headers CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${CMAKE_SOURCE_DIR}/Source/*.h")
list(FILTER _modern_headers EXCLUDE REGEX
    "^${CMAKE_SOURCE_DIR}/Source/(D2OpenGL|MacSpecific|StormMac|D2Rave|D2Uni|D2Server|D2VideoTest|Launcher)/")
set(D2_MODERN_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}")
foreach(h IN LISTS _modern_headers)
    get_filename_component(_dir "${h}" DIRECTORY)
    list(APPEND D2_MODERN_INCLUDE_DIRS "${_dir}")
endforeach()
list(REMOVE_DUPLICATES D2_MODERN_INCLUDE_DIRS)

set(_d2_arch_flags)
foreach(_arch IN LISTS CMAKE_OSX_ARCHITECTURES)
    if(_arch STREQUAL "arm64")
        list(APPEND _d2_arch_flags "SHELL:-Xarch_arm64 -DD2_ARCH_ARM64=1")
    elseif(_arch STREQUAL "x86_64")
        list(APPEND _d2_arch_flags "SHELL:-Xarch_x86_64 -DD2_ARCH_X64=1")
    else()
        message(FATAL_ERROR "mac-modern: unsupported architecture ${_arch} (arm64 or x86_64)")
    endif()
endforeach()
# -g and no -O, as the Windows build (link.sh); -fwrapv for the same reason (CMakeLists.txt).
# d2_platform.h is forced ahead of every unit, as in every other build.
# Warnings stay on (no -w): this is the build where 64-bit narrowing shows, so
# -Wshorten-64-to-32 is added. Off by name, as noise on this target only: the Windows calling
# conventions the tree spells (no meaning on arm64 or x86-64), string literals held as char *
# (the decompile's spelling), and the SDK's deprecation notes (sprintf, the GL calls).
function(d2_modern_game_setup _target)
    set_target_properties(${_target} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
    target_include_directories(${_target} PRIVATE ${D2_MODERN_INCLUDE_DIRS})
    target_compile_definitions(${_target} PRIVATE
        D2_OS_MAC=1 D2_BACKEND_POSIX=1 D2_MAC_CARBON=0 D2_TARGET_CLIENT=1)
    if(REDIVIVUS_OPENGL)
        target_compile_definitions(${_target} PRIVATE D2_RENDERER_OPENGL=1)
    endif()
    if(REDIVIVUS_MODS)
        target_compile_definitions(${_target} PRIVATE D2_FEATURE_MODS=1)
    endif()
    target_compile_options(${_target} PRIVATE
        ${_d2_arch_flags}
        -g -fwrapv -fpascal-strings
        -Wshorten-64-to-32 -Wno-ignored-attributes -Wno-writable-strings -Wno-deprecated-declarations
        "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h"
        -Werror=implicit-function-declaration -ferror-limit=0)
endfunction()

add_library(d2_modern_objs OBJECT EXCLUDE_FROM_ALL ${D2_MODERN_SOURCES})
d2_modern_game_setup(d2_modern_objs)
if(REDIVIVUS_MODS)
    if(REDIVIVUS_MODS_PATCHABLE)
        # One nop at each entry of the game's functions: an override stores a B to its thunk over it
        # (a single aligned instruction, which arm64 lets a running thread meet half-written never).
        target_compile_options(d2_modern_objs PRIVATE -fpatchable-function-entry=1,0)
    endif()
    # LuaJIT, built by its own Makefile for arm64 macOS (cmake/luajit.cmake).
    set(D2_ROOT "${CMAKE_SOURCE_DIR}")
    include("${CMAKE_SOURCE_DIR}/cmake/luajit.cmake")
    # The host (Redivivus/Lua and its generated glue), nothing of it overridable (no patch area).
    # Most of it is plain C++ that reads no game header, compiled as the host test compiles it; the
    # units that reach the engine (d2_lua.cpp, engine/, the enum checks) get the game's flags with
    # the C++ library read ahead of the Win32 surface (Redivivus/Lua/d2_lua_posix_prelude.h). The
    # two an overridden call runs through are optimised, as in the Windows build.
    file(GLOB _lua_host_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
        "${CMAKE_SOURCE_DIR}/Redivivus/Lua/*.cpp" "${CMAKE_SOURCE_DIR}/Redivivus/Lua/generated/*.cpp"
        "${CMAKE_SOURCE_DIR}/Redivivus/Lua/engine/*.cpp")
    # The raw tier's verified record layouts (the cdefs; plain data, no Lua header).
    list(APPEND _lua_host_sources "${CMAKE_SOURCE_DIR}/Redivivus/Lua/generated/ffi/d2_lua_ffi.gen.cpp")
    set(_lua_engine_sources ${_lua_host_sources})
    list(FILTER _lua_engine_sources INCLUDE REGEX "/Redivivus/Lua/(d2_lua\\.cpp|engine/.*|generated/.*_asserts\\.gen\\.cpp)$")
    add_library(d2_modern_lua_objs OBJECT EXCLUDE_FROM_ALL ${_lua_host_sources})
    set_target_properties(d2_modern_lua_objs PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
    target_include_directories(d2_modern_lua_objs PRIVATE "${CMAKE_SOURCE_DIR}" "${D2_LUAJIT_OUT}/src")
    # The tree's header directories only for the units that read game headers: some hold headers
    # named as system ones.
    set_property(SOURCE ${_lua_engine_sources} APPEND PROPERTY INCLUDE_DIRECTORIES ${D2_MODERN_INCLUDE_DIRS})
    target_compile_definitions(d2_modern_lua_objs PRIVATE
        D2_OS_MAC=1 D2_BACKEND_POSIX=1 D2_MAC_CARBON=0 D2_TARGET_CLIENT=1 D2_FEATURE_MODS=1)
    if(REDIVIVUS_OPENGL)
        target_compile_definitions(d2_modern_lua_objs PRIVATE D2_RENDERER_OPENGL=1)
    endif()
    target_compile_options(d2_modern_lua_objs PRIVATE ${_d2_arch_flags} -g -fwrapv)
    set_source_files_properties(${_lua_engine_sources} PROPERTIES COMPILE_OPTIONS
        "-include;${CMAKE_SOURCE_DIR}/Redivivus/Lua/d2_lua_posix_prelude.h;-include;${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h;-fpascal-strings;-Wno-ignored-attributes;-Wno-writable-strings;-Wno-deprecated-declarations")
    add_dependencies(d2_modern_lua_objs luajit_make)
    set_source_files_properties("${CMAKE_SOURCE_DIR}/Redivivus/Lua/d2_lua_override.cpp" "${CMAKE_SOURCE_DIR}/Redivivus/Lua/d2_lua_host.cpp"
        PROPERTIES COMPILE_OPTIONS -O2)
    set(_lua_objs $<TARGET_OBJECTS:d2_modern_lua_objs>)
    include("${CMAKE_SOURCE_DIR}/cmake/lua-api.cmake")
    if(D2_LUA_API_CHECK)
        add_dependencies(d2_modern_objs ${D2_LUA_API_CHECK})
    endif()
    # The host's own test program, natively (d2_lua_host_test).
    add_subdirectory("${CMAKE_SOURCE_DIR}/Redivivus/Lua/test" "${CMAKE_BINARY_DIR}/lua-host-test")
endif()
add_library(d2_modern_opengl_objs OBJECT EXCLUDE_FROM_ALL ${_ogl_sources})
d2_modern_game_setup(d2_modern_opengl_objs)
# OpenGL.framework is deprecated on macOS but present; its headers' notes are silenced here only.
target_compile_definitions(d2_modern_opengl_objs PRIVATE GL_SILENCE_DEPRECATION=1)
# Built with d2_modern_objs, so `ninja d2_modern_objs` still compiles the renderer.
add_custom_target(d2_modern_opengl_built DEPENDS $<TARGET_OBJECTS:d2_modern_opengl_objs>)
add_dependencies(d2_modern_objs d2_modern_opengl_built)

# D2Uni: every unit but the PowerPC back ends (dspCore.cpp, qdCore.cpp compile to nothing here
# anyway). Its tree headers are found from the root, as the PowerPC check finds them.
file(GLOB _uni_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false "${CMAKE_SOURCE_DIR}/Source/D2Uni/Src/*.cpp")
list(FILTER _uni_sources EXCLUDE REGEX "/Source/D2Uni/Src/(dspCore|qdCore)\\.cpp$")

# ---- Win32Posix and the link ----
#
# d2_win32posix_kernel  the kernel half of Win32Posix (Source/StormMac/Win32Posix/Kernel*.cpp):
#                       POSIX only, no SDL, so its unit test links it alone.
# d2_win32posix         the rest of Win32Posix (User, Sockets, DirectSound, Shell ...): every
#                       other .cpp in the directory, picked up as it is added.
# d2_modern_link_deps   what the objects reference and neither the tree nor the layer defines:
#                       the third-party libraries (crashy's report file in 3rdparty/modernstubs,
#                       and Bink and Smacker as below) and the Intel JPEG Library on
#                       stb_image_write (Redivivus/x64/d2_ijl.cpp, as the 64-bit Windows build).
#                       Each unit reads its own headers: no forced include.
# d2_modern_media       Bink and Smacker as the 64-bit Windows build has them (Redivivus/x64:
#                       d2_bink, d2_smack, d2_media, d2_ffmpeg, d2_pcmout), decoding through
#                       FFmpeg's dylibs, opened with dlopen at run time (never linked), and
#                       playing the audio through SDL3. Built when FFmpeg's headers are found
#                       (REDIVIVUS_FFMPEG_INCLUDE, else Homebrew's include/); the dylibs met at
#                       run time must have the same major versions. Without the headers the
#                       stubs in 3rdparty/modernstubs stand in and every video is skipped, as
#                       when the dylibs are missing at run time.
# d2_modern             the executable: d2_modern_objs, d2_uni_objs, both halves of the layer
#                       and the link dependencies, on SDL3. Outside `all` until it links;
#                       asm_matching/mac/modern-link-probe.ts lists what it still lacks.
# d2_win32posix_test    the kernel's unit test (Source/StormMac/Win32Posix/Tests).
# d2_win32posix_crt_test  the CRT path calls (fopen, stat, _findfirst ...) on Windows-spelled paths.
# d2_sockets_test       Winsock on loopback (SocketsTest.cpp): TCP, UDP, select and the codes.
# d2_directsound_test   DirectSound's mixer and a tone on SDL's dummy audio driver.
#
# A layer unit is handed d2_platform.h ahead of everything, as the game's units are, unless it
# reads Win32PosixHost.h (directly or through Win32PosixKernelPriv.h): such a unit reads the
# host headers it needs first and the Win32 surface after them. SocketsBsd.cpp reads neither
# the prelude nor the surface, only the system's socket headers, and is named here.
file(GLOB _posix_all CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/*.cpp"
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/*.mm")
set(_posix_kernel ${_posix_all})
list(FILTER _posix_kernel INCLUDE REGEX "/Win32Posix/Kernel[^/]*\\.cpp$")
set(_posix_rest ${_posix_all})
list(FILTER _posix_rest EXCLUDE REGEX "/Win32Posix/Kernel[^/]*\\.cpp$")
set(_posix_system_only "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/SocketsBsd.cpp")

# The Objective-C units (MacMenu.mm) read AppKit and no Win32 surface: Objective-C's BOOL is
# not Windows'. They are compiled with ARC, and whatever links the layer's objects links AppKit
# for them (_posix_frameworks).
set(_posix_objc ${_posix_all})
list(FILTER _posix_objc INCLUDE REGEX "\\.mm$")
set(_posix_frameworks)
if(_posix_objc)
    enable_language(OBJCXX)
    list(APPEND _posix_system_only ${_posix_objc})
    set_source_files_properties(${_posix_objc} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    set(_posix_frameworks "-framework AppKit")
endif()

foreach(_src IN LISTS _posix_all)
    file(STRINGS "${_src}" _reads_host REGEX "#include \"Source/StormMac/Win32Posix/Win32Posix(Host|KernelPriv)\\.h\"" LIMIT_COUNT 1)
    if(NOT _reads_host AND NOT _src IN_LIST _posix_system_only)
        set_source_files_properties("${_src}" PROPERTIES
            COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")
    endif()
endforeach()

function(d2_win32posix_setup _target)
    set_target_properties(${_target} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
    target_include_directories(${_target} PRIVATE "${CMAKE_SOURCE_DIR}")
    target_compile_definitions(${_target} PRIVATE
        D2_OS_MAC=1 D2_BACKEND_POSIX=1 D2_MAC_CARBON=0 D2_TARGET_CLIENT=1)
    target_compile_options(${_target} PRIVATE ${_d2_arch_flags}
        -g -fwrapv -fpascal-strings -Wshorten-64-to-32 -Wno-ignored-attributes -Wno-writable-strings
        -Wno-deprecated-declarations -Werror=implicit-function-declaration)
endfunction()

add_library(d2_win32posix_kernel OBJECT EXCLUDE_FROM_ALL ${_posix_kernel})
d2_win32posix_setup(d2_win32posix_kernel)

find_path(REDIVIVUS_FFMPEG_INCLUDE libavformat/avformat.h
    PATHS ENV REDIVIVUS_FFMPEG_INCLUDE /opt/homebrew/include /usr/local/include NO_DEFAULT_PATH
    DOC "include/ of FFmpeg (libavformat/avformat.h ...): the Bink and Smacker videos")
if(EXISTS "${REDIVIVUS_FFMPEG_INCLUDE}/libavformat/avformat.h")
    set(_d2_ffmpeg ON)
    message(STATUS "Bink and Smacker on FFmpeg, headers from ${REDIVIVUS_FFMPEG_INCLUDE} (dylibs loaded at run time)")
    set(_media_stubs)
else()
    message(STATUS "No FFmpeg headers: Bink and Smacker are stubs, every video is skipped")
    set(_media_stubs
        "${CMAKE_SOURCE_DIR}/3rdparty/modernstubs/bink_stub.cpp"
        "${CMAKE_SOURCE_DIR}/3rdparty/modernstubs/smack_stub.cpp")
endif()

add_library(d2_modern_link_deps OBJECT EXCLUDE_FROM_ALL
    ${_media_stubs}
    "${CMAKE_SOURCE_DIR}/3rdparty/modernstubs/crashy_posix.cpp"
    "${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_ijl.cpp")
d2_win32posix_setup(d2_modern_link_deps)
target_include_directories(d2_modern_link_deps PRIVATE ${D2_MODERN_INCLUDE_DIRS})
target_include_directories(d2_modern_link_deps SYSTEM PRIVATE "${CMAKE_SOURCE_DIR}/3rdparty/stb")
# stb_image_write.h is static and only part of it is called.
set_source_files_properties("${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_ijl.cpp" PROPERTIES COMPILE_OPTIONS -Wno-unused-function)

find_package(SDL3 CONFIG QUIET PATHS /opt/homebrew /usr/local)
if(SDL3_FOUND)
    add_library(d2_uni_objs OBJECT EXCLUDE_FROM_ALL ${_uni_sources})
    d2_modern_game_setup(d2_uni_objs)
    target_link_libraries(d2_uni_objs PRIVATE SDL3::SDL3)
    target_link_libraries(d2_modern_opengl_objs PRIVATE SDL3::SDL3)
    if(REDIVIVUS_OPENGL)
        set(_ogl_objs $<TARGET_OBJECTS:d2_modern_opengl_objs>)
    endif()
    if(_posix_rest)
        add_library(d2_win32posix OBJECT EXCLUDE_FROM_ALL ${_posix_rest})
        d2_win32posix_setup(d2_win32posix)
        target_link_libraries(d2_win32posix PRIVATE SDL3::SDL3)
        set(_posix_rest_objs $<TARGET_OBJECTS:d2_win32posix>)
    endif()
    if(_d2_ffmpeg)
        add_library(d2_modern_media OBJECT EXCLUDE_FROM_ALL
            "${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_bink.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_smack.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_media.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_ffmpeg.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_pcmout.cpp")
        d2_win32posix_setup(d2_modern_media)
        target_include_directories(d2_modern_media SYSTEM PRIVATE "${REDIVIVUS_FFMPEG_INCLUDE}")
        target_link_libraries(d2_modern_media PRIVATE SDL3::SDL3)
        set(_media_objs $<TARGET_OBJECTS:d2_modern_media>)
    endif()
    add_executable(d2_modern EXCLUDE_FROM_ALL
        $<TARGET_OBJECTS:d2_modern_objs> $<TARGET_OBJECTS:d2_uni_objs> $<TARGET_OBJECTS:d2_win32posix_kernel>
        ${_posix_rest_objs} $<TARGET_OBJECTS:d2_modern_link_deps> ${_media_objs} ${_ogl_objs} ${_lua_objs})
    set_target_properties(d2_modern PROPERTIES OUTPUT_NAME "Diablo II")
    target_link_libraries(d2_modern PRIVATE SDL3::SDL3 "-framework OpenGL" ${_posix_frameworks})
    if(REDIVIVUS_MODS)
        target_link_libraries(d2_modern PRIVATE luajit)
    endif()
    # The tree's packed records keep 1.14d's offsets, and on a 64-bit target the pointers in
    # their static tables (the Txt field definitions, the DRLG level data, the chat forms)
    # fall on 4-byte boundaries. Chained fixups cannot rebase a pointer that is not 8-byte
    # aligned, so ld refuses them; the classic rebase opcodes can, as PE base relocations do
    # for the same records in the 64-bit Windows build. ld still warns at each such pointer.
    target_link_options(d2_modern PRIVATE "LINKER:-no_fixup_chains")

    # d2_modern_app  "Diablo II.app" in the build directory (cmake/mac-modern-bundle.cmake): the
    #                executable, an Info.plist (macOS 12, high-DPI, the game category), SDL3 in
    #                Contents/Frameworks reached through @executable_path/../Frameworks, and an
    #                ad-hoc signature, verified. The bundle has the architectures of the SDL3 it
    #                copies: Homebrew's is arm64 only, so a universal bundle needs SDL3 built
    #                universal. No icon (the game's art is in the player's MPQs, not the tree),
    #                and no MPQs: the game finds the player's own at run time (GameData.cpp).
    set(D2_BUNDLE_ID "app.redivivus.diablo2" CACHE STRING "CFBundleIdentifier of Diablo II.app")
    add_custom_target(d2_modern_app
        COMMAND "${CMAKE_COMMAND}"
            "-DD2_EXE=$<TARGET_FILE:d2_modern>"
            "-DD2_BUNDLE=${CMAKE_BINARY_DIR}/Diablo II.app"
            "-DD2_SDL3=$<TARGET_FILE:SDL3::SDL3-shared>"
            "-DD2_PLIST_IN=${CMAKE_SOURCE_DIR}/cmake/mac-modern-Info.plist.in"
            "-DD2_BUNDLE_ID=${D2_BUNDLE_ID}"
            # Game.exe 1.14d's file version.
            "-DD2_BUNDLE_VERSION=1.14.3" "-DD2_BUNDLE_BUILD=1.14.3.71"
            -P "${CMAKE_SOURCE_DIR}/cmake/mac-modern-bundle.cmake"
        DEPENDS d2_modern "${CMAKE_SOURCE_DIR}/cmake/mac-modern-bundle.cmake"
            "${CMAKE_SOURCE_DIR}/cmake/mac-modern-Info.plist.in"
        VERBATIM)

    add_executable(d2_directsound_test EXCLUDE_FROM_ALL
        "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/DirectSoundTest.cpp"
        "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/DirectSound.cpp"
        $<TARGET_OBJECTS:d2_win32posix_kernel>)
    d2_win32posix_setup(d2_directsound_test)
    target_link_libraries(d2_directsound_test PRIVATE SDL3::SDL3)
    set_source_files_properties("${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/DirectSoundTest.cpp" PROPERTIES
        COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

    # d2_bink_test  the Bink shim closing a movie early with its audio queued and opening the
    #               next (Redivivus/x64/test/bink_reopen_test.cpp), with and without the game's
    #               DirectSound device up. Needs the FFmpeg headers; the movies come from the
    #               player's d2video.mpq through REDIVIVUS_TEST_BIK_DIR, and it skips without them.
    if(_d2_ffmpeg)
        add_executable(d2_bink_test EXCLUDE_FROM_ALL
            "${CMAKE_SOURCE_DIR}/Redivivus/x64/test/bink_reopen_test.cpp"
            "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/DirectSound.cpp"
            $<TARGET_OBJECTS:d2_modern_media> $<TARGET_OBJECTS:d2_win32posix_kernel>)
        d2_win32posix_setup(d2_bink_test)
        target_include_directories(d2_bink_test SYSTEM PRIVATE "${REDIVIVUS_FFMPEG_INCLUDE}")
        target_link_libraries(d2_bink_test PRIVATE SDL3::SDL3)
        set_source_files_properties("${CMAKE_SOURCE_DIR}/Redivivus/x64/test/bink_reopen_test.cpp" PROPERTIES
            COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")
    endif()

    # d2_uni_test  the D2Uni table on the SDL3 back end (Source/D2Uni/Tests/UniSdlTest.cpp):
    #              primitives and a DC6 sprite through D2CMP's blitter, presented and read back,
    #              headless on SDL's dummy driver. The test supplies the game calls those reach.
    add_executable(d2_uni_test EXCLUDE_FROM_ALL
        "${CMAKE_SOURCE_DIR}/Source/D2Uni/Tests/UniSdlTest.cpp"
        "${CMAKE_SOURCE_DIR}/Source/D2CMP/Src/CelCmp.cpp"
        "${CMAKE_SOURCE_DIR}/Source/D2CMP/Src/FastCmp.cpp"
        "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMem.cpp"
        "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMemOps.cpp"
        $<TARGET_OBJECTS:d2_uni_objs> $<TARGET_OBJECTS:d2_win32posix_kernel> ${_posix_rest_objs})
    d2_modern_game_setup(d2_uni_test)
    target_link_libraries(d2_uni_test PRIVATE SDL3::SDL3 ${_posix_frameworks})
else()
    message(STATUS "mac-modern: no SDL3 (brew install sdl3); d2_modern and d2_directsound_test are not defined")
endif()

add_executable(d2_sockets_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/SocketsTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Sockets.cpp"
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/SocketsBsd.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_sockets_test)
set_source_files_properties("${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/SocketsTest.cpp" PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

add_executable(d2_win32posix_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/KernelTest.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_win32posix_test)

# d2_mpqdir_test  where the MPQs are looked for (MpqDir) and the kept folder choice
#                 (MpqDir_Store), one child process per case, headless.
add_executable(d2_mpqdir_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/MpqDirTest.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_mpqdir_test)

# d2_smem_test  Storm's heap (Source/Storm/Source/SMem.cpp) on the kernel: many heaps, the
#               free lists, large blocks and reallocation, at addresses above 4 GB on arm64.
add_executable(d2_smem_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/SMemTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMem.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMemOps.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_smem_test)
target_include_directories(d2_smem_test PRIVATE ${D2_MODERN_INCLUDE_DIRS})
target_compile_options(d2_smem_test PRIVATE
    "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

# d2_fogmem_test  Fog's pool allocator (Source/Fog/Memory.cpp) on the kernel: a malloc'd block
#                 whose slot quotient above a pool region does not fit 32 bits stays a tracked
#                 block through ReAlloc and Free.
add_executable(d2_fogmem_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/FogMemoryTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Fog/Memory.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_fogmem_test)
target_include_directories(d2_fogmem_test PRIVATE ${D2_MODERN_INCLUDE_DIRS})
target_compile_options(d2_fogmem_test PRIVATE
    "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

# d2_unicode_format_test  D2Lang's wide formatter (Source/D2Lang/Unicode/UNISYS.cpp) on the kernel:
#                         pointer and number arguments formatted between a stack buffer and a page
#                         more than 2^32 bytes away, both ways.
add_executable(d2_unicode_format_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/UnicodeFormatTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/D2Lang/Unicode/UNISYS.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_unicode_format_test)
target_include_directories(d2_unicode_format_test PRIVATE ${D2_MODERN_INCLUDE_DIRS})
target_compile_options(d2_unicode_format_test PRIVATE
    "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

# d2_scomp_test  Storm's codecs (Source/Storm/Source/SComp.cpp) with zlib and PKWARE: an MPQ
#                sector compressed by the reference zlib (method 0x02) through SCompDecompress,
#                and round trips through SCompCompress, on a 64-bit target.
file(GLOB _d2_scomp_codec_sources LIST_DIRECTORIES false
    "${CMAKE_SOURCE_DIR}/Source/Storm/3rdparty/zlib/*.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/3rdparty/PKWARE/*.cpp")
add_executable(d2_scomp_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/SCompTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Runtime.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SComp.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMem.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMemOps.cpp"
    ${_d2_scomp_codec_sources}
    "${CMAKE_SOURCE_DIR}/Source/globals/Storm.cpp"
    "${CMAKE_SOURCE_DIR}/Source/globals/globals.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_scomp_test)
target_include_directories(d2_scomp_test PRIVATE ${D2_MODERN_INCLUDE_DIRS})
target_compile_options(d2_scomp_test PRIVATE
    "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

# d2_win32posix_crt_test  the CRT's path functions over the kernel's path mapping
#                         (Win32PosixCrt.h): C:\ and backslash paths, case, relative, parents made.
add_executable(d2_win32posix_crt_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/CrtTest.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_win32posix_crt_test)

# ---- The raw tier's layout dump ----
#
# d2_lua_ffi_dump  outside `all`: what Apple clang makes of every record of the tree, with the
#                  game's flags (cmake/lua-layout-dump.cmake, Redivivus/Lua/tools/src/ffi-verify.ts).
include("${CMAKE_SOURCE_DIR}/cmake/lua-layout-dump.cmake")
d2_lua_layout_dump_target()
d2_modern_game_setup(d2_lua_ffi_dump)

if(REDIVIVUS_SERVER)
    include("${CMAKE_SOURCE_DIR}/cmake/mac-server.cmake")
endif()
