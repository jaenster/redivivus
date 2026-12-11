// crashy src/win/BlizzardError.cpp: the process and thread queries of the error path.
// 1.14d 004013a0-00401685, and the static initializer at 006ca6f0; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

uint32_t __stdcall IsDebuggerPresent() {
    BOOL bPresent = ::IsDebuggerPresent();
    return (uint32_t)(bPresent == 1);
}

// @wasnamed TerminateProcess - named after the Win32 API it calls; the body read as infinite recursion.
// @evidence PUSH ECX; CALL GetCurrentProcess [0x006cc13c]; PUSH EAX; CALL TerminateProcess [0x006cc274].
// ECX is pushed as the second stdcall argument, i.e. uExitCode, and is read before ever being written -
// it is an incoming register argument that the old __stdcall/0-parameter prototype made invisible.
// Its single caller, Fog::ErrorManager::DumpLog, sets it at 0040861d with OR ECX,0xffffffff, so the
// process exits with 0xFFFFFFFF. The convention is __fastcall with that argument explicit.
// @abi __fastcall(UINT uExitCode @ECX) -> BOOL.
void __fastcall TerminateProcess(uint32_t uExitCode) {
    /* HANDLE hProcess for TerminateProcess */ ::TerminateProcess(GetCurrentProcess(), uExitCode);
}

// @wasnamed SYSTEM_GetParentProcessId - it does not return a parent PID.
// @evidence The Toolhelp record at EBP-0x230 is PROCESSENTRY32W (dwSize 0x22c = 556, memset of
// 0x228 from +4). The loop stops at the entry whose +8 (th32ProcessID) equals GetCurrentProcessId,
// and 00401459 returns [EBP-0x21c] = record+0x14, which is cntThreads, not th32ParentProcessID
// (+0x18). Fog::Src::ErrorManager::GetParentProcessId @ 00407990 does read +0x18 and keeps its name.
// The offset was only readable once the local was widened to the real struct; before that it was
// six loose dwords with invented names. No callers, so the rename is local.
int __stdcall GetThreadCount() {
    PROCESSENTRY32W processEntry;
    DWORD dwCurrentPid = GetCurrentProcessId();
    HANDLE hSnapshot = (HANDLE)CreateToolhelp32Snapshot(0xf, 0);
    memset(&processEntry.cntUsage, 0, sizeof(processEntry) - offsetof(PROCESSENTRY32W, cntUsage));
    processEntry.dwSize = sizeof(processEntry);
    int bFound = Process32FirstW(hSnapshot, &processEntry);
    while (bFound && processEntry.th32ProcessID != dwCurrentPid) {
      bFound = Process32NextW(hSnapshot, &processEntry);
    }

    /* HANDLE hObject for CloseHandle */ CloseHandle(hSnapshot);
    if (bFound) {
      return processEntry.cntThreads;
    }

    return -1;
}

static uint8_t __stdcall GetStackAddresses(LPCVOID * ppStackBase, LPCVOID pAddress, LPCVOID * ppStackTop) {
    _MEMORY_BASIC_INFORMATION mbi;
    SIZE_T pVqResult = VirtualQuery(pAddress, &mbi, 0x1c);
    if (!(pVqResult && mbi.State == 0x1000 && mbi.Type == 0x20000 && mbi.Protect == 4)) {
      return 0;
    }

    *ppStackTop = (LPCVOID)(mbi.RegionSize + (char*)mbi.BaseAddress);
    if ((LPCVOID)(mbi.RegionSize + (char*)mbi.BaseAddress) <= pAddress) {
      return 0;
    }

    /* SIZE_T dwLength for VirtualQuery */ /* PMEMORY_BASIC_INFORMATION lpBuffer for VirtualQuery */ /* LPCVOID lpAddress for VirtualQuery */ *ppStackBase = mbi.AllocationBase;
    pVqResult = VirtualQuery(mbi.AllocationBase, &mbi, 0x1c);
    if (!(pVqResult && mbi.Type == 0x20000 && mbi.BaseAddress == *ppStackBase)) {
      return 0;
    }

    LPCVOID pvVar1 = (LPCVOID)((char*)*ppStackBase + mbi.RegionSize);
    if (mbi.State == 0x1000) {
      if (pvVar1 == *ppStackTop) {
        *ppStackBase = mbi.AllocationBase;
        return 1;
      }
    } else if (mbi.State == 0x2000 && pvVar1 < *ppStackTop) {
      *ppStackBase = mbi.AllocationBase;
      return 1;
    }

    return 0;
}

// NOTE: Return type changed void→char (1 callers, MEDIUM confidence)
char __stdcall GetThreadStackInfo(int * pStackSize, DWORD dwThreadId, LPCVOID * pnStackTop, LPCVOID * ppEsp) {
    // codegen-chosen: the size first and the top third, the original's parameter order
    CONTEXT ctx;
    HANDLE hThread = (HANDLE)0x0;
    ctx.ContextFlags = 0x10001;
    if (::GetCurrentThreadId() == dwThreadId) {
      RtlCaptureContext(&ctx);
    } else {
      hThread = OpenThread(0x4a, 0, dwThreadId);
      if (!hThread) {
        return '\0';
      }
      if (SuspendThread(hThread) == (DWORD)-1) {
        return '\0';
      }
      if (!::GetThreadContext(hThread, &ctx)) {
        ResumeThread(hThread);
        CloseHandle(hThread);
        return '\0';
      }
    }

    *ppEsp = (LPCVOID)D2_CONTEXT_FIELD(ctx, Esp);
    LPCVOID pStackBase;
    LPCVOID pStackTop;
    const uint8_t bResult = GetStackAddresses(&pStackBase, (LPCVOID)D2_CONTEXT_FIELD(ctx, Esp), &pStackTop);
    if (bResult) {
      *pnStackTop = pStackTop;
      *pStackSize = (int)((intptr_t)pStackTop - (intptr_t)pStackBase);
    }
    if (hThread) {
      ResumeThread(hThread);
      CloseHandle(hThread);
    }

    return bResult;
}

static bool __stdcall GetThreadName(int32_t wThreadId, char * pBuffer) {
    if (dwCurrentThreadId == wThreadId) {
      strncpy_s(pBuffer, 0x80, "Main Thread", -1);
    } else {
      *pBuffer = '\0';
    }

    return true;
}

// The id of the thread StaticInitS_mainThread recorded as the main thread. Unreferenced in 1.14d.
DWORD __stdcall GetMainThreadId() {
    return dwCurrentThreadId;
}

// JMP thunk
DWORD __stdcall GetCurrentThreadId() {
    return ::GetCurrentThreadId();
}

void __stdcall StaticInitS_mainThread() {
    dwCurrentThreadId = ::GetCurrentThreadId();
}

static void * keep_00401640 = (0 ? (GetThreadName(*(int32_t *)0, *(char * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy

#endif
