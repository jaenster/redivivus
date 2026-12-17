// Redivivus' own code, not recovered from any Blizzard binary.
//
// The engine's halts, told to the host (rd_server_config.on_halt) through Fog's server-build hook
// (ErrorManager.h gpfnServerHaltHook), before the engine writes its report and ends the process.
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "Source/Fog/Src/ErrorManager.h"
#include "Redivivus/Server/ServerInternal.h"

namespace Redivivus::Server {
namespace {

void (RD_CALL * gpfnOnHalt)(void *, const char *, int32_t, const char *) = nullptr;
void * gpHaltUser = nullptr;
volatile LONG gnHalted = 0;

const char * BaseName(const char * szPath) {
    const char * p = szPath;
    for (const char * q = szPath; *q; q++) {
        if (*q == '/' || *q == '\\') {
            p = q + 1;
        }
    }
    return p;
}

// "<file>+0x<offset>": the program or library pCode is in, and its offset from that file's load
// address. "?" when the platform cannot tell.
void Where(void * pCode, char * szOut, size_t nSize) {
    const char * szFile = nullptr;
    uintptr_t nBase = 0;
#if defined(_WIN32)
    HMODULE hModule = nullptr;
    char szPath[MAX_PATH];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)pCode, &hModule) &&
        GetModuleFileNameA(hModule, szPath, sizeof(szPath))) {
        szFile = szPath;
        nBase = (uintptr_t)hModule;
    }
#else
    Dl_info tInfo;
    if (dladdr(pCode, &tInfo) && tInfo.dli_fname && tInfo.dli_fbase) {
        szFile = tInfo.dli_fname;
        nBase = (uintptr_t)tInfo.dli_fbase;
    }
#endif
    if (szFile) {
        snprintf(szOut, nSize, "%s+0x%llx", BaseName(szFile), (unsigned long long)((uintptr_t)pCode - nBase));
    } else {
        snprintf(szOut, nSize, "?");
    }
}

void OnHalt(int32_t nLine, void * pAddress, void * pCaller, const char * szContext) {
    // Once: a halt inside the host's callback ends the process as the engine would.
    if (!gpfnOnHalt || InterlockedExchange(&gnHalted, 1) != 0) {
        return;
    }
    char szWhere[512];
    char szReport[1024];
    Where(pCaller, szWhere, sizeof(szWhere));
    // The line ErrorHandler is given (UnrecoverableInternalErrorHalt), with the line itself.
    if (szContext) {
        snprintf(szReport, sizeof(szReport), "Unrecoverable internal error %08llx (line %d): %s",
                 (unsigned long long)(uintptr_t)pAddress, (int)nLine, szContext);
    } else {
        snprintf(szReport, sizeof(szReport), "Unrecoverable internal error %08llx (line %d)",
                 (unsigned long long)(uintptr_t)pAddress, (int)nLine);
    }
    Log(RD_LOG_ERROR, "the engine halted at %s: %s", szWhere, szReport);
    gpfnOnHalt(gpHaltUser, szWhere, nLine, szReport);
}

}  // namespace

void SetHaltHandler(void (RD_CALL * pfnOnHalt)(void *, const char *, int32_t, const char *), void * pUser) {
    gpfnOnHalt = pfnOnHalt;
    gpHaltUser = pUser;
    Fog::Src::ErrorManager::gpfnServerHaltHook = pfnOnHalt ? &OnHalt : nullptr;
}

}  // namespace Redivivus::Server
