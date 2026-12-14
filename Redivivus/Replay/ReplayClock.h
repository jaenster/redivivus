// Redivivus' own code, not recovered from any Blizzard binary.
//
// The clock as a replay input. A recording logs every clock read the game thread makes, in order;
// a replay serves the logged values back in that order. Only the thread that started the
// recording or the replay is captured: other threads (the QServer accept thread, a host) read the
// real clock.
//
// The capture point is the Win32 clock shim of the POSIX build (Source/StormMac/Win32Posix/
// Win32PosixClock.h): GetTickCount, timeGetTime, QueryPerformanceCounter, GetSystemTime and
// GetLocalTime. A Windows build calls kernel32 itself and Available() is false there; the C
// library's time() is not captured on either.
#pragma once

#include <stdint.h>

#include <deque>
#include <functional>
#include <string>
#include <utility>

namespace Replay {
namespace Clock {

// The build can capture the clock.
bool Available();

using Sink = std::function<void(uint32_t nClock, uint64_t nValue)>;

// Logs each read of the calling thread to sink, and returns the real value.
void StartRecording(Sink fnSink);

// Serves each read of the calling thread from the front of *pQueue. A read whose clock differs
// from the queued one, or a read with the queue empty, gets the real value and counts in
// *pnMismatches; the first one is described in *psFirst (which read, which clock, what the log
// held, and the call stack that asked) when psFirst is given.
void StartServing(std::deque<std::pair<uint32_t, uint64_t>> * pQueue, uint32_t * pnMismatches, std::string * psFirst = nullptr);

void Stop();

}  // namespace Clock
}  // namespace Replay
