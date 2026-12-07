// The QServer trace stubs: their own 1.14d object (006be2f0..006be301), between DataArrays and
// QServer. Both are bare RETs, yet QServer's RemoveClient reloads its token argument after each
// call and keeps none in a register across it, which a caller that sees these empty bodies in
// its own unit does not do. On the Mac QSERVER_LOG (002f731d) sits on its own after the
// high-res timer's run, away from QServer at 002f45xx. The name is from the content; no
// __FILE__ names it.

#include "Source/Fog/Src/QServer/QServer.h"
#include "Source/D2Headers/d2_platform.h"

namespace Fog { namespace Src {

// The body here is a bare
// RET (byte c3) - __cdecl, so the caller cleans up. Every call site pushes a tag pointer
// (006cc837, the empty string) followed by a printf-style format and its arguments:
// "[sRemoveClient]  Couldn't remove TCLIENT id = %d" and "...  Couldn't remove TCLIENT %d %s
// from IP-hash" from QServer::RemoveClient, and "GQCS1b nClientId %d does not match
// overlapped ptClient 0x%08X %d" from QServerNT::PumpIoCompletionQueueForWorker. That makes
// this the stubbed-out varargs error-trace hook rather than a generic no-op.
// 006bf750 - also a bare RET, but its single call site in QServerNT::AcceptThreadMain pushes
// nothing - is _NullSub.
void __cdecl _NullSubTrace(const char* szModule, const char* szFormat, ...) {

}

void QSERVER_LOG(char * szModul, char * szFormatString, ...) {

}

}} // namespace Fog::Src
