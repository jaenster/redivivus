# The tree's test programs under CTest: `ctest --test-dir <build>` after building them.
#
# d2_add_test(<name> <target> [DATA] [SKIP_REGULAR_EXPRESSION <regex>] [WORKING_DIRECTORY <dir>]
#             [ENV <VAR=value>...] [ARGS <arg>...])
#   registers <target> as test <name>, run in <dir> (default: the build directory). A Windows
#   program built on another host runs under wine (REDIVIVUS_TEST_WINE, found on PATH). Every
#   test gets RD_TEST_DATA_DIR, the directory of the 1.14d MPQs (REDIVIVUS_TEST_DATA_DIR, from
#   the environment's RD_TEST_DATA_DIR or D2_MPQ_DIR at configure time); a test that needs the
#   tables says it skipped without them. DATA labels the test `data` (it reads the MPQs), else it
#   is labelled `unit`: `ctest -L unit` runs what needs no game data. A test whose output
#   matches SKIP_REGULAR_EXPRESSION is reported skipped, not passed (its input was missing).
#   The SDL tests run headless on SDL's dummy drivers. The targets stay outside `all`: build
#   them (the `d2_tests` target builds every registered one), then run ctest.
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

if(NOT TARGET d2_tests)
    add_custom_target(d2_tests)
endif()

function(d2_add_test _name _target)
    cmake_parse_arguments(PARSE_ARGV 2 _t "DATA" "WORKING_DIRECTORY;SKIP_REGULAR_EXPRESSION" "ENV;ARGS")
    if(NOT _t_WORKING_DIRECTORY)
        set(_t_WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    add_test(NAME ${_name} COMMAND ${D2_TEST_LAUNCHER} "$<TARGET_FILE:${_target}>" ${_t_ARGS}
        WORKING_DIRECTORY "${_t_WORKING_DIRECTORY}")
    set(_env "RD_TEST_DATA_DIR=${REDIVIVUS_TEST_DATA_DIR}"
        "SDL_VIDEO_DRIVER=dummy" "SDL_VIDEODRIVER=dummy" "SDL_AUDIO_DRIVER=dummy" "SDL_AUDIODRIVER=dummy"
        ${_t_ENV})
    if(D2_TEST_LAUNCHER)
        list(APPEND _env "WINEDEBUG=-all")
    endif()
    if(_t_DATA)
        set(_label data)
    else()
        set(_label unit)
    endif()
    set_tests_properties(${_name} PROPERTIES ENVIRONMENT "${_env}" LABELS ${_label})
    if(_t_SKIP_REGULAR_EXPRESSION)
        set_tests_properties(${_name} PROPERTIES SKIP_REGULAR_EXPRESSION "${_t_SKIP_REGULAR_EXPRESSION}")
    endif()
    add_dependencies(d2_tests ${_target})
endfunction()

# The Win32Posix layer's and the engine pieces' own tests (cmake/mac-modern.cmake,
# cmake/linux-modern.cmake): every one of these that the platform defined, as a `unit` test.
# d2_bink_test needs .bik movies (REDIVIVUS_TEST_BIK_DIR) and reports skipped without them.
function(d2_add_layer_tests)
    foreach(_t d2_win32posix_test d2_win32posix_crt_test d2_mpqdir_test d2_smem_test d2_fogmem_test
               d2_scomp_test d2_unicode_format_test d2_sockets_test d2_directsound_test d2_uni_test
               d2_user_test d2_touch_test)
        if(TARGET ${_t})
            d2_add_test(${_t} ${_t})
        endif()
    endforeach()
    if(TARGET d2_bink_test)
        d2_add_test(d2_bink_test d2_bink_test SKIP_REGULAR_EXPRESSION "SKIP: no \\.bik movies"
            ENV "REDIVIVUS_TEST_BIK_DIR=$ENV{REDIVIVUS_TEST_BIK_DIR}")
    endif()
endfunction()
