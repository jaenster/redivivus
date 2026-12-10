# tools/Battle.net/Patcher: Blizzard's Battle.net patcher, reconstructed from the 2003 builds that
# Diablo II 1.10 to 1.14d ship. Built here: BNUpdate.exe (bnupdate/, common/, and tools/MoPaq) and the
# Prepatch stub that fronts every D2Patch_*.exe (prepatch) and LODPatch_*.exe (prepatch_lod), from
# Prepatch/ and common/. All link Storm, which is the tree's own 1.14d Storm through the shared
# storm114 layer (tools/compat) and its own compat/.
# compat/ is ours, not original (compat/README.md).
#
# Standalone:  cmake -S tools/Battle.net/Patcher -B build-patcher -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
# From root:   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
#
# i686 only: the patcher's structures, the patch records and the Storm it calls are 32-bit.
cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(BattleNetPatcher LANGUAGES C CXX RC)
else()
    enable_language(RC)
endif()
if(NOT WIN32 OR MSVC)
    message(FATAL_ERROR "The patcher targets Windows with mingw-w64. Configure with cmake/mingw-i686.cmake.")
endif()
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(STATUS "tools/Battle.net/Patcher is 32-bit only; skipped in this 64-bit build (bnupdate, prepatch).")
    return()
endif()
if(NOT DEFINED D2_ROOT)
    get_filename_component(D2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
endif()
# Storm (ToolsStorm, ToolsStormSupport), its storm114 layer (ToolsStorm114) and tools_d2_unit come
# from tools/compat.
if(NOT TARGET ToolsStorm114)
    add_subdirectory("${D2_ROOT}/tools/compat" "${CMAKE_CURRENT_BINARY_DIR}/compat" EXCLUDE_FROM_ALL)
endif()

set(PATCHER_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(PATCHER_WARN -g -Wall -Wextra -Werror)

# compat: the 2003 Storm API over the 1.14d Storm. storm114/Patcher114.cpp is the only unit that
# sees Source/Storm headers, so it is built with the game's flags.
add_library(PatcherCompat114 STATIC "${PATCHER_DIR}/compat/storm114/Patcher114.cpp")
tools_d2_unit(PatcherCompat114)
target_link_libraries(PatcherCompat114 PUBLIC ToolsStorm ToolsStormSupport)

file(GLOB _patcher_compat CONFIGURE_DEPENDS LIST_DIRECTORIES false "${PATCHER_DIR}/compat/*.cpp")
add_library(PatcherCompat STATIC ${_patcher_compat})
target_compile_features(PatcherCompat PUBLIC cxx_std_17)
# compat/storm.h and common/stpl.h build on the Storm declarations and list templates of the
# Mopaq-API (tools/MoPaq/h/storm).
set(PATCHER_MOPAQ_H "${D2_ROOT}/tools/MoPaq/h")
target_include_directories(PatcherCompat PUBLIC "${PATCHER_DIR}/compat" "${PATCHER_MOPAQ_H}" PRIVATE "${PATCHER_DIR}" "${D2_ROOT}")
target_compile_options(PatcherCompat PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${PATCHER_WARN}>")
target_link_libraries(PatcherCompat PUBLIC PatcherCompat114
    "$<LINK_GROUP:RESCAN,ToolsStorm114,ToolsStorm,ToolsStormSupport>")

# The Mopaq-API BNUpdate links statically: tools/MoPaq (MoPaqApi). PatcherCompat supplies the Storm
# calls it declares and the implode (compat/Implode.cpp).
if(NOT TARGET MoPaqApi)
    add_subdirectory("${D2_ROOT}/tools/MoPaq" "${CMAKE_CURRENT_BINARY_DIR}/MoPaq" EXCLUDE_FROM_ALL)
endif()

set(PATCHER_LIBS user32 gdi32 advapi32 shell32 comctl32 version ole32)

# The common units (C:\Src\Battle.net\Patcher\common), built into both programs. __FILE__ is the
# bare file name, as the logs show it from the original's full path.
function(patcher_unit_flags t)
    target_compile_features(${t} PRIVATE cxx_std_17)
    target_include_directories(${t} PRIVATE "${PATCHER_DIR}" "${PATCHER_DIR}/compat" "${PATCHER_MOPAQ_H}")
    target_compile_options(${t} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${PATCHER_WARN};-fmacro-prefix-map=${PATCHER_DIR}/bnupdate/=;-fmacro-prefix-map=${PATCHER_DIR}/common/=;-fmacro-prefix-map=${PATCHER_DIR}/Prepatch/=>")
endfunction()

# BNUpdate.exe
file(GLOB _bnupdate CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${PATCHER_DIR}/bnupdate/*.cpp" "${PATCHER_DIR}/common/*.cpp" "${PATCHER_DIR}/bnupdate/*.rc")
add_executable(bnupdate WIN32 ${_bnupdate})
set_target_properties(bnupdate PROPERTIES OUTPUT_NAME BNUpdate)
patcher_unit_flags(bnupdate)
target_link_libraries(bnupdate PRIVATE MoPaqApi PatcherCompat ${PATCHER_LIBS})
target_link_options(bnupdate PRIVATE -static -static-libgcc -static-libstdc++)

# The Prepatch stub. The patch executable is this stub with the patch MPQ appended on a 512-byte
# boundary (test/README.md).
file(GLOB _prepatch CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${PATCHER_DIR}/Prepatch/*.cpp" "${PATCHER_DIR}/common/*.cpp" "${PATCHER_DIR}/Prepatch/*.rc")
add_executable(prepatch WIN32 ${_prepatch})
set_target_properties(prepatch PROPERTIES OUTPUT_NAME Prepatch)
patcher_unit_flags(prepatch)
target_link_libraries(prepatch PRIVATE PatcherCompat ${PATCHER_LIBS})
target_link_options(prepatch PRIVATE -static -static-libgcc -static-libstdc++)

# The Lord of Destruction stub (LODPatch_110..114d): the same sources with the LoD product name and
# source archives (PREPATCH_LOD, Prepatch/patchreg.cpp).
add_executable(prepatch_lod WIN32 ${_prepatch})
set_target_properties(prepatch_lod PROPERTIES OUTPUT_NAME PrepatchLoD)
patcher_unit_flags(prepatch_lod)
target_compile_definitions(prepatch_lod PRIVATE PREPATCH_LOD)
target_link_libraries(prepatch_lod PRIVATE PatcherCompat ${PATCHER_LIBS})
target_link_options(prepatch_lod PRIVATE -static -static-libgcc -static-libstdc++)
