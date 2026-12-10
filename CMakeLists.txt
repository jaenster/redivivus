# Redivivus - Diablo II 1.14d Game.exe recovered as source that builds.
#
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
#   cmake --build build -j
#
# Produces build/d2.exe, the same executable recon/runs/link.sh links: every
# translation unit compiled with the same flags, the hand-written assembly
# support, and import libraries for the three licensed DLLs Game.exe used but did
# not contain.
#
# The tree is one library per module (project.json "modules", read through the
# generated Source/modules.cmake): each Blizzard module under Source/<Module>/ (Storm
# too), crashy under 3rdparty/, the shared headers in Source/D2Headers/, and the
# project's own support code in Redivivus/. The executable links every library
# whole, in the 1.14d link order. A wrong-direction include between modules is
# reported in build/module-gates.tsv; in a module marked strict it is an error.
#
# The target is 32-bit Windows and the code assumes the MSVC x86 ABI. The
# reference compiler is a mingw-w64 i686 g++ (native or cross); Visual Studio
# 2026/2022 (cl or clang-cl, x86 and x64) builds the same tree for debugging,
# through CMakePresets.json (docs/building-msvc.md).

cmake_minimum_required(VERSION 3.24)
project(Redivivus LANGUAGES C CXX)
# GNU assembly (Redivivus/d2_link_support.s); an MSVC build defines its one symbol in C++.
if(NOT MSVC)
    enable_language(ASM)
endif()

# Mac OS X: the Mac-only code (Storm's Mac layer), compile only. See cmake/mac.cmake.
# The modern macOS build (toolchain cmake/mac-appleclang.cmake) is cmake/mac-modern.cmake.
if(APPLE)
    if(D2_MAC_MODERN)
        include("${CMAKE_SOURCE_DIR}/cmake/mac-modern.cmake")
    else()
        include("${CMAKE_SOURCE_DIR}/cmake/mac.cmake")
    endif()
    return()
endif()
# The native Linux build (toolchain cmake/linux-clang.cmake) is cmake/linux-modern.cmake.
if(D2_LINUX_MODERN)
    include("${CMAKE_SOURCE_DIR}/cmake/linux-modern.cmake")
    return()
endif()

if(NOT WIN32 OR NOT (CMAKE_SIZEOF_VOID_P EQUAL 4 OR CMAKE_SIZEOF_VOID_P EQUAL 8))
    message(FATAL_ERROR "Redivivus targets 32-bit Windows. Configure with "
        "-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake (or a native i686 mingw-w64 g++).")
endif()
# The 64-bit build (cmake/mingw-x86_64.cmake) is an experiment beside the target:
# it selects the shims in Redivivus/x64/ in place of the three licensed 32-bit DLLs
# and leaves the 32-bit build untouched. Nothing in it is a release.
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(D2_ARCH_X64 ON)
    message(STATUS "64-bit build: Bink, Smacker and IJL come from Redivivus/x64/ (FFmpeg at run time)")
else()
    set(D2_ARCH_X64 OFF)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# link.sh builds unoptimised with debug info, and the fault handler's RVAs are
# turned back into file:line with addr2line - so that is the default here too.
# An optimising build type changes code generation of decompiled code that may
# lean on undefined behaviour; treat one as an experiment, not a release.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "" CACHE STRING "Empty = link.sh flags (-g, no -O)" FORCE)
endif()

option(REDIVIVUS_MODULE_LIBRARIES
    "One static library per module, linked whole in the original order. OFF compiles the tree into the executable directly." ON)
option(REDIVIVUS_PERMISSIVE
    "Add -fpermissive. Opt-in only: the gate is that every TU compiles strict." OFF)
option(REDIVIVUS_DEV
    "Development build: per-call tracing and the in-process control channel, which listens on an unauthenticated TCP port." OFF)
option(REDIVIVUS_LOUD
    "Loud build: 0xFE-filled locals, stack canaries, array index checks and guard zones between globals that report at the defect (Redivivus/d2_loud.cpp). Not for release." OFF)
option(REDIVIVUS_LOUD_STACK_PROTECTOR
    "With REDIVIVUS_LOUD: also -fstack-protector-strong (fatal on a smashed canary). OFF gives the playable loud build." ON)
option(REDIVIVUS_OPENGL
    "Link the D2OpenGL renderer into the game as video mode 5 (-opengl), defining D2_RENDERER_OPENGL=1. Not part of the 1.14d Windows build." OFF)
option(REDIVIVUS_X64_LOWMEM_SMOKE
    "64-bit smoke test only: link d2 and d2host without large-address awareness, high-entropy VA or ASLR at a low image base, so every address stays below 2 GB and a pointer the code still truncates to 32 bits survives. Never a release setting." OFF)
option(REDIVIVUS_SERVER
    "Build the dedicated server (d2host.exe) from the server modules, every unit compiled with D2_TARGET_SERVER=1. The game executable leaves the default target in such a build directory." OFF)
option(REDIVIVUS_MODS
    "Mods: the mod runtime (Redivivus/Lua, on LuaJIT from 3rdparty/luajit) built, every unit compiled with D2_FEATURE_MODS=1." OFF)
option(REDIVIVUS_TELNETD
    "Build TelnetD.dll, the 1.07 beta telnet console (Source/TelnetD), linked with the tree's Storm. Not part of the 1.14d build." OFF)
option(REDIVIVUS_LAUNCHER
    "Build Diablo II.exe, the launcher that starts Game.exe (Source/Launcher), reconstructed from the LoD 1.07 build. A standalone program; nothing of the game build changes." OFF)
set(REDIVIVUS_LAUNCHER_ICON "" CACHE FILEPATH
    "An .ico file to give the rebuilt Diablo II.exe as icon group 101 (the original's icon is not in the tree). Empty: no icon.")
option(REDIVIVUS_TOOLS
    "Also build Blizzard's Mopaq-API as the 2003 patcher links it (tools/MoPaq), the 2024 MPQ tools (tools/MoPaq2024: their Mopaq-API, mopaq, modump, mocheck, moextract, mounpaq, mpqcmp, mpqcrc) and Signature (tools/Signature), the Diablo II installer INSTALL.EXE and uninstaller DIIUnin.exe (tools/DiabInst) and the Battle.net patcher BNUpdate.exe and Prepatch stub (tools/Battle.net/Patcher), linked against the tree's own 1.14d Storm (tools/compat), and compile the classic Mac OS installer (tools/StarInstaller, object files only). Nothing of the game build changes either way." OFF)
if(REDIVIVUS_MODS AND D2_ARCH_X64)
    message(FATAL_ERROR "REDIVIVUS_MODS is 32-bit only: a 64-bit build with mods has never "
        "been verified. Configure it with cmake/mingw-i686.cmake, or turn REDIVIVUS_MODS off.")
endif()

set(D2_ROOT "${CMAKE_SOURCE_DIR}")
set(D2_SUPPORT "${D2_ROOT}/Redivivus")
set(D2_PLATFORM_HEADER "${D2_ROOT}/Source/D2Headers/d2_platform.h")
include("${D2_ROOT}/Source/modules.cmake")
# The module table is project.json "modules"; modules.cmake is generated from it.
include("${D2_ROOT}/cmake/check-modules.cmake")
d2_check_modules("${D2_ROOT}/project.json")

# ---------------------------------------------------------------------------
# Sources. Globbed, not listed: the generator adds and removes files on every
# regen, and a hand list goes stale. CONFIGURE_DEPENDS re-globs on each build.
# ---------------------------------------------------------------------------
file(GLOB_RECURSE D2_SOURCES CONFIGURE_DEPENDS
    LIST_DIRECTORIES false
    "${D2_ROOT}/Source/*.cpp"
    "${D2_ROOT}/3rdparty/*.cpp"
    "${D2_ROOT}/Redivivus/*.cpp"
    "${D2_ROOT}/Redivivus/*.s")
file(GLOB D2_ROOT_SOURCES CONFIGURE_DEPENDS LIST_DIRECTORIES false "${D2_ROOT}/*.cpp")
list(APPEND D2_SOURCES ${D2_ROOT_SOURCES})
file(GLOB_RECURSE D2_HEADERS CONFIGURE_DEPENDS
    LIST_DIRECTORIES false
    "${D2_ROOT}/Source/*.h"
    "${D2_ROOT}/3rdparty/*.h"
    "${D2_ROOT}/Redivivus/*.h")
foreach(list D2_SOURCES D2_HEADERS)
    # Vendored C library, built as its own target below; its headers (config.h,
    # internal.h) must not land on the game's include path.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/3rdparty/libbacktrace/")
    # LuaJIT source, built by its own Makefile (cmake/luajit.cmake).
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/3rdparty/luajit/")
    # Mac link dependencies (zlib, blast, MoreFiles, the link stubs): built by cmake/mac.cmake only,
    # and the modern build's (modernstubs) by cmake/mac-modern.cmake only.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/3rdparty/(zlib|blast|MoreFiles|macstubs|modernstubs)/")
    # The Lua host's own test program has a main(); it is a target of its own below.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Redivivus/Lua/test/")
    # The override tables: each one #includes its Source unit and takes that unit's place in a
    # mods build (d2_ov_units below), never a unit of its own.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Redivivus/Lua/generated/override/")
    # The raw tier's layout dump has a main(); it is a target of its own (cmake/lua-layout-dump.cmake).
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Redivivus/Lua/generated/ffi/d2_lua_ffi_dump\\.gen\\.cpp$")
    # The Lua tools' node_modules (packages for the generator and the mod CLI) hold no game code.
    list(FILTER ${list} EXCLUDE REGEX "/node_modules/")
    list(FILTER ${list} EXCLUDE REGEX "^${CMAKE_BINARY_DIR}/")
    # The 64-bit shims are their own target below, never part of the Redivivus module.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Redivivus/x64/")
    # D2Server (the 1.00 game-server host) is its own object library below, never part
    # of the game executable.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Source/D2Server/")
    # TelnetD (the 1.07 beta telnet console DLL) is its own DLL below, never part of the
    # game executable.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Source/TelnetD/")
    # D2VideoTest (the 1.13d video test, D2VidTst.exe) is its own executable below.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Source/D2VideoTest/")
    # Launcher (Diablo II.exe, the stub that starts Game.exe) is its own executable below.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Source/Launcher/")
    # The dedicated-server host (Redivivus/Server) is its own executable below.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Redivivus/Server/")
    # Our own tools (Redivivus/tools: scripts, and the difftest host with its trampoline,
    # which run.sh builds itself) belong to no build.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Redivivus/tools/")
    # D2OpenGL and the MacSpecific texture manager it builds on are the Mac 1.14d
    # renderer, their own object library below; the rest of MacSpecific (the Mac shell)
    # is Mac-only, built by cmake/mac.cmake, and so is Source/StormMac (Storm's Mac
    # project). Their directories stay off the include path too: they include by
    # tree-relative path, and their globals.h would shadow.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/Source/(D2OpenGL|MacSpecific|StormMac)/")
    # D2Rave and D2Uni are the classic Mac PowerPC renderers (RAVE, and DrawSprocket with
    # QuickDraw), and Redivivus/Platform holds the stub headers they are checked against:
    # none belongs to any build here. cmake/check-macppc.sh syntax-checks them.
    list(FILTER ${list} EXCLUDE REGEX "^${D2_ROOT}/(Source/D2Rave|Source/D2Uni|Redivivus/Platform)/")
endforeach()
if(D2_ARCH_X64 OR MSVC)
    # GNU i686 assembly: the stub the 64-bit build defines in C++ instead
    # (Redivivus/x64/d2_crt_x64.cpp), and an MSVC build in d2_crt_impl.cpp.
    list(FILTER D2_SOURCES EXCLUDE REGEX "/Redivivus/d2_link_support\\.s$")
endif()
list(SORT D2_SOURCES)

if(NOT REDIVIVUS_DEV)
    list(REMOVE_ITEM D2_SOURCES "${D2_SUPPORT}/d2_control.cpp")
endif()
if(NOT REDIVIVUS_LOUD)
    list(REMOVE_ITEM D2_SOURCES "${D2_SUPPORT}/d2_loud.cpp")
endif()
if(NOT REDIVIVUS_MODS)
    list(FILTER D2_SOURCES EXCLUDE REGEX "^${D2_SUPPORT}/Lua/")
endif()

# A mods build compiles each Source unit that has an override table through that table
# (Redivivus/Lua/generated/override/<unit>.ov.cpp, which #includes the unit), in the unit's place:
# same module, same position in the link order.
function(d2_ov_units out)
    set(mapped)
    foreach(src IN LISTS ARGN)
        set(ov "")
        if(REDIVIVUS_MODS AND src MATCHES "^${D2_ROOT}/(Source/.*|3rdparty/crashy/crashyRoot(_[A-Za-z0-9_]+)?)\\.cpp$")
            set(ov "${D2_SUPPORT}/Lua/generated/override/${CMAKE_MATCH_1}.ov.cpp")
        endif()
        if(ov AND EXISTS "${ov}")
            list(APPEND mapped "${ov}")
        else()
            list(APPEND mapped "${src}")
        endif()
    endforeach()
    set(${out} ${mapped} PARENT_SCOPE)
endfunction()

# Headers are included by tree-relative path ("Source/D2Game/Unit/SUNITNPC.h"),
# with a handful by bare name from their own directory. link.sh puts every
# directory on the include path; the ones that hold headers are the ones that matter.
set(D2_INCLUDE_DIRS "${D2_ROOT}")
foreach(h IN LISTS D2_HEADERS)
    get_filename_component(dir "${h}" DIRECTORY)
    list(APPEND D2_INCLUDE_DIRS "${dir}")
endforeach()
list(REMOVE_DUPLICATES D2_INCLUDE_DIRS)

# ---------------------------------------------------------------------------
# Compile flags - identical to link.sh, shared by every library.
#   -w               warnings off, so real type holes surface as errors
#   -fms-extensions  the decompilation's MSVC-isms
#   -include ...     d2_platform.h carries the MSVC ABI model; Redivivus/d2_hand.h
#                    the hand-written declarations. Few TUs include them, so
#                    both are forced in ahead of every source.
# SHELL: keeps each -include paired with its file; CMake de-duplicates plain
# repeated options, which would orphan the second header.
# The macro prefix map makes __FILE__ tree-relative, as it is when link.sh
# compiles from inside the tree; debug info keeps absolute paths for addr2line.
# -fwrapv: signed overflow wraps. VC8 never exploits signed-overflow UB, so the
# original's arithmetic wraps wherever it overflows; GCC without it may assume the
# overflow away (SEVT_NextPowerOf2 folded its loop that way).
# ---------------------------------------------------------------------------
set(CXX_ONLY "$<COMPILE_LANGUAGE:CXX>")
add_library(d2_flags INTERFACE)
target_compile_features(d2_flags INTERFACE cxx_std_17)
target_include_directories(d2_flags INTERFACE ${D2_INCLUDE_DIRS})
if(MSVC)
    include("${D2_ROOT}/cmake/msvc.cmake")
else()
    target_compile_options(d2_flags INTERFACE
        "$<${CXX_ONLY}:-g;-w;-fms-extensions;-fwrapv>"
        "$<${CXX_ONLY}:SHELL:-include ${D2_PLATFORM_HEADER}>"
        "$<${CXX_ONLY}:-fmacro-prefix-map=${D2_ROOT}/=>")
    if(EXISTS "${D2_SUPPORT}/d2_hand.h")
        target_compile_options(d2_flags INTERFACE
            "$<${CXX_ONLY}:SHELL:-include ${D2_SUPPORT}/d2_hand.h>")
    endif()
    if(REDIVIVUS_PERMISSIVE)
        target_compile_options(d2_flags INTERFACE "$<${CXX_ONLY}:-fpermissive>")
    endif()
endif()
if(REDIVIVUS_DEV)
    target_compile_definitions(d2_flags INTERFACE REDIVIVUS_DEV)
endif()
# The target axes (Source/D2Headers/D2Arch.h), from the toolchain: the operating system,
# the architecture, and the product. Exactly one of D2_TARGET_CLIENT and D2_TARGET_SERVER
# is defined; REDIVIVUS_SERVER (below) selects the server.
target_compile_definitions(d2_flags INTERFACE D2_OS_WIN=1)
if(D2_ARCH_X64)
    target_compile_definitions(d2_flags INTERFACE D2_ARCH_X64=1)
else()
    target_compile_definitions(d2_flags INTERFACE D2_ARCH_X86=1)
endif()
if(NOT REDIVIVUS_SERVER)
    target_compile_definitions(d2_flags INTERFACE D2_TARGET_CLIENT=1)
endif()
# Optional renderers, each a positive flag. The server renders nothing.
if(REDIVIVUS_OPENGL AND NOT REDIVIVUS_SERVER)
    target_compile_definitions(d2_flags INTERFACE D2_RENDERER_OPENGL=1)
endif()
if(REDIVIVUS_MODS)
    target_compile_definitions(d2_flags INTERFACE D2_FEATURE_MODS=1)
    # Function overrides (Redivivus/Lua/d2_lua_override.h): five nops at every entry, entries on 16
    # bytes so they and the three after them are one aligned 8-byte block. Nothing goes before an
    # entry: GNU as for PE adds a symbol's offset in its COMDAT section to calls from the same
    # object, so a label that does not start its section would be called that many bytes in.
    # REDIVIVUS_MODS_PATCHABLE=OFF leaves them out (every override is then refused): for measuring
    # what they cost.
    option(REDIVIVUS_MODS_PATCHABLE "Mods: patchable function entries, which function overrides need." ON)
    if(REDIVIVUS_MODS_PATCHABLE AND NOT MSVC)
        target_compile_options(d2_flags INTERFACE "$<${CXX_ONLY}:-fpatchable-function-entry=5,0;-falign-functions=16>")
    endif()
endif()

# The raw tier's layout dump, outside `all`, with the game's flags (cmake/lua-layout-dump.cmake).
include("${D2_ROOT}/cmake/lua-layout-dump.cmake")
d2_lua_layout_dump_target()
if(TARGET d2_lua_ffi_dump)
    target_link_libraries(d2_lua_ffi_dump PRIVATE d2_flags)
endif()

# The loud build: every game TU gets the checks, the code that reports them does
# not - a bounds check inside its own handler would recurse, and the crash report
# must keep working on a smashed stack. See docs/runtime-testing.md, "The loud build".
if(REDIVIVUS_LOUD)
    # REDIVIVUS_LOUD_STACK_PROTECTOR=OFF is the playable variant: the two non-fatal checks
    # without the canaries, whose slot sort breaks a frame run Ghidra still splits.
    if(REDIVIVUS_LOUD_STACK_PROTECTOR)
        set(D2_LOUD_FLAGS
            -ftrivial-auto-var-init=pattern -fstack-protector-strong -fsanitize=bounds-strict)
    else()
        set(D2_LOUD_FLAGS -ftrivial-auto-var-init=pattern -fsanitize=bounds-strict)
    endif()
    # Guard zones between globals (D2_GLOBAL_GUARD in d2_platform.h): definitions keep
    # source order, and an all-zero initializer stays in .data beside its guard.
    list(APPEND D2_LOUD_FLAGS -DREDIVIVUS_LOUD_GUARDS -fno-toplevel-reorder -fno-zero-initialized-in-bss)
    foreach(src IN LISTS D2_SOURCES)
        if(src MATCHES "\\.cpp$" AND NOT src MATCHES "/Redivivus/d2_(loud|crash)\\.cpp$")
            set_property(SOURCE "${src}" APPEND PROPERTY COMPILE_OPTIONS ${D2_LOUD_FLAGS})
        endif()
    endforeach()
endif()

# ---------------------------------------------------------------------------
# The modules. Each library compiles with D2_MODULE_<itself>, D2_SEES_<m> for
# every module its dependencies let it include and D2_LOADS_<m> for each module it
# loads; the generated headers check D2_SEES_<m> (an error only where
# D2_MODULE_STRICT is set) and compile a declaration no other module uses only
# inside its own module. A module's interface is its public header
# (D2_MODULE_<m>_PUBLIC): another module's internal header is an error in a strict
# module too. Each library links the modules it imports. Source/globals/ and any
# other unowned unit are the shared remainder (d2_root), which sees every module.
# ---------------------------------------------------------------------------
set(D2_MODULE_LIBRARIES_LINKED)
set(D2_UNCLAIMED ${D2_SOURCES})
set(D2_ALL_MODULE_DEFS D2_MODULE_LIBRARIES)
foreach(m IN LISTS D2_MODULES)
    list(APPEND D2_ALL_MODULE_DEFS D2_MODULE_${m} D2_SEES_${m} D2_LOADS_${m})
endforeach()

if(REDIVIVUS_MODULE_LIBRARIES)
    foreach(m IN LISTS D2_MODULES)
        set(dir "${D2_ROOT}/${D2_MODULE_${m}_DIR}")
        if(D2_MODULE_${m}_KIND STREQUAL "headers-only")
            add_library(${m} INTERFACE)
            continue()
        endif()
        if(m STREQUAL "libbacktrace")
            continue()
        endif()
        set(srcs ${D2_UNCLAIMED})
        list(FILTER srcs INCLUDE REGEX "^${dir}/")
        # Its units in the 1.14d link's order (D2_MODULE_<m>_UNITS, project.json
        # "unitOrder"), any unit the list does not name after them in path order: the
        # archive's members follow the list, and the executable links them whole in
        # member order.
        if(D2_MODULE_${m}_UNITS)
            set(ordered)
            foreach(u IN LISTS D2_MODULE_${m}_UNITS)
                if("${D2_ROOT}/${u}" IN_LIST srcs)
                    list(APPEND ordered "${D2_ROOT}/${u}")
                endif()
            endforeach()
            if(ordered)
                list(REMOVE_ITEM srcs ${ordered})
            endif()
            set(srcs ${ordered} ${srcs})
        endif()
        if(D2_MODULE_${m}_DATA AND EXISTS "${D2_ROOT}/${D2_MODULE_${m}_DATA}")
            list(APPEND srcs "${D2_ROOT}/${D2_MODULE_${m}_DATA}")
        endif()
        if(NOT srcs)
            continue()
        endif()
        list(REMOVE_ITEM D2_UNCLAIMED ${srcs})
        d2_ov_units(srcs ${srcs})
        add_library(${m} STATIC ${srcs})
        target_link_libraries(${m} PRIVATE d2_flags)
        if(D2_MODULE_${m}_KIND STREQUAL "ours")
            target_compile_definitions(${m} PRIVATE ${D2_ALL_MODULE_DEFS})
        else()
            set(defs D2_MODULE_LIBRARIES D2_MODULE_${m})
            foreach(s IN LISTS D2_MODULE_${m}_SEES)
                list(APPEND defs D2_SEES_${s})
            endforeach()
            foreach(l IN LISTS D2_MODULE_${m}_LOADS)
                list(APPEND defs D2_LOADS_${l})
            endforeach()
            if(D2_MODULE_${m}_STRICT)
                list(APPEND defs D2_MODULE_STRICT)
            endif()
            target_compile_definitions(${m} PRIVATE ${defs})
        endif()
        set_target_properties(${m} PROPERTIES
            D2_DEPENDS "${D2_MODULE_${m}_DEPENDS}" D2_KIND "${D2_MODULE_${m}_KIND}")
        # The library's interface: its public header, the one header another module includes.
        if(D2_MODULE_${m}_PUBLIC AND EXISTS "${D2_ROOT}/${D2_MODULE_${m}_PUBLIC}")
            target_sources(${m} INTERFACE FILE_SET HEADERS BASE_DIRS "${D2_ROOT}"
                FILES "${D2_ROOT}/${D2_MODULE_${m}_PUBLIC}")
        endif()
        list(APPEND D2_MODULE_LIBRARIES_LINKED ${m})
    endforeach()
    # Each library depends on the modules it imports (the 1.13d import tables) and takes
    # their interface. Not as a link item: a link dependency makes CMake put the imported
    # library after its users on the executable's line, and the executable links the
    # libraries in the 1.14d order, which decides the COMDAT copy the linker keeps.
    foreach(m IN LISTS D2_MODULE_LIBRARIES_LINKED)
        foreach(i IN LISTS D2_MODULE_${m}_IMPORTS)
            if(TARGET ${i} AND i IN_LIST D2_MODULE_LIBRARIES_LINKED)
                if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.27)
                    target_link_libraries(${m} PUBLIC "$<COMPILE_ONLY:${i}>")
                endif()
                add_dependencies(${m} ${i})
            endif()
        endforeach()
        set_property(TARGET ${m} PROPERTY D2_IMPORTS "${D2_MODULE_${m}_IMPORTS}")
    endforeach()
    # What no module owns: globals.cpp and any root unit.
    if(D2_UNCLAIMED)
        d2_ov_units(D2_UNCLAIMED ${D2_UNCLAIMED})
        add_library(d2_root STATIC ${D2_UNCLAIMED})
        target_link_libraries(d2_root PRIVATE d2_flags)
        target_compile_definitions(d2_root PRIVATE ${D2_ALL_MODULE_DEFS})
        list(APPEND D2_MODULE_LIBRARIES_LINKED d2_root)
    endif()
    file(WRITE "${CMAKE_BINARY_DIR}/d2_link_anchor.cpp" "")
    add_executable(d2 "${CMAKE_BINARY_DIR}/d2_link_anchor.cpp")
    foreach(lib IN LISTS D2_MODULE_LIBRARIES_LINKED)
        target_link_libraries(d2 PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,${lib}>")
    endforeach()
else()
    d2_ov_units(_d2_units ${D2_SOURCES})
    add_executable(d2 ${_d2_units})
    target_link_libraries(d2 PRIVATE d2_flags)
endif()

# ---------------------------------------------------------------------------
# D2Server: Blizzard's 1.00 game-server host (Source/D2Server), reconstructed from
# the 1.00 D2Server.dll. Compiled, not linked: it is not part of Game.exe, and its
# imports from the 1.00 DLLs are not bound to the tree yet. Not built by default:
#   cmake --build build --target d2server_objs
# ---------------------------------------------------------------------------
file(GLOB_RECURSE D2SERVER_SOURCES CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${D2_ROOT}/Source/D2Server/*.cpp")
list(SORT D2SERVER_SOURCES)
if(D2SERVER_SOURCES)
    add_library(d2server_objs OBJECT EXCLUDE_FROM_ALL ${D2SERVER_SOURCES})
    target_link_libraries(d2server_objs PRIVATE d2_flags)
endif()

# ---------------------------------------------------------------------------
# TelnetD: the game server's telnet console (Source/TelnetD), reconstructed from the LoD
# 1.07 beta TelnetD.dll. A DLL of its own with the original's exports and ordinals
# (TelnetD.def), its Storm calls bound to the tree's Storm library. Not part of Game.exe;
# built only with -DREDIVIVUS_TELNETD=ON:
#   cmake --build build --target TelnetD
# ---------------------------------------------------------------------------
if(REDIVIVUS_TELNETD)
    if(NOT TARGET Storm OR NOT TARGET d2_root OR NOT TARGET Redivivus OR MSVC OR D2_ARCH_X64)
        message(FATAL_ERROR "REDIVIVUS_TELNETD needs the 32-bit mingw build with module "
            "libraries (cmake/mingw-i686.cmake, REDIVIVUS_MODULE_LIBRARIES=ON).")
    endif()
    add_library(TelnetD SHARED
        "${D2_ROOT}/Source/TelnetD/telnetd.cpp"
        "${D2_ROOT}/Source/TelnetD/stpl_CONNREC.cpp"
        "${D2_ROOT}/Source/TelnetD/TND_IO.cpp"
        "${D2_ROOT}/Source/TelnetD/Log.cpp"
        "${D2_ROOT}/Source/TelnetD/Session.cpp"
        "${D2_ROOT}/Source/TelnetD/TelnetD.def")
    # Storm's string and table data lives in Source/globals (d2_root), and the MSVC runtime
    # helpers its code calls (_eh_vector_*_iterator_) in Redivivus/d2_crt_impl.cpp.
    target_link_libraries(TelnetD PRIVATE d2_flags Storm d2_root Redivivus ws2_32 mswsock advapi32)
    set_target_properties(TelnetD PROPERTIES PREFIX "" OUTPUT_NAME "TelnetD")
    target_link_options(TelnetD PRIVATE -static -Wl,--gc-sections)
endif()

# ---------------------------------------------------------------------------
# D2OpenGL: the OpenGL renderer of the Mac 1.14d build (Source/D2OpenGL/Src, with its
# texture manager base in Source/MacSpecific/Source/CD2Textures), with the Mac system
# calls restored on Win32/WGL. Compiled, not linked: the game does not reference it.
# Not built by default:
#   cmake --build build --target d2opengl_objs
# ---------------------------------------------------------------------------
file(GLOB_RECURSE D2OPENGL_SOURCES CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${D2_ROOT}/Source/D2OpenGL/*.cpp"
    "${D2_ROOT}/Source/MacSpecific/Source/CD2Textures/*.cpp")
list(SORT D2OPENGL_SOURCES)
# The renderer is written for GCC/Clang (__attribute__ in its headers). A Visual Studio
# generator builds every target in "Build Solution", EXCLUDE_FROM_ALL or not, so under MSVC
# the target is defined only when REDIVIVUS_OPENGL asks for it.
if(D2OPENGL_SOURCES AND (NOT MSVC OR REDIVIVUS_OPENGL))
    add_library(d2opengl_objs OBJECT EXCLUDE_FROM_ALL ${D2OPENGL_SOURCES})
    target_link_libraries(d2opengl_objs PRIVATE d2_flags)
    # REDIVIVUS_OPENGL links it into the game: D2GFX_Initialize's mode-5 row and
    # ApplicationMain's -opengl choice are compiled in with D2_RENDERER_OPENGL.
    if(REDIVIVUS_OPENGL AND NOT REDIVIVUS_SERVER)
        target_sources(d2 PRIVATE $<TARGET_OBJECTS:d2opengl_objs>)
        target_link_libraries(d2 PRIVATE opengl32 glu32)
    endif()
endif()

# ---------------------------------------------------------------------------
# D2VideoTest: Blizzard's video test, D2VidTst.exe (Source/D2VideoTest), reconstructed
# from the 1.13d executable. A program of its own, linked against the tree's Fog, Storm
# and D2Hell; nothing of it is in Game.exe. Not built by default:
#   cmake --build build --target d2videotest
# ---------------------------------------------------------------------------
file(GLOB D2VIDEOTEST_SOURCES CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${D2_ROOT}/Source/D2VideoTest/*.cpp")
list(SORT D2VIDEOTEST_SOURCES)
if(D2VIDEOTEST_SOURCES AND WIN32 AND REDIVIVUS_MODULE_LIBRARIES AND NOT MSVC
        AND NOT D2_ARCH_X64 AND NOT REDIVIVUS_SERVER)
    enable_language(RC)
    add_executable(d2videotest WIN32 EXCLUDE_FROM_ALL ${D2VIDEOTEST_SOURCES}
        "${D2_ROOT}/Source/D2VideoTest/D2VideoTest.rc")
    target_link_libraries(d2videotest PRIVATE d2_flags)
    target_compile_definitions(d2videotest PRIVATE D2_MODULE_LIBRARIES D2_MODULE_STRICT
        D2_SEES_Fog D2_SEES_Storm D2_SEES_D2Hell D2_SEES_D2Headers)
    set_target_properties(d2videotest PROPERTIES OUTPUT_NAME D2VidTst)
    # The tree's libraries reach each other in both directions; one group, rescanned.
    set(_d2vt_group Fog Storm crashy D2Lang D2Hell Redivivus d2_root libbacktrace)
    if(REDIVIVUS_MODS)
        list(APPEND _d2vt_group luajit)
    endif()
    string(JOIN "," _d2vt_group ${_d2vt_group})
    target_link_libraries(d2videotest PRIVATE "$<LINK_GROUP:RESCAN,${_d2vt_group}>"
        kernel32 user32 gdi32 advapi32 shell32 ole32 winmm ws2_32 version imagehlp psapi
        dbghelp crypt32 wintrust ddraw)
    target_link_options(d2videotest PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# ---------------------------------------------------------------------------
# Launcher: Diablo II.exe (Source/Launcher), the stub that starts Game.exe and waits for it,
# reconstructed from the LoD 1.07 build. A program of its own on the plain Win32 API and the
# C runtime; it links nothing of the tree. Built only with -DREDIVIVUS_LAUNCHER=ON:
#   cmake --build build --target launcher
# ---------------------------------------------------------------------------
if(REDIVIVUS_LAUNCHER)
    if(NOT WIN32 OR MSVC OR D2_ARCH_X64)
        message(FATAL_ERROR "REDIVIVUS_LAUNCHER needs the 32-bit mingw build (cmake/mingw-i686.cmake).")
    endif()
    enable_language(RC)
    add_executable(launcher WIN32
        "${D2_ROOT}/Source/Launcher/Launcher.cpp"
        "${D2_ROOT}/Source/Launcher/Launcher.rc")
    set_target_properties(launcher PROPERTIES OUTPUT_NAME "Diablo II")
    target_compile_features(launcher PRIVATE cxx_std_17)
    target_compile_options(launcher PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>")
    if(REDIVIVUS_LAUNCHER_ICON)
        target_compile_definitions(launcher PRIVATE "LAUNCHER_ICON=\"${REDIVIVUS_LAUNCHER_ICON}\"")
    endif()
    target_link_libraries(launcher PRIVATE kernel32 user32)
    target_link_options(launcher PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# ---------------------------------------------------------------------------
# The module gate report: every include of a module the includer may not see,
# per module pair (build/module-gates.tsv, per module module-gates-summary.tsv).
# Report only, except for a module marked strict in the module table.
# ---------------------------------------------------------------------------
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${D2_ROOT}/Source/modules.cmake")
if(EXISTS "${D2_ROOT}/project.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${D2_ROOT}/project.json")
endif()
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/module-gates.tsv" "${CMAKE_BINARY_DIR}/module-gates-summary.tsv"
    COMMAND "${CMAKE_COMMAND}" -DROOT=${D2_ROOT} -DOUT=${CMAKE_BINARY_DIR} -P "${D2_ROOT}/cmake/module-gates.cmake"
    DEPENDS ${D2_SOURCES} ${D2_HEADERS} "${D2_ROOT}/Source/modules.cmake" "${D2_ROOT}/cmake/module-gates.cmake"
    COMMENT "Module gate report"
    VERBATIM)
add_custom_target(module_gates ALL DEPENDS "${CMAKE_BINARY_DIR}/module-gates.tsv")

# ---------------------------------------------------------------------------
# Crash reports (Redivivus/d2_crash.cpp) symbolise the stack from this build's own
# DWARF with libbacktrace, vendored as C. The report names the build, so the git
# describe of the tree is baked in at configure time; only d2_crash.cpp sees it,
# so a new commit recompiles that one file.
# ---------------------------------------------------------------------------
# An MSVC build carries a PDB instead, which d2_crash.cpp reads through DbgHelp.
if(MSVC)
    target_link_libraries(d2 PRIVATE dbghelp)
else()
set(D2_BACKTRACE "${D2_ROOT}/${D2_MODULE_libbacktrace_DIR}")
add_library(libbacktrace STATIC
    ${D2_BACKTRACE}/alloc.c
    ${D2_BACKTRACE}/dwarf.c
    ${D2_BACKTRACE}/fileline.c
    ${D2_BACKTRACE}/pecoff.c
    ${D2_BACKTRACE}/posix.c
    ${D2_BACKTRACE}/read.c
    ${D2_BACKTRACE}/sort.c
    ${D2_BACKTRACE}/state.c)
set_target_properties(libbacktrace PROPERTIES C_STANDARD 99 C_EXTENSIONS ON)
target_include_directories(libbacktrace PRIVATE "${D2_BACKTRACE}")
target_compile_options(libbacktrace PRIVATE -g -w)
target_link_libraries(d2 PRIVATE libbacktrace)
endif()

# ---------------------------------------------------------------------------
# Mods: the Lua mod runtime (Redivivus/Lua) with LuaJIT 2.1 from source
# (3rdparty/luajit), built by its own Makefile for this toolchain's target: see
# cmake/luajit.cmake. A 32-bit target from a Mac builds LuaJIT in docker.
# The host on its own, for a run without the game:
#   cmake --build build-lua --target d2_lua_host_test
#   wine build-lua/d2_lua_host_test.exe
# ---------------------------------------------------------------------------
if(REDIVIVUS_MODS)
    include("${D2_ROOT}/cmake/luajit.cmake")
    target_link_libraries(d2 PRIVATE luajit)
    # The host's units are compiled in whichever module library owns Redivivus/ (or in d2):
    # they get LuaJIT's generated headers, and every game unit waits for the LuaJIT make.
    file(GLOB _lua_host_sources "${D2_SUPPORT}/Lua/*.cpp" "${D2_SUPPORT}/Lua/generated/*.cpp" "${D2_SUPPORT}/Lua/engine/*.cpp")
    set_property(SOURCE ${_lua_host_sources} APPEND PROPERTY INCLUDE_DIRECTORIES "${D2_LUAJIT_OUT}/src")
    # An overridden call goes through these two on every call: optimised (they are the host's own
    # code, none of it decompiled).
    if(NOT MSVC)
        set_property(SOURCE "${D2_SUPPORT}/Lua/d2_lua_override.cpp" "${D2_SUPPORT}/Lua/d2_lua_host.cpp"
            APPEND PROPERTY COMPILE_OPTIONS -O2)
        # Their floating point in SSE (LuaJIT needs SSE2 anyway): the x87 conversions cost more
        # than the rest of a call where the CPU is emulated.
        if(NOT D2_ARCH_X64)
            set_property(SOURCE "${D2_SUPPORT}/Lua/d2_lua_override.cpp" "${D2_SUPPORT}/Lua/d2_lua_host.cpp"
                APPEND PROPERTY COMPILE_OPTIONS -msse2 -mfpmath=sse)
        endif()
    endif()
    add_dependencies(d2_flags luajit_make)
    include("${D2_ROOT}/cmake/lua-api.cmake")
    if(D2_LUA_API_CHECK)
        add_dependencies(d2_flags ${D2_LUA_API_CHECK})
    endif()
    add_subdirectory("${D2_SUPPORT}/Lua/test" "${CMAKE_BINARY_DIR}/lua-host-test")
endif()

if(NOT REDIVIVUS_BUILD_ID)
    execute_process(COMMAND git describe --always --dirty --tags
        WORKING_DIRECTORY "${D2_ROOT}"
        OUTPUT_VARIABLE REDIVIVUS_BUILD_ID OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET RESULT_VARIABLE _describe_rc)
    if(NOT _describe_rc EQUAL 0 OR NOT REDIVIVUS_BUILD_ID)
        set(REDIVIVUS_BUILD_ID "unknown")
    endif()
endif()
if(REDIVIVUS_LOUD AND REDIVIVUS_LOUD_STACK_PROTECTOR)
    string(APPEND REDIVIVUS_BUILD_ID "-loud")
elseif(REDIVIVUS_LOUD)
    string(APPEND REDIVIVUS_BUILD_ID "-loudnosp")
endif()
set_source_files_properties("${D2_SUPPORT}/d2_crash.cpp" PROPERTIES
    COMPILE_DEFINITIONS "REDIVIVUS_BUILD_ID=\"${REDIVIVUS_BUILD_ID}\"")
if(REDIVIVUS_LOUD)
    set_source_files_properties("${D2_SUPPORT}/d2_loud.cpp" PROPERTIES
        COMPILE_DEFINITIONS "REDIVIVUS_BUILD_ID=\"${REDIVIVUS_BUILD_ID}\"")
    if(NOT REDIVIVUS_LOUD_STACK_PROTECTOR)
        set_property(SOURCE "${D2_SUPPORT}/d2_loud.cpp" APPEND PROPERTY
            COMPILE_DEFINITIONS REDIVIVUS_LOUD_NOSP)
    endif()
endif()

# ---------------------------------------------------------------------------
# Link.
# -static*: self-contained exe, no libgcc/libstdc++ DLLs beside it. The AtlThrow
# shim performs a real C++ throw, so libstdc++ is needed regardless.
# ---------------------------------------------------------------------------
set_target_properties(d2 PROPERTIES WIN32_EXECUTABLE ON OUTPUT_NAME d2)
if(MSVC)
    target_link_options(d2 PRIVATE ${D2_MSVC_LINK_OPTIONS})
else()
    target_link_options(d2 PRIVATE -static -static-libgcc -static-libstdc++)
endif()

target_link_libraries(d2 PRIVATE
    kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32
    winmm ws2_32 version comctl32 comdlg32 imm32 uuid
    ddraw dsound dxguid wintrust crypt32)

# Bink, Smacker and IJL were licensed DLLs, never inside Game.exe. Their import
# libraries are built from the checked-in .def files (derived from the shipped
# export tables - see 3rdparty/implibs/gen-implibs.sh), so the references resolve
# for real rather than against stubs.
set(D2_IMPLIB_DEFS "${D2_ROOT}/3rdparty/implibs")
if(D2_ARCH_X64)
    # No 64-bit binkw32/smackw32/ijl11 exists. Redivivus/x64/ provides the same
    # entry points: Bink and Smacker decode through FFmpeg's DLLs, loaded at run
    # time (LoadLibrary, no import), IJL writes the JPEG with stb_image_write. The
    # FFmpeg headers are a compile-time dependency only; point at the include/ of
    # the same shared build whose DLLs will sit beside the exe (docs/building.md).
    set(REDIVIVUS_FFMPEG_INCLUDE "$ENV{REDIVIVUS_FFMPEG_INCLUDE}" CACHE PATH
        "include/ of an FFmpeg shared build (libavformat/avformat.h ...), 64-bit build only")
    # FFmpeg is optional. With its headers the Bink and Smacker shims decode through
    # FFmpeg's DLLs, found at run time (absent DLLs skip the videos too). Without the
    # headers, stubs that find no video replace the shims and every cinematic is skipped.
    if(EXISTS "${REDIVIVUS_FFMPEG_INCLUDE}/libavformat/avformat.h")
        set(D2_HAVE_FFMPEG ON)
    else()
        set(D2_HAVE_FFMPEG OFF)
        message(STATUS "64-bit build without FFmpeg headers (REDIVIVUS_FFMPEG_INCLUDE): "
            "cinematics will be skipped")
    endif()
endif()
if(D2_ARCH_X64)
    if(D2_HAVE_FFMPEG)
        file(GLOB D2_X64_SOURCES CONFIGURE_DEPENDS LIST_DIRECTORIES false "${D2_SUPPORT}/x64/*.cpp")
    else()
        set(D2_X64_SOURCES "${D2_SUPPORT}/x64/d2_ijl.cpp" "${D2_SUPPORT}/x64/d2_crt_x64.cpp"
            "${D2_SUPPORT}/x64/stub/d2_video_stub.cpp")
    endif()
    add_library(d2_x64deps STATIC ${D2_X64_SOURCES})
    target_compile_features(d2_x64deps PRIVATE cxx_std_17)
    if(NOT MSVC)
        target_compile_options(d2_x64deps PRIVATE -g -Wall -Wextra)
        # stb_image_write.h is static and only part of it is called.
        set_source_files_properties("${D2_SUPPORT}/x64/d2_ijl.cpp" PROPERTIES COMPILE_OPTIONS -Wno-unused-function)
    endif()
    target_include_directories(d2_x64deps PRIVATE "${D2_ROOT}" "${D2_ROOT}/Source/D2Headers"
        "${D2_ROOT}/3rdparty/stb")
    if(D2_HAVE_FFMPEG)
        target_include_directories(d2_x64deps SYSTEM PRIVATE "${REDIVIVUS_FFMPEG_INCLUDE}")
    endif()
    target_link_libraries(d2_x64deps PUBLIC winmm)
    target_link_libraries(d2 PRIVATE d2_x64deps)
    # The decode/write path on its own, for a run without the game (docs/building.md).
    if(D2_HAVE_FFMPEG)
        add_executable(x64deps_test EXCLUDE_FROM_ALL "${D2_SUPPORT}/x64/test/x64deps_test.cpp")
        target_compile_features(x64deps_test PRIVATE cxx_std_17)
        target_include_directories(x64deps_test PRIVATE "${D2_ROOT}" "${D2_ROOT}/Source/D2Headers" "${D2_ROOT}/3rdparty/stb")
        target_link_libraries(x64deps_test PRIVATE d2_x64deps)
    endif()
    # A 64-bit glide3x.dll beside it, resolved by the decorated names Glide.cpp asks for.
    add_executable(glidetest WIN32 EXCLUDE_FROM_ALL "${D2_SUPPORT}/x64/test/glidetest.cpp")
    target_compile_features(glidetest PRIVATE cxx_std_17)
    target_link_libraries(glidetest PRIVATE user32 gdi32)
    if(NOT MSVC)
        if(D2_HAVE_FFMPEG)
            target_link_options(x64deps_test PRIVATE -static -static-libgcc -static-libstdc++)
        endif()
        target_link_options(glidetest PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
elseif(NOT D2_ARCH_X64 AND MSVC AND EXISTS "${D2_IMPLIB_DEFS}")
    d2_msvc_implibs("${D2_IMPLIB_DEFS}" D2_IMPLIBS)
    target_link_libraries(d2 PRIVATE ${D2_IMPLIBS})
elseif(NOT D2_ARCH_X64 AND EXISTS "${D2_IMPLIB_DEFS}")
    if(NOT CMAKE_DLLTOOL)
        find_program(CMAKE_DLLTOOL NAMES ${D2_TOOL_PREFIX}dlltool dlltool REQUIRED)
    endif()
    foreach(dll binkw32 smackw32 ijl11)
        set(def "${D2_IMPLIB_DEFS}/${dll}.def")
        set(implib "${CMAKE_BINARY_DIR}/implibs/lib${dll}.a")
        add_custom_command(OUTPUT "${implib}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/implibs"
            COMMAND "${CMAKE_DLLTOOL}" -d "${def}" -l "${implib}"
            DEPENDS "${def}"
            COMMENT "Import library lib${dll}.a")
        list(APPEND D2_IMPLIBS "${implib}")
    endforeach()
    add_custom_target(d2_implibs DEPENDS ${D2_IMPLIBS})
    add_dependencies(d2 d2_implibs)
    target_link_libraries(d2 PRIVATE ${D2_IMPLIBS})
endif()

# ---------------------------------------------------------------------------
# The dedicated server: the server library (redivivus_server, a C API in
# Redivivus/Server/include/redivivus/server.h; cmake/server-library.cmake) built from the
# modules a game server runs and Redivivus/Server, and d2host.exe, the default host on it
# (ServerHost.h is the seam to the engine; exactly one server row is linked). Every
# unit of the build directory gets D2_TARGET_SERVER=1, so code can tell the two targets
# apart with a positive test; the game executable built beside it would carry that too,
# so it leaves the default target here (it can still be built by name).
#   cmake -S . -B build-server -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_SERVER=ON
#   cmake --build build-server --target d2host redivivus_server redivivus_server_static
# -DREDIVIVUS_SERVER_HOST=<file.cpp> links that row in place of Server/ServerHost.cpp.
# The libraries link as an ordinary rescanned group, not whole: only what the server
# reaches is pulled in, so client code the server never calls stays out.
# ---------------------------------------------------------------------------
if(REDIVIVUS_X64_LOWMEM_SMOKE)
    if(NOT D2_ARCH_X64)
        message(FATAL_ERROR "REDIVIVUS_X64_LOWMEM_SMOKE is for the 64-bit build only")
    endif()
    if(MSVC)
        set(D2_X64_LOWMEM_LINK /LARGEADDRESSAWARE:NO /HIGHENTROPYVA:NO /DYNAMICBASE:NO /BASE:0x400000)
        target_link_options(d2 PRIVATE ${D2_X64_LOWMEM_LINK})
    else()
        # GNU ld has no --disable-large-address-aware for PE32+; the flag is cleared after the link.
        set(D2_X64_LOWMEM_LINK -Wl,--disable-high-entropy-va -Wl,--disable-dynamicbase
            -Wl,--image-base=0x400000)
        target_link_options(d2 PRIVATE ${D2_X64_LOWMEM_LINK})
        add_custom_command(TARGET d2 POST_BUILD
            COMMAND "${CMAKE_COMMAND}" "-DPE=$<TARGET_FILE:d2>" -P "${D2_ROOT}/cmake/pe-clear-laa.cmake")
    endif()
endif()

if(REDIVIVUS_SERVER)
    if(NOT REDIVIVUS_MODULE_LIBRARIES)
        message(FATAL_ERROR "REDIVIVUS_SERVER needs REDIVIVUS_MODULE_LIBRARIES=ON")
    endif()
    target_compile_definitions(d2_flags INTERFACE D2_TARGET_SERVER=1)
    set_target_properties(d2 PROPERTIES EXCLUDE_FROM_ALL ON)

    set(D2_SERVER_MODULES crashy Fog Game Storm D2Hell D2Lang D2Net D2Game D2CMP D2Common d2_root)
    set(D2_SERVER_LIBRARIES)
    foreach(m IN LISTS D2_SERVER_MODULES)
        if(TARGET ${m} AND m IN_LIST D2_MODULE_LIBRARIES_LINKED)
            list(APPEND D2_SERVER_LIBRARIES ${m})
        endif()
    endforeach()

    # The project's support code, compiled into the executable so its constructors run,
    # minus the game's static-init list: the server has its own in Redivivus/Server. The
    # tracer only traces in a development build and probes D2gfx state; outside one the
    # server leaves it out and holds its packet counters in Redivivus/Server.
    get_target_property(D2_SERVER_SUPPORT_SOURCES Redivivus SOURCES)
    list(FILTER D2_SERVER_SUPPORT_SOURCES EXCLUDE REGEX "/Redivivus/d2_static_init\\.cpp$")
    if(NOT REDIVIVUS_DEV)
        list(FILTER D2_SERVER_SUPPORT_SOURCES EXCLUDE REGEX "/Redivivus/d2_trace\\.cpp$")
    endif()
    # A host kept outside the tree (a test host that serves players, say) takes the place
    # of the default server row; it implements ServerHost.h like ServerHost.cpp does.
    set(REDIVIVUS_SERVER_HOST "" CACHE FILEPATH
        "Source linked in place of Redivivus/Server/ServerHost.cpp (empty: the default server row)")
    set(D2_SERVER_WIN32_LIBS
        kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32
        winmm ws2_32 version comctl32 imm32 uuid wintrust crypt32)
    if(D2_ARCH_X64)
        # The x86 link takes _Wrappers::CRT_ExceptionFilter1 from d2_link_support.s;
        # on x64 it is d2_crt_x64.cpp, the one piece of d2_x64deps the server needs.
        list(APPEND D2_SERVER_SUPPORT_SOURCES "${D2_SUPPORT}/x64/d2_crt_x64.cpp")
    endif()
    function(d2_server_lib_setup _target)
        target_link_libraries(${_target} PRIVATE d2_flags)
        target_compile_definitions(${_target} PRIVATE ${D2_ALL_MODULE_DEFS})
        if(D2_ARCH_X64)
            target_include_directories(${_target} PRIVATE "${D2_ROOT}/Source/D2Headers")
        endif()
    endfunction()

    if(MSVC)
        # link.exe has no partial link: d2host links the library's units and the modules
        # directly, and the library itself is a GNU-toolchain product.
        file(GLOB D2_SERVER_LIB_UNITS CONFIGURE_DEPENDS LIST_DIRECTORIES false "${D2_SUPPORT}/Server/*.cpp")
        add_executable(d2host ${D2_SERVER_LIB_UNITS} ${D2_SERVER_SUPPORT_SOURCES} "${D2_SUPPORT}/Server/d2host/d2host.c")
        d2_server_lib_setup(d2host)
        target_compile_definitions(d2host PRIVATE RD_SERVER_STATIC=1)
        target_include_directories(d2host PRIVATE "${D2_SUPPORT}/Server/include")
        target_link_libraries(d2host PRIVATE ${D2_SERVER_LIBRARIES} dbghelp ${D2_SERVER_WIN32_LIBS})
        target_link_options(d2host PRIVATE ${D2_MSVC_LINK_OPTIONS})
        if(REDIVIVUS_MODS)
            target_link_libraries(d2host PRIVATE luajit)
        endif()
    else()
        set(D2_SERVER_LIB_PLATFORM_SOURCES ${D2_SERVER_SUPPORT_SOURCES})
        set(D2_SERVER_LIB_GROUP ${D2_SERVER_LIBRARIES} libbacktrace)
        if(REDIVIVUS_MODS)
            list(APPEND D2_SERVER_LIB_GROUP luajit)
        endif()
        set(D2_SERVER_LIB_SYSTEM_LIBS ${D2_SERVER_WIN32_LIBS})
        set(D2_SERVER_LIB_SETUP d2_server_lib_setup)
        include("${D2_ROOT}/cmake/server-library.cmake")
        if(REDIVIVUS_X64_LOWMEM_SMOKE)
            target_link_options(d2host PRIVATE ${D2_X64_LOWMEM_LINK})
            add_custom_command(TARGET d2host POST_BUILD COMMAND ${D2_X64_LOWMEM_POST} "$<TARGET_FILE:d2host>")
        endif()
    endif()
endif()

# The MPQ tools, Signature, the installer, the uninstaller, the patcher and the Mac installer's objects (REDIVIVUS_TOOLS).
# Their own targets only; the game's are untouched.
if(REDIVIVUS_TOOLS)
    add_subdirectory(tools/compat)
    add_subdirectory(tools/MoPaq2024)
    add_subdirectory(tools/MoPaq)
    add_subdirectory(tools/Signature)
    add_subdirectory(tools/DiabInst)
    add_subdirectory(tools/StarInstaller)
    add_subdirectory(tools/Battle.net/Patcher)
endif()
