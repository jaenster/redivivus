# tools/compat: ours, not original. The tree's own 1.14d Storm (Source/Storm) built once for every
# tool that links Storm (tools/MoPaq2024, tools/Signature, tools/DiabInst, tools/Battle.net/Patcher),
# and storm114/, the one place that includes Source/Storm headers and exposes those calls under
# neutral names (README.md). Each tool's own compat/ builds its Storm revision's API on top of it.
#
# Not configured on its own: each tool adds it when the targets are not there yet.
cmake_minimum_required(VERSION 3.24)
if(TARGET ToolsStorm114)
    return()
endif()
get_filename_component(_tools_compat_root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# Units that see Storm's 1.14d headers (Storm itself, its globals, storm114/ and a tool's own
# extension of it) compile with the game build's flags. They are kept in global properties, so
# tools_d2_unit() gives them to a target in any directory.
set(_flags -g -w -fms-extensions -fwrapv
    "SHELL:-include ${_tools_compat_root}/Source/D2Headers/d2_platform.h"
    "SHELL:-include ${_tools_compat_root}/Redivivus/d2_hand.h")
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_defs D2_OS_WIN=1 D2_TARGET_CLIENT=1 D2_ARCH_X64=1)
    list(APPEND _flags -fpermissive)    # as the 64-bit game build (docs/building-x64.md)
else()
    set(_defs D2_OS_WIN=1 D2_TARGET_CLIENT=1 D2_ARCH_X86=1)
endif()
set_property(GLOBAL PROPERTY TOOLS_D2_ROOT "${_tools_compat_root}")
set_property(GLOBAL PROPERTY TOOLS_D2_FLAGS "${_flags}")
set_property(GLOBAL PROPERTY TOOLS_D2_DEFS "${_defs}")
function(tools_d2_unit t)
    get_property(_root GLOBAL PROPERTY TOOLS_D2_ROOT)
    get_property(_flags GLOBAL PROPERTY TOOLS_D2_FLAGS)
    get_property(_defs GLOBAL PROPERTY TOOLS_D2_DEFS)
    target_compile_features(${t} PRIVATE cxx_std_17)
    target_include_directories(${t} PRIVATE "${_root}")
    target_compile_options(${t} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${_flags}>")
    target_compile_definitions(${t} PRIVATE ${_defs})
endfunction()

# Storm, the 1.14d one. Its globals are in Source/globals (the game's d2_root) and its EH vector
# iterators in Redivivus/d2_crt_impl.cpp, so those units come along. Built here with the flags above
# even inside the root build, so the tools never depend on how the game's module libraries are laid
# out.
file(GLOB_RECURSE _storm CONFIGURE_DEPENDS LIST_DIRECTORIES false "${_tools_compat_root}/Source/Storm/*.cpp")
add_library(ToolsStorm STATIC ${_storm})
tools_d2_unit(ToolsStorm)
add_library(ToolsStormSupport STATIC
    "${_tools_compat_root}/Source/globals/Storm.cpp"
    "${_tools_compat_root}/Source/globals/globals.cpp"
    "${_tools_compat_root}/Redivivus/d2_crt_impl.cpp")
tools_d2_unit(ToolsStormSupport)

# storm114/: the 1.14d calls under neutral names (namespace storm114), and Storm's C++ static
# initialisers, which the game runs from Redivivus/d2_static_init.cpp.
file(GLOB _storm114 CONFIGURE_DEPENDS LIST_DIRECTORIES false "${CMAKE_CURRENT_SOURCE_DIR}/storm114/*.cpp")
add_library(ToolsStorm114 STATIC ${_storm114})
tools_d2_unit(ToolsStorm114)
target_link_libraries(ToolsStorm114 PUBLIC ToolsStorm ToolsStormSupport)
