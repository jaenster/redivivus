# tools/Signature: Blizzard's map-signing tool (Engine/Tools/Signature plus Engine/Source/Crypt/Signature),
# part of the 2024 set with tools/MoPaq2024 (its README). Built on that tree's compat layer
# (tools/MoPaq2024/compat), which maps the Storm, OsClient, bc and blz calls it makes onto
# Redivivus's own 1.14d Storm.
#
# Standalone:  cmake -S tools/Signature -B build-signature -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
# From root:   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Signature LANGUAGES C CXX)
endif()
if(NOT TARGET MoPaq2024Compat)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../MoPaq2024" "${CMAKE_CURRENT_BINARY_DIR}/MoPaq")
endif()

set(SIGNATURE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(SIGNATURE_COMPAT "${CMAKE_CURRENT_SOURCE_DIR}/../MoPaq2024/compat")
file(GLOB _signature CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${SIGNATURE_DIR}/*.cpp" "${SIGNATURE_DIR}/Crypt/*.cpp")
add_executable(Signature ${_signature})
# Its own precompiled-header stand-ins (pch.h, EnginePch.h) come before MoPaq's.
target_include_directories(Signature BEFORE PRIVATE "${SIGNATURE_COMPAT}/Signature" "${SIGNATURE_DIR}")
target_compile_options(Signature PRIVATE -g -w)
target_link_libraries(Signature PRIVATE MoPaq2024Compat)
target_link_options(Signature PRIVATE -static -municode)
