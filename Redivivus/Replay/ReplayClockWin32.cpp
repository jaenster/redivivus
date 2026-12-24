// Redivivus' own code, not recovered from any Blizzard binary.
//
// The clock capture of a Windows build built with GCC (ReplayClockWin32.h).
#if defined(_WIN32) && defined(__GNUC__)

#include "Redivivus/Replay/ReplayClockWin32.h"

#include <cxxabi.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <mutex>
#include <vector>

#include <windows.h>

#include "Source/StormMac/Win32Posix/Win32PosixClock.h"

namespace Replay {
namespace Clock {
namespace Win32 {

namespace {

HookFn gpfnHook = nullptr;

// The module this code is linked into: the one whose imports are the game's.
HMODULE ThisModule() {
    HMODULE h = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(void *)&ThisModule, &h);
    return h;
}

IMAGE_NT_HEADERS * NtHeaders(HMODULE h) {
    BYTE * pBase = (BYTE *)h;
    const IMAGE_DOS_HEADER * pDos = (const IMAGE_DOS_HEADER *)pBase;
    if (!pBase || pDos->e_magic != IMAGE_DOS_SIGNATURE) {
        return nullptr;
    }
    IMAGE_NT_HEADERS * pNt = (IMAGE_NT_HEADERS *)(pBase + pDos->e_lfanew);
    return pNt->Signature == IMAGE_NT_SIGNATURE ? pNt : nullptr;
}

// ---- The symbol table ----

struct Function {
    uintptr_t nAddr;
    uint32_t nName;  // into gsNames
};

std::once_flag gtLoad;
std::vector<Function> * gpFunctions = nullptr;
std::string * gpsNames = nullptr;

// A COFF symbol name as the linker wrote it, to the name __cxa_demangle reads: i686 prefixes an
// underscore (a fastcall function an '@') and suffixes a stdcall or fastcall function '@<bytes>'.
std::string Demangle(std::string s) {
#if defined(__i386__)
    if (!s.empty() && (s[0] == '_' || s[0] == '@')) {
        s.erase(0, 1);
    }
    const size_t k = s.rfind('@');
    if (k != std::string::npos && k > 0 && k + 1 < s.size() && strspn(s.c_str() + k + 1, "0123456789") == s.size() - k - 1) {
        s.erase(k);
    }
#endif
    int nStatus = 0;
    char * sz = s.compare(0, 2, "_Z") == 0 ? abi::__cxa_demangle(s.c_str(), nullptr, nullptr, &nStatus) : nullptr;
    if (sz) {
        s = sz;
        free(sz);
    }
    return s;
}

bool ReadAt(HANDLE hFile, uint32_t nOffset, void * p, uint32_t n) {
    LARGE_INTEGER t;
    t.QuadPart = nOffset;
    DWORD nRead = 0;
    return SetFilePointerEx(hFile, t, nullptr, FILE_BEGIN) && ReadFile(hFile, p, n, &nRead, nullptr) && nRead == n;
}

// The functions of the module's COFF symbol table (storage class external or static, function
// type, in an executable section), sorted by address.
void Load() {
    gpFunctions = new std::vector<Function>();
    gpsNames = new std::string();
    const HMODULE hModule = ThisModule();
    const IMAGE_NT_HEADERS * pNt = NtHeaders(hModule);
    if (!pNt || !pNt->FileHeader.PointerToSymbolTable || !pNt->FileHeader.NumberOfSymbols) {
        return;
    }
    const IMAGE_SECTION_HEADER * pSections = IMAGE_FIRST_SECTION(pNt);
    const uint32_t nSections = pNt->FileHeader.NumberOfSections;
    wchar_t szPath[MAX_PATH * 2];
    const DWORD nPath = GetModuleFileNameW(hModule, szPath, sizeof(szPath) / sizeof(szPath[0]));
    if (!nPath || nPath >= sizeof(szPath) / sizeof(szPath[0])) {
        return;
    }
    HANDLE hFile = CreateFileW(szPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return;
    }
    constexpr uint32_t kSymbolSize = 18;  // IMAGE_SIZEOF_SYMBOL
    const uint32_t nSymbols = pNt->FileHeader.NumberOfSymbols;
    const uint32_t nAt = pNt->FileHeader.PointerToSymbolTable;
    std::vector<uint8_t> aSymbols((size_t)nSymbols * kSymbolSize);
    uint32_t nStrings = 0;
    std::vector<char> aStrings;
    bool bOk = ReadAt(hFile, nAt, aSymbols.data(), (uint32_t)aSymbols.size()) && ReadAt(hFile, nAt + (uint32_t)aSymbols.size(), &nStrings, 4);
    if (bOk && nStrings > 4) {
        aStrings.resize(nStrings + 1, 0);
        bOk = ReadAt(hFile, nAt + (uint32_t)aSymbols.size(), aStrings.data(), nStrings);
    }
    CloseHandle(hFile);
    if (!bOk) {
        return;
    }
    const uintptr_t nBase = (uintptr_t)hModule;
    for (uint32_t i = 0; i < nSymbols; i++) {
        const uint8_t * p = aSymbols.data() + (size_t)i * kSymbolSize;
        uint32_t nValue, nLong[2];
        int16_t nSection;
        uint16_t nType;
        memcpy(nLong, p, 8);
        memcpy(&nValue, p + 8, 4);
        memcpy(&nSection, p + 12, 2);
        memcpy(&nType, p + 14, 2);
        const uint8_t nClass = p[16];
        const uint8_t nAux = p[17];
        const bool bFunction = (nType & 0x30) == (IMAGE_SYM_DTYPE_FUNCTION << 4);
        if (bFunction && (nClass == IMAGE_SYM_CLASS_EXTERNAL || nClass == IMAGE_SYM_CLASS_STATIC) && nSection > 0 && (uint32_t)nSection <= nSections &&
            (pSections[nSection - 1].Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
            std::string sName;
            if (nLong[0] == 0) {
                if (nLong[1] < nStrings) {
                    sName = aStrings.data() + nLong[1];
                }
            } else {
                sName.assign((const char *)p, strnlen((const char *)p, 8));
            }
            gpFunctions->push_back(Function{nBase + pSections[nSection - 1].VirtualAddress + nValue, (uint32_t)gpsNames->size()});
            *gpsNames += Demangle(sName);
            gpsNames->push_back('\0');
        }
        i += nAux;
    }
    std::sort(gpFunctions->begin(), gpFunctions->end(), [](const Function & a, const Function & b) { return a.nAddr < b.nAddr; });
}

// ---- The import table ----

struct Patched {
    void ** ppSlot;
    void * pOld;
};

std::vector<Patched> * gpPatched = nullptr;

typedef DWORD(WINAPI * PfnTick)();
typedef BOOL(WINAPI * PfnCounter)(LARGE_INTEGER *);
typedef void(WINAPI * PfnSystemTime)(LPSYSTEMTIME);
typedef __time32_t(__cdecl * PfnTime32)(__time32_t *);

PfnTick gpfnGetTickCount = nullptr;
PfnTick gpfnTimeGetTime = nullptr;
PfnCounter gpfnQueryPerformanceCounter = nullptr;
PfnSystemTime gpfnGetSystemTime = nullptr;
PfnSystemTime gpfnGetLocalTime = nullptr;
PfnTime32 gpfnTime32 = nullptr;

uint64_t Hooked(uint32_t nClock, uint64_t nValue, const void * pCaller) {
    const HookFn pfn = gpfnHook;
    return pfn ? pfn(nClock, nValue, pCaller) : nValue;
}

DWORD WINAPI HookGetTickCount() {
    return (DWORD)Hooked(kWin32PosixClockGetTickCount, gpfnGetTickCount(), __builtin_return_address(0));
}

DWORD WINAPI HookTimeGetTime() {
    return (DWORD)Hooked(kWin32PosixClockTimeGetTime, gpfnTimeGetTime(), __builtin_return_address(0));
}

BOOL WINAPI HookQueryPerformanceCounter(LARGE_INTEGER * pCount) {
    const BOOL b = gpfnQueryPerformanceCounter(pCount);
    pCount->QuadPart = (LONGLONG)Hooked(kWin32PosixClockQueryPerformanceCounter, (uint64_t)pCount->QuadPart, __builtin_return_address(0));
    return b;
}

// The real-time clock in FILETIME units (UTC), through the hook.
uint64_t RealTimeNow(uint32_t nClock, const void * pCaller) {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return Hooked(nClock, ((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime, pCaller);
}

FILETIME ToFileTime(uint64_t n) {
    FILETIME t;
    t.dwLowDateTime = (DWORD)n;
    t.dwHighDateTime = (DWORD)(n >> 32);
    return t;
}

void WINAPI HookGetSystemTime(LPSYSTEMTIME pTime) {
    const FILETIME t = ToFileTime(RealTimeNow(kWin32PosixClockGetSystemTime, __builtin_return_address(0)));
    if (!FileTimeToSystemTime(&t, pTime)) {
        gpfnGetSystemTime(pTime);
    }
}

void WINAPI HookGetLocalTime(LPSYSTEMTIME pTime) {
    const FILETIME t = ToFileTime(RealTimeNow(kWin32PosixClockGetLocalTime, __builtin_return_address(0)));
    FILETIME tLocal;
    if (!FileTimeToLocalFileTime(&t, &tLocal) || !FileTimeToSystemTime(&tLocal, pTime)) {
        gpfnGetLocalTime(pTime);
    }
}

__time32_t __cdecl HookTime32(__time32_t * pTime) {
    const __time32_t nTime = (__time32_t)(uint32_t)Hooked(kWin32PosixClockTime32, (uint32_t)gpfnTime32(nullptr), __builtin_return_address(0));
    if (pTime) {
        *pTime = nTime;
    }
    return nTime;
}

struct Import {
    const char * szName;
    void * pHook;
    void ** ppReal;
};

const Import kImports[] = {
    {"GetTickCount", (void *)&HookGetTickCount, (void **)&gpfnGetTickCount},
    {"timeGetTime", (void *)&HookTimeGetTime, (void **)&gpfnTimeGetTime},
    {"QueryPerformanceCounter", (void *)&HookQueryPerformanceCounter, (void **)&gpfnQueryPerformanceCounter},
    {"GetSystemTime", (void *)&HookGetSystemTime, (void **)&gpfnGetSystemTime},
    {"GetLocalTime", (void *)&HookGetLocalTime, (void **)&gpfnGetLocalTime},
    {"_time32", (void *)&HookTime32, (void **)&gpfnTime32},
};

#if defined(__x86_64__) && !defined(_UCRT)
// The slot d2_crt_x64.cpp fills where msvcrt's import library has no _time32: it is not in the
// import table, so Install() points it at the hook by itself.
extern "C" __time32_t(__cdecl * __imp__time32)(__time32_t *);
#define REPLAY_CLOCK_TIME32_SLOT 1
#else
#define REPLAY_CLOCK_TIME32_SLOT 0
#endif

void SetSlot(void ** ppSlot, void * p) {
    DWORD nOld = 0;
    if (VirtualProtect(ppSlot, sizeof(void *), PAGE_READWRITE, &nOld)) {
        *ppSlot = p;
        VirtualProtect(ppSlot, sizeof(void *), nOld, &nOld);
    }
}

}  // namespace

bool HasSymbols() {
    std::call_once(gtLoad, Load);
    return !gpFunctions->empty();
}

bool Install(HookFn pfnHook) {
    if (!HasSymbols()) {
        return false;
    }
    gpfnHook = pfnHook;
    if (gpPatched) {
        return true;
    }
    gpPatched = new std::vector<Patched>();
    const HMODULE hModule = ThisModule();
    BYTE * pBase = (BYTE *)hModule;
    const IMAGE_NT_HEADERS * pNt = NtHeaders(hModule);
    const IMAGE_DATA_DIRECTORY & d = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!d.VirtualAddress) {
        return true;
    }
    // By the import's name (the lookup table), whichever DLL exports it: kernel32, winmm, msvcrt or
    // the UCRT's api-ms-win-crt-time.
    for (const IMAGE_IMPORT_DESCRIPTOR * pImp = (const IMAGE_IMPORT_DESCRIPTOR *)(pBase + d.VirtualAddress); pImp->Name; pImp++) {
        if (!pImp->OriginalFirstThunk) {
            continue;
        }
        const IMAGE_THUNK_DATA * pName = (const IMAGE_THUNK_DATA *)(pBase + pImp->OriginalFirstThunk);
        IMAGE_THUNK_DATA * pSlot = (IMAGE_THUNK_DATA *)(pBase + pImp->FirstThunk);
        for (; pName->u1.AddressOfData; pName++, pSlot++) {
            if (IMAGE_SNAP_BY_ORDINAL(pName->u1.Ordinal)) {
                continue;
            }
            const char * szName = (const char *)((const IMAGE_IMPORT_BY_NAME *)(pBase + pName->u1.AddressOfData))->Name;
            for (const Import & t : kImports) {
                if (strcmp(szName, t.szName) != 0) {
                    continue;
                }
                void ** ppSlot = (void **)&pSlot->u1.Function;
                if (!*t.ppReal) {
                    *t.ppReal = *ppSlot;
                }
                gpPatched->push_back(Patched{ppSlot, *ppSlot});
                SetSlot(ppSlot, t.pHook);
            }
        }
    }
#if REPLAY_CLOCK_TIME32_SLOT
    if ((void *)__imp__time32 != (void *)&HookTime32) {
        void ** ppSlot = (void **)&__imp__time32;
        if (!gpfnTime32) {
            gpfnTime32 = __imp__time32;
        }
        gpPatched->push_back(Patched{ppSlot, *ppSlot});
        SetSlot(ppSlot, (void *)&HookTime32);
    }
#endif
    return true;
}

void Uninstall() {
    gpfnHook = nullptr;
    if (!gpPatched) {
        return;
    }
    for (const Patched & t : *gpPatched) {
        SetSlot(t.ppSlot, t.pOld);
    }
    delete gpPatched;
    gpPatched = nullptr;
}

std::string FunctionAt(const void * p) {
    if (!p || !HasSymbols()) {
        return std::string();
    }
    const uintptr_t n = (uintptr_t)p;
    auto it = std::upper_bound(gpFunctions->begin(), gpFunctions->end(), n, [](uintptr_t v, const Function & f) { return v < f.nAddr; });
    if (it == gpFunctions->begin()) {
        return std::string();
    }
    --it;
    return std::string(gpsNames->c_str() + it->nName);
}

const void * FrameAbove(const void * pCaller) {
    void * a[24];
    const USHORT n = RtlCaptureStackBackTrace(0, 24, a, nullptr);
    for (USHORT i = 0; i + 1 < n; i++) {
        if (a[i] == pCaller) {
            return a[i + 1];
        }
    }
    return nullptr;
}

}  // namespace Win32
}  // namespace Clock
}  // namespace Replay

#endif
