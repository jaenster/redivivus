// Redivivus' own code, not recovered from any Blizzard binary.
//
// The clock capture of a Windows build built with GCC (mingw-w64), for ReplayClock.cpp.
//
// A Windows build calls kernel32, winmm and the C runtime itself, so there is no clock shim to
// hook as the POSIX build's (Win32PosixClock.h). Instead, while a recording or a replay runs,
// the import address table of the module this code is linked into (the executable, which links
// every game module statically) points the clock imports at functions here: GetTickCount,
// timeGetTime, QueryPerformanceCounter, GetSystemTime, GetLocalTime and _time32, the same clocks
// with the same values (Win32PosixClockId) the POSIX shim hands its hook. Every call the game makes
// to them goes through that table, so the return address is the code that read the clock, as in
// the POSIX build. Off, the table is the loader's: nothing changes.
//
// Which function a return address lies in comes from the executable's COFF symbol table (GCC
// keeps it unless the link strips it), demangled as dladdr's name is on POSIX. A module without
// one (an MSVC build, a stripped link) has no capture: Install() fails and Available() is false.
#pragma once

#include <stdint.h>

#include <string>

namespace Replay {
namespace Clock {
namespace Win32 {

// nClock: a Win32PosixClockId; pCaller: the return address of the clock call.
using HookFn = uint64_t (*)(uint32_t nClock, uint64_t nValue, const void * pCaller);

// Whether the module has a symbol table to tell server code by (loads it on first use).
bool HasSymbols();

// Points the module's clock imports at the hook; false when it has no symbol table.
bool Install(HookFn pfnHook);

// The loader's imports again.
void Uninstall();

// The demangled name of the function p lies in ("" when none), as dladdr and __cxa_demangle give it.
std::string FunctionAt(const void * p);

// The return address one frame above pCaller on this thread's stack (null when not found).
const void * FrameAbove(const void * pCaller);

}  // namespace Win32
}  // namespace Clock
}  // namespace Replay
