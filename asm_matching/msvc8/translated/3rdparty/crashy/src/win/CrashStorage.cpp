// The crash reporter's process state and dynamically loaded API pointers.
// These definitions belong to the data ranges at 0074c6e4 and 0098a280.
#include "3rdparty/crashy/src/win/WinUtils.h"

char gszCrashLogTempDir[1024] = {0}; D2_GLOBAL_GUARD(gszCrashLogTempDir, "gszCrashLogTempDir");

// Three pointers that no code reads, in front of the process handle (0074c6e4-0074c6ef): the error
// reporter's check host and the minidump thread's name and file stem.
const char* gszInternalCheckHost = "internalcheck.corp.blizzard.net"; D2_GLOBAL_GUARD(gszInternalCheckHost, "gszInternalCheckHost");
const char* gszMiniDumpThreadName = "MiniDump Thread"; D2_GLOBAL_GUARD(gszMiniDumpThreadName, "gszMiniDumpThreadName");
const char* gszMiniDumpName = "MiniDump"; D2_GLOBAL_GUARD(gszMiniDumpName, "gszMiniDumpName");
pfnSymGetModuleInfo64 pSymGetModuleInfo64 = (pfnSymGetModuleInfo64)0; D2_GLOBAL_GUARD(pSymGetModuleInfo64, "pSymGetModuleInfo64");
pfnSymGetSymFromAddr64 pSymGetSymFromAddr64 = (pfnSymGetSymFromAddr64)0; D2_GLOBAL_GUARD(pSymGetSymFromAddr64, "pSymGetSymFromAddr64");
uint8_t bDebugSymbolsInitialized = 0; D2_GLOBAL_GUARD(bDebugSymbolsInitialized, "bDebugSymbolsInitialized");
D2CrashDumpRequestStrc * pCrashDumpInfo = 0; D2_GLOBAL_GUARD(pCrashDumpInfo, "pCrashDumpInfo");
pfnSymGetLineFromAddr64 pSymGetLineFromAddr64 = (pfnSymGetLineFromAddr64)0; D2_GLOBAL_GUARD(pSymGetLineFromAddr64, "pSymGetLineFromAddr64");
_RTL_CRITICAL_SECTION gDbgHelpCritSect = {0}; D2_GLOBAL_GUARD(gDbgHelpCritSect, "gDbgHelpCritSect");
char szCustomSymbolSearchPath[32768] = {0}; D2_GLOBAL_GUARD(szCustomSymbolSearchPath, "szCustomSymbolSearchPath");
HMODULE gaEnumProcessModuleHandles[1024] = {0}; D2_GLOBAL_GUARD(gaEnumProcessModuleHandles, "gaEnumProcessModuleHandles");
pfnFogExceptionFilter gpCurrentExceptionFilter = (pfnFogExceptionFilter)0; D2_GLOBAL_GUARD(gpCurrentExceptionFilter, "gpCurrentExceptionFilter");
void * gpCurrentExceptionContext = 0; D2_GLOBAL_GUARD(gpCurrentExceptionContext, "gpCurrentExceptionContext");
#if defined(_WIN32)
HANDLE ghCurrentProcessHandle = INVALID_HANDLE_VALUE; D2_GLOBAL_GUARD(ghCurrentProcessHandle, "ghCurrentProcessHandle");
#endif

#if defined(_WIN32)
namespace crashy {
char gszSystemGlobalString[1024] = {0}; D2_GLOBAL_GUARD(gszSystemGlobalString, "gszSystemGlobalString");
LPTOP_LEVEL_EXCEPTION_FILTER gpPreviousExceptionFilter = nullptr; D2_GLOBAL_GUARD(gpPreviousExceptionFilter, "crashy::gpPreviousExceptionFilter");
} // namespace crashy
#endif

namespace crashy { namespace NDebugHelp {
pfnSymSetSearchPath pSymSetSearchPath = (pfnSymSetSearchPath)0; D2_GLOBAL_GUARD(pSymSetSearchPath, "pSymSetSearchPath");
pfnSymUnloadModule64 pSymUnloadModule64 = (pfnSymUnloadModule64)0; D2_GLOBAL_GUARD(pSymUnloadModule64, "pSymUnloadModule64");
pfnSymFunctionTableAccess64 pSymFunctionTableAccess64 = (pfnSymFunctionTableAccess64)0; D2_GLOBAL_GUARD(pSymFunctionTableAccess64, "pSymFunctionTableAccess64");
pfnSymGetModuleBase64 pSymGetModuleBase64 = (pfnSymGetModuleBase64)0; D2_GLOBAL_GUARD(pSymGetModuleBase64, "pSymGetModuleBase64");
pfnStackWalk64 pStackWalk64 = (pfnStackWalk64)0; D2_GLOBAL_GUARD(pStackWalk64, "pStackWalk64");
pfnEnumerateLoadedModules64 pEnumerateLoadedModules64 = (pfnEnumerateLoadedModules64)0; D2_GLOBAL_GUARD(pEnumerateLoadedModules64, "pEnumerateLoadedModules64");
pfnSymInitialize pSymInitializeApi = (pfnSymInitialize)0; D2_GLOBAL_GUARD(pSymInitializeApi, "pSymInitializeApi");
pfnSymGetOptions pSymGetOptionsApi = (pfnSymGetOptions)0; D2_GLOBAL_GUARD(pSymGetOptionsApi, "pSymGetOptionsApi");
uint8_t bEnableCrashDumps = 0; D2_GLOBAL_GUARD(bEnableCrashDumps, "bEnableCrashDumps");
pfnSymSetOptions pSymSetOptionsApi = (pfnSymSetOptions)0; D2_GLOBAL_GUARD(pSymSetOptionsApi, "pSymSetOptionsApi");
pfnSymCleanup pSymCleanupApi = (pfnSymCleanup)0; D2_GLOBAL_GUARD(pSymCleanupApi, "pSymCleanupApi");
HANDLE hCrashDumpCompleteEvent = 0; D2_GLOBAL_GUARD(hCrashDumpCompleteEvent, "hCrashDumpCompleteEvent");
HANDLE hCrashDumpRequestEvent = 0; D2_GLOBAL_GUARD(hCrashDumpRequestEvent, "hCrashDumpRequestEvent");
_RTL_CRITICAL_SECTION gMiniDumpCritSect = {0}; D2_GLOBAL_GUARD(gMiniDumpCritSect, "gMiniDumpCritSect");
pfnSymLoadModule64 pSymLoadModule64 = (pfnSymLoadModule64)0; D2_GLOBAL_GUARD(pSymLoadModule64, "pSymLoadModule64");
pfnMiniDumpWriteDump pMiniDumpWriteDumpApi = (pfnMiniDumpWriteDump)0; D2_GLOBAL_GUARD(pMiniDumpWriteDumpApi, "pMiniDumpWriteDumpApi");
pfnSymFindFileInPath pSymFindFileInPath = (pfnSymFindFileInPath)0; D2_GLOBAL_GUARD(pSymFindFileInPath, "pSymFindFileInPath");

// The crash-dump request thread NDebugHelp::Initialize starts and NDebugHelp::Terminate joins.
HANDLE hDebugThread; D2_GLOBAL_GUARD_BSS(hDebugThread, "hDebugThread");
DWORD dwDebugThreadId; D2_GLOBAL_GUARD_BSS(dwDebugThreadId, "dwDebugThreadId");
#if defined(_WIN32)
pfnSymEnumerateModules64 pSymEnumerateModules64; D2_GLOBAL_GUARD_BSS(pSymEnumerateModules64, "crashy::NDebugHelp::pSymEnumerateModules64");
#endif
}} // namespace crashy::NDebugHelp
