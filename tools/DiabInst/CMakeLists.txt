# tools/DiabInst: Blizzard's installer engine, reconstructed from the Diablo II 1.00 retail build.
# Built here: the installer INSTALL.EXE (Source/, Install.rc) and the uninstaller DIIUnin.exe
# (Uninstall/, DIIUnin.rc). The uninstaller was linked from older revisions of the shared units, so
# it keeps its own copies. Both link Storm, which is the tree's own 1.14d Storm through the shared
# storm114 layer (tools/compat); the installer also links the 2000 Mopaq-API (Mopaq2000/).
# compat/ is ours, not original (README.md).
#
# Standalone:  cmake -S tools/DiabInst -B build-diabinst -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
# From root:   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
#
# i686 is the target: the undo file holds registry root keys as dwords.
cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(DiabInst LANGUAGES C CXX RC)
else()
    enable_language(RC)
endif()
# Both programs are 32-bit only: a 64-bit configure skips them instead of failing to build them.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(STATUS "DiabInst: skipped, INSTALL.EXE and DIIUnin.exe build for 32-bit targets only")
    return()
endif()
if(NOT DEFINED D2_ROOT)
    get_filename_component(D2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
endif()
if(NOT WIN32 OR MSVC)
    message(FATAL_ERROR "DiabInst targets Windows with mingw-w64. Configure with cmake/mingw-i686.cmake.")
endif()
# Storm (ToolsStorm, ToolsStormSupport) and its storm114 layer (ToolsStorm114) come from tools/compat.
if(NOT TARGET ToolsStorm114)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../compat" "${CMAKE_CURRENT_BINARY_DIR}/compat" EXCLUDE_FROM_ALL)
endif()

set(DIABINST_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# The uninstaller.
file(GLOB _diiunin CONFIGURE_DEPENDS LIST_DIRECTORIES false "${DIABINST_DIR}/Uninstall/*.cpp")
add_executable(diiunin WIN32 ${_diiunin} "${DIABINST_DIR}/compat/Storm.cpp" "${DIABINST_DIR}/compat/gem.cpp"
    "${DIABINST_DIR}/DIIUnin.rc")
set_target_properties(diiunin PROPERTIES OUTPUT_NAME DIIUnin)
target_compile_features(diiunin PRIVATE cxx_std_17)
target_include_directories(diiunin PRIVATE "${DIABINST_DIR}/Uninstall" "${DIABINST_DIR}/compat" "${D2_ROOT}")
# __FILE__ is the bare file name, as the error dialog shows it from the original's full path.
target_compile_options(diiunin PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:-g;-Wall;-Wextra;-Werror;-fmacro-prefix-map=${DIABINST_DIR}/Uninstall/=>")
target_link_libraries(diiunin PRIVATE
    "$<LINK_GROUP:RESCAN,ToolsStorm114,ToolsStorm,ToolsStormSupport>"
    user32 gdi32 advapi32 shell32 winmm version ole32 comctl32 shlwapi)
target_link_options(diiunin PRIVATE -static -static-libgcc -static-libstdc++)

# binkw32.dll: INSTALL.EXE imports eight functions from it. The import library is made from
# compat/binkw32.def; no Bink code is built or linked.
if(NOT CMAKE_DLLTOOL)
    find_program(CMAKE_DLLTOOL NAMES i686-w64-mingw32-dlltool dlltool REQUIRED)
endif()
set(_binklib "${CMAKE_CURRENT_BINARY_DIR}/libbinkw32.a")
add_custom_command(OUTPUT "${_binklib}"
    COMMAND "${CMAKE_DLLTOOL}" -d "${DIABINST_DIR}/compat/binkw32.def" -l "${_binklib}"
    DEPENDS "${DIABINST_DIR}/compat/binkw32.def"
    COMMENT "Making the binkw32.dll import library")
add_custom_target(diabinst_binkw32 DEPENDS "${_binklib}")
add_library(DiabInstBink STATIC IMPORTED)
set_target_properties(DiabInstBink PROPERTIES IMPORTED_LOCATION "${_binklib}")
add_dependencies(DiabInstBink diabinst_binkw32)

# The Mopaq-API the installer links statically (Mopaq2000/: MPQAPI.cpp, Sign.cpp, Encrypt.cpp, 0x41b130-
# 0x41d030), the 2000 ancestor of tools/MoPaq2024. Its Storm and PKWARE calls (mpqimports.h) go through
# compat/Storm.cpp and compat/StormComp.cpp. __FILE__ is the bare name, as for the installer.
file(GLOB _mopaq2000 CONFIGURE_DEPENDS LIST_DIRECTORIES false "${DIABINST_DIR}/Mopaq2000/*.cpp")
add_library(DiabInstMopaq2000 STATIC ${_mopaq2000})
target_compile_features(DiabInstMopaq2000 PRIVATE cxx_std_17)
target_include_directories(DiabInstMopaq2000 PUBLIC "${DIABINST_DIR}/Mopaq2000" PRIVATE "${DIABINST_DIR}/compat")
target_compile_options(DiabInstMopaq2000 PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:-g;-Wall;-Wextra;-Werror;-fmacro-prefix-map=${DIABINST_DIR}/Mopaq2000/=>")

# The installer. LOGFILE.CPP keeps the original's upper-case extension.
file(GLOB _diabinst CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${DIABINST_DIR}/Source/*.cpp" "${DIABINST_DIR}/Source/*.CPP" "${DIABINST_DIR}/compat/*.cpp")
set_source_files_properties("${DIABINST_DIR}/Source/LOGFILE.CPP" PROPERTIES LANGUAGE CXX)
# Exec (Procs.cpp) bounds its strncat calls by the whole buffer, as the original does.
set_source_files_properties("${DIABINST_DIR}/Source/Procs.cpp" PROPERTIES COMPILE_OPTIONS "-Wno-stringop-overflow")
add_executable(diabinst WIN32 ${_diabinst} "${DIABINST_DIR}/Install.rc")
set_target_properties(diabinst PROPERTIES OUTPUT_NAME INSTALL)
target_compile_features(diabinst PRIVATE cxx_std_17)
target_include_directories(diabinst PRIVATE "${DIABINST_DIR}/Source" "${DIABINST_DIR}/compat" "${D2_ROOT}")
target_compile_options(diabinst PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:-g;-Wall;-Wextra;-Werror;-fmacro-prefix-map=${DIABINST_DIR}/Source/=>")
target_link_libraries(diabinst PRIVATE
    DiabInstMopaq2000
    "$<LINK_GROUP:RESCAN,ToolsStorm114,ToolsStorm,ToolsStormSupport>"
    DiabInstBink
    user32 gdi32 advapi32 shell32 winmm version ole32 comctl32 comdlg32 shlwapi)
target_link_options(diabinst PRIVATE -static -static-libgcc -static-libstdc++)
