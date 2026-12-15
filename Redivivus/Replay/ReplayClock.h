// Redivivus' own code, not recovered from any Blizzard binary.
//
// The clock as a replay input. A recording logs every clock read the game thread makes, in order;
// a replay serves the logged values back in that order. Only the thread that started the
// recording or the replay is captured: other threads (the QServer accept thread, a host) read the
// real clock.
//
// The capture point is the Win32 clock shim of the POSIX build (Source/StormMac/Win32Posix/
// Win32PosixClock.h): GetTickCount, timeGetTime, QueryPerformanceCounter, GetSystemTime,
// GetLocalTime and _time32. A Windows build built with GCC calls kernel32 itself; there the same
// clocks are taken from the executable's import table while a recording or a replay runs
// (ReplayClockWin32.h), and the functions are named by its COFF symbol table. Without one (MSVC, a
// stripped link) Available() is false.
//
// Only the reads of server code are captured, by the code that made the read, the rule the 1.14d
// recorder (Charon, redivivus_recorder.h) logs Game.exe by, so a log from either replays here:
//   - a read made by a function of D2Game or D2Common (the namespace of the function the return
//     address lies in), except the two loop drivers SrvProcessAllGames and
//     QServerDispatchAndCleanup: their reads gate frames and throttle the flush, which a replay
//     does not run (each logged frame is one that ran);
//   - a read made by Fog's GetHighResolutionTime (the seconds clock: GetTickCount, and _time32
//     every 30 s) when its caller is such a function;
//   - a read the host makes on the game's behalf through TickCount() below.
// Every other read (Storm's file requests, Fog's logs and pools, D2Net's queues, the harness)
// reads the real clock in a recording and in a replay alike.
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

// GetTickCount read by the host for the game, captured and served like the game's own reads: a
// harness standing in for what a client's packets would set (D2ClientStrc.dwTimeOut).
uint32_t TickCount();

// Whether a read by the code at pCaller (a return address) is captured, by the rule above;
// pNext is the frame above it, for a read made inside GetHighResolutionTime. For the tests.
bool Captures(const void * pCaller, const void * pNext);

}  // namespace Clock
}  // namespace Replay
