# The Lua host's test program, on its own or as part of the game's build (REDIVIVUS_MODS=ON adds
# this directory). On its own it builds for whatever the toolchain targets, natively too:
#
#   cmake -S Redivivus/Lua/test -B build-luatest                                    (this machine)
#   cmake -S Redivivus/Lua/test -B build-luatest32 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
#   cmake -S Redivivus/Lua/test -B build-luatest64 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-x86_64.cmake
#   cmake --build build-luatest && build-luatest/d2_lua_host_test
cmake_minimum_required(VERSION 3.24)
if(NOT D2_ROOT)
    project(d2_lua_host_test LANGUAGES C CXX)
    get_filename_component(D2_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
endif()
if(NOT TARGET luajit)
    include("${D2_ROOT}/cmake/luajit.cmake")
endif()

# The whole host (every unit of Redivivus/Lua and the generated main API), the test's own native
# class and its generated glue, and the test program.
file(GLOB _lua_host_test_sources CONFIGURE_DEPENDS
    "${D2_ROOT}/Redivivus/Lua/*.cpp"
    "${D2_ROOT}/Redivivus/Lua/generated/*.cpp"
    "${D2_ROOT}/Redivivus/Lua/generated/ffi/d2_lua_ffi.gen.cpp"
    "${D2_ROOT}/Redivivus/Lua/test/*.cpp"
    "${D2_ROOT}/Redivivus/Lua/test/generated/*.cpp")
list(REMOVE_ITEM _lua_host_test_sources "${D2_ROOT}/Redivivus/Lua/d2_lua.cpp")
# The engine enum value checks include the engine's headers, which do not build beside this one's.
list(FILTER _lua_host_test_sources EXCLUDE REGEX "_asserts\\.gen\\.cpp$")
add_executable(d2_lua_host_test EXCLUDE_FROM_ALL ${_lua_host_test_sources})
# The dispatch of an overridden call and the guarded entries it goes through run on every call of
# an overridden function: optimised, as in the game's build (the root CMakeLists.txt).
set_source_files_properties("${D2_ROOT}/Redivivus/Lua/d2_lua_override.cpp" "${D2_ROOT}/Redivivus/Lua/d2_lua_host.cpp"
    PROPERTIES COMPILE_OPTIONS "-O2")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86|i[3-6]86)$")
    set_property(SOURCE "${D2_ROOT}/Redivivus/Lua/d2_lua_override.cpp" "${D2_ROOT}/Redivivus/Lua/d2_lua_host.cpp"
        APPEND PROPERTY COMPILE_OPTIONS -msse2 -mfpmath=sse)
endif()
# The override fixture's table (#includes test/override/d2_lua_override_fixture.cpp) gets the game's
# patchable entries on an x86 target, so the host test patches and restores real entries there.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86|i[3-6]86|AMD64|x86_64|amd64)$" AND NOT (APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64"))
    set_source_files_properties("${D2_ROOT}/Redivivus/Lua/test/generated/d2_lua_override_fixture.ov.cpp" PROPERTIES
        COMPILE_OPTIONS "-fpatchable-function-entry=5,0;-falign-functions=16")
elseif((APPLE AND (CMAKE_OSX_ARCHITECTURES STREQUAL "arm64" OR (NOT CMAKE_OSX_ARCHITECTURES AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")))
       OR (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$"))
    # arm64 macOS and Linux: the one nop the native game's units have (cmake/mac-modern.cmake,
    # cmake/linux-modern.cmake).
    set_source_files_properties("${D2_ROOT}/Redivivus/Lua/test/generated/d2_lua_override_fixture.ov.cpp" PROPERTIES
        COMPILE_OPTIONS "-fpatchable-function-entry=1,0")
endif()
if(PROJECT_NAME STREQUAL d2_lua_host_test)
    set_target_properties(d2_lua_host_test PROPERTIES EXCLUDE_FROM_ALL OFF)
endif()
target_compile_features(d2_lua_host_test PRIVATE cxx_std_17)
if(D2_LUAJIT_CHECKHOOK)
    set(_checkhook 1)
else()
    set(_checkhook 0)
endif()
target_compile_definitions(d2_lua_host_test PRIVATE
    D2_FEATURE_MODS=1 D2_LUA_HOST_TEST=1 D2_LUAJIT_CHECKHOOK=${_checkhook})
target_compile_options(d2_lua_host_test PRIVATE -g -Wall -Wextra)
target_include_directories(d2_lua_host_test PRIVATE "${D2_ROOT}")
if(WIN32)
    target_link_options(d2_lua_host_test PRIVATE -static -static-libgcc -static-libstdc++)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(d2_lua_host_test PRIVATE Threads::Threads)
endif()
target_link_libraries(d2_lua_host_test PRIVATE luajit)
# The raw tier's layout dump, compiled with the game's flags where the game is built (i686 Windows,
# arm64 macOS), so the test checks the declared layouts against the compiler in-process.
if(NOT COMMAND d2_lua_layout_dump_flags)
    include("${D2_ROOT}/cmake/lua-layout-dump.cmake")
endif()
add_library(d2_lua_host_test_dump OBJECT EXCLUDE_FROM_ALL "${D2_ROOT}/Redivivus/Lua/generated/ffi/d2_lua_ffi_dump.gen.cpp")
d2_lua_layout_dump_flags(d2_lua_host_test_dump _dump_supported)
if(_dump_supported)
    target_sources(d2_lua_host_test PRIVATE $<TARGET_OBJECTS:d2_lua_host_test_dump>)
    target_compile_definitions(d2_lua_host_test PRIVATE D2_LUA_FFI_DUMP_LINKED=1)
    d2_lua_layout_dump_link(d2_lua_host_test)
endif()
add_dependencies(d2_lua_host_test luajit_make)
if(NOT DEFINED D2_LUA_API_CHECK)
    include("${D2_ROOT}/cmake/lua-api.cmake")
endif()
if(D2_LUA_API_CHECK)
    add_dependencies(d2_lua_host_test ${D2_LUA_API_CHECK})
endif()
# Under CTest beside the engine tests (cmake/tests.cmake): under wine when built for Windows elsewhere.
include("${D2_ROOT}/cmake/tests.cmake")
# It reads the mods from the repository root, its working directory.
d2_add_test(d2_lua_host_test d2_lua_host_test WORKING_DIRECTORY "${D2_ROOT}")
