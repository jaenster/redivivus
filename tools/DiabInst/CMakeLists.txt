# tools/DiabInst: Blizzard's installer engine. Built here: the Diablo II uninstaller, DIIUnin.exe
# (Uninstall/, DIIUnin.rc), reconstructed from the 1.00 retail build. It links Storm, which is the tree's
# own 1.14d Storm through the MoPaq tools' storm114 layer; compat/ is ours, not original (README.md).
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
if(NOT DEFINED D2_ROOT)
    get_filename_component(D2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
endif()
if(NOT WIN32 OR MSVC)
    message(FATAL_ERROR "DiabInst targets Windows with mingw-w64. Configure with cmake/mingw-i686.cmake.")
endif()
# Storm (MoPaqStorm, MoPaqStormSupport) and its storm114 layer (MoPaqCompat114) come from tools/MoPaq.
if(NOT TARGET MoPaqCompat114)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../MoPaq" "${CMAKE_CURRENT_BINARY_DIR}/MoPaq" EXCLUDE_FROM_ALL)
endif()

set(DIABINST_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
file(GLOB _diiunin CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${DIABINST_DIR}/Uninstall/*.cpp" "${DIABINST_DIR}/compat/*.cpp")
add_executable(diiunin WIN32 ${_diiunin} "${DIABINST_DIR}/DIIUnin.rc")
set_target_properties(diiunin PROPERTIES OUTPUT_NAME DIIUnin)
target_compile_features(diiunin PRIVATE cxx_std_17)
target_include_directories(diiunin PRIVATE "${DIABINST_DIR}/Uninstall" "${DIABINST_DIR}/compat" "${D2_ROOT}")
# __FILE__ is the bare file name, as the error dialog shows it from the original's full path.
target_compile_options(diiunin PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:-g;-Wall;-Wextra;-Werror;-fmacro-prefix-map=${DIABINST_DIR}/Uninstall/=>")
target_link_libraries(diiunin PRIVATE
    "$<LINK_GROUP:RESCAN,MoPaqCompat114,MoPaqStorm,MoPaqStormSupport>"
    user32 gdi32 advapi32 shell32 winmm version ole32 comctl32 shlwapi)
target_link_options(diiunin PRIVATE -static -static-libgcc -static-libstdc++)
