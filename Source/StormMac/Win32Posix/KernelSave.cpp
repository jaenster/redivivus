// Win32Posix: the save request (Win32PosixKernel.h) - raised by whoever knows the process may
// end soon (UserSuspend.cpp), taken by the game server's next frame.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <atomic>

#include "Source/StormMac/Win32Posix/Win32PosixKernelPriv.h"

static std::atomic<bool> s_bSaveRequested;

void Win32Posix_RequestSave(void) {
    s_bSaveRequested = true;
}

BOOL Win32Posix_SaveRequested(void) {
    return s_bSaveRequested;
}

BOOL Win32Posix_TakeSaveRequest(void) {
    return s_bSaveRequested.exchange(false);
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
