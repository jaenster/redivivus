# The raw tier's layout dump (Redivivus/Lua/generated/ffi/d2_lua_ffi_dump.gen.cpp, written by
# Redivivus/Lua/tools/src/ffi.ts): a program that prints what the compiler makes of every record
# of the tree, compiled with the game's flags of a target. Redivivus/Lua/tools/src/ffi-verify.ts
# compares its rows with LuaJIT's view of the same declarations and writes the verified list.
#
#   d2_lua_ffi_dump   outside `all`, in a game build directory: the i686 Windows build
#                     (CMakeLists.txt, the game's d2_flags) and the modern macOS build
#                     (cmake/mac-modern.cmake, d2_modern_game_setup). Never part of a game.
#
# The host test (Redivivus/Lua/test) compiles the same unit into itself with
# d2_lua_layout_dump_flags, the same flags spelled out, to check the declared layouts in-process.
#
# The tree's headers define a few functions and template members that name game symbols; nothing
# calls them, so the dump is linked with unreferenced sections dropped.

if(D2_ROOT)
    set(_d2_lua_dump_root "${D2_ROOT}")
else()
    set(_d2_lua_dump_root "${CMAKE_SOURCE_DIR}")
endif()
set(D2_LUA_FFI_DUMP_SOURCE "${_d2_lua_dump_root}/Redivivus/Lua/generated/ffi/d2_lua_ffi_dump.gen.cpp")

# The link options that drop the sections nothing references.
function(d2_lua_layout_dump_link _target)
    if(APPLE)
        target_link_options(${_target} PRIVATE -Wl,-dead_strip)
    else()
        target_link_options(${_target} PRIVATE -Wl,--gc-sections)
    endif()
endfunction()

# The game's flags, for a target with no game build around it: what d2_flags gives the i686
# Windows build and d2_modern_game_setup the arm64 macOS one. Returns (in _supported) whether this
# toolchain is one of the two.
function(d2_lua_layout_dump_flags _target _supported)
    set(${_supported} OFF PARENT_SCOPE)
    if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4 AND NOT MSVC)
        set(_defs D2_OS_WIN=1 D2_ARCH_X86=1 D2_TARGET_CLIENT=1)
        set(_opts -g -w -fms-extensions -fwrapv
            "SHELL:-include ${_d2_lua_dump_root}/Source/D2Headers/d2_platform.h"
            "SHELL:-include ${_d2_lua_dump_root}/Redivivus/d2_hand.h")
    elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
        set(_defs D2_OS_MAC=1 D2_BACKEND_POSIX=1 D2_MAC_CARBON=0 D2_TARGET_CLIENT=1 D2_ARCH_ARM64=1 D2_RENDERER_OPENGL=1)
        set(_opts -g -w -fwrapv -fpascal-strings "SHELL:-include ${_d2_lua_dump_root}/Source/D2Headers/d2_platform.h")
    else()
        return()
    endif()
    file(GLOB_RECURSE _h CONFIGURE_DEPENDS LIST_DIRECTORIES false "${_d2_lua_dump_root}/Source/*.h")
    list(FILTER _h EXCLUDE REGEX "^${_d2_lua_dump_root}/Source/(D2OpenGL|MacSpecific|StormMac|D2Rave|D2Uni|D2Server|D2VideoTest|Launcher)/")
    set(_dirs "${_d2_lua_dump_root}")
    foreach(h IN LISTS _h)
        get_filename_component(_d "${h}" DIRECTORY)
        list(APPEND _dirs "${_d}")
    endforeach()
    list(REMOVE_DUPLICATES _dirs)
    set_target_properties(${_target} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
    target_include_directories(${_target} PRIVATE ${_dirs})
    target_compile_definitions(${_target} PRIVATE ${_defs} D2_FEATURE_MODS=1)
    target_compile_options(${_target} PRIVATE ${_opts} -ffunction-sections -fdata-sections)
    set(${_supported} ON PARENT_SCOPE)
endfunction()

# The program in a game build directory; the caller gives it the game's flags.
function(d2_lua_layout_dump_target)
    if(MSVC)
        return()
    endif()
    add_executable(d2_lua_ffi_dump EXCLUDE_FROM_ALL "${D2_LUA_FFI_DUMP_SOURCE}")
    target_compile_definitions(d2_lua_ffi_dump PRIVATE D2_LUA_FFI_DUMP_MAIN=1 D2_FEATURE_MODS=1)
    target_compile_options(d2_lua_ffi_dump PRIVATE -w -ffunction-sections -fdata-sections)
    d2_lua_layout_dump_link(d2_lua_ffi_dump)
    if(WIN32)
        target_link_options(d2_lua_ffi_dump PRIVATE -static)
    endif()
endfunction()
