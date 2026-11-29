// The mod runtime's few calls of the operating system outside Windows (the native macOS build):
// where the mods are, and the Mods screen's restart. Plain C++ over POSIX, in a unit that reads no
// game header (d2_lua_posix.cpp); the Windows build uses the Win32 calls in d2_lua.cpp and
// engine/d2_lua_menu.cpp instead.
#pragma once

#if D2_FEATURE_MODS && !defined(_WIN32)
#include <string>

// The mods directory: $D2_MODS_DIR, else "mods" beside the executable (outside a bundle) or beside
// Diablo II.app, else ~/Library/Application Support/Diablo II/mods. False when none of them is a
// directory; *psTried names what was looked at.
bool D2LuaPosix_ModsDir(std::string* psDir, std::string* psTried);
// Start this executable again with the same arguments, the new process told to wait for this one
// (D2LuaPosix_WaitForPrevious). False when it could not start.
bool D2LuaPosix_Relaunch(void);
// A restart started this process: wait (at most 20 s) until the one that started it has quit.
void D2LuaPosix_WaitForPrevious(void);
#endif
