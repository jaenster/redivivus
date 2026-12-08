# The tree's test programs under CTest: `ctest --test-dir <build>` after building them.
#
# d2_add_test(<name> <target> [WORKING_DIRECTORY <dir>] [ENV <VAR=value>...] [ARGS <arg>...])
#   registers <target> as test <name>, run in <dir> (default: the build directory). A Windows program built on another host runs under wine
#   (REDIVIVUS_TEST_WINE, found on PATH), as the i686 Lua host test always has. Every test gets
#   RD_TEST_DATA_DIR, the directory of the 1.14d MPQs (REDIVIVUS_TEST_DATA_DIR, from the
#   environment's RD_TEST_DATA_DIR or D2_MPQ_DIR at configure time); a test that needs the tables
#   says it skipped without them. The targets stay outside `all`: build them, then run ctest.
include_guard(GLOBAL)
enable_testing()

set(_d2_test_data_default "$ENV{RD_TEST_DATA_DIR}")
if(NOT _d2_test_data_default)
    set(_d2_test_data_default "$ENV{D2_MPQ_DIR}")
endif()
set(REDIVIVUS_TEST_DATA_DIR "${_d2_test_data_default}" CACHE PATH
    "The 1.14d MPQs for the tests that need the game's tables (empty: those tests skip)")

set(D2_TEST_LAUNCHER)
if(WIN32 AND NOT CMAKE_HOST_WIN32)
    find_program(REDIVIVUS_TEST_WINE NAMES wine wine64 DOC "wine, which runs the Windows test programs on this host")
    if(REDIVIVUS_TEST_WINE)
        set(D2_TEST_LAUNCHER "${REDIVIVUS_TEST_WINE}")
    else()
        message(STATUS "No wine on PATH: the Windows test programs are registered but cannot run here")
    endif()
endif()

function(d2_add_test _name _target)
    cmake_parse_arguments(PARSE_ARGV 2 _t "" "WORKING_DIRECTORY" "ENV;ARGS")
    if(NOT _t_WORKING_DIRECTORY)
        set(_t_WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    add_test(NAME ${_name} COMMAND ${D2_TEST_LAUNCHER} "$<TARGET_FILE:${_target}>" ${_t_ARGS}
        WORKING_DIRECTORY "${_t_WORKING_DIRECTORY}")
    set(_env "RD_TEST_DATA_DIR=${REDIVIVUS_TEST_DATA_DIR}" ${_t_ENV})
    if(D2_TEST_LAUNCHER)
        list(APPEND _env "WINEDEBUG=-all")
    endif()
    set_tests_properties(${_name} PROPERTIES ENVIRONMENT "${_env}")
endfunction()
