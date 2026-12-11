// crashy src/win/Context.cpp: a thread's register context.
// 1.14d 00404660-004046ca; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

bool GetThreadContext(uint32_t dwThreadId, LPCONTEXT pContext) {
    pContext->ContextFlags = 0x1003f;
    DWORD dwCurrentTid = ::GetCurrentThreadId();
    if (dwCurrentTid == dwThreadId) {
      RtlCaptureContext(pContext);
      return true;
    }

    HANDLE hThread = OpenThread(0x4a, 0, dwThreadId);
    if (!hThread) {
      return false;
    }

    /* HANDLE hThread for SuspendThread */ dwCurrentTid = SuspendThread(hThread);
    if (dwCurrentTid == -1) {
      /* HANDLE hObject for CloseHandle */ CloseHandle(hThread);
      return false;
    }

    BOOL bGotContext;
    /* LPCONTEXT lpContext for GetThreadContext */ /* HANDLE hThread for GetThreadContext */ bGotContext = ::GetThreadContext(hThread, pContext);
    /* HANDLE hThread for ResumeThread */ ResumeThread(hThread);
    /* HANDLE hObject for CloseHandle */ CloseHandle(hThread);
    return bGotContext;
}

}}} // namespace Fog::_3rdparty::crashy

#endif
