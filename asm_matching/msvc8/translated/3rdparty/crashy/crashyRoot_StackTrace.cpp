// The stack trace printer (00403100) with the symbol lookups and the line formatter it calls,
// built as the original code-generated them: an /LTCG link of their own
// (asm_matching/msvc8/flags.tsv, group stacktrace) in which only the printer is a root, so the
// address describer (00405250), the module, symbol-name and source-line lookups (00401df0,
// 00401f10, 004020d0) and the formatter (00402d60) take the conventions LTCG gives them there.
// crashy's module link cannot: in it the symbol-name lookup takes its address on the stack and its
// name in ESI. The thread-stack helpers are file-local copies of crashyRoot.cpp's
// SYSTEM_GetStackRegion and SYSTEM_CaptureThreadContext (00401480, 00401540), which crashyRoot.cpp's
// unwinder calls too.

// codegen-chosen: the describer and the line formatter are file-local, as the original's link has
// them (a public function of the group is a root and keeps its declared convention), so the
// headers' declarations of them are renamed away for this unit.
#define DEBUG_FormatAddressInfo DEBUG_FormatAddressInfo_DeclaredPublic
#define FormatAddressDebugString FormatAddressDebugString_DeclaredPublic
#include "3rdparty/crashy/crashyRoot.h"
#include "3rdparty/crashy/crashyRoot.modules.h"
#include "Source/Fog/Fog.h"
#include "3rdparty/crashy/crashy.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "3rdparty/crashy/Report.h"
#include "Source/Fog/Debug.h"
#include "Source/Fog/Engine/Application.h"
#include "Source/Fog/Memory.h"
#include "Source/Fog/Src/ErrorManager.h"
#include "Source/Fog/Src/LogManager.h"
#include "Source/Fog/Src/String/FogString.h"
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/Fog/Debug.data.h"
#include "Source/D2Headers/D2Arch.h"
#include "Source/Fog/File.h"
#include "Source/Fog/File.data.h"
#if !defined(_WIN32)
#include <sys/stat.h>
#endif
#include "Source/Storm/Storm.h"
#undef DEBUG_FormatAddressInfo
#undef FormatAddressDebugString

#if defined(_WIN32)
// The dbghelp entry points as this unit calls them: the address one 64-bit argument.
// codegen-chosen: a 64-bit address parameter, whose zero high half the original keeps in a register
typedef BOOL (__stdcall *pfnStackTraceGetLine)(HANDLE hProcess, uint64_t qwAddr, DWORD * pdwDisplacement, void * pLine64);
typedef BOOL (__stdcall *pfnStackTraceGetModuleInfo)(HANDLE hProcess, uint64_t qwAddr, void * pModuleInfo);
typedef BOOL (__stdcall *pfnStackTraceGetSymFromAddr)(HANDLE hProcess, uint64_t qwAddr, uint64_t * pqwDisplacement, void * pSymbol);
extern HANDLE ghCurrentProcessHandle;
extern uint8_t bDebugSymbolsInitialized;
extern _RTL_CRITICAL_SECTION lpCriticalSection_0098a6f0;

// Names of this unit for objects of crashyRoot.cpp. Two of them name an object a second time,
// because the original enters the lock and calls the module-info entry through an address the
// code generator sees as another. VC8 sees them as objects of their own, which the linker binds
// to crashyRoot.cpp's; other compilers see references to those objects.
#if defined(_MSC_VER) && _MSC_VER < 1800
extern pfnStackTraceGetLine pStackTraceGetLine;
extern pfnStackTraceGetModuleInfo pStackTraceGetModuleInfo;
extern pfnStackTraceGetModuleInfo pStackTraceGetModuleInfoCall;
extern pfnStackTraceGetSymFromAddr pStackTraceGetSymFromAddr;
extern _RTL_CRITICAL_SECTION lpStackTraceLockEnter;
#pragma comment(linker, "/alternatename:?pStackTraceGetLine@@3P6GHPAX_KPAK0@ZA=?pSymGetLineFromAddr64@@3P6GHPAXKKPAK0@ZA")
#pragma comment(linker, "/alternatename:?pStackTraceGetModuleInfo@@3P6GHPAX_K0@ZA=?pSymGetModuleInfo64@@3P6GHPAXKK0@ZA")
#pragma comment(linker, "/alternatename:?pStackTraceGetModuleInfoCall@@3P6GHPAX_K0@ZA=?pSymGetModuleInfo64@@3P6GHPAXKK0@ZA")
#pragma comment(linker, "/alternatename:?pStackTraceGetSymFromAddr@@3P6GHPAX_KPA_K0@ZA=?pSymGetSymFromAddr64@@3P6GHPAXKK00@ZA")
#pragma comment(linker, "/alternatename:?lpStackTraceLockEnter@@3U_RTL_CRITICAL_SECTION@@A=?lpCriticalSection_0098a6f0@@3U_RTL_CRITICAL_SECTION@@A")
#else
// crashyRoot.cpp's own types for them (x86 passes the address as two DWORDs, the same stack).
#if D2_ARCH_X86
typedef BOOL (__stdcall *pfnSymGetLineFromAddr64)(HANDLE hProcess, DWORD qwAddrLow, DWORD qwAddrHigh, DWORD * pdwDisplacement, void * pLine64);
typedef BOOL (__stdcall *pfnSymGetModuleInfo64)(HANDLE hProcess, DWORD qwAddrLow, DWORD qwAddrHigh, void * pModuleInfo);
typedef BOOL (__stdcall *pfnSymGetSymFromAddr64)(HANDLE hProcess, DWORD AddressLow, DWORD AddressHigh, void * pDisplacement, void * pSymbol);
#else
typedef BOOL (__stdcall *pfnSymGetLineFromAddr64)(HANDLE hProcess, DWORD64 qwAddr, DWORD * pdwDisplacement, void * pLine64);
typedef BOOL (__stdcall *pfnSymGetModuleInfo64)(HANDLE hProcess, DWORD64 qwAddr, void * pModuleInfo);
typedef BOOL (__stdcall *pfnSymGetSymFromAddr64)(HANDLE hProcess, DWORD64 Address, void * pDisplacement, void * pSymbol);
#endif
extern pfnSymGetLineFromAddr64 pSymGetLineFromAddr64;
extern pfnSymGetModuleInfo64 pSymGetModuleInfo64;
extern pfnSymGetSymFromAddr64 pSymGetSymFromAddr64;
static pfnStackTraceGetLine & pStackTraceGetLine = *(pfnStackTraceGetLine *)&pSymGetLineFromAddr64;
static pfnStackTraceGetModuleInfo & pStackTraceGetModuleInfo = *(pfnStackTraceGetModuleInfo *)&pSymGetModuleInfo64;
static pfnStackTraceGetModuleInfo & pStackTraceGetModuleInfoCall = *(pfnStackTraceGetModuleInfo *)&pSymGetModuleInfo64;
static pfnStackTraceGetSymFromAddr & pStackTraceGetSymFromAddr = *(pfnStackTraceGetSymFromAddr *)&pSymGetSymFromAddr64;
static _RTL_CRITICAL_SECTION & lpStackTraceLockEnter = lpCriticalSection_0098a6f0;
#endif

namespace Fog { namespace Debug {
// codegen-chosen: in an unnamed namespace, so the lock's members are inline functions of this unit alone
namespace {
class CStackTraceLock {
  public:
    CStackTraceLock() { EnterCriticalSection(&lpCriticalSection_0098a6f0); }
    explicit CStackTraceLock(LPCRITICAL_SECTION pLock) { EnterCriticalSection(pLock); }
    ~CStackTraceLock() { LeaveCriticalSection(&lpCriticalSection_0098a6f0); }
};
} // namespace


static uint8_t __stdcall StackTraceStackRegion(LPCVOID * ppStackBase, LPCVOID pAddress, LPCVOID * ppStackTop) {
    _MEMORY_BASIC_INFORMATION mbi;
    SIZE_T pVqResult = VirtualQuery(pAddress, &mbi, 0x1c);
    if (!(pVqResult && mbi.State == 0x1000 && mbi.Type == 0x20000 && mbi.Protect == 4)) {
      return 0;
    }

    *ppStackTop = (LPCVOID)(mbi.RegionSize + (char*)mbi.BaseAddress);
    if ((LPCVOID)(mbi.RegionSize + (char*)mbi.BaseAddress) <= pAddress) {
      return 0;
    }

    *ppStackBase = mbi.AllocationBase;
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

static char __stdcall StackTraceThreadStack(int * pStackSize, DWORD dwThreadId, LPCVOID * pnStackTop, LPCVOID * ppEsp) {
    // codegen-chosen: the size first and the top third, the original's parameter order
    CONTEXT ctx;
    HANDLE hThread = (HANDLE)0x0;
    ctx.ContextFlags = 0x10001;
    if (GetCurrentThreadId() == dwThreadId) {
      RtlCaptureContext(&ctx);
    } else {
      hThread = OpenThread(0x4a, 0, dwThreadId);
      if (!hThread) {
        return '\0';
      }
      if (SuspendThread(hThread) == (DWORD)-1) {
        return '\0';
      }
      if (!GetThreadContext(hThread, &ctx)) {
        ResumeThread(hThread);
        CloseHandle(hThread);
        return '\0';
      }
    }

    *ppEsp = (LPCVOID)D2_CONTEXT_FIELD(ctx, Esp);
    LPCVOID pStackBase;
    LPCVOID pStackTop;
    const uint8_t bResult = StackTraceStackRegion(&pStackBase, (LPCVOID)D2_CONTEXT_FIELD(ctx, Esp), &pStackTop);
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

// codegen-chosen: the name second and the base third, the parameter order of the original's caller
static __declspec(noinline) bool __stdcall GetModuleInfoForAddress(uintptr_t dwQueryAddr, char * szModuleName, uintptr_t * pdwModuleBase) {
    szModuleName[0] = '\0';
    *pdwModuleBase = 0;
    CStackTraceLock tLock;
    if ((hDbgHelpDll || DEBUG_LoadDbgHelp64Apis()) && (bDebugSymbolsInitialized || InitializeDebugSymbols())) {
      pfnStackTraceGetModuleInfo pfnGetModuleInfo = pStackTraceGetModuleInfo;
      if (pfnGetModuleInfo) {
        IMAGEHLP_MODULE64 sModuleInfo;
        memset(&sModuleInfo, 0, sizeof(sModuleInfo));
        sModuleInfo.SizeOfStruct = sizeof(sModuleInfo);
        if ((*pStackTraceGetModuleInfo)(ghCurrentProcessHandle, dwQueryAddr, &sModuleInfo)) {
          if (GetModuleHandleA(sModuleInfo.LoadedImageName)) {
            *pdwModuleBase = (uintptr_t)sModuleInfo.BaseOfImage;
          }
          strncpy_s(szModuleName, 0x100, sModuleInfo.ImageName, -1);
          return true;
        }
      }
    }
    return false;
}

// codegen-chosen: the lock entered through its second name and the module info read through its
// second name, which give this function the original's registers
static __declspec(noinline) bool __stdcall GetSymbolNameForAddress(char * szSymbolName, DWORD_PTR dwQueryAddr, uint32_t * pdwSymDisplacement) {
    szSymbolName[0] = '\0';
    *pdwSymDisplacement = 0;
    CStackTraceLock tLock(&lpStackTraceLockEnter);
    if ((hDbgHelpDll || DEBUG_LoadDbgHelp64Apis()) && (bDebugSymbolsInitialized || InitializeDebugSymbols())) {
      if (pStackTraceGetSymFromAddr) {
        D2ImagehlpSymbol64BufStrc sSymbol;
        memset(&sSymbol, 0, sizeof(sSymbol));
        sSymbol.SizeOfStruct = 0x20;
        sSymbol.Address = dwQueryAddr;
        sSymbol.MaxNameLength = 0x400;
        uint64_t qwDisplacement = 0;
        if ((*pStackTraceGetSymFromAddr)(ghCurrentProcessHandle, dwQueryAddr, &qwDisplacement, &sSymbol)) {
          if (pStackTraceGetModuleInfo) {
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
    }
    return false;
}

// dbghelp loaded and its symbol handler initialised, loading and initialising as needed.
static D2_FORCEINLINE bool StackTraceSymbolsReady() {
    if (!hDbgHelpDll && !DEBUG_LoadDbgHelp64Apis()) {
      return false;
    }
    if (!bDebugSymbolsInitialized && !InitializeDebugSymbols()) {
      return false;
    }
    return true;
}

static __declspec(noinline) bool __stdcall GetSourceLineForAddress(uintptr_t dwQueryAddr, char * szFileName, uint32_t * pdwLineNumber) {
    DWORD dwDisplacement;
    szFileName[0] = '\0';
    *pdwLineNumber = 0;
    CStackTraceLock tLock;
    if (StackTraceSymbolsReady()) {
      pfnStackTraceGetLine pfnGetLine = pStackTraceGetLine;
      if (pfnGetLine) {
        IMAGEHLP_LINE64 sLineInfo;
        memset(&sLineInfo, 0, sizeof(sLineInfo));
        sLineInfo.SizeOfStruct = sizeof(sLineInfo);
        if ((*pfnGetLine)(ghCurrentProcessHandle, dwQueryAddr, &dwDisplacement, &sLineInfo)) {
          strncpy_s(szFileName, 0x100, sLineInfo.FileName, -1);
          *pdwLineNumber = sLineInfo.LineNumber;
          return true;
        }
      }
    }
    return false;
}

// The file name part of a path: what follows the last '/', '\\' or ':'.
static D2_FORCEINLINE const char * StackTraceFileName(const char * szPath) {
    const char * pLast = 0;
    const char * pSep = strrchr(szPath, '/');
    if (pSep && pSep > pLast) {
      pLast = pSep;
    }
    pSep = strrchr(szPath, '\\');
    if (pSep && pSep > pLast) {
      pLast = pSep;
    }
    pSep = strrchr(szPath, ':');
    if (pSep && pSep > pLast) {
      pLast = pSep;
    }
    return pLast ? pLast + 1 : szPath;
}

}} // namespace Fog::Debug

namespace Fog { namespace Engine { namespace Application {
static __declspec(noinline) bool __stdcall DEBUG_FormatAddressInfo(uintptr_t nAddress, D2FogAddressInfoStrc * pOutput) {
    char szPath[0x100];
    uintptr_t nModuleBase;
    pOutput->dwSymbolDisplacement = 0;
    pOutput->szSourceFile[0] = '\0';
    pOutput->nSourceLine = 0;
    pOutput->szSymbol[0] = '\0';
    pOutput->szModule[0] = '\0';
    nModuleBase = 0;
    if (Debug::GetModuleInfoForAddress(nAddress, szPath, &nModuleBase)) {
      strncpy_s(pOutput->szModule, sizeof(pOutput->szModule), Debug::StackTraceFileName(szPath), -1);
    } else {
      pOutput->szModule[0] = '\0';
    }

    Debug::GetSymbolNameForAddress(pOutput->szSymbol, nAddress, &pOutput->dwSymbolDisplacement);
    Debug::GetSourceLineForAddress(nAddress, szPath, &pOutput->nSourceLine);
    strncpy_s(pOutput->szSourceFile, sizeof(pOutput->szSourceFile), Debug::StackTraceFileName(szPath), -1);
    return true;
}
}}} // namespace Fog::Engine::Application

namespace Fog { namespace Debug {

static __declspec(noinline) void __fastcall FormatAddressDebugString(D2CrashFrameStrc * pAddrInfo, D2FogAddressInfoStrc * pSymInfo, char * szOutput) {
    char szParamDetail[80];
    szOutput[0] = '\0';
    szParamDetail[0] = '\0';
    if (pAddrInfo->b10) {
      __snprintf_s(szParamDetail, 0x50, -1, " (%p,%p,%p,%p)", (void*)pAddrInfo->a14[0], (void*)pAddrInfo->a14[1], (void*)pAddrInfo->a14[2], (void*)pAddrInfo->a14[3]);
    }
    if (!pSymInfo->szSymbol[0]) {
      __snprintf_s(szOutput, 0x400, -1, "DBG-ADDR<%p>(\"%s\")%s", (void*)pAddrInfo->dwReturnAddr, pSymInfo->szModule, szParamDetail);
      return;
    }

    int nOffset = __snprintf_s(szOutput, 0x400, -1, "%p %s", (void*)pAddrInfo->dwReturnAddr, pSymInfo->szModule);
    int nPadding = 0x15 - nOffset;
    if (nPadding > 0) {
      nOffset += __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, "%*s", nPadding, " ");
    }
    if (pSymInfo->szSymbol[0] || pSymInfo->dwSymbolDisplacement > 0) {
      nOffset += __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, " %s+%llu", pSymInfo->szSymbol, (unsigned long long)pSymInfo->dwSymbolDisplacement);
    }
    nOffset += __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, "%s", szParamDetail);
    if (pSymInfo->szSourceFile[0] || pSymInfo->nSourceLine > 0) {
      __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, " (%s,%u)", pSymInfo->szSourceFile, pSymInfo->nSourceLine);
    }
}

void __fastcall CRASH_FormatStackTrace(DWORD dwThreadId, D2CrashFrameStrc * aFrameAddrs, int32_t nNumFrames, fnCrashOutputLine pOutputCallback, ::Report * pReport, char bIncludeThreadName, char bIncludeStackInfo) {
    char szThreadName[0x80];
    char szLine[0x400];
    if (bIncludeStackInfo) {
      if (_3rdparty::crashy::dwCurrentThreadId == dwThreadId) {
        strncpy_s(szThreadName, 0x80, "Main Thread", -1);
      } else {
        szThreadName[0] = '\0';
      }

      int nStackSize;
      LPCVOID pStackTop;
      LPCVOID pStackEsp;
      const char bStack = StackTraceThreadStack(&nStackSize, dwThreadId, &pStackTop, &pStackEsp);
      int nWritten = __snprintf_s(szLine, 0x400, -1, "Thread 0x%08x", dwThreadId);
      if (szThreadName[0]) {
        nWritten += __snprintf_s(szLine + nWritten, 0x400 - nWritten, -1, " \"%s\"", szThreadName);
      }
      if (bStack) {
        nWritten += __snprintf_s(szLine + nWritten, 0x400 - nWritten, -1, " [Stack Base: 0x%p Used Space: %llu/%llu bytes]", pStackTop, (unsigned long long)(uintptr_t)((intptr_t)pStackTop - (intptr_t)pStackEsp), (unsigned long long)(uint32_t)nStackSize);
      }
      __snprintf_s(szLine + nWritten, 0x400 - nWritten, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
    }

    for (uint32_t i = 0; i < (uint32_t)nNumFrames; ++i) {
      D2FogAddressInfoStrc sAddressInfo;
      Engine::Application::DEBUG_FormatAddressInfo(aFrameAddrs[i].dwReturnAddr, &sAddressInfo);
      if (!bIncludeThreadName) {
        sAddressInfo.szSymbol[0] = '\0';
      }
      FormatAddressDebugString(&aFrameAddrs[i], &sAddressInfo, szLine);
      const uint32_t nLineLen = strlen(szLine);
      if (nLineLen >= 0x3ff) {
        szLine[0x3fe] = '\n';
        szLine[0x3ff] = '\0';
      } else {
        szLine[nLineLen] = '\n';
        szLine[nLineLen + 1] = '\0';
      }
      (*pOutputCallback)(pReport, szLine);
    }
}
}} // namespace Fog::Debug
#endif
