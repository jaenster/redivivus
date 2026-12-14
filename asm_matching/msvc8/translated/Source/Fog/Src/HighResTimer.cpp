// The high-res timer and the system queries before it: their own 1.14d object
// (00410790..00410b04). The object starts with its own out-of-line copy of time() (00410790),
// so DeleteHighResTimerLock..IsWindowsNT (004107a0..004109cc), which lie between that copy and
// InitHighResTimer, belong to it. InitHighResTimer's assert reports line 60, after
// LogManager.cpp's last asserts at lines 299..371, so a new file starts before it. On the Mac
// the two timer functions, the timer lock's DeleteCriticalSection and the IsWindowsNT stub
// (002f731d) are likewise one run from 002f7257, away from LogManager at 002f02xx. The name is
// from the content; no __FILE__ names it.

#include "Source/Fog/Src/LogManager.h"
#include "Source/Fog/Src/ErrorManager.h"
#include "Source/Fog/Source/SFile.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Fog/Src/LogManager.data.h"

#ifndef RECON_FPTD_pfnGetDiskFreeSpaceEx
#define RECON_FPTD_pfnGetDiskFreeSpaceEx
typedef BOOL (__stdcall *pfnGetDiskFreeSpaceEx)(LPCSTR lpDirectoryName, ULONGLONG * lpFreeBytesAvailableToCaller, ULONGLONG * lpTotalNumberOfBytes, ULONGLONG * lpTotalNumberOfFreeBytes);
#endif

// Atomic64Store and Atomic64Load treat the stamp as one 64-bit word. LOCK CMPXCHG8B takes
// any address; a 64-bit atomic elsewhere (arm64) faults with SIGBUS unless the word is
// 8-aligned, and with external linkage in position-independent code the compiler no
// longer raises the struct's 4-byte alignment on its own.
#if defined(__GNUC__)
__attribute__((aligned(8)))
#endif
D2HighResTimestampStrc gHighResTimerInitTimestamp = D2HighResTimestampStrc(); D2_STATIC_GUARD(gHighResTimerInitTimestamp, "gHighResTimerInitTimestamp");
CRITICAL_SECTION gHighResTimerCS = {0}; D2_STATIC_GUARD(gHighResTimerCS, "gHighResTimerCS");

namespace Fog { namespace Src { namespace LogManager {

// Deletes the high-res timer critical section at 0x0075e880. Takes no arguments: the body pushes that address as a hard-coded constant and ends in a bare RET (a __stdcall with one dword arg would RET 4); the only caller, ExitAtExit at 0x00407f43, pushes nothing.
void DeleteHighResTimerLock() {
    /* LPCRITICAL_SECTION lpCriticalSection for DeleteCriticalSection */ DeleteCriticalSection(&gHighResTimerCS);
}

#if !D2_OS_MAC
// Atomic 64-bit store of *pllValue into *pllTarget: LOCK CMPXCHG8B retried until it succeeds, so the old value is never kept (ECX=target, EDX=value).
// @renamed-from AtomicCompareExchange64 (asm 004107be JNZ loops back to the CMPXCHG8B)
// codegen-chosen: naked hand-written asm on x86 MSVC, like Atomic64Load: InitHighResTimer and
// GetHighResolutionTime keep every argument store only when the body is opaque to them
#if defined(_MSC_VER) && defined(_M_IX86)
__declspec(naked)
#endif
void __fastcall Atomic64Store(int64_t * pllTarget, int64_t * pllValue) {
#if defined(_MSC_VER) && defined(_M_IX86)
    // The original's assembly takes both arguments straight from ECX and EDX.
    __asm {
      push ebx
      push edi
      mov edi, ecx
      mov ebx, [edx]
      mov ecx, [edx + 4]
      mov eax, [edi]
      mov edx, [edi + 4]
    retry:
      lock cmpxchg8b qword ptr [edi]
      jne retry
      pop edi
      pop ebx
      ret
    }
#else
    int64_t llNewValue = *pllValue;
    int64_t llCurrent = *pllTarget;
    while (!D2_AtomicCompareExchange(pllTarget, &llCurrent, llNewValue)) {
    }
#endif
}
#endif

#if !D2_OS_MAC
// Atomic 64-bit read of *pllSource into *pllResult via LOCK CMPXCHG8B: the comparand EDX:EAX is the don't-care ECX:EBX, and either path leaves the current value in EDX:EAX (ECX=result, EDX=source). The EBX half is not a parameter: callers at 00410a1c and 00410a9a set only ECX and EDX.
// @renamed-from AtomicExchange64 (it never changes *pllSource)
// [override: replace]
// codegen-chosen: naked hand-written asm on x86 MSVC, as the original has no frame under /Oy-
#if defined(_MSC_VER) && defined(_M_IX86)
__declspec(naked)
#endif
void __fastcall Atomic64Load(int64_t * pllResult, int64_t * pllSource) {
#if defined(_MSC_VER) && defined(_M_IX86)
    __asm {
      push ebx
      push esi
      mov esi, edx
      mov eax, ebx
      mov edx, ecx
      lock cmpxchg8b qword ptr [esi]
      mov [ecx], eax
      mov [ecx + 4], edx
      pop esi
      pop ebx
      ret
    }
#else
    // Hand-supplied body. Ghidra address 004107d0. ECX = pllResult, EDX = pllSource.
    //
    //   004107d4  MOV EAX,EBX ; 004107d6 MOV EDX,ECX   comparand EDX:EAX = new value ECX:EBX
    //   004107d8  LOCK CMPXCHG8B [ESI]                 ESI = pllSource
    //   004107dc  MOV [ECX],EAX ; 004107de MOV [ECX+4],EDX
    //
    // A compare-exchange whose comparand and new value are the same 64 bits: on a match it
    // writes back what is there, otherwise it loads it, so EDX:EAX is *pllSource either way and
    // the target never changes - an atomic 64-bit read. The comparand (EBX, ECX) is a
    // don't-care; 0 stands in for it, on both sides, so a match still writes back the same value.
    // D2_AtomicCompareExchange is the sequentially consistent compare-exchange (d2_platform.h).
    int64_t llValue = 0;
    D2_AtomicCompareExchange((int64_t*)pllSource, &llValue, (int64_t)0); // 004107d8
    *(int64_t*)pllResult = llValue;                                  // 004107dc / 004107de
#endif
}
#endif

#if defined(_WIN32)
ULONGLONG __stdcall GetFreeDiskSpaceForSavePath() {
    char szSavePath[1024];
    Source::SFile::GetAndCreateSavePath(szSavePath, 0x400);
    HMODULE hModule = LoadLibraryA("kernel32.dll");
    if (hModule) {
      pfnGetDiskFreeSpaceEx npfnGetDiskFreeSpaceEx = (pfnGetDiskFreeSpaceEx)GetProcAddress(hModule, "GetDiskFreeSpaceExA");
      if (npfnGetDiskFreeSpaceEx) {
        ULONGLONG uTotalFreeBytes = 0;
        ULONGLONG uTotalBytes = 0;
        ULONGLONG uFreeBytesAvailable = 0;
        npfnGetDiskFreeSpaceEx(szSavePath, &uFreeBytesAvailable, &uTotalBytes, &uTotalFreeBytes);
        FreeLibrary(hModule);
        return uFreeBytesAvailable;
      }
    }

    for (uint32_t nCharIndex = 0; nCharIndex < sizeof(szSavePath); nCharIndex++) {
      if (szSavePath[nCharIndex] == '\\') {
        szSavePath[nCharIndex + 1] = '\0';
        break;
      }
    }

    DWORD dwSectorsPerCluster = 0;
    DWORD dwBytesPerSector = 0;
    DWORD dwNumberOfFreeClusters = 0;
    DWORD dwTotalNumberOfClusters = 0;
    GetDiskFreeSpaceA(szSavePath, &dwSectorsPerCluster, &dwBytesPerSector, &dwNumberOfFreeClusters, &dwTotalNumberOfClusters);
    return dwNumberOfFreeClusters * dwBytesPerSector * dwSectorsPerCluster;
}
#endif

#if defined(_WIN32)
void GetGlobalMemoryStatus(LPMEMORYSTATUS pMemoryStatus) {
    memset(pMemoryStatus, 0, sizeof(*pMemoryStatus));
    /* LPMEMORYSTATUS lpBuffer for GlobalMemoryStatus */ pMemoryStatus->dwLength = sizeof(*pMemoryStatus);
    GlobalMemoryStatus(pMemoryStatus);
}
#endif

#if defined(_WIN32)
int __stdcall IsWindowsNT() {
    _OSVERSIONINFOA sVersionInfo;
    memset(&sVersionInfo, 0, sizeof(sVersionInfo));
    /* LPOSVERSIONINFOA lpVersionInformation for GetVersionExA */ sVersionInfo.dwOSVersionInfoSize = sizeof(sVersionInfo);
    BOOL bGotVersion = GetVersionExA(&sVersionInfo);
    if (!bGotVersion) {
      return 0;
    }

    return (uint32_t)(sVersionInfo.dwPlatformId == 2);
}
#endif

#if !defined(_WIN32)
// 1.14d mac: 002f731d
// The Mac build has no Windows NT: the check the init code makes (the error manager, the QServer's
// local mode) is this stub, always zero.
int __stdcall IsWindowsNT() {
    return 0;
}
#endif

#if D2_OS_MAC
// 1.14d mac: 002f7257
// The Mac build keeps no atomic 64-bit timestamp: the start time and tick are two plain stores.
void InitHighResTimer() {
    InitializeCriticalSection(&gHighResTimerCS);
    __time32_t nStartSeconds = (__time32_t)time(nullptr);
    gHighResTimerInitTimestamp.dwTick = GetTickCount();
    gHighResTimerInitTimestamp.nSeconds = nStartSeconds;
}
#else
void InitHighResTimer() {
    /* LPCRITICAL_SECTION lpCriticalSection for InitializeCriticalSection */ InitializeCriticalSection(&gHighResTimerCS);
    int64_t qwTestTarget = 0;
    int64_t qwTestValue = (int64_t)0x29aull;
    int64_t qwResult = (int64_t)0xffffffffffffffffull;
    Atomic64Store(&qwTestTarget, &qwTestValue);
    Atomic64Load(&qwResult, &qwTestTarget);
    if (qwResult != 0x29a) {
      ErrorManager::UnrecoverableInternalErrorHalt("", ErrorManager::GetInstructionPointer(), 0x3c);
      exit(-1);
    }

    D2HighResTimestampStrc tInitTimestamp;
    tInitTimestamp.nSeconds = (uint32_t)time(nullptr);
    tInitTimestamp.dwTick = GetTickCount();
    Atomic64Store((int64_t*)&gHighResTimerInitTimestamp, (int64_t*)&tInitTimestamp);
}
#endif

// Returns the current wall-clock second count in EAX: the base seconds plus the ticks elapsed since
// the base, in seconds. Every 30 s it takes a fresh base.
// 1.14d mac: 002f72b8
uint32_t GetHighResolutionTime() {
    D2HighResTimestampStrc tBase;
    DWORD dwNowTick = GetTickCount();
#if D2_OS_MAC
    tBase = gHighResTimerInitTimestamp;
#else
    Atomic64Load((int64_t*)&tBase, (int64_t*)&gHighResTimerInitTimestamp);
#endif
    if (dwNowTick - tBase.dwTick > 30000) {
#if !D2_MAC_CARBON
      int nPriority = GetThreadPriority(GetCurrentThread());
      if (nPriority != THREAD_PRIORITY_ERROR_RETURN) {
        SetThreadPriority(GetCurrentThread(), nPriority);
      }
#endif

      D2HighResTimestampStrc tRefresh;
      tRefresh.nSeconds = (uint32_t)time(nullptr);
      tRefresh.dwTick = GetTickCount();
#if D2_OS_MAC
      gHighResTimerInitTimestamp = tRefresh;
#else
      Atomic64Store((int64_t*)&gHighResTimerInitTimestamp, (int64_t*)&tRefresh);
#endif
    }

    return (dwNowTick - tBase.dwTick) / 1000 + tBase.nSeconds;
}

}}} // namespace Fog::Src::LogManager
