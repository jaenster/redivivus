// Redivivus' own code, not recovered from any Blizzard binary.
//
// The clock as a replay input (ReplayClock.h).
#include "Redivivus/Replay/ReplayClock.h"

#include <stdio.h>

#include <thread>

#if !defined(_WIN32)
#include <execinfo.h>
#include <stdlib.h>
#endif

#include "Source/D2Headers/D2Arch.h"

#if !defined(_WIN32) && D2_BACKEND_POSIX
#include <cxxabi.h>
#include <dlfcn.h>
#include <string.h>

#include <mutex>
#include <unordered_map>

#if defined(__linux__)
#include <elf.h>
#include <link.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <vector>
#endif

#include "Source/StormMac/Win32Posix/Win32PosixClock.h"
#define REPLAY_CLOCK_HOOK 1
#define REPLAY_CLOCK_WIN32 0
extern "C" uint32_t GetTickCount();
#elif defined(_WIN32) && defined(__GNUC__)
// The import table instead of the shim (ReplayClockWin32.h).
#include <string.h>

#include <mutex>
#include <unordered_map>

#include "Redivivus/Replay/ReplayClockWin32.h"
#include "Source/StormMac/Win32Posix/Win32PosixClock.h"
#define REPLAY_CLOCK_HOOK 1
#define REPLAY_CLOCK_WIN32 1
#else
#define REPLAY_CLOCK_HOOK 0
#define REPLAY_CLOCK_WIN32 0
#endif

#if defined(_WIN32)
#include <windows.h>
#endif

namespace Replay {
namespace Clock {

namespace {

enum class Mode { Off, Recording, Serving };

Mode geMode = Mode::Off;
std::thread::id gtThread;
Sink gfnSink;
std::deque<std::pair<uint32_t, uint64_t>> * gpQueue = nullptr;
uint32_t * gpnMismatches = nullptr;
std::string * gpsFirst = nullptr;
uint32_t gnServed = 0;

bool gbHostRead = false;           // TickCount() is reading

// By Win32PosixClockId (1, 2, 3, 5, 6, 7).
const char * ClockName(uint32_t n) {
    static const char * const a[] = {nullptr, "GetTickCount", "timeGetTime", "QueryPerformanceCounter", nullptr, "GetSystemTime", "GetLocalTime",
                                     "_time32"};
    return n < sizeof(a) / sizeof(a[0]) && a[n] ? a[n] : "clock";
}

void DescribeFirst(uint32_t nClock) {
    if (!gpsFirst || !gpsFirst->empty()) {
        return;
    }
    char sz[256];
    if (gpQueue->empty()) {
        snprintf(sz, sizeof(sz), "clock read %u (%s, clock %u) asked for more clock reads than the recording holds here", gnServed + 1, ClockName(nClock), nClock);
    } else {
        snprintf(sz, sizeof(sz), "clock read %u (%s, clock %u) where the recording holds %s (clock %u)", gnServed + 1, ClockName(nClock), nClock,
            ClockName(gpQueue->front().first), gpQueue->front().first);
    }
    *gpsFirst = sz;
#if !defined(_WIN32)
    void * a[12];
    const int n = backtrace(a, 12);
    char ** pp = backtrace_symbols(a, n);
    if (pp) {
        *gpsFirst += "; asked from:";
        for (int i = 2; i < n; i++) {
            *gpsFirst += "\n    ";
            *gpsFirst += pp[i];
        }
        free(pp);
    }
#endif
}

#if REPLAY_CLOCK_HOOK
// What kind of code a return address lies in, by the name of its function (ReplayClock.h).
enum class Site : uint8_t { Other, Server, HighRes };

bool StartsWith(const std::string & s, const char * szPrefix) {
    return s.compare(0, strlen(szPrefix), szPrefix) == 0;
}

#if defined(__linux__)
// The functions of one ELF module's symbol table. dladdr reads the dynamic symbols only, which
// never hold a file-static function; on macOS it reads the full table.
struct ElfFunctions {
    struct Function {
        uintptr_t nStart;
        uintptr_t nEnd;
        uint32_t nName;
    };
    std::vector<Function> aFunctions;  // by nStart, relative to the module's load address
    std::string sNames;

    explicit ElfFunctions(const char * szPath) {
        std::ifstream tFile(szPath, std::ios::binary);
        const std::string s((std::istreambuf_iterator<char>(tFile)), std::istreambuf_iterator<char>());
        ElfW(Ehdr) tHeader;
        if (s.size() < sizeof(tHeader) || memcmp(s.data(), ELFMAG, SELFMAG) != 0) {
            return;
        }
        memcpy(&tHeader, s.data(), sizeof(tHeader));
        std::vector<ElfW(Shdr)> aSections(tHeader.e_shnum);
        const size_t nSectionBytes = aSections.size() * sizeof(ElfW(Shdr));
        if (tHeader.e_shentsize != sizeof(ElfW(Shdr)) || tHeader.e_shoff > s.size() || nSectionBytes > s.size() - tHeader.e_shoff) {
            return;
        }
        memcpy(aSections.data(), s.data() + tHeader.e_shoff, nSectionBytes);
        auto Inside = [&s](const ElfW(Shdr) & t) { return t.sh_offset <= s.size() && t.sh_size <= s.size() - t.sh_offset; };
        for (const ElfW(Shdr) & tSymbols : aSections) {
            if (tSymbols.sh_type != SHT_SYMTAB || tSymbols.sh_link >= aSections.size() || !Inside(tSymbols) || !Inside(aSections[tSymbols.sh_link])) {
                continue;
            }
            sNames.assign(s, aSections[tSymbols.sh_link].sh_offset, aSections[tSymbols.sh_link].sh_size);
            for (size_t i = 0; i < tSymbols.sh_size / sizeof(ElfW(Sym)); i++) {
                ElfW(Sym) tSymbol;
                memcpy(&tSymbol, s.data() + tSymbols.sh_offset + i * sizeof(tSymbol), sizeof(tSymbol));
                if ((tSymbol.st_info & 0xf) == STT_FUNC && tSymbol.st_shndx != SHN_UNDEF && tSymbol.st_size && tSymbol.st_name < sNames.size()) {
                    aFunctions.push_back({(uintptr_t)tSymbol.st_value, (uintptr_t)(tSymbol.st_value + tSymbol.st_size), (uint32_t)tSymbol.st_name});
                }
            }
            break;
        }
        std::sort(aFunctions.begin(), aFunctions.end(), [](const Function & a, const Function & b) { return a.nStart < b.nStart; });
    }

    const char * At(uintptr_t n) const {
        auto it = std::upper_bound(aFunctions.begin(), aFunctions.end(), n, [](uintptr_t v, const Function & f) { return v < f.nStart; });
        return it != aFunctions.begin() && n < (--it)->nEnd ? sNames.c_str() + it->nName : nullptr;
    }
};

// The symbol of p in the module this code is linked into; null for another module's.
const char * OwnSymbolAt(const void * p) {
    struct Module {
        const void * pBase = nullptr;
        uintptr_t nLoad = 0;
        std::string sPath;
        Module() {
            Dl_info tInfo;
            link_map * pMap = nullptr;
            if (dladdr1((const void *)&OwnSymbolAt, &tInfo, (void **)&pMap, RTLD_DL_LINKMAP) && pMap) {
                pBase = tInfo.dli_fbase;
                nLoad = (uintptr_t)pMap->l_addr;
                // The executable's own link map has no name.
                sPath = pMap->l_name && *pMap->l_name ? pMap->l_name : "/proc/self/exe";
            }
        }
    };
    static const Module tModule;
    static const ElfFunctions tFunctions(tModule.sPath.c_str());
    Dl_info tInfo;
    if (!tModule.pBase || !dladdr(p, &tInfo) || tInfo.dli_fbase != tModule.pBase) {
        return nullptr;
    }
    return tFunctions.At((uintptr_t)p - tModule.nLoad);
}
#endif

// The demangled name of the function p lies in ("" when none).
std::string FunctionAt(const void * p) {
#if REPLAY_CLOCK_WIN32
    return Win32::FunctionAt(p);
#else
    if (!p) {
        return std::string();
    }
    const char * szName = nullptr;
#if defined(__linux__)
    szName = OwnSymbolAt(p);
#endif
    Dl_info tInfo;
    if (!szName && dladdr(p, &tInfo)) {
        szName = tInfo.dli_sname;
    }
    if (!szName) {
        return std::string();
    }
    int nStatus = 0;
    char * sz = abi::__cxa_demangle(szName, nullptr, nullptr, &nStatus);
    const std::string s = sz ? sz : szName;
    free(sz);
    return s;
#endif
}

Site Classify(const void * p) {
    static std::mutex tLock;
    static std::unordered_map<const void *, Site> tSites;
    std::lock_guard<std::mutex> g(tLock);
    const auto it = tSites.find(p);
    if (it != tSites.end()) {
        return it->second;
    }
    Site e = Site::Other;
    const std::string s = FunctionAt(p);
    if (!s.empty()) {
        if (StartsWith(s, "D2Game::GAME::Server::SrvProcessAllGames(") || StartsWith(s, "D2Game::GAME::Server::QServerDispatchAndCleanup(")) {
            e = Site::Other;
        } else if (StartsWith(s, "D2Game::") || StartsWith(s, "D2Common::")) {
            e = Site::Server;
        } else if (StartsWith(s, "Fog::Src::LogManager::GetHighResolutionTime(")) {
            e = Site::HighRes;
        }
    }
    tSites.emplace(p, e);
    return e;
}

// The return address one frame above pCaller on this thread's stack.
const void * FrameAbove(const void * pCaller) {
#if REPLAY_CLOCK_WIN32
    return Win32::FrameAbove(pCaller);
#else
    void * a[24];
    const int n = backtrace(a, 24);
    for (int i = 0; i + 1 < n; i++) {
        if (a[i] == pCaller) {
            return a[i + 1];
        }
    }
    return nullptr;
#endif
}

uint64_t Hook(uint32_t nClock, uint64_t nValue, const void * pCaller) {
    if (geMode == Mode::Off || std::this_thread::get_id() != gtThread) {
        return nValue;
    }
    if (!gbHostRead) {
        const Site e = Classify(pCaller);
        if (e == Site::Other || (e == Site::HighRes && Classify(FrameAbove(pCaller)) != Site::Server)) {
            return nValue;
        }
    }
    if (geMode == Mode::Recording) {
        gfnSink(nClock, nValue);
        return nValue;
    }
    if (gpQueue->empty() || gpQueue->front().first != nClock) {
        DescribeFirst(nClock);
        (*gpnMismatches)++;
        return nValue;
    }
    gnServed++;
    const uint64_t v = gpQueue->front().second;
    gpQueue->pop_front();
    return v;
}
#endif

// Points the clocks at Hook.
void Attach() {
#if REPLAY_CLOCK_WIN32
    Win32::Install(Hook);
#elif REPLAY_CLOCK_HOOK
    gpfnWin32PosixClockHook = Hook;
#endif
}

}  // namespace

bool Available() {
#if REPLAY_CLOCK_WIN32
    return Win32::HasSymbols();
#else
    return REPLAY_CLOCK_HOOK != 0;
#endif
}

void StartRecording(Sink fnSink) {
    gfnSink = std::move(fnSink);
    gtThread = std::this_thread::get_id();
    geMode = Mode::Recording;
    Attach();
}

void StartServing(std::deque<std::pair<uint32_t, uint64_t>> * pQueue, uint32_t * pnMismatches, std::string * psFirst) {
    gpQueue = pQueue;
    gpnMismatches = pnMismatches;
    gpsFirst = psFirst;
    gnServed = 0;
    gtThread = std::this_thread::get_id();
    geMode = Mode::Serving;
    Attach();
}

uint32_t TickCount() {
    gbHostRead = true;
    const uint32_t n = (uint32_t)GetTickCount();
    gbHostRead = false;
    return n;
}

bool Captures(const void * pCaller, const void * pNext) {
#if REPLAY_CLOCK_HOOK
    const Site e = Classify(pCaller);
    return e == Site::Server || (e == Site::HighRes && Classify(pNext) == Site::Server);
#else
    (void)pCaller;
    (void)pNext;
    return false;
#endif
}

void Stop() {
#if REPLAY_CLOCK_WIN32
    Win32::Uninstall();
#elif REPLAY_CLOCK_HOOK
    gpfnWin32PosixClockHook = nullptr;
#endif
    geMode = Mode::Off;
    gfnSink = nullptr;
    gpQueue = nullptr;
    gpnMismatches = nullptr;
    gpsFirst = nullptr;
}

}  // namespace Clock
}  // namespace Replay
