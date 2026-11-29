// The C++ library ahead of the Win32 surface, for the mod runtime's units that use both on the
// native macOS build (d2_lua.cpp, engine/): Win32Posix gives u_long and fd_set their Winsock
// shapes, and <sys/types.h>, which the C++ library's headers read, gives them the system's. This
// header is forced ahead of Source/D2Headers/d2_platform.h there: the library is read first with
// the system's two names moved aside, so the surface that follows declares its own. Nothing here
// names either afterwards. The Windows build and the host test never read it.
#pragma once

#if !defined(_WIN32)
#define u_long d2_lua_system_u_long
#define fd_set d2_lua_system_fd_set
#include <sys/types.h>
#include <sys/select.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <atomic>
#include <functional>
#undef u_long
#undef fd_set
#undef FD_SET
#undef FD_CLR
#undef FD_ISSET
#undef FD_ZERO
#undef FD_SETSIZE
#endif
