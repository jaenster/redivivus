// crashy src/win/StackTrace.cpp: the EBP-chain stack walk.
// 1.14d 00405060-00405236; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

// Unwinds stack frames for crash dumps. Walks EBP chain up to 128 frames, validates stack pointers, skips first N frames. Captures EIP, ESP, EBP for each frame. Handles current thread or remote thread via OpenThread/SuspendThread.
int __stdcall StackTrace(CONTEXT * pContext, DWORD dwThreadId, D2CrashFrameStrc * pFrameArray, uint32_t nSkipFrames) {
    // codegen-chosen: an output cursor copy, the frame limit in a variable and the frame count started
    // after the context is taken
    D2CrashFrameStrc* pOut = pFrameArray;
    uint32_t nMaxFrames = 0x80;
    CONTEXT tContext;
    HANDLE hThread = NULL;
    if (pContext) {
      tContext = *pContext;
    } else {
      if (::GetCurrentThreadId() == dwThreadId) {
        tContext.ContextFlags = FOG_CONTEXT_CONTROL;
        RtlCaptureContext(&tContext);
      } else {
        tContext.ContextFlags = FOG_CONTEXT_CONTROL;
        hThread = OpenThread(0x4a, FALSE, dwThreadId);
        if (!hThread) {
          return 0;
        }
        if (SuspendThread(hThread) == (DWORD)-1) {
          return 0;
        }
        if (!::GetThreadContext(hThread, &tContext)) {
          ResumeThread(hThread);
          CloseHandle(hThread);
          return 0;
        }
      }
    }

    uint32_t nFrames = 0;
    uintptr_t nEip = D2_CONTEXT_FIELD(tContext, Eip);
    uintptr_t nEbp = D2_CONTEXT_FIELD(tContext, Ebp);
    uintptr_t nEsp = D2_CONTEXT_FIELD(tContext, Esp);
    int nStackSize;
    LPCVOID pStackTop;
    LPCVOID pStackEsp;
    if (!GetThreadStackInfo(&nStackSize, dwThreadId, &pStackTop, &pStackEsp)) {
      if (hThread) {
        ResumeThread(hThread);
        CloseHandle(hThread);
      }
      return 0;
    }

    // A frame chain read from a foreign stack can point anywhere: a fault ends the walk.
    D2_SEH_TRY
      for (uint32_t nWalk = 0; nWalk < nMaxFrames; nWalk++) {
        if (nWalk >= nSkipFrames) {
          pOut[nFrames].dwReturnAddr = nEip;
          pOut[nFrames].dw08 = nEsp;
          pOut[nFrames].dw04 = nEbp;
          nFrames++;
          if (nFrames >= nMaxFrames) {
            break;
          }
        }
        if (nEbp <= nEsp || (LPCVOID)(nEbp + 2 * sizeof(uintptr_t)) > pStackTop) {
          break;
        }
        uintptr_t nNextEbp = *(uintptr_t*)nEbp;
        if ((nNextEbp & 3) != 0 || nNextEbp <= nEbp) {
          break;
        }
        nEip = *(uintptr_t*)(nEbp + sizeof(uintptr_t));
        nEsp = nEbp + sizeof(uintptr_t);
        nEbp = nNextEbp;
      }
    D2_SEH_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    D2_SEH_END

    if (hThread) {
      ResumeThread(hThread);
      CloseHandle(hThread);
    }
    return nFrames;
}

}}} // namespace Fog::_3rdparty::crashy

#endif
