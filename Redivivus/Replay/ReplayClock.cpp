// Redivivus' own code, not recovered from any Blizzard binary.
//
// The clock as a replay input (ReplayClock.h).
#include "Redivivus/Replay/ReplayClock.h"

#include <stdio.h>

#include <thread>

#if !defined(_WIN32)
#include <execinfo.h>
#include <stdlib.h>
#endif

#include "Source/D2Headers/D2Arch.h"

#if !defined(_WIN32) && D2_BACKEND_POSIX
#include "Source/StormMac/Win32Posix/Win32PosixClock.h"
#define REPLAY_CLOCK_HOOK 1
#else
#define REPLAY_CLOCK_HOOK 0
#endif

namespace Replay {
namespace Clock {

namespace {

enum class Mode { Off, Recording, Serving };

Mode geMode = Mode::Off;
std::thread::id gtThread;
Sink gfnSink;
std::deque<std::pair<uint32_t, uint64_t>> * gpQueue = nullptr;
uint32_t * gpnMismatches = nullptr;
std::string * gpsFirst = nullptr;
uint32_t gnServed = 0;

// By Win32PosixClockId (1, 2, 3, 5, 6).
const char * ClockName(uint32_t n) {
    static const char * const a[] = {nullptr, "GetTickCount", "timeGetTime", "QueryPerformanceCounter", nullptr, "GetSystemTime", "GetLocalTime"};
    return n < sizeof(a) / sizeof(a[0]) && a[n] ? a[n] : "clock";
}

void DescribeFirst(uint32_t nClock) {
    if (!gpsFirst || !gpsFirst->empty()) {
        return;
    }
    char sz[256];
    if (gpQueue->empty()) {
        snprintf(sz, sizeof(sz), "clock read %u (%s, clock %u) asked for more clock reads than the recording holds here", gnServed + 1, ClockName(nClock), nClock);
    } else {
        snprintf(sz, sizeof(sz), "clock read %u (%s, clock %u) where the recording holds %s (clock %u)", gnServed + 1, ClockName(nClock), nClock,
            ClockName(gpQueue->front().first), gpQueue->front().first);
    }
    *gpsFirst = sz;
#if !defined(_WIN32)
    void * a[12];
    const int n = backtrace(a, 12);
    char ** pp = backtrace_symbols(a, n);
    if (pp) {
        *gpsFirst += "; asked from:";
        for (int i = 2; i < n; i++) {
            *gpsFirst += "\n    ";
            *gpsFirst += pp[i];
        }
        free(pp);
    }
#endif
}

#if REPLAY_CLOCK_HOOK
uint64_t Hook(uint32_t nClock, uint64_t nValue) {
    if (geMode == Mode::Off || std::this_thread::get_id() != gtThread) {
        return nValue;
    }
    if (geMode == Mode::Recording) {
        gfnSink(nClock, nValue);
        return nValue;
    }
    if (gpQueue->empty() || gpQueue->front().first != nClock) {
        DescribeFirst(nClock);
        (*gpnMismatches)++;
        return nValue;
    }
    gnServed++;
    const uint64_t v = gpQueue->front().second;
    gpQueue->pop_front();
    return v;
}
#endif

}  // namespace

bool Available() {
    return REPLAY_CLOCK_HOOK != 0;
}

void StartRecording(Sink fnSink) {
    gfnSink = std::move(fnSink);
    gtThread = std::this_thread::get_id();
    geMode = Mode::Recording;
#if REPLAY_CLOCK_HOOK
    gpfnWin32PosixClockHook = Hook;
#endif
}

void StartServing(std::deque<std::pair<uint32_t, uint64_t>> * pQueue, uint32_t * pnMismatches, std::string * psFirst) {
    gpQueue = pQueue;
    gpnMismatches = pnMismatches;
    gpsFirst = psFirst;
    gnServed = 0;
    gtThread = std::this_thread::get_id();
    geMode = Mode::Serving;
#if REPLAY_CLOCK_HOOK
    gpfnWin32PosixClockHook = Hook;
#endif
}

void Stop() {
#if REPLAY_CLOCK_HOOK
    gpfnWin32PosixClockHook = nullptr;
#endif
    geMode = Mode::Off;
    gfnSink = nullptr;
    gpQueue = nullptr;
    gpnMismatches = nullptr;
    gpsFirst = nullptr;
}

}  // namespace Clock
}  // namespace Replay
