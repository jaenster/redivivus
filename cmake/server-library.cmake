# The game server as a library: redivivus_server, with the C API of
# Redivivus/Server/include/redivivus/server.h and nothing else exported.
#
# Included by the server build of each platform (CMakeLists.txt for Windows, cmake/linux-server.cmake)
# after it defined:
#   D2_SERVER_LIB_PLATFORM_SOURCES  sources the platform adds to the library's own units
#   D2_SERVER_LIB_GROUP             the module libraries, linked as one rescanned group
#   D2_SERVER_LIB_SYSTEM_LIBS       what the platform links after them
#   D2_SERVER_LIB_SETUP             a function that sets a target's compile options (optional)
#   D2_SERVER_LIB_COMPILE_LIBS      libraries the units take compile settings from (optional)
#
# Targets:
#   redivivus_server_objs     the library's own units (the API, the realm bridge, the server row)
#   redivivus_server_native   its plain C units on the system's own headers (the IPv6 front)
#   redivivus_server          the shared library (.so, .dll + import library)
#   redivivus_server_static   libredivivus_server.a: the units as one object, then every module
#                             archive's members, in one archive
#   redivivus_server_test     the C test with a fake realm (Redivivus/Server/test)
#   redivivus_drlg_test       map generation checks that need the tables (Redivivus/Server/test)
#   d2host                    the default host, linked against the static library
#
#   ninja redivivus_server redivivus_server_static d2host redivivus_server_test

set(D2_SERVER_LIB_DIR "${CMAKE_SOURCE_DIR}/Redivivus/Server")
set(D2_SERVER_LIB_SYMBOLS "${D2_SERVER_LIB_DIR}/redivivus_server.syms")

file(GLOB _srvlib_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false "${D2_SERVER_LIB_DIR}/*.cpp")
list(SORT _srvlib_sources)
if(REDIVIVUS_SERVER_HOST)
    list(FILTER _srvlib_sources EXCLUDE REGEX "/Server/ServerHost\\.cpp$")
    list(APPEND _srvlib_sources "${REDIVIVUS_SERVER_HOST}")
endif()
add_library(redivivus_server_objs OBJECT EXCLUDE_FROM_ALL ${_srvlib_sources} ${D2_SERVER_LIB_PLATFORM_SOURCES})
if(D2_SERVER_LIB_SETUP)
    cmake_language(CALL ${D2_SERVER_LIB_SETUP} redivivus_server_objs)
endif()
if(D2_SERVER_LIB_COMPILE_LIBS)
    target_link_libraries(redivivus_server_objs PRIVATE ${D2_SERVER_LIB_COMPILE_LIBS})
endif()
set_target_properties(redivivus_server_objs PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(redivivus_server_objs PRIVATE RD_SERVER_BUILD=1)
target_include_directories(redivivus_server_objs PRIVATE "${CMAKE_SOURCE_DIR}")

# The library's C units: built on the system's own headers, without the Win32 surface the other
# units are compiled against (the IPv6 front needs the system's IPv6 socket records).
file(GLOB _srvlib_native_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false "${D2_SERVER_LIB_DIR}/*.c")
add_library(redivivus_server_native OBJECT EXCLUDE_FROM_ALL ${_srvlib_native_sources})
set_target_properties(redivivus_server_native PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(redivivus_server_native PRIVATE "${CMAKE_SOURCE_DIR}")

# The exported names, one per line, for the linkers' export lists.
file(STRINGS "${D2_SERVER_LIB_SYMBOLS}" _srvlib_exports REGEX "^rd_")

# ---- the shared library ----
add_library(redivivus_server SHARED EXCLUDE_FROM_ALL $<TARGET_OBJECTS:redivivus_server_objs>
    $<TARGET_OBJECTS:redivivus_server_native>)
set_target_properties(redivivus_server PROPERTIES OUTPUT_NAME redivivus_server LINKER_LANGUAGE CXX
    VERSION 1 SOVERSION 1)
# A name added to the list re-runs the configure, which writes the export lists from it, and
# relinks the library with them.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${D2_SERVER_LIB_SYMBOLS}")
set_property(TARGET redivivus_server APPEND PROPERTY LINK_DEPENDS "${D2_SERVER_LIB_SYMBOLS}")
if(APPLE)
    # ld64 searches every archive until nothing more resolves: no group needed.
    target_link_libraries(redivivus_server PRIVATE ${D2_SERVER_LIB_GROUP} ${D2_SERVER_LIB_SYSTEM_LIBS})
else()
    string(JOIN "," _srvlib_group ${D2_SERVER_LIB_GROUP})
    target_link_libraries(redivivus_server PRIVATE "$<LINK_GROUP:RESCAN,${_srvlib_group}>" ${D2_SERVER_LIB_SYSTEM_LIBS})
endif()
if(WIN32)
    set(_srvlib_def "${CMAKE_CURRENT_BINARY_DIR}/redivivus_server.def")
    string(JOIN "\n    " _srvlib_def_body ${_srvlib_exports})
    file(WRITE "${_srvlib_def}" "LIBRARY redivivus_server\nEXPORTS\n    ${_srvlib_def_body}\n")
    # Only the .def's names: the engine's own dllexport-free units export nothing anyway, and
    # --exclude-all-symbols keeps the toolchain from exporting everything when none is marked.
    target_link_options(redivivus_server PRIVATE "${_srvlib_def}" -Wl,--exclude-all-symbols
        -static-libgcc -static-libstdc++)
    set_target_properties(redivivus_server PROPERTIES PREFIX "" IMPORT_PREFIX "lib" IMPORT_SUFFIX ".dll.a")
elseif(APPLE)
    set(_srvlib_list "${CMAKE_CURRENT_BINARY_DIR}/redivivus_server.exported")
    list(TRANSFORM _srvlib_exports PREPEND "_" OUTPUT_VARIABLE _srvlib_mach)
    string(JOIN "\n" _srvlib_mach_body ${_srvlib_mach})
    file(WRITE "${_srvlib_list}" "${_srvlib_mach_body}\n")
    target_link_options(redivivus_server PRIVATE "LINKER:-exported_symbols_list,${_srvlib_list}")
else()
    set(_srvlib_map "${CMAKE_CURRENT_BINARY_DIR}/redivivus_server.map")
    file(WRITE "${_srvlib_map}" "{\n  global:\n    rd_*;\n  local:\n    *;\n};\n")
    # The C++ runtime is linked in, the unwinder is not: the engine's threads end in ExitThread,
    # which is pthread_exit, whose forced unwind runs in the system's libgcc_s. A private copy
    # of the unwinder (-static-libgcc) would then be handed libgcc_s's frames and abort.
    target_link_options(redivivus_server PRIVATE "LINKER:--version-script=${_srvlib_map}" "LINKER:--no-undefined"
        -static-libstdc++)
endif()

# ---- the static library ----
# libredivivus_server.a: the library's own units partially linked (-r) into one object, so a
# host that references any rd_* function also gets every static initialiser they carry, then
# every member of the module archives beside it. One archive, which the linkers rescan on their
# own, so a host needs no link group. The engine's names stay global in it: only the shared
# library limits its exports to the API.
set(_srvlib_static_dir "${CMAKE_CURRENT_BINARY_DIR}/redivivus_server_static")
set(_srvlib_core "${_srvlib_static_dir}/redivivus_server_core.o")
set(_srvlib_archive "${CMAKE_CURRENT_BINARY_DIR}/libredivivus_server.a")
set(_srvlib_group_files)
foreach(_lib IN LISTS D2_SERVER_LIB_GROUP)
    list(APPEND _srvlib_group_files "$<TARGET_FILE:${_lib}>")
endforeach()
if(APPLE)
    set(_srvlib_combine libtool -static -o "${_srvlib_archive}" "${_srvlib_core}" ${_srvlib_group_files})
else()
    set(_srvlib_mri "${_srvlib_static_dir}/combine.mri")
    set(_srvlib_mri_libs)
    foreach(_lib IN LISTS D2_SERVER_LIB_GROUP)
        string(APPEND _srvlib_mri_libs "ADDLIB $<TARGET_FILE:${_lib}>\n")
    endforeach()
    file(GENERATE OUTPUT "${_srvlib_mri}"
        CONTENT "CREATE ${_srvlib_archive}\nADDMOD ${_srvlib_core}\n${_srvlib_mri_libs}SAVE\nEND\n")
    set(_srvlib_combine "${CMAKE_AR}" -M < "${_srvlib_mri}")
endif()
# A cross compiler needs its target and its linker for the partial link as well (the toolchain
# file cmake/linux-cross-clang.cmake sets D2_CROSS_LINK_FLAGS).
set(_srvlib_partial_flags ${D2_CROSS_LINK_FLAGS})
if(CMAKE_CXX_COMPILER_TARGET)
    list(PREPEND _srvlib_partial_flags "${CMAKE_CXX_COMPILE_OPTIONS_TARGET}${CMAKE_CXX_COMPILER_TARGET}")
endif()
add_custom_command(OUTPUT "${_srvlib_archive}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_srvlib_static_dir}"
    COMMAND "${CMAKE_CXX_COMPILER}" ${_srvlib_partial_flags} -r -nostdlib -o "${_srvlib_core}" "$<TARGET_OBJECTS:redivivus_server_objs>"
        "$<TARGET_OBJECTS:redivivus_server_native>"
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${_srvlib_archive}"
    COMMAND ${_srvlib_combine}
    # The objects themselves, not only the target: an object library has no file of its own,
    # so naming it alone would not rebuild the archive when one of its units changes.
    DEPENDS redivivus_server_objs "$<TARGET_OBJECTS:redivivus_server_objs>" redivivus_server_native
        "$<TARGET_OBJECTS:redivivus_server_native>" ${D2_SERVER_LIB_GROUP}
    COMMAND_EXPAND_LISTS
    COMMENT "Linking the static server library")
add_custom_target(redivivus_server_static DEPENDS "${_srvlib_archive}")

# What a host links with the static library: the archive, then the system libraries.
add_library(redivivus_server_a STATIC IMPORTED GLOBAL)
set_target_properties(redivivus_server_a PROPERTIES IMPORTED_LOCATION "${_srvlib_archive}"
    INTERFACE_INCLUDE_DIRECTORIES "${D2_SERVER_LIB_DIR}/include"
    INTERFACE_COMPILE_DEFINITIONS RD_SERVER_STATIC=1)
target_link_libraries(redivivus_server_a INTERFACE ${D2_SERVER_LIB_SYSTEM_LIBS})
add_dependencies(redivivus_server_a redivivus_server_static)

# ---- d2host, the default host ----
add_executable(d2host EXCLUDE_FROM_ALL "${D2_SERVER_LIB_DIR}/d2host/d2host.c")
set_target_properties(d2host PROPERTIES LINKER_LANGUAGE CXX)
target_link_libraries(d2host PRIVATE redivivus_server_a)
if(WIN32)
    target_link_options(d2host PRIVATE -static -static-libgcc -static-libstdc++)
elseif(NOT APPLE)
    set_target_properties(d2host PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
endif()

# ---- the test: the same C program against each library ----
add_executable(redivivus_server_test EXCLUDE_FROM_ALL "${D2_SERVER_LIB_DIR}/test/server_test.c")
set_target_properties(redivivus_server_test PROPERTIES LINKER_LANGUAGE CXX)
target_link_libraries(redivivus_server_test PRIVATE redivivus_server_a)
# The static test reaches an engine function by its C++ name (the halt scenario).
target_compile_definitions(redivivus_server_test PRIVATE RD_TEST_STATIC_LIBRARY=1)
add_executable(redivivus_server_test_shared EXCLUDE_FROM_ALL "${D2_SERVER_LIB_DIR}/test/server_test.c")
target_include_directories(redivivus_server_test_shared PRIVATE "${D2_SERVER_LIB_DIR}/include")
target_link_libraries(redivivus_server_test_shared PRIVATE redivivus_server)
if(NOT WIN32)
    target_link_libraries(redivivus_server_test PRIVATE Threads::Threads)
    target_link_libraries(redivivus_server_test_shared PRIVATE Threads::Threads)
endif()
# ---- map generation checks on the engine's own tables (skipped without the MPQs) ----
# It reads the modules' internal headers, so it needs the platform's compile settings.
if(D2_SERVER_LIB_SETUP)
    add_executable(redivivus_drlg_test EXCLUDE_FROM_ALL "${D2_SERVER_LIB_DIR}/test/drlg_test.cpp")
    cmake_language(CALL ${D2_SERVER_LIB_SETUP} redivivus_drlg_test)
    target_include_directories(redivivus_drlg_test PRIVATE "${CMAKE_SOURCE_DIR}" "${D2_SERVER_LIB_DIR}/include")
    target_link_libraries(redivivus_drlg_test PRIVATE redivivus_server_a)
    if(APPLE)
        target_link_options(redivivus_drlg_test PRIVATE "LINKER:-no_fixup_chains")
    endif()

    # zstd (3rdparty/zstd, BSD licence): the replay log's compression (Redivivus/Replay/ReplayLog.h).
    # Optimised whatever the build type: an unoptimised zstd makes reading a long log slow.
    file(GLOB _zstd_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
        "${CMAKE_SOURCE_DIR}/3rdparty/zstd/common/*.c"
        "${CMAKE_SOURCE_DIR}/3rdparty/zstd/compress/*.c"
        "${CMAKE_SOURCE_DIR}/3rdparty/zstd/decompress/*.c")
    add_library(redivivus_zstd STATIC EXCLUDE_FROM_ALL ${_zstd_sources})
    target_compile_definitions(redivivus_zstd PRIVATE ZSTD_DISABLE_ASM=1 XXH_NAMESPACE=ZSTD_)
    target_compile_options(redivivus_zstd PRIVATE -O2 -w)
    # Rewrites a replay log in the current format and checks it reads back the same
    # (Replay::ConvertLog): redivivus_replay_convert <from> <to>.
    add_executable(redivivus_replay_convert EXCLUDE_FROM_ALL
        "${CMAKE_SOURCE_DIR}/Redivivus/Replay/convert/ReplayConvert.cpp"
        "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayLog.cpp")
    target_compile_features(redivivus_replay_convert PRIVATE cxx_std_17)
    target_include_directories(redivivus_replay_convert PRIVATE "${CMAKE_SOURCE_DIR}")
    target_link_libraries(redivivus_replay_convert PRIVATE redivivus_zstd)
    if(WIN32)
        target_link_options(redivivus_replay_convert PRIVATE -static -static-libgcc -static-libstdc++)
    endif()

    # ---- the engine tests: doctest cases on the engine's own tables (test/engine) ----
    # The cases sit in test/engine and, filed by the module they test, its subdirectories.
    file(GLOB_RECURSE _engine_test_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false "${D2_SERVER_LIB_DIR}/test/engine/*.cpp")
    # The replay serializer and its generated schema (Redivivus/Replay), which the replay case
    # records and replays a game with.
    file(GLOB _replay_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false
        "${CMAKE_SOURCE_DIR}/Redivivus/Replay/*.cpp" "${CMAKE_SOURCE_DIR}/Redivivus/Replay/generated/*.cpp")
    add_executable(redivivus_engine_test EXCLUDE_FROM_ALL ${_engine_test_sources} ${_replay_sources})
    cmake_language(CALL ${D2_SERVER_LIB_SETUP} redivivus_engine_test)
    target_include_directories(redivivus_engine_test PRIVATE "${CMAKE_SOURCE_DIR}" "${D2_SERVER_LIB_DIR}/include")
    set_source_files_properties("${D2_SERVER_LIB_DIR}/test/engine/engine_test_main.cpp" PROPERTIES
        COMPILE_DEFINITIONS DOCTEST_CONFIG_IMPLEMENT)
    if(NOT WIN32)
        # The C++ library and doctest ahead of the Win32 surface (test/engine/engine_test_prelude.h):
        # the setup's forced d2_platform.h moves behind the prelude.
        get_target_property(_engine_test_opts redivivus_engine_test COMPILE_OPTIONS)
        list(FILTER _engine_test_opts EXCLUDE REGEX "d2_platform\\.h")
        list(APPEND _engine_test_opts
            "SHELL:-include ${D2_SERVER_LIB_DIR}/test/engine/engine_test_prelude.h"
            "SHELL:-include ${CMAKE_SOURCE_DIR}/Source/D2Headers/d2_platform.h")
        set_property(TARGET redivivus_engine_test PROPERTY COMPILE_OPTIONS "${_engine_test_opts}")
    endif()
    target_link_libraries(redivivus_engine_test PRIVATE redivivus_server_a redivivus_zstd)
    if(APPLE)
        target_link_options(redivivus_engine_test PRIVATE "LINKER:-no_fixup_chains")
    elseif(NOT WIN32)
        target_link_libraries(redivivus_engine_test PRIVATE Threads::Threads)
        # The replay clock names the caller of a clock read with dladdr (ReplayClock.cpp), which finds
        # an ELF executable's functions only with -rdynamic.
        set_target_properties(redivivus_engine_test PROPERTIES ENABLE_EXPORTS ON)
    endif()
    if(WIN32)
        target_link_options(redivivus_drlg_test PRIVATE -static -static-libgcc -static-libstdc++)
        target_link_options(redivivus_engine_test PRIVATE -static -static-libgcc -static-libstdc++)
        if(CMAKE_SIZEOF_VOID_P EQUAL 4)
            # 4 GB instead of 2 under WoW64 and Wine: a replayed session of long games holds
            # gigabytes of log records.
            target_link_options(redivivus_engine_test PRIVATE "LINKER:--large-address-aware")
        endif()
    endif()
    # Optional: libd2's item port, compared with this tree by the "libd2:" case. LIBD2_DIR is a
    # built libd2 packages/item for this host (zig build: zig-out/include/d2item.h and
    # zig-out/lib/libd2item.dylib or .so). The test loads the library at run time (the server
    # library's link, -no_fixup_chains on macOS, cannot take a Zig dylib); without it the case is
    # not compiled.
    set(REDIVIVUS_LIBD2_DIR "$ENV{LIBD2_DIR}" CACHE PATH
        "A built libd2 packages/item for the engine test's libd2 comparison (empty: left out)")
    if(REDIVIVUS_LIBD2_DIR AND NOT WIN32)
        find_library(REDIVIVUS_LIBD2_ITEM NAMES d2item
            PATHS "${REDIVIVUS_LIBD2_DIR}/zig-out/lib" "${REDIVIVUS_LIBD2_DIR}/lib" NO_DEFAULT_PATH)
        find_path(REDIVIVUS_LIBD2_INCLUDE d2item.h
            PATHS "${REDIVIVUS_LIBD2_DIR}/zig-out/include" "${REDIVIVUS_LIBD2_DIR}/include" NO_DEFAULT_PATH)
        if(REDIVIVUS_LIBD2_ITEM AND REDIVIVUS_LIBD2_INCLUDE)
            target_compile_definitions(redivivus_engine_test PRIVATE REDIVIVUS_LIBD2_ITEM=1
                "REDIVIVUS_LIBD2_ITEM_LIBRARY=\"${REDIVIVUS_LIBD2_ITEM}\"")
            target_include_directories(redivivus_engine_test PRIVATE "${REDIVIVUS_LIBD2_INCLUDE}")
            target_link_libraries(redivivus_engine_test PRIVATE ${CMAKE_DL_LIBS})
            message(STATUS "Engine test: comparing with libd2 (${REDIVIVUS_LIBD2_ITEM})")
        else()
            message(STATUS "Engine test: no d2item library under ${REDIVIVUS_LIBD2_DIR}; the libd2 case is left out")
        endif()
        # libd2's map generator (packages/drlg, zig build) for the "libd2:" map case: beside
        # packages/item, or under LIBD2_DIR when that is the libd2 checkout itself.
        set(_libd2_drlg_dirs "${REDIVIVUS_LIBD2_DIR}" "${REDIVIVUS_LIBD2_DIR}/../drlg"
            "${REDIVIVUS_LIBD2_DIR}/packages/drlg")
        list(TRANSFORM _libd2_drlg_dirs APPEND "/zig-out/lib" OUTPUT_VARIABLE _libd2_drlg_libs)
        list(TRANSFORM _libd2_drlg_dirs APPEND "/zig-out/include" OUTPUT_VARIABLE _libd2_drlg_includes)
        find_library(REDIVIVUS_LIBD2_DRLG NAMES d2drlg PATHS ${_libd2_drlg_libs} NO_DEFAULT_PATH)
        find_path(REDIVIVUS_LIBD2_DRLG_INCLUDE d2drlg.h PATHS ${_libd2_drlg_includes} NO_DEFAULT_PATH)
        if(REDIVIVUS_LIBD2_DRLG AND REDIVIVUS_LIBD2_DRLG_INCLUDE AND NOT REDIVIVUS_LIBD2_DRLG MATCHES "\\.a$")
            target_compile_definitions(redivivus_engine_test PRIVATE REDIVIVUS_LIBD2_DRLG=1
                "REDIVIVUS_LIBD2_DRLG_LIBRARY=\"${REDIVIVUS_LIBD2_DRLG}\"")
            target_include_directories(redivivus_engine_test PRIVATE "${REDIVIVUS_LIBD2_DRLG_INCLUDE}")
            target_link_libraries(redivivus_engine_test PRIVATE ${CMAKE_DL_LIBS})
            message(STATUS "Engine test: comparing map generation with libd2 (${REDIVIVUS_LIBD2_DRLG})")
        else()
            message(STATUS "Engine test: no d2drlg library beside ${REDIVIVUS_LIBD2_DIR}; the libd2 map case is left out")
        endif()
    endif()
    # The recorder as a DLL with a C ABI (Redivivus/Replay/recorder/redivivus_recorder.h), for a
    # host that is not this tree: the original 1.14d Game.exe through a patch DLL. The serializer,
    # the log and the schema's layouts, and no game code: the host fills in the txt tables and the
    # function addresses (Redivivus/Replay/ReplayHost.h). 32-bit Windows only, like Game.exe.
    if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        add_library(redivivus_recorder SHARED EXCLUDE_FROM_ALL
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/recorder/RecorderDll.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayClock.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayClockWin32.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayHost.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayLog.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayMigrate.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplaySchemaDesc.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplaySession.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayStale.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayState.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/ReplayWidth.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/generated/ReplaySchema.gen.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/generated/ReplaySchemaHistory.gen.cpp"
            "${CMAKE_SOURCE_DIR}/Redivivus/Replay/generated/ReplayFunctions.gen.cpp")
        cmake_language(CALL ${D2_SERVER_LIB_SETUP} redivivus_recorder)
        target_include_directories(redivivus_recorder PRIVATE "${CMAKE_SOURCE_DIR}")
        target_link_libraries(redivivus_recorder PRIVATE redivivus_zstd)
        set_target_properties(redivivus_recorder PROPERTIES PREFIX "" OUTPUT_NAME redivivus_recorder)
        target_link_options(redivivus_recorder PRIVATE -static -static-libgcc -static-libstdc++)
        # The engine test records a session through it too (replay_test.cpp), from beside the exe.
        add_dependencies(redivivus_engine_test redivivus_recorder)
    endif()
    include("${CMAKE_SOURCE_DIR}/cmake/tests.cmake")
    d2_add_test(redivivus_engine_test redivivus_engine_test DATA
        ENV "RD_ITEMROLL_GOLDEN=${D2_SERVER_LIB_DIR}/test/engine/itemroll.golden"
            "RD_ITEMROLL_CASES=${D2_SERVER_LIB_DIR}/test/engine/itemroll.cases"
            "RD_DRLG_GOLDEN=${D2_SERVER_LIB_DIR}/test/engine/drlg.golden")
    d2_add_test(redivivus_drlg_test redivivus_drlg_test DATA
        SKIP_REGULAR_EXPRESSION "redivivus_drlg_test: skipped")
    # The committed replay schema output is what the generator makes of the schema and the
    # headers now (Redivivus/tools/replay-gen). It needs node and clang with the mingw sysroots;
    # without them it reports skipped (exit 77).
    find_program(REDIVIVUS_NODE NAMES node DOC "Node.js 22.6 or later, for the TypeScript tools")
    if(REDIVIVUS_NODE)
        add_test(NAME replay_gen_check
            COMMAND "${REDIVIVUS_NODE}" --experimental-strip-types --no-warnings
                "${CMAKE_SOURCE_DIR}/Redivivus/tools/replay-gen/replay-gen.ts" --check --src "${CMAKE_SOURCE_DIR}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
        set_tests_properties(replay_gen_check PROPERTIES SKIP_RETURN_CODE 77 LABELS unit)
        # The descriptions of the schemas older logs were recorded with, read from those commits
        # (Redivivus/tools/replay-gen/schema-history.ts); skipped without the git history.
        add_test(NAME replay_schema_history_check
            COMMAND "${REDIVIVUS_NODE}" --experimental-strip-types --no-warnings
                "${CMAKE_SOURCE_DIR}/Redivivus/tools/replay-gen/schema-history.ts" --check
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
        set_tests_properties(replay_schema_history_check PROPERTIES SKIP_RETURN_CODE 77 LABELS unit)
        # What a client build compiles has nothing of the Pandemonium Event, and 1.14d's empty
        # functions stay empty in it.
        add_test(NAME client_stubs_check
            COMMAND "${REDIVIVUS_NODE}" "${CMAKE_SOURCE_DIR}/Redivivus/tools/lint/client-stubs.mjs" "${CMAKE_SOURCE_DIR}")
        set_tests_properties(client_stubs_check PROPERTIES LABELS unit)
    endif()
endif()
# The C test against each library. Without the MPQs it checks the API contract only. With them
# it runs the server and plays joins (POSIX), the character's files kept in a home of its own.
# The two listen on the same ports (4000, 4123), so they never run at the same time.
include("${CMAKE_SOURCE_DIR}/cmake/tests.cmake")
foreach(_t redivivus_server_test redivivus_server_test_shared)
    d2_add_test(${_t} ${_t} DATA
        ENV "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/${_t}.home" "D2_INSTALL_DIR=${CMAKE_CURRENT_BINARY_DIR}/${_t}.home")
    set_tests_properties(${_t} PROPERTIES RESOURCE_LOCK redivivus_server_ports TIMEOUT 600)
endforeach()
if(WIN32)
    target_link_libraries(redivivus_server_test PRIVATE ws2_32)
    target_link_libraries(redivivus_server_test_shared PRIVATE ws2_32)
    target_link_options(redivivus_server_test PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# ---- what a release ships: include/, lib/, a pkg-config file ----
set(D2_SERVER_LIB_PC "${CMAKE_CURRENT_BINARY_DIR}/redivivus_server.pc")
set(_srvlib_pc_private "-lstdc++ -lm")
if(NOT WIN32)
    string(APPEND _srvlib_pc_private " -lpthread -ldl")
endif()
file(WRITE "${D2_SERVER_LIB_PC}"
"prefix=\${pcfiledir}/../..
includedir=\${prefix}/include
libdir=\${prefix}/lib

Name: redivivus_server
Description: The Redivivus Diablo II 1.14d game server as a library (C API)
Version: 1
Cflags: -I\${includedir}
Libs: -L\${libdir} -lredivivus_server
Libs.private: ${_srvlib_pc_private}
")
