// Redivivus' own code, not recovered from any Blizzard binary.
//
// The clock as a replay input (ReplayClock.h).
#include "Redivivus/Replay/ReplayClock.h"

#include <thread>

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
        (*gpnMismatches)++;
        return nValue;
    }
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

void StartServing(std::deque<std::pair<uint32_t, uint64_t>> * pQueue, uint32_t * pnMismatches) {
    gpQueue = pQueue;
    gpnMismatches = pnMismatches;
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
}

}  // namespace Clock
}  // namespace Replay
