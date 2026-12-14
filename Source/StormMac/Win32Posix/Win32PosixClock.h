// Win32Posix: a hook on the clocks, for a recorder or a replay (Redivivus/Replay).
//
// Null by default, and then every clock reads the system as before. When set, each read of
// GetTickCount, timeGetTime, QueryPerformanceCounter, GetSystemTime, GetLocalTime and the C
// library's 32-bit time (_time32, d2_platform.h) hands the hook the clock, the value just read and
// the return address of the call (the code that read the clock), and returns what the hook gives
// back: a recorder logs the value and returns it, a replay returns the logged one. The value is the
// function's own unit: milliseconds for the tick counts, counter ticks (10 MHz) for the performance
// counter, FILETIME units (100 ns from 1601-01-01 UTC) of the real-time clock for the two
// SYSTEMTIME reads, before the local-time conversion, and seconds for _time32.
#pragma once

#include <stdint.h>

enum Win32PosixClockId : uint32_t {
    kWin32PosixClockGetTickCount = 1,
    kWin32PosixClockTimeGetTime = 2,
    kWin32PosixClockQueryPerformanceCounter = 3,
    kWin32PosixClockGetSystemTime = 5,
    kWin32PosixClockGetLocalTime = 6,
    kWin32PosixClockTime32 = 7,
};

typedef uint64_t (*Win32PosixClockHook)(uint32_t nClock, uint64_t nValue, const void * pCaller);

extern "C" Win32PosixClockHook gpfnWin32PosixClockHook;
