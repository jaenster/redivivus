// Redivivus' own code, not recovered from any Blizzard binary.
//
// The engine tests' prelude, forced ahead of Source/D2Headers/d2_platform.h on the native
// POSIX builds (cmake/server-library.cmake): the C++ library and doctest are read first, with
// the system's u_long and fd_set moved aside, so the Win32 surface that follows declares its
// own (as Redivivus/Lua/d2_lua_posix_prelude.h does for the mod runtime). engine_test_main.cpp
// is compiled with DOCTEST_CONFIG_IMPLEMENT, which brings doctest's implementation in here.
#pragma once

#if !defined(_WIN32)
#define u_long engine_test_system_u_long
#define fd_set engine_test_system_fd_set
#include <sys/types.h>
#include <sys/select.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#define DOCTEST_CONFIG_NO_POSIX_SIGNALS
#include "3rdparty/doctest/doctest.h"
#undef u_long
#undef fd_set
#undef FD_SET
#undef FD_CLR
#undef FD_ISSET
#undef FD_ZERO
#undef FD_SETSIZE
#endif
