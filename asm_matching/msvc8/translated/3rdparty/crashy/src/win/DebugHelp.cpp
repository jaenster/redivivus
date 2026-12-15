// crashy src/win/DebugHelp.cpp: the dbghelp wrappers (NDebugHelp) and the minidump writer.
// Debugger query (004013a0), lock and dbghelp calls (00401a40-00402b55)
// and their exception handlers (006ca570-006ca6ea).

#include "3rdparty/crashy/src/win/WinUtils.h"
#include "3rdparty/crashy/src/win/DbgHelpLock.h"

// Three pointers that no code reads, in front of the process handle (0074c6e4-0074c6ef): the error
// reporter's check host and the minidump thread's name and file stem.
const char* gszInternalCheckHost = "internalcheck.corp.blizzard.net"; D2_GLOBAL_GUARD(gszInternalCheckHost, "gszInternalCheckHost");
const char* gszMiniDumpThreadName = "MiniDump Thread"; D2_GLOBAL_GUARD(gszMiniDumpThreadName, "gszMiniDumpThreadName");
const char* gszMiniDumpName = "MiniDump"; D2_GLOBAL_GUARD(gszMiniDumpName, "gszMiniDumpName");

#if defined(_WIN32)

HANDLE ghCurrentProcessHandle = INVALID_HANDLE_VALUE; D2_GLOBAL_GUARD(ghCurrentProcessHandle, "ghCurrentProcessHandle");

#endif

pfnSymGetModuleInfo64 pSymGetModuleInfo64 = (pfnSymGetModuleInfo64)0; D2_GLOBAL_GUARD(pSymGetModuleInfo64, "pSymGetModuleInfo64");

pfnSymGetSymFromAddr64 pSymGetSymFromAddr64 = (pfnSymGetSymFromAddr64)0; D2_GLOBAL_GUARD(pSymGetSymFromAddr64, "pSymGetSymFromAddr64");

static pfnSymSetSearchPath pSymSetSearchPath = (pfnSymSetSearchPath)0; D2_STATIC_GUARD(pSymSetSearchPath, "pSymSetSearchPath");

static pfnSymUnloadModule64 pSymUnloadModule64 = (pfnSymUnloadModule64)0; D2_STATIC_GUARD(pSymUnloadModule64, "pSymUnloadModule64");

static pfnSymFunctionTableAccess64 pSymFunctionTableAccess64 = (pfnSymFunctionTableAccess64)0; D2_STATIC_GUARD(pSymFunctionTableAccess64, "pSymFunctionTableAccess64");

static pfnSymGetModuleBase64 pSymGetModuleBase64 = (pfnSymGetModuleBase64)0; D2_STATIC_GUARD(pSymGetModuleBase64, "pSymGetModuleBase64");

static pfnStackWalk64 pStackWalk64 = (pfnStackWalk64)0; D2_STATIC_GUARD(pStackWalk64, "pStackWalk64");

static pfnEnumerateLoadedModules64 pEnumerateLoadedModules64 = (pfnEnumerateLoadedModules64)0; D2_STATIC_GUARD(pEnumerateLoadedModules64, "pEnumerateLoadedModules64");

static pfnSymInitialize pSymInitializeApi = (pfnSymInitialize)0; D2_STATIC_GUARD(pSymInitializeApi, "pSymInitializeApi");

static pfnSymGetOptions pSymGetOptionsApi = (pfnSymGetOptions)0; D2_STATIC_GUARD(pSymGetOptionsApi, "pSymGetOptionsApi");

uint8_t bDebugSymbolsInitialized = 0; D2_GLOBAL_GUARD(bDebugSymbolsInitialized, "bDebugSymbolsInitialized");

static uint8_t bEnableCrashDumps = 0; D2_STATIC_GUARD(bEnableCrashDumps, "bEnableCrashDumps");

static pfnSymSetOptions pSymSetOptionsApi = (pfnSymSetOptions)0; D2_STATIC_GUARD(pSymSetOptionsApi, "pSymSetOptionsApi");

static pfnSymCleanup pSymCleanupApi = (pfnSymCleanup)0; D2_STATIC_GUARD(pSymCleanupApi, "pSymCleanupApi");

static HANDLE hCrashDumpCompleteEvent = 0; D2_STATIC_GUARD(hCrashDumpCompleteEvent, "hCrashDumpCompleteEvent");

static HANDLE hCrashDumpRequestEvent = 0; D2_STATIC_GUARD(hCrashDumpRequestEvent, "hCrashDumpRequestEvent");

static _RTL_CRITICAL_SECTION gMiniDumpCritSect = {0}; D2_STATIC_GUARD(gMiniDumpCritSect, "gMiniDumpCritSect");

static pfnSymLoadModule64 pSymLoadModule64 = (pfnSymLoadModule64)0; D2_STATIC_GUARD(pSymLoadModule64, "pSymLoadModule64");

static pfnMiniDumpWriteDump pMiniDumpWriteDumpApi = (pfnMiniDumpWriteDump)0; D2_STATIC_GUARD(pMiniDumpWriteDumpApi, "pMiniDumpWriteDumpApi");

D2CrashDumpRequestStrc * pCrashDumpInfo = 0; D2_GLOBAL_GUARD(pCrashDumpInfo, "pCrashDumpInfo");

pfnSymGetLineFromAddr64 pSymGetLineFromAddr64 = (pfnSymGetLineFromAddr64)0; D2_GLOBAL_GUARD(pSymGetLineFromAddr64, "pSymGetLineFromAddr64");

static pfnSymFindFileInPath pSymFindFileInPath = (pfnSymFindFileInPath)0; D2_STATIC_GUARD(pSymFindFileInPath, "pSymFindFileInPath");

_RTL_CRITICAL_SECTION gDbgHelpCritSect = {0}; D2_GLOBAL_GUARD(gDbgHelpCritSect, "gDbgHelpCritSect");

char szCustomSymbolSearchPath[32768] = {0}; D2_GLOBAL_GUARD(szCustomSymbolSearchPath, "szCustomSymbolSearchPath");

// The crash-dump request thread NDebugHelp::Initialize starts and NDebugHelp::Terminate joins.
static HANDLE hDebugThread; D2_STATIC_GUARD_BSS(hDebugThread, "hDebugThread");

static DWORD dwDebugThreadId; D2_STATIC_GUARD_BSS(dwDebugThreadId, "dwDebugThreadId");

#if defined(_WIN32)
namespace crashy {

D2_INLINE uint32_t __stdcall IsDebuggerPresent() {
    return ::IsDebuggerPresent() == 1;
}

} // namespace crashy

// 00401a30 is not a crashy function: it is <string.h>'s inline C++ overload
// strrchr(char *, int), the COMDAT every object that calls strrchr on a char * emits.
// crashy is built /GL, and link.exe takes the copy of an ordinary object over the code
// generator's, so the image holds the plain overload with its frame and tail jump.
// 00401a40 and 00401a60 are CDbgHelpLock's constructor and destructor (src/win/DbgHelpLock.h).

namespace crashy { namespace NDebugHelp {

void __stdcall DebuggerSetThreadName() {
    void* pSavedEsp;
    if (crashy::IsDebuggerPresent()) {
      THREADNAME_INFO tThreadNameInfo;
      tThreadNameInfo.dwType = 0x1000;
      tThreadNameInfo.szName = "MiniDump Thread";
      tThreadNameInfo.dwThreadID = -1;
      tThreadNameInfo.dwFlags = 0;
      // __try / __except (EXCEPTION_CONTINUE_EXECUTION): scope table 00702290, filter 00401adf; the handler 00401ae3 resumes at 00401ae6, after the __try
      D2_SEH_TRY
        /* ULONG_PTR * lpArguments for RaiseException */ /* DWORD nNumberOfArguments for RaiseException */ /* DWORD dwExceptionFlags for RaiseException */ /* DWORD dwExceptionCode for RaiseException */ ::RaiseException(0x406d1388, 0, 4, (ULONG_PTR*)&tThreadNameInfo.dwType);
      D2_SEH_EXCEPT(EXCEPTION_CONTINUE_EXECUTION)
      D2_SEH_END
    }
}

// Loads dbghelp.dll once and resolves its 64-bit symbol APIs into globals. Returns true when the library is (already) loaded and every API resolved, in AL.
bool __stdcall LoadLibrary() {
    // Static local variables (originally global data)
    static pfnSymEnumerateModules64 pSymEnumerateModules64; D2_STATIC_GUARD_BSS(pSymEnumerateModules64, "Fog::Debug::LoadLibrary::pSymEnumerateModules64");

    if (Fog::Debug::hDbgHelpDll) {
      return true;
    }

    HMODULE hModule = LoadLibraryW(L"DbgHelp.dll");
    if (!hModule) {
      return false;
    }

    pEnumerateLoadedModules64 = (pfnEnumerateLoadedModules64)GetProcAddress(hModule, "EnumerateLoadedModules64");
    if (!pEnumerateLoadedModules64) {
      CloseHandle(hModule);
      return false;
    }

    pStackWalk64 = (pfnStackWalk64)GetProcAddress(hModule, "StackWalk64");
    if (!pStackWalk64) {
      CloseHandle(hModule);
      return false;
    }

    pSymFunctionTableAccess64 = (pfnSymFunctionTableAccess64)GetProcAddress(hModule, "SymFunctionTableAccess64");
    if (!pSymFunctionTableAccess64) {
      CloseHandle(hModule);
      return false;
    }

    pSymGetLineFromAddr64 = (pfnSymGetLineFromAddr64)GetProcAddress(hModule, "SymGetLineFromAddr64");
    if (!pSymGetLineFromAddr64) {
      CloseHandle(hModule);
      return false;
    }

    pSymGetModuleBase64 = (pfnSymGetModuleBase64)GetProcAddress(hModule, "SymGetModuleBase64");
    if (!pSymGetModuleBase64) {
      CloseHandle(hModule);
      return false;
    }

    pSymGetModuleInfo64 = (pfnSymGetModuleInfo64)GetProcAddress(hModule, "SymGetModuleInfo64");
    if (!pSymGetModuleInfo64) {
      CloseHandle(hModule);
      return false;
    }

    pSymGetOptionsApi = (pfnSymGetOptions)GetProcAddress(hModule, "SymGetOptions");
    if (!pSymGetOptionsApi) {
      CloseHandle(hModule);
      return false;
    }

    pSymGetSymFromAddr64 = (pfnSymGetSymFromAddr64)GetProcAddress(hModule, "SymGetSymFromAddr64");
    if (!pSymGetSymFromAddr64) {
      CloseHandle(hModule);
      return false;
    }

    pSymInitializeApi = (pfnSymInitialize)GetProcAddress(hModule, "SymInitialize");
    if (!pSymInitializeApi) {
      CloseHandle(hModule);
      return false;
    }

    pSymCleanupApi = (pfnSymCleanup)GetProcAddress(hModule, "SymCleanup");
    if (!pSymCleanupApi) {
      CloseHandle(hModule);
      return false;
    }

    pSymSetOptionsApi = (pfnSymSetOptions)GetProcAddress(hModule, "SymSetOptions");
    if (!pSymSetOptionsApi) {
      CloseHandle(hModule);
      return false;
    }

    pSymEnumerateModules64 = (pfnSymEnumerateModules64)GetProcAddress(hModule, "SymEnumerateModules64");
    if (!pSymEnumerateModules64) {
      CloseHandle(hModule);
      return false;
    }

    pSymSetSearchPath = (pfnSymSetSearchPath)GetProcAddress(hModule, "SymSetSearchPath");
    if (!pSymSetSearchPath) {
      CloseHandle(hModule);
      return false;
    }

    pSymFindFileInPath = (pfnSymFindFileInPath)GetProcAddress(hModule, "SymFindFileInPath");
    if (!pSymFindFileInPath) {
      CloseHandle(hModule);
      return false;
    }

    pSymLoadModule64 = (pfnSymLoadModule64)GetProcAddress(hModule, "SymLoadModule64");
    if (!pSymLoadModule64) {
      CloseHandle(hModule);
      return false;
    }

    pSymUnloadModule64 = (pfnSymUnloadModule64)GetProcAddress(hModule, "SymUnloadModule64");
    if (!pSymUnloadModule64) {
      CloseHandle(hModule);
      return false;
    }

    pMiniDumpWriteDumpApi = (pfnMiniDumpWriteDump)GetProcAddress(hModule, "MiniDumpWriteDump");
    Fog::Debug::hDbgHelpDll = hModule;
    return true;
}

}} // namespace crashy::NDebugHelp

#endif

namespace crashy { namespace NDebugHelp {

void __stdcall UnloadLibrary() {
    if (!(bDebugSymbolsInitialized != '\0' && Fog::Debug::hDbgHelpDll)) {
      return;
    }

    FreeLibrary(Fog::Debug::hDbgHelpDll);
    Fog::Debug::hDbgHelpDll = (HMODULE)0x0;
}

}} // namespace crashy::NDebugHelp

#if defined(_WIN32)
namespace crashy { namespace NDebugHelp {

bool __stdcall LoadSymbols() {
    DWORD dwOptions;
    char szSymbolPath[32768];
    if (bDebugSymbolsInitialized) {
      return true;
    }
    if (!Fog::Debug::hDbgHelpDll) {
      return false;
    }
    if (!pSymSetOptionsApi) {
      return false;
    }
    if (!pSymInitializeApi) {
      return false;
    }

    dwOptions = (*pSymGetOptionsApi)();
    (*pSymSetOptionsApi)(dwOptions | 0x214);
    if (szCustomSymbolSearchPath[0] == '\0') {
      GetModuleFileNameA(nullptr, szSymbolPath, sizeof(szSymbolPath));
      szSymbolPath[0x7fff] = '\0';
      char* pLastBackslash = strrchr(szSymbolPath, '\\');
      if (pLastBackslash) {
        *pLastBackslash = '\0';
      }
    } else {
      strncpy_s(szSymbolPath, 0x8000, szCustomSymbolSearchPath, -1);
    }
    if (ghCurrentProcessHandle == (HANDLE)-1) {
      ghCurrentProcessHandle = GetCurrentProcess();
    }

    if (!(*pSymInitializeApi)(ghCurrentProcessHandle, szSymbolPath, GetProcessId(ghCurrentProcessHandle) ? 1 : 0)) {
      return false;
    }

    bDebugSymbolsInitialized = 1;
    return true;
}

void __stdcall UnloadSymbols() {
    if (bDebugSymbolsInitialized == '\0') {
      return;
    }

    (*pSymCleanupApi)(ghCurrentProcessHandle);
    bDebugSymbolsInitialized = '\0';
}

}} // namespace crashy::NDebugHelp

#endif

#if defined(_WIN32)
// GetAddressSymbol checks and calls the same dbghelp function and both lock operations
// refer to gDbgHelpCritSect. VC8 gives the lookup its original registers only when the
// call and the lock entry each have a second name.
#if defined(_MSC_VER) && _MSC_VER < 1800
extern pfnSymGetModuleInfo64 pStackTraceGetModuleInfoCall;
#pragma comment(linker, "/alternatename:?pStackTraceGetModuleInfoCall@@3P6GHPAX_KPAUIMAGEHLP_MODULE64@@@ZA=?pSymGetModuleInfo64@@3P6GHPAX_KPAUIMAGEHLP_MODULE64@@@ZA")
extern _RTL_CRITICAL_SECTION lpStackTraceLockEnter;
#pragma comment(linker, "/alternatename:?lpStackTraceLockEnter@@3U_RTL_CRITICAL_SECTION@@A=?gDbgHelpCritSect@@3U_RTL_CRITICAL_SECTION@@A")
#else
static pfnSymGetModuleInfo64 & pStackTraceGetModuleInfoCall = pSymGetModuleInfo64;
static _RTL_CRITICAL_SECTION & lpStackTraceLockEnter = gDbgHelpCritSect;
#endif

namespace crashy { namespace NDebugHelp {

// codegen-chosen: the name second and the base third, the parameter order of the original's caller
bool __stdcall GetAddressModule(uintptr_t dwQueryAddr, char * szModuleName, uintptr_t * pdwModuleBase) {
    szModuleName[0] = '\0';
    *pdwModuleBase = 0;
    CDbgHelpLock tLock;
    if (!Fog::Debug::hDbgHelpDll && !LoadLibrary()) {
      return false;
    }
    if (!bDebugSymbolsInitialized && !LoadSymbols()) {
      return false;
    }
    if (pSymGetModuleInfo64) {
      IMAGEHLP_MODULE64 sModuleInfo;
      memset(&sModuleInfo, 0, sizeof(sModuleInfo));
      sModuleInfo.SizeOfStruct = sizeof(sModuleInfo);
      if ((*pSymGetModuleInfo64)(ghCurrentProcessHandle, dwQueryAddr, &sModuleInfo)) {
        if (GetModuleHandleA(sModuleInfo.LoadedImageName)) {
          *pdwModuleBase = (uintptr_t)sModuleInfo.BaseOfImage;
        }
        strncpy_s(szModuleName, 0x100, sModuleInfo.ImageName, -1);
        return true;
      }
    }
    return false;
}

// codegen-chosen: the lock entered through its second name and the module info read through its
// second name, which give this function the original's registers
bool __stdcall GetAddressSymbol(char * szSymbolName, DWORD_PTR dwQueryAddr, uint32_t * pdwSymDisplacement) {
    szSymbolName[0] = '\0';
    *pdwSymDisplacement = 0;
    CDbgHelpLock tLock(&lpStackTraceLockEnter);
    if (!Fog::Debug::hDbgHelpDll && !LoadLibrary()) {
      return false;
    }
    if (!bDebugSymbolsInitialized && !LoadSymbols()) {
      return false;
    }
    if (pSymGetSymFromAddr64) {
      D2ImagehlpSymbol64BufStrc sSymbol;
      memset(&sSymbol, 0, sizeof(sSymbol));
      sSymbol.SizeOfStruct = 0x20;
      sSymbol.Address = dwQueryAddr;
      sSymbol.MaxNameLength = 0x400;
      uint64_t qwDisplacement = 0;
      if ((*pSymGetSymFromAddr64)(ghCurrentProcessHandle, dwQueryAddr, &qwDisplacement, &sSymbol)) {
        if (pSymGetModuleInfo64) {
          IMAGEHLP_MODULE64 moduleInfo;
          memset(&moduleInfo, 0, sizeof(moduleInfo));
          moduleInfo.SizeOfStruct = sizeof(moduleInfo);
          if ((*pStackTraceGetModuleInfoCall)(ghCurrentProcessHandle, dwQueryAddr, &moduleInfo)
              && moduleInfo.SymType && moduleInfo.SymType != 4 && moduleInfo.SymType != 5) {
            strncpy_s(szSymbolName, 0x200, sSymbol.Name, -1);
            *pdwSymDisplacement = (uint32_t)qwDisplacement;
            return true;
          }
        }
      }
    }
    return false;
}

bool __stdcall GetAddressFileAndLine(uintptr_t dwQueryAddr, char * szFileName, uint32_t * pdwLineNumber) {
    DWORD dwDisplacement;
    szFileName[0] = '\0';
    *pdwLineNumber = 0;
    CDbgHelpLock tLock;
    if (!Fog::Debug::hDbgHelpDll && !LoadLibrary()) {
      return false;
    }
    if (!bDebugSymbolsInitialized && !LoadSymbols()) {
      return false;
    }
    if (pSymGetLineFromAddr64) {
      IMAGEHLP_LINE64 sLineInfo;
      memset(&sLineInfo, 0, sizeof(sLineInfo));
      sLineInfo.SizeOfStruct = sizeof(sLineInfo);
      if ((*pSymGetLineFromAddr64)(ghCurrentProcessHandle, dwQueryAddr, &dwDisplacement, &sLineInfo)) {
        strncpy_s(szFileName, 0x100, sLineInfo.FileName, -1);
        *pdwLineNumber = sLineInfo.LineNumber;
        return true;
      }
    }
    return false;
}

bool __stdcall EnumerateModules(void * pfnModuleCallback, void * pUserContext) {
    CDbgHelpLock tLock;
    if (!Fog::Debug::hDbgHelpDll && !LoadLibrary()) {
      return false;
    }
    if (!pEnumerateLoadedModules64) {
      return false;
    }

    return (*pEnumerateLoadedModules64)(ghCurrentProcessHandle, pfnModuleCallback, pUserContext) != 0;
}

BOOL __fastcall SymSetSearchPath(char * szSearchPath) {
    bool bVar1;
    CDbgHelpLock tLock;
    strncpy_s(szCustomSymbolSearchPath, 0x8000, szSearchPath, -1);
    if (bDebugSymbolsInitialized == '\0') {
      return TRUE;
    }
    if (!Fog::Debug::hDbgHelpDll) {
      bVar1 = LoadLibrary();
      if (!bVar1) {
        return FALSE;
      }
    }
    if (bDebugSymbolsInitialized == '\0') {
      bVar1 = LoadSymbols();
      if (!bVar1) {
        return FALSE;
      }
    }
    if (pSymSetSearchPath) {
      return (*pSymSetSearchPath)(ghCurrentProcessHandle, szSearchPath);
    }

    return FALSE;
}

}} // namespace crashy::NDebugHelp

#endif

namespace crashy { namespace NDebugHelp {

// The default SymFindFileInPath callback: no file is ever accepted.
BOOL __stdcall SymFindFileInPathProc(char * szFileName, void * pContext) {
    return 0;
}

}} // namespace crashy::NDebugHelp

#if defined(_WIN32)
namespace crashy { namespace NDebugHelp {

int __fastcall SymFindFileInPath(void * pfnFindCallback, int, char * szSearchPath, char * szFileName, void * nId, uint32_t dwTimestamp, uint32_t nThree, uint32_t dwFlags, char * szFoundFile, void * pUserContext) {
    bool bVar1;
    CDbgHelpLock tLock;
    if (!Fog::Debug::hDbgHelpDll) {
      bVar1 = LoadLibrary();
      if (!bVar1) {
        return 0;
      }
    }
    if (bDebugSymbolsInitialized == '\0') {
      bVar1 = LoadSymbols();
      if (!bVar1) {
        return 0;
      }
    }
    if (pSymFindFileInPath) {
      return (*pSymFindFileInPath)(ghCurrentProcessHandle, szSearchPath, szFileName, nId, dwTimestamp, nThree, dwFlags, szFoundFile, pfnFindCallback ? pfnFindCallback : (void*)SymFindFileInPathProc, pUserContext);
    }
    return 0;
}

uint64_t __stdcall SymLoadModule64(HANDLE hFile, char * szImageName, char * szModuleName, uint32_t dwBaseOfDll, uint32_t dwSizeOfDll, uint32_t dwBaseHigh) {
    bool bVar1;
    CDbgHelpLock tLock;
    if (!Fog::Debug::hDbgHelpDll) {
      bVar1 = LoadLibrary();
      if (!bVar1) {
        return 0;
      }
    }
    if (bDebugSymbolsInitialized == '\0') {
      bVar1 = LoadSymbols();
      if (!bVar1) {
        return 0;
      }
    }
    if (pSymLoadModule64) {
      // SymLoadModule64's DWORD64 base address, passed on whole in EDX:EAX.
#if D2_ARCH_X86
      return (*pSymLoadModule64)(ghCurrentProcessHandle, hFile, szImageName, szModuleName, dwBaseOfDll, dwSizeOfDll, dwBaseHigh);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
      return (*pSymLoadModule64)(ghCurrentProcessHandle, hFile, szImageName, szModuleName, FOG_DBGHELP_ADDR64(dwBaseOfDll, dwSizeOfDll), dwBaseHigh);
#endif
    }
    return 0;
}

uint32_t __stdcall SymUnloadModule64(uint32_t dwBaseOfDll, uint32_t dwBaseHigh) {
    bool bVar1;
    CDbgHelpLock tLock;
    if (!Fog::Debug::hDbgHelpDll) {
      bVar1 = LoadLibrary();
      if (!bVar1) {
        return 0;
      }
    }
    if (bDebugSymbolsInitialized == '\0') {
      bVar1 = LoadSymbols();
      if (!bVar1) {
        return 0;
      }
    }
    if (pSymUnloadModule64) {
      BOOL bUnloaded;
      bUnloaded = (*pSymUnloadModule64)(ghCurrentProcessHandle, FOG_DBGHELP_ADDR64(dwBaseOfDll, dwBaseHigh));
      return (uint32_t)(bUnloaded != 0);
    }
    return 0;
}

bool __stdcall StackWalk64(HANDLE hThread, void * pStackFrame, void * pContextRecord) {
    bool bVar1;
    CDbgHelpLock tLock;
    if (!Fog::Debug::hDbgHelpDll) {
      bVar1 = LoadLibrary();
      if (!bVar1) {
        return false;
      }
    }
    if (bDebugSymbolsInitialized == '\0') {
      bVar1 = LoadSymbols();
      if (!bVar1) {
        return false;
      }
    }
    if (pStackWalk64 && pSymFunctionTableAccess64 && pSymGetModuleBase64) {
      BOOL bWalkOk;
      bWalkOk = (*pStackWalk64)(FOG_DBGHELP_MACHINE, ghCurrentProcessHandle, hThread, pStackFrame, pContextRecord, nullptr, (void*)pSymFunctionTableAccess64, (void*)pSymGetModuleBase64, nullptr);
      return bWalkOk;
    }
    return false;
}

// Write crash dump via background thread - wrapper for MiniDumpWriteDump on Windows
void __stdcall MiniDumpThreadWrite() {
    D2CrashDumpRequestStrc* pRequest = pCrashDumpInfo;
    _EXCEPTION_POINTERS** ppExceptionPointers = &pCrashDumpInfo->pExceptionPointers;
    MINIDUMP_EXCEPTION_INFORMATION sExceptionInfo;
    sExceptionInfo.ThreadId = pCrashDumpInfo->dwThreadId;
    sExceptionInfo.ExceptionPointers = pCrashDumpInfo->pExceptionPointers;
    // dbghelp.h's MINIDUMP_USER_STREAM and MINIDUMP_USER_STREAM_INFORMATION, which the tree does not declare.
    struct D2MiniDumpUserStreamStrc {
      ULONG Type;
      ULONG BufferSize;
      void* Buffer;
    };
    struct D2MiniDumpUserStreamInfoStrc {
      ULONG UserStreamCount;
      D2MiniDumpUserStreamStrc* UserStreamArray;
    };
    D2MiniDumpUserStreamStrc sUserStream;
    D2MiniDumpUserStreamInfoStrc sUserStreamInfo;
    // codegen-chosen: the stream count through one local, which the original merges with the zeroed ClientPointers register
    ULONG nUserStreamCount = 0;
    sExceptionInfo.ClientPointers = 0;
    char* szComment = pCrashDumpInfo->szComment;
    if (szComment) {
      sUserStream.Type = 0x1000;
      sUserStream.BufferSize = (ULONG)strlen(szComment) + 1;
      sUserStream.Buffer = szComment;
      nUserStreamCount = 1;
    }
    sUserStreamInfo.UserStreamCount = nUserStreamCount;
    sUserStreamInfo.UserStreamArray = &sUserStream;

    CDbgHelpLock tLock;
    if (!pMiniDumpWriteDumpApi) {
      pRequest->bSuccess = 0;
    } else {
      pRequest->bSuccess = (*pMiniDumpWriteDumpApi)(ghCurrentProcessHandle, GetCurrentProcessId(), pRequest->hFile, 0x40,
          *ppExceptionPointers ? &sExceptionInfo : nullptr, &sUserStreamInfo, 0) != 0;
    }
}

// lpStartAddress parameter of CreateThread
DWORD __stdcall MiniDumpThreadProc(void * lpThreadParam) {
    // codegen-chosen: a zeroed volatile slot read back once, the 4-byte frame and load the original opens with
    volatile int nUnused = 0;
    (void)nUnused;
    DebuggerSetThreadName();
    /* DWORD dwMilliseconds for WaitForSingleObject */ /* HANDLE hHandle for WaitForSingleObject */ WaitForSingleObject(hCrashDumpRequestEvent, -1);
    while (pCrashDumpInfo) {
      MiniDumpThreadWrite();
      /* HANDLE hEvent for SetEvent */ SetEvent(hCrashDumpCompleteEvent);
      /* DWORD dwMilliseconds for WaitForSingleObject */ /* HANDLE hHandle for WaitForSingleObject */ WaitForSingleObject(hCrashDumpRequestEvent, -1);
    }

    return 0;
}

bool __fastcall WriteMiniDump(LPCSTR szDumpPath, char * szComment, _EXCEPTION_POINTERS * pExceptionPointers, DWORD dwThreadId) {
    WCHAR wszDumpPath[MAX_PATH];
    if (!bEnableCrashDumps) {
      return false;
    }

    EnterCriticalSection(&gDbgHelpCritSect);
    if (!Fog::Debug::hDbgHelpDll && !LoadLibrary()) {
      LeaveCriticalSection(&gDbgHelpCritSect);
      return false;
    }
    LeaveCriticalSection(&gDbgHelpCritSect);

    if (MultiByteToWideChar(CP_UTF8, 0, szDumpPath, -1, wszDumpPath, MAX_PATH) <= 0) {
      return false;
    }

    HANDLE hFile = CreateFileW(wszDumpPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
      return false;
    }

    EnterCriticalSection(&gMiniDumpCritSect);
    D2CrashDumpRequestStrc sDumpRequest;
    sDumpRequest.hFile = hFile;
    sDumpRequest.dwThreadId = dwThreadId ? dwThreadId : ::GetCurrentThreadId();
    sDumpRequest.szComment = szComment;
    sDumpRequest.pExceptionPointers = pExceptionPointers;
    sDumpRequest.bSuccess = false;
    pCrashDumpInfo = &sDumpRequest;
    SetEvent(hCrashDumpRequestEvent);
    WaitForSingleObject(hCrashDumpCompleteEvent, INFINITE);
    pCrashDumpInfo = 0;
    LeaveCriticalSection(&gMiniDumpCritSect);
    CloseHandle(hFile);
    return sDumpRequest.bSuccess;
}

void __stdcall Initialize() {
    /* LPCRITICAL_SECTION lpCriticalSection for InitializeCriticalSection */ InitializeCriticalSection(&gDbgHelpCritSect);
    /* LPCRITICAL_SECTION lpCriticalSection for InitializeCriticalSection */ InitializeCriticalSection(&gMiniDumpCritSect);
    /* LPCWSTR lpName for CreateEventW */ /* BOOL bInitialState for CreateEventW */ /* BOOL bManualReset for CreateEventW */ /* LPSECURITY_ATTRIBUTES lpEventAttributes for CreateEventW */ hCrashDumpRequestEvent = CreateEventW((LPSECURITY_ATTRIBUTES)0x0, 0, 0, (LPCWSTR)0x0);
    /* LPCWSTR lpName for CreateEventW */ /* BOOL bInitialState for CreateEventW */ /* BOOL bManualReset for CreateEventW */ /* LPSECURITY_ATTRIBUTES lpEventAttributes for CreateEventW */ hCrashDumpCompleteEvent = CreateEventW((LPSECURITY_ATTRIBUTES)0x0, 0, 0, (LPCWSTR)0x0);
    /* LPDWORD lpThreadId for CreateThread */ /* DWORD dwCreationFlags for CreateThread */ /* LPVOID lpParameter for CreateThread */ /* LPTHREAD_START_ROUTINE lpStartAddress for CreateThread */ /* SIZE_T dwStackSize for CreateThread */ /* LPSECURITY_ATTRIBUTES lpThreadAttributes for CreateThread */ hDebugThread = CreateThread((LPSECURITY_ATTRIBUTES)0x0, 0x40000, (LPTHREAD_START_ROUTINE)MiniDumpThreadProc, (LPVOID)0x0, 0x10000, &dwDebugThreadId);
    bEnableCrashDumps = !crashy::IsDebuggerPresent();
}

// Undoes Initialize: wakes and joins the crash-dump request thread, closes its events, deletes the
// two critical sections and releases the symbol engine. Nothing in 1.14d calls it.
void __stdcall Terminate() {
    SetEvent(hCrashDumpRequestEvent);
    WaitForSingleObject(hDebugThread, INFINITE);
    CloseHandle(hDebugThread);
    hDebugThread = 0;
    dwDebugThreadId = 0;
    CloseHandle(hCrashDumpCompleteEvent);
    CloseHandle(hCrashDumpRequestEvent);
    DeleteCriticalSection(&gMiniDumpCritSect);
    DeleteCriticalSection(&gDbgHelpCritSect);
    if (bDebugSymbolsInitialized) {
      (*pSymCleanupApi)(ghCurrentProcessHandle);
      bDebugSymbolsInitialized = 0;
    }
}

uint32_t __stdcall IsLoaded() {
    return (uint32_t)(Fog::Debug::hDbgHelpDll != (HMODULE)0x0);
}

bool __stdcall GetDbgHelpModuleAddress(LPVOID * ppBaseOfDll, DWORD * pdwSizeOfImage) {
    _MODULEINFO moduleInfo;
    if (!Fog::Debug::hDbgHelpDll) {
      return false;
    }

    if (!GetModuleInformation(GetCurrentProcess(), Fog::Debug::hDbgHelpDll, &moduleInfo, sizeof(moduleInfo))) {
      return false;
    }

    *ppBaseOfDll = moduleInfo.lpBaseOfDll;
    *pdwSizeOfImage = moduleInfo.SizeOfImage;
    return true;
}

void __stdcall PurgeSymbols() {
    CDbgHelpLock tLock;
    if (bDebugSymbolsInitialized != '\0') {
      (*pSymCleanupApi)(ghCurrentProcessHandle);
      bDebugSymbolsInitialized = '\0';
    }

}

// Sets the process handle the symbol engine works on (EAX). Nothing in 1.14d calls it.
void SetProcessHandle(HANDLE hProcess) {
    ghCurrentProcessHandle = hProcess;
}

}} // namespace crashy::NDebugHelp

#endif
