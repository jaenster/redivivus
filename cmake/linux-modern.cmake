# The native Linux build: the shared game code, the D2Uni software renderer on SDL3 and D2OpenGL
# through SDL3 and libGL, compiled with clang for x86_64 or arm64 against the Win32Posix layer
# (Source/StormMac/Win32Posix). Included from CMakeLists.txt when the toolchain is
# cmake/linux-clang.cmake. It mirrors cmake/mac-modern.cmake target for target; what differs:
#
#   - the target axes: D2_OS_LINUX (not D2_OS_MAC), D2_BACKEND_POSIX, D2_MAC_CARBON=0. Linux takes
#     the 1.14d Windows game's behaviour wherever the 1.14d Mac build differs from it, and the
#     POSIX layer's wherever the build is simply not Windows.
#   - no bundle and no frameworks: OpenGL is libGL (an OpenGL 2.1 compatibility context through
#     SDL3, as on the Mac), and the Mac menu bar (Win32Posix/MacMenu.mm) is not built.
#   - the renderer: D2OpenGL by default, where the Mac defaults to D2Uni. -nogl asks for D2Uni,
#     and a GL that gives no 2.1 context falls back to it (OGL_SdlPreferOpenGL, oglSdl.cpp).
#   - the player's files follow XDG: saves and Registry.ini under $XDG_DATA_HOME/Diablo II
#     (default ~/.local/share/Diablo II), see Win32Posix/KernelPaths.cpp.
#
# Targets:
#   d2_modern              the game executable ("diablo2"), outside `all` like the Mac one.
#   d2_modern_objs, d2_modern_opengl_objs, d2_uni_objs, d2_win32posix(_kernel)   as on the Mac.
#   d2_lua_host_test       with REDIVIVUS_MODS: the Lua host's test program.
#   d2host                 with REDIVIVUS_SERVER: the dedicated server, native (cmake/linux-server.cmake).
#   the layer's unit tests (d2_win32posix_test, d2_sockets_test, d2_smem_test, ...).

option(REDIVIVUS_OPENGL
    "Link the D2OpenGL renderer into d2_modern as video mode 5 (the default; -nogl for D2Uni), defining D2_RENDERER_OPENGL=1." ON)
option(REDIVIVUS_MODS
    "Mods: the mod runtime (Redivivus/Lua, on LuaJIT from 3rdparty/luajit) in d2_modern, every game unit compiled with D2_FEATURE_MODS=1." OFF)
option(REDIVIVUS_MODS_PATCHABLE "Mods: patchable function entries, which function overrides need." ON)
option(REDIVIVUS_SERVER
    "Also build the dedicated server (d2host) from the server modules, every unit of it compiled with D2_TARGET_SERVER=1." OFF)

# char is signed, as on Windows, macOS and x86 Linux: arm64 Linux makes it unsigned, and the
# decompiled code reads signed counts and offsets through char (the RLE blitters' runs, ...).
add_compile_options(-fsigned-char)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(D2_LINUX_ARCH ARM64)
    set(_d2_arch_flags -DD2_ARCH_ARM64=1)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(D2_LINUX_ARCH X64)
    set(_d2_arch_flags -DD2_ARCH_X64=1)
else()
    message(FATAL_ERROR "linux-modern: unsupported architecture ${CMAKE_SYSTEM_PROCESSOR} (x86_64 or aarch64)")
endif()
set(D2_LINUX_DEFS D2_OS_LINUX=1 D2_BACKEND_POSIX=1 D2_MAC_CARBON=0)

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
list(APPEND D2_MODERN_SOURCES "${CMAKE_SOURCE_DIR}/Redivivus/d2_static_init.cpp")
list(FILTER D2_MODERN_SOURCES EXCLUDE REGEX "/Source/(D2gfx|D2Hell)/Mac/")
# The Windows LNG resource loader and the Warden client, left out as in the macOS builds.
list(FILTER D2_MODERN_SOURCES EXCLUDE REGEX "/Source/D2Client/Core/Lng\\.cpp$")
list(FILTER D2_MODERN_SOURCES EXCLUDE REGEX "/Source/D2Client/Warden/(WardenClient\\.cpp|NWardenClient/.*)$")

file(GLOB _ogl_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${CMAKE_SOURCE_DIR}/Source/D2OpenGL/Src/*.cpp"
    "${CMAKE_SOURCE_DIR}/Source/MacSpecific/Source/CD2Textures/*.cpp")
list(FILTER _ogl_sources EXCLUDE REGEX "/Source/D2OpenGL/Src/MacSdkOnWin32\\.cpp$")
list(REMOVE_DUPLICATES D2_MODERN_SOURCES)
list(SORT D2_MODERN_SOURCES)
if(REDIVIVUS_MODS)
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

# -g and no -O, -fwrapv, d2_platform.h forced ahead of every unit and the warnings, as the modern
# macOS build has them (cmake/mac-modern.cmake).
function(d2_modern_game_setup _target)
    set_target_properties(${_target} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
    target_include_directories(${_target} PRIVATE ${D2_MODERN_INCLUDE_DIRS})
    target_compile_definitions(${_target} PRIVATE ${D2_LINUX_DEFS} D2_TARGET_CLIENT=1)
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
    # The patch area at each entry of the game's functions that an override stores a branch over
    # (Redivivus/Lua/d2_lua_override.h): one nop on arm64, as on the Mac, and on x86-64 the five
    # the host test's fixture has.
    if(REDIVIVUS_MODS_PATCHABLE)
        if(D2_LINUX_ARCH STREQUAL "ARM64")
            target_compile_options(d2_modern_objs PRIVATE -fpatchable-function-entry=1,0)
        else()
            target_compile_options(d2_modern_objs PRIVATE -fpatchable-function-entry=5,0 -falign-functions=16)
        endif()
    endif()
    set(D2_ROOT "${CMAKE_SOURCE_DIR}")
    include("${CMAKE_SOURCE_DIR}/cmake/luajit.cmake")
    file(GLOB _lua_host_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
        "${CMAKE_SOURCE_DIR}/Redivivus/Lua/*.cpp" "${CMAKE_SOURCE_DIR}/Redivivus/Lua/generated/*.cpp"
        "${CMAKE_SOURCE_DIR}/Redivivus/Lua/engine/*.cpp")
    list(APPEND _lua_host_sources "${CMAKE_SOURCE_DIR}/Redivivus/Lua/generated/ffi/d2_lua_ffi.gen.cpp")
    set(_lua_engine_sources ${_lua_host_sources})
    list(FILTER _lua_engine_sources INCLUDE REGEX "/Redivivus/Lua/(d2_lua\\.cpp|engine/.*|generated/.*_asserts\\.gen\\.cpp)$")
    add_library(d2_modern_lua_objs OBJECT EXCLUDE_FROM_ALL ${_lua_host_sources})
    set_target_properties(d2_modern_lua_objs PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
    target_include_directories(d2_modern_lua_objs PRIVATE "${CMAKE_SOURCE_DIR}" "${D2_LUAJIT_OUT}/src")
    set_property(SOURCE ${_lua_engine_sources} APPEND PROPERTY INCLUDE_DIRECTORIES ${D2_MODERN_INCLUDE_DIRS})
    target_compile_definitions(d2_modern_lua_objs PRIVATE
        ${D2_LINUX_DEFS} D2_TARGET_CLIENT=1 D2_FEATURE_MODS=1)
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
    add_subdirectory("${CMAKE_SOURCE_DIR}/Redivivus/Lua/test" "${CMAKE_BINARY_DIR}/lua-host-test")
endif()
add_library(d2_modern_opengl_objs OBJECT EXCLUDE_FROM_ALL ${_ogl_sources})
d2_modern_game_setup(d2_modern_opengl_objs)
add_custom_target(d2_modern_opengl_built DEPENDS $<TARGET_OBJECTS:d2_modern_opengl_objs>)
add_dependencies(d2_modern_objs d2_modern_opengl_built)

file(GLOB _uni_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false "${CMAKE_SOURCE_DIR}/Source/D2Uni/Src/*.cpp")
list(FILTER _uni_sources EXCLUDE REGEX "/Source/D2Uni/Src/(dspCore|qdCore)\\.cpp$")

# ---- Win32Posix and the link ----
# As cmake/mac-modern.cmake, less the Objective-C units (the AppKit menu bar).
file(GLOB _posix_all CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/*.cpp")
set(_posix_kernel ${_posix_all})
list(FILTER _posix_kernel INCLUDE REGEX "/Win32Posix/Kernel[^/]*\\.cpp$")
set(_posix_rest ${_posix_all})
list(FILTER _posix_rest EXCLUDE REGEX "/Win32Posix/Kernel[^/]*\\.cpp$")
set(_posix_system_only "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/SocketsBsd.cpp")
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
    target_compile_definitions(${_target} PRIVATE ${D2_LINUX_DEFS} D2_TARGET_CLIENT=1)
    target_compile_options(${_target} PRIVATE ${_d2_arch_flags}
        -g -fwrapv -fpascal-strings -Wshorten-64-to-32 -Wno-ignored-attributes -Wno-writable-strings
        -Wno-deprecated-declarations -Werror=implicit-function-declaration)
endfunction()

add_library(d2_win32posix_kernel OBJECT EXCLUDE_FROM_ALL ${_posix_kernel})
d2_win32posix_setup(d2_win32posix_kernel)

find_package(Threads REQUIRED)

find_path(REDIVIVUS_FFMPEG_INCLUDE libavformat/avformat.h
    PATHS ENV REDIVIVUS_FFMPEG_INCLUDE /usr/include /usr/local/include
    PATH_SUFFIXES ffmpeg NO_DEFAULT_PATH
    DOC "include/ of FFmpeg (libavformat/avformat.h ...): the Bink and Smacker videos")
if(EXISTS "${REDIVIVUS_FFMPEG_INCLUDE}/libavformat/avformat.h")
    set(_d2_ffmpeg ON)
    message(STATUS "Bink and Smacker on FFmpeg, headers from ${REDIVIVUS_FFMPEG_INCLUDE} (shared objects loaded at run time)")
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
set_source_files_properties("${CMAKE_SOURCE_DIR}/Redivivus/x64/d2_ijl.cpp" PROPERTIES COMPILE_OPTIONS -Wno-unused-function)

find_package(SDL3 CONFIG QUIET)
set(OpenGL_GL_PREFERENCE LEGACY)
find_package(OpenGL QUIET)
if(SDL3_FOUND AND TARGET OpenGL::GL AND TARGET OpenGL::GLU)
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
    set_target_properties(d2_modern PROPERTIES OUTPUT_NAME "diablo2")
    target_link_libraries(d2_modern PRIVATE SDL3::SDL3 OpenGL::GL OpenGL::GLU Threads::Threads ${CMAKE_DL_LIBS} m)
    if(REDIVIVUS_MODS)
        target_link_libraries(d2_modern PRIVATE luajit)
    endif()
    # The tree's packed records keep 1.14d's offsets, so pointers in their static tables fall on
    # 4-byte boundaries; ELF relative relocations take them as they are (no -no_fixup_chains).
    # The executable finds an SDL3 shipped beside it (the release tarball) before the system's.
    set_target_properties(d2_modern PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
    # GetProcAddress on the program's own module is dlsym on it (Win32Posix/KernelProcess.cpp),
    # which finds what a Mach-O executable exports by default and an ELF one only with -rdynamic.
    set_target_properties(d2_modern PROPERTIES ENABLE_EXPORTS ON)

    add_executable(d2_directsound_test EXCLUDE_FROM_ALL
        "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/DirectSoundTest.cpp"
        "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/DirectSound.cpp"
        $<TARGET_OBJECTS:d2_win32posix_kernel>)
    d2_win32posix_setup(d2_directsound_test)
    target_link_libraries(d2_directsound_test PRIVATE SDL3::SDL3 Threads::Threads ${CMAKE_DL_LIBS})
    set_source_files_properties("${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/DirectSoundTest.cpp" PROPERTIES
        COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

    add_executable(d2_uni_test EXCLUDE_FROM_ALL
        "${CMAKE_SOURCE_DIR}/Source/D2Uni/Tests/UniSdlTest.cpp"
        "${CMAKE_SOURCE_DIR}/Source/D2CMP/Src/CelCmp.cpp"
        "${CMAKE_SOURCE_DIR}/Source/D2CMP/Src/FastCmp.cpp"
        "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMem.cpp"
        "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMemOps.cpp"
        $<TARGET_OBJECTS:d2_uni_objs> $<TARGET_OBJECTS:d2_win32posix_kernel> ${_posix_rest_objs})
    d2_modern_game_setup(d2_uni_test)
    target_link_libraries(d2_uni_test PRIVATE SDL3::SDL3 Threads::Threads ${CMAKE_DL_LIBS})
else()
    message(STATUS "linux-modern: no SDL3, OpenGL or GLU; d2_modern and d2_directsound_test are not defined")
endif()

add_executable(d2_sockets_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/SocketsTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Sockets.cpp"
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/SocketsBsd.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_sockets_test)
target_link_libraries(d2_sockets_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
set_source_files_properties("${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/SocketsTest.cpp" PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")

add_executable(d2_win32posix_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/KernelTest.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_win32posix_test)
set_target_properties(d2_win32posix_test PROPERTIES ENABLE_EXPORTS ON)
target_link_libraries(d2_win32posix_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

add_executable(d2_mpqdir_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/MpqDirTest.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_mpqdir_test)
target_link_libraries(d2_mpqdir_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

add_executable(d2_smem_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/SMemTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMem.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Storm/Source/SMemOps.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_smem_test)
target_include_directories(d2_smem_test PRIVATE ${D2_MODERN_INCLUDE_DIRS})
target_compile_options(d2_smem_test PRIVATE
    "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")
target_link_libraries(d2_smem_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

add_executable(d2_fogmem_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/FogMemoryTest.cpp"
    "${CMAKE_SOURCE_DIR}/Source/Fog/Memory.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_fogmem_test)
target_include_directories(d2_fogmem_test PRIVATE ${D2_MODERN_INCLUDE_DIRS})
target_compile_options(d2_fogmem_test PRIVATE
    "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")
target_link_libraries(d2_fogmem_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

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
target_link_libraries(d2_scomp_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

add_executable(d2_win32posix_crt_test EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/Source/StormMac/Win32Posix/Tests/CrtTest.cpp"
    $<TARGET_OBJECTS:d2_win32posix_kernel>)
d2_win32posix_setup(d2_win32posix_crt_test)
target_link_libraries(d2_win32posix_crt_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

include("${CMAKE_SOURCE_DIR}/cmake/lua-layout-dump.cmake")
d2_lua_layout_dump_target()
d2_modern_game_setup(d2_lua_ffi_dump)

if(REDIVIVUS_SERVER)
    include("${CMAKE_SOURCE_DIR}/cmake/linux-server.cmake")
endif()
