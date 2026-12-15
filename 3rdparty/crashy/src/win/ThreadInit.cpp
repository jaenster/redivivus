// Record the main thread before the game starts (006ca6f0).
// This is the first function after the exception handlers in the startup
// code. VC8 needs an ordinary object to put it with the other initializers.

#include "3rdparty/crashy/src/win/WinUtils.h"

#if defined(_WIN32)
namespace crashy {

void __stdcall StaticInitS_mainThread() {
    dwCurrentThreadId = ::GetCurrentThreadId();
}

} // namespace crashy
#endif
