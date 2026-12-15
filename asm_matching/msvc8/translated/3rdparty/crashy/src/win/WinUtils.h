// crashy's private header, included by its translation units alone: the headers they use, the
// dbghelp entry point types, the data and functions one unit defines and another uses, and the
// module walk.
#pragma once

#include "3rdparty/crashy/src/Utils.h"
#include "Source/Fog/Fog.h"
#include "3rdparty/crashy/crashy.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "3rdparty/crashy/include/crashy/crashy.h"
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
#include "Source/Fog/Engine/Application.data.h"

// internal::snprintf and internal::vsnprintf are attested names that the VC8 shim defines as macros
// (snprintf -> _snprintf): dropped for this file, so the functions keep their names. The C runtime's
// formatter is called as ::_vsnprintf.
#ifdef snprintf
#undef snprintf
#endif
#ifdef vsnprintf
#undef vsnprintf
#endif



#define DEFAULT_SECURITY_COOKIE 0xBB40E64E


#if defined(_WIN32)
#endif




#define DEFAULT_SECURITY_COOKIE 0xBB40E64E





// Hex address field of the crash-dump lines: 8 digits on x86, the full pointer on x64.
#if (defined(_WIN64) || defined(__LP64__))
#define FOG_ADDR_FMT "%016I64X"
#define FOG_ADDR_FMT_L "%016I64X"
#else
#define FOG_ADDR_FMT "%08X"
#define FOG_ADDR_FMT_L "%08lX"
#endif

// The clamps use the Windows SDK min/max macros, as windef.h defines them for VC8.
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif

static_assert(sizeof(void*) != 4 || sizeof(D2FogModuleNodeStrc) == 0x210, "module nodes are cleared whole: 0x210 bytes on 32-bit");
static_assert(sizeof(void*) != 4 || offsetof(D2CrashDumpRecordStrc, aData) == 0x10, "a crash dump record is a 0x10-byte header plus its dwords");
static_assert(sizeof(void*) != 4 || sizeof(D2ImagehlpSymbol64BufStrc) == 0x420, "IMAGEHLP_SYMBOL64 with its 0x400 name buffer");

// DbgHelp's 64-bit address arguments. 1.14d (32-bit stdcall) passes each DWORD64 as two DWORDs,
// low then high; a 64-bit build passes the DWORD64 itself. 64-bit dbghelp exports only the *64
// entry points, so the unsuffixed names resolve to those, with the AMD64 machine type.
#if D2_ARCH_X86
#define FOG_DBGHELP_ADDR64(lo, hi) lo, hi
#define FOG_DBGHELP_MACHINE 0x14c
#define FOG_DBGHELP_NAME(name, name64) name
#define FOG_IMAGEHLP_SYMBOL_SIZE 0x18
#define FOG_DBGHELP_FPO 1
#define FOG_PRINTF_U64(v) v, 0 // a %llu argument as two DWORDs, low then high
#define FOG_CONTEXT_FULL 0x10007 // CONTEXT_i386 | CONTROL | INTEGER | SEGMENTS
#elif D2_ARCH_X64 || D2_ARCH_ARM64
#define FOG_DBGHELP_ADDR64(lo, hi) ((DWORD64)(lo) | ((DWORD64)(hi) << 32))
#define FOG_DBGHELP_MACHINE IMAGE_FILE_MACHINE_AMD64
#define FOG_DBGHELP_NAME(name, name64) name64
#define FOG_IMAGEHLP_SYMBOL_SIZE 0x20 // sizeof(IMAGEHLP_SYMBOL64) with its one-char Name
#define FOG_DBGHELP_FPO 0 // StackWalk64 on AMD64 returns a RUNTIME_FUNCTION, not FPO data
#define FOG_PRINTF_U64(v) (unsigned long long)(v)
#define FOG_CONTEXT_FULL (CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_SEGMENTS)
#else
#error "Debug.cpp: no DbgHelp calling form for this architecture"
#endif

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

#ifndef D2_FREE_AT
#define D2_FREE_AT(p, szFile, nLine) Fog::Memory::FreeClientMemory((p), (szFile), (nLine), 0)
#endif

#ifndef D2_ALLOC_AT
#define D2_ALLOC_AT(size, szFile, nLine) Fog::Memory::AllocClientMemory((size), (szFile), (nLine), 0)
#endif

#ifndef D2_NEW_AT
#define D2_NEW_AT(T, szFile, nLine) ((T*)D2_ALLOC_AT(sizeof(T), (szFile), (nLine)))
#endif

static_assert(sizeof(void*) != 4 || sizeof(::D2FogModuleNodeStrc) == 0x210, "D2_NEW_AT(D2FogModuleNodeStrc): the 32-bit layout must be the 0x210 bytes 1.14d allocates");


#ifndef RECON_FPTD_pfnEnumerateLoadedModules64
#define RECON_FPTD_pfnEnumerateLoadedModules64
typedef BOOL (__stdcall *pfnEnumerateLoadedModules64)(HANDLE hProcess, void * EnumLoadedModulesCallback, void * UserContext);
#endif
#ifndef RECON_FPTD_pfnStackWalk64
#define RECON_FPTD_pfnStackWalk64
typedef BOOL (__stdcall *pfnStackWalk64)(DWORD MachineType, HANDLE hProcess, HANDLE hThread, void * StackFrame, void * ContextRecord, void * ReadMemoryRoutine, void * FunctionTableAccessRoutine, void * GetModuleBaseRoutine, void * TranslateAddress);
#endif
#ifndef RECON_FPTD_pfnSymFunctionTableAccess64
#define RECON_FPTD_pfnSymFunctionTableAccess64
#if D2_ARCH_X86
typedef void * (__stdcall *pfnSymFunctionTableAccess64)(HANDLE hProcess, DWORD AddrBaseLow, DWORD AddrBaseHigh);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef void * (__stdcall *pfnSymFunctionTableAccess64)(HANDLE hProcess, DWORD64 AddrBase);
#endif
#endif
#ifndef RECON_FPTD_pfnSymGetModuleBase64
#define RECON_FPTD_pfnSymGetModuleBase64
#if D2_ARCH_X86
typedef uint64_t (__stdcall *pfnSymGetModuleBase64)(HANDLE hProcess, DWORD qwAddrLow, DWORD qwAddrHigh);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef uint64_t (__stdcall *pfnSymGetModuleBase64)(HANDLE hProcess, DWORD64 qwAddr);
#endif
#endif
#ifndef RECON_FPTD_pfnSymGetOptions
#define RECON_FPTD_pfnSymGetOptions
typedef DWORD (__stdcall *pfnSymGetOptions)();
#endif
#ifndef RECON_FPTD_pfnSymInitialize
#define RECON_FPTD_pfnSymInitialize
typedef BOOL (__stdcall *pfnSymInitialize)(HANDLE hProcess, char * UserSearchPath, BOOL fInvadeProcess);
#endif
#ifndef RECON_FPTD_pfnSymCleanup
#define RECON_FPTD_pfnSymCleanup
typedef BOOL (__stdcall *pfnSymCleanup)(HANDLE hProcess);
#endif
#ifndef RECON_FPTD_pfnSymSetOptions
#define RECON_FPTD_pfnSymSetOptions
typedef DWORD (__stdcall *pfnSymSetOptions)(DWORD SymOptions);
#endif
#ifndef RECON_FPTD_pfnSymEnumerateModules64
#define RECON_FPTD_pfnSymEnumerateModules64
typedef BOOL (__stdcall *pfnSymEnumerateModules64)(HANDLE hProcess, void * EnumModulesCallback, void * UserContext);
#endif
#ifndef RECON_FPTD_pfnSymSetSearchPath
#define RECON_FPTD_pfnSymSetSearchPath
typedef BOOL (__stdcall *pfnSymSetSearchPath)(HANDLE hProcess, char * SearchPath);
#endif
#ifndef RECON_FPTD_pfnSymFindFileInPath
#define RECON_FPTD_pfnSymFindFileInPath
typedef BOOL (__stdcall *pfnSymFindFileInPath)(HANDLE hProcess, char * SearchPath, char * FileName, void * id, DWORD two, DWORD three, DWORD flags, char * FoundFile, void * callback, void * context);
#endif
#ifndef RECON_FPTD_pfnSymLoadModule64
#define RECON_FPTD_pfnSymLoadModule64
#if D2_ARCH_X86
typedef uint64_t (__stdcall *pfnSymLoadModule64)(HANDLE hProcess, HANDLE hFile, char * ImageName, char * ModuleName, DWORD BaseOfDllLow, DWORD BaseOfDllHigh, DWORD SizeOfDll);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef uint64_t (__stdcall *pfnSymLoadModule64)(HANDLE hProcess, HANDLE hFile, char * ImageName, char * ModuleName, DWORD64 BaseOfDll, DWORD SizeOfDll);
#endif
#endif
#ifndef RECON_FPTD_pfnSymUnloadModule64
#define RECON_FPTD_pfnSymUnloadModule64
#if D2_ARCH_X86
typedef BOOL (__stdcall *pfnSymUnloadModule64)(HANDLE hProcess, DWORD BaseOfDllLow, DWORD BaseOfDllHigh);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef BOOL (__stdcall *pfnSymUnloadModule64)(HANDLE hProcess, DWORD64 BaseOfDll);
#endif
#endif
#ifndef RECON_FPTD_pfnMiniDumpWriteDump
#define RECON_FPTD_pfnMiniDumpWriteDump
typedef BOOL (__stdcall *pfnMiniDumpWriteDump)(HANDLE hProcess, DWORD ProcessId, HANDLE hFile, DWORD DumpType, void * ExceptionParam, void * UserStreamParam, void * CallbackParam);
#endif
#ifndef RECON_FPTD_pfnEHHandlerRoutine
#define RECON_FPTD_pfnEHHandlerRoutine
typedef _EXCEPTION_DISPOSITION (*pfnEHHandlerRoutine)(EHExceptionRecord * pExceptionRecord, EHRegistrationNode * pRegistrationNode, _CONTEXT * pContext, void * pDispatcherContext);
#endif
#ifndef RECON_FPTD_fnCrashOutputLine
#define RECON_FPTD_fnCrashOutputLine
typedef void (__fastcall *fnCrashOutputLine)(::crashy::Report * pReport, char * szString);
#endif
#ifndef RECON_FPTD_pfnCreateToolhelp32Snapshot
#define RECON_FPTD_pfnCreateToolhelp32Snapshot
typedef HANDLE (__stdcall *pfnCreateToolhelp32Snapshot)(DWORD dwFlags, DWORD th32ProcessID);
#endif
#ifndef RECON_FPTD_pfnModule32First
#define RECON_FPTD_pfnModule32First
typedef BOOL (__stdcall *pfnModule32First)(HANDLE hSnapshot, void * lpme);
#endif
#ifndef RECON_FPTD_pfnModule32Next
#define RECON_FPTD_pfnModule32Next
typedef BOOL (__stdcall *pfnModule32Next)(HANDLE hSnapshot, void * lpme);
#endif
#ifndef RECON_FPTD_pfnGetModuleInformation
#define RECON_FPTD_pfnGetModuleInformation
typedef BOOL (__stdcall *pfnGetModuleInformation)(HANDLE hProcess, void * hModule, void * lpmodinfo, DWORD cb);
#endif
#ifndef RECON_FPTD_pfnEnumProcessModules
#define RECON_FPTD_pfnEnumProcessModules
typedef BOOL (__stdcall *pfnEnumProcessModules)(HANDLE hProcess, void * lphModule, DWORD cb, LPDWORD lpcbNeeded);
#endif
#ifndef RECON_FPTD_pfnGetModuleFileNameExA
#define RECON_FPTD_pfnGetModuleFileNameExA
typedef DWORD (__stdcall *pfnGetModuleFileNameExA)(HANDLE hProcess, void * hModule, LPSTR lpFilename, DWORD nSize);
#endif
#ifndef RECON_FPTD_pfnGetModuleBaseNameA
#define RECON_FPTD_pfnGetModuleBaseNameA
typedef DWORD (__stdcall *pfnGetModuleBaseNameA)(HANDLE hProcess, void * hModule, LPSTR lpBaseName, DWORD nSize);
#endif
#ifndef RECON_FPTD_pfnSymFunctionTableAccess
#define RECON_FPTD_pfnSymFunctionTableAccess
#if D2_ARCH_X86
typedef void * (__stdcall *pfnSymFunctionTableAccess)(HANDLE hProcess, DWORD AddrBase);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef void * (__stdcall *pfnSymFunctionTableAccess)(HANDLE hProcess, DWORD64 AddrBase);
#endif
#endif
#ifndef RECON_FPTD_pfnSymGetLineFromAddr
#define RECON_FPTD_pfnSymGetLineFromAddr
#if D2_ARCH_X86
typedef BOOL (__stdcall *pfnSymGetLineFromAddr)(HANDLE hProcess, DWORD dwAddr, void * pdwDisplacement, void * pLine);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef BOOL (__stdcall *pfnSymGetLineFromAddr)(HANDLE hProcess, DWORD64 dwAddr, void * pdwDisplacement, void * pLine);
#endif
#endif
#ifndef RECON_FPTD_pfnSymGetModuleBase
#define RECON_FPTD_pfnSymGetModuleBase
#if D2_ARCH_X86
typedef DWORD (__stdcall *pfnSymGetModuleBase)(HANDLE hProcess, DWORD dwAddr);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef DWORD64 (__stdcall *pfnSymGetModuleBase)(HANDLE hProcess, DWORD64 dwAddr);
#endif
#endif
#ifndef RECON_FPTD_pfnSymGetModuleInfo
#define RECON_FPTD_pfnSymGetModuleInfo
#if D2_ARCH_X86
typedef BOOL (__stdcall *pfnSymGetModuleInfo)(HANDLE hProcess, DWORD dwAddr, void * pModuleInfo);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef BOOL (__stdcall *pfnSymGetModuleInfo)(HANDLE hProcess, DWORD64 dwAddr, void * pModuleInfo);
#endif
#endif
#ifndef RECON_FPTD_pfnSymGetSymFromAddr
#define RECON_FPTD_pfnSymGetSymFromAddr
#if D2_ARCH_X86
typedef BOOL (__stdcall *pfnSymGetSymFromAddr)(HANDLE hProcess, DWORD_PTR dwAddr, void * pDisplacement, void * pSymbol);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef BOOL (__stdcall *pfnSymGetSymFromAddr)(HANDLE hProcess, DWORD64 dwAddr, void * pDisplacement, void * pSymbol);
#endif
#endif
#ifndef RECON_FPTD_pfnSymLoadModule
#define RECON_FPTD_pfnSymLoadModule
#if D2_ARCH_X86
typedef DWORD (__stdcall *pfnSymLoadModule)(HANDLE hProcess, HANDLE hFile, char * ImageName, char * ModuleName, DWORD_PTR BaseOfDll, DWORD SizeOfDll);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef DWORD64 (__stdcall *pfnSymLoadModule)(HANDLE hProcess, HANDLE hFile, char * ImageName, char * ModuleName, DWORD64 BaseOfDll, DWORD SizeOfDll);
#endif
#endif
#ifndef RECON_FPTD_pfnSymUnloadModule
#define RECON_FPTD_pfnSymUnloadModule
#if D2_ARCH_X86
typedef BOOL (__stdcall *pfnSymUnloadModule)(HANDLE hProcess, DWORD BaseOfDll);
#elif D2_ARCH_X64 || D2_ARCH_ARM64
typedef BOOL (__stdcall *pfnSymUnloadModule)(HANDLE hProcess, DWORD64 BaseOfDll);
#endif
#endif
#ifndef RECON_FPTD_pfnStackWalk
#define RECON_FPTD_pfnStackWalk
typedef BOOL (__stdcall *pfnStackWalk)(DWORD MachineType, HANDLE hProcess, HANDLE hThread, void * StackFrame, void * ContextRecord, void * ReadMemoryRoutine, pfnSymFunctionTableAccess FunctionTableAccessRoutine, pfnSymGetModuleBase GetModuleBaseRoutine, void * TranslateAddress);
#endif
#ifndef RECON_FPTD_pfnUnDecorateSymbolName
#define RECON_FPTD_pfnUnDecorateSymbolName
typedef DWORD (__stdcall *pfnUnDecorateSymbolName)(char * DecoratedName, char * UnDecoratedName, DWORD UndecoratedLength, DWORD Flags);
#endif

// The crash handler, stack walker and dump writer are Windows machinery (SEH, dbghelp, ToolHelp, the PE image): the 1.14d Mac binary has none of it, its crash handler is a Mach exception server. That code is under `#if defined(_WIN32)`.
#if defined(_WIN32)
#endif



#if !defined(_WIN32)
#endif

// A general register is a DWORD on x86 and a DWORD64 on x64.
#if D2_ARCH_X86
#define CRASH_REGISTER_FORMAT "%6s:0x%08x"
#elif D2_ARCH_X64 || D2_ARCH_ARM64
#define CRASH_REGISTER_FORMAT "%6s:0x%016I64x"
#else
#error "File.cpp: no register dump format for this architecture"
#endif

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E


#ifndef RECON_FPTD_CONTAINER_TypeInitialValue
#define RECON_FPTD_CONTAINER_TypeInitialValue
typedef void (__fastcall *CONTAINER_TypeInitialValue)(void * pBuffer);
#endif
#ifndef RECON_FPTD_fnCrashOutputLine
#define RECON_FPTD_fnCrashOutputLine
typedef void (__fastcall *fnCrashOutputLine)(::crashy::Report * pReport, char * szString);
#endif
#ifndef RECON_FPTD_pfnFogExceptionFilter
#define RECON_FPTD_pfnFogExceptionFilter
#if !defined(_WIN32) && D2_MAC_CARBON
// The Mac exception callback returns nothing (1.14d mac 002ee625).
typedef void (__fastcall *pfnFogExceptionFilter)(D2CrashReportStrc * pExceptionReport, void * pUserContext);
#else
typedef int (__fastcall *pfnFogExceptionFilter)(D2CrashReportStrc * pExceptionReport, void * pUserContext);
#endif
#endif




static_assert(sizeof(void*) != 4 || sizeof(D2FogDebugModuleEntryStrc) == 0x228, "module list slots are copied whole: 0x228 bytes on 32-bit");
static_assert(sizeof(D2FogAddressInfoStrc) == 0x348, "the resolved-address record LogStackFrames keeps in its frame");

#if D2_ARCH_X86
#define FOG_CONTEXT_CONTROL 0x10001 // CONTEXT_i386 | CONTEXT_CONTROL
#elif D2_ARCH_X64 || D2_ARCH_ARM64
#define FOG_CONTEXT_CONTROL CONTEXT_CONTROL
#else
#error "Application.cpp: no CONTEXT flags for this architecture"
#endif

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E


#ifndef RECON_FPTD_pfnEnumProcessModules
#define RECON_FPTD_pfnEnumProcessModules
typedef BOOL (__stdcall *pfnEnumProcessModules)(HANDLE hProcess, void * lphModule, DWORD cb, LPDWORD lpcbNeeded);
#endif
#ifndef RECON_FPTD_pfnGetModuleInformation
#define RECON_FPTD_pfnGetModuleInformation
typedef BOOL (__stdcall *pfnGetModuleInformation)(HANDLE hProcess, void * hModule, void * lpmodinfo, DWORD cb);
#endif
#ifndef RECON_FPTD_pfnGetModuleBaseNameW
#define RECON_FPTD_pfnGetModuleBaseNameW
typedef DWORD (__stdcall *pfnGetModuleBaseNameW)(HANDLE hProcess, void * hModule, LPWSTR lpBaseName, DWORD nSize);
#endif
#ifndef RECON_FPTD_pfnSHGetKnownFolderPath
#define RECON_FPTD_pfnSHGetKnownFolderPath
typedef HRESULT (__stdcall *pfnSHGetKnownFolderPath)(GUID * rfid, DWORD dwFlags, HANDLE hToken, LPWSTR * ppszPath);
#endif


namespace crashy { namespace internal {
// Copy at most nDestSize - 1 bytes and terminate if there is space.
// Return the source length, including any part that did not fit.
inline size_t strlcpy(char * szDest, const char * szSrc, size_t nDestSize) {
    const char* pSrcScan = szSrc;
    size_t nRemaining = nDestSize;
    if (nRemaining != 0) {
      while (--nRemaining != 0) {
        if ((*szDest++ = *pSrcScan++) == '\0') {
          break;
        }
      }
    }
    if (!nRemaining) {
      if (nDestSize) {
        *szDest = '\0';
      }
      while (*pSrcScan++) {
      }
    }

    return pSrcScan - szSrc - 1;
}

size_t __stdcall strlcat(char * szDest, int32_t nDestSize, char * szSrc);
bool __stdcall FileBasename(char * szDest, char * szSrcPath, uint32_t nDestSize);
bool __stdcall FileCopy(LPCSTR szSrcPath, LPCSTR szDestPath);
bool GetTempDir(LPSTR szDest);
bool PathAppend(char * szPath, size_t nDestSize, const char * szComponent);
// Convention __cdecl_ediesi: the destination and its size arrive in EDI/ESI, the format and its arguments on the stack. A model, not custom storage, because the decompiler drops custom register parameters at a varargs call site.
int snprintf(char * szDest, int32_t nDestSize, char * szFormat, ...);
bool __fastcall LaunchApplication(LPCSTR lpApplicationName, LPCSTR szCommandLine);
bool __stdcall FileExists(LPCSTR lpMultiByteStr);
FILE * __stdcall FileOpen(LPCSTR lpMultiByteStr);
bool __stdcall MakeDir(LPCSTR szPathName);
// The file-name part of szPath: what follows the last '/', '\' or ':'. The stack trace's
// address describer (00405250) expands it; 004046e0 is the copy the code generator keeps.
inline char * GetPathLeaf(char * szPath) {
    char* pSeparator = 0;
    char* pFound = strrchr(szPath, '/');
    if (pFound && pFound > pSeparator) {
      pSeparator = pFound;
    }

    pFound = strrchr(szPath, '\\');
    if (pFound && pFound > pSeparator) {
      pSeparator = pFound;
    }

    pFound = strrchr(szPath, ':');
    if (pFound && pFound > pSeparator) {
      pSeparator = pFound;
    }

    return pSeparator ? pSeparator + 1 : szPath;
}
}} // namespace crashy::internal
#if defined(_WIN32)
namespace crashy {
int __stdcall StackTrace(CONTEXT * pContext, DWORD dwThreadId, struct D2CrashFrameStrc * pFrameArray, uint32_t nSkipFrames);
char __stdcall GetThreadStackInfo(int * pStackSize, DWORD dwThreadId, LPCVOID * pnStackTop, LPCVOID * ppEsp);
bool GetThreadContext(uint32_t dwThreadId, LPCONTEXT pContext);
} // namespace crashy
#endif

// Process state owned by win/CrashStorage.cpp.
extern pfnSymGetModuleInfo64 pSymGetModuleInfo64;
extern pfnSymGetSymFromAddr64 pSymGetSymFromAddr64;
extern uint8_t bDebugSymbolsInitialized;
extern pfnSymGetLineFromAddr64 pSymGetLineFromAddr64;
#if defined(_WIN32)
extern HANDLE ghCurrentProcessHandle;

namespace crashy {
extern char gszSystemGlobalString[1024];
extern LPTOP_LEVEL_EXCEPTION_FILTER gpPreviousExceptionFilter;
} // namespace crashy
#endif

namespace crashy { namespace NDebugHelp {
extern pfnSymSetSearchPath pSymSetSearchPath;
extern pfnSymUnloadModule64 pSymUnloadModule64;
extern pfnSymFunctionTableAccess64 pSymFunctionTableAccess64;
extern pfnSymGetModuleBase64 pSymGetModuleBase64;
extern pfnStackWalk64 pStackWalk64;
extern pfnEnumerateLoadedModules64 pEnumerateLoadedModules64;
extern pfnSymInitialize pSymInitializeApi;
extern pfnSymGetOptions pSymGetOptionsApi;
extern uint8_t bEnableCrashDumps;
extern pfnSymSetOptions pSymSetOptionsApi;
extern pfnSymCleanup pSymCleanupApi;
extern HANDLE hCrashDumpCompleteEvent;
extern HANDLE hCrashDumpRequestEvent;
extern _RTL_CRITICAL_SECTION gMiniDumpCritSect;
extern pfnSymLoadModule64 pSymLoadModule64;
extern pfnMiniDumpWriteDump pMiniDumpWriteDumpApi;
extern pfnSymFindFileInPath pSymFindFileInPath;
extern HANDLE hDebugThread;
extern DWORD dwDebugThreadId;
#if defined(_WIN32)
extern pfnSymEnumerateModules64 pSymEnumerateModules64;
#endif
}} // namespace crashy::NDebugHelp

// The module walk.
#ifndef RECON_FPTD_pfnEnumProcessModules
#define RECON_FPTD_pfnEnumProcessModules
typedef BOOL (__stdcall *pfnEnumProcessModules)(HANDLE hProcess, void * lphModule, DWORD cb, LPDWORD lpcbNeeded);
#endif
#ifndef RECON_FPTD_pfnGetModuleInformation
#define RECON_FPTD_pfnGetModuleInformation
typedef BOOL (__stdcall *pfnGetModuleInformation)(HANDLE hProcess, void * hModule, void * lpmodinfo, DWORD cb);
#endif
#ifndef RECON_FPTD_pfnGetModuleBaseNameW
#define RECON_FPTD_pfnGetModuleBaseNameW
typedef DWORD (__stdcall *pfnGetModuleBaseNameW)(HANDLE hProcess, void * hModule, LPWSTR lpBaseName, DWORD nSize);
#endif

#if defined(_WIN32)
extern HMODULE gaEnumProcessModuleHandles[1024];
#endif

namespace crashy {
// Adds one loaded module to a walker's table (00404ab0). Only crashy's own /LTCG code calls it, so
// VC8 picks its convention: the image base in ECX, the other three on the stack, ret 0xc.
// codegen-chosen: __stdcall with the table before the image base, the declaration that link turns into it
bool __stdcall ExecuteEnumCallback(int * pModuleList, short * pModuleBase, LPCWSTR szModulePath, int32_t nPathLength);
} // namespace crashy
