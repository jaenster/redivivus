// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's small entry points: the 512-step sine table and its stubs (FogRoot.cpp), the executable
// folder and the module list of Debug.cpp, and the SFile helpers round 1 left: the system record,
// the buffer offset, the Mac path helpers and the calendar before year 1. Pure: no tables.
#include "Source/Fog/FogRoot.h"
#include "Source/Fog/Debug.h"
#include "Source/Fog/Source/SFile.h"
#include "Source/Fog/Memory.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include <string>
#include <vector>

namespace {

// The most blocks the module-list case allocates while looking for its two freed nodes.
const size_t kMaxRefills = 1u << 16;

namespace SFile = Fog::Source::SFile;

const double kPi = 3.14159265358979323846;

char gszFile[] = "fog_root_test.cpp";

}  // namespace

TEST_CASE("fog: the sine table holds sin(2 pi i / 512)") {
    CHECK(Fog::MathSinTableF32Get(0) == 0.0f);
    CHECK(Fog::MathSinTableF32Get(128) == 1.0f);
    int nOff = 0;
    for (uint32_t i = 0; i < 512; i++) {
        const double fExpected = sin(2.0 * kPi * (double)i / 512.0);
        if (fabs((double)Fog::MathSinTableF32Get(i) - fExpected) > 1e-6) {
            nOff++;
        }
    }
    CHECK(nOff == 0);
    CHECK(Fog::MathSinTableF32Get(384) == doctest::Approx(-1.0).epsilon(1e-6));
    // The index wraps at 512.
    CHECK(Fog::MathSinTableF32Get(512 + 128) == 1.0f);
    CHECK(Fog::MathSinTableF32Get(0xffffffffu) == Fog::MathSinTableF32Get(511));
}

TEST_CASE("fog: the offset sine table read is the cosine") {
    // Index + 128 (a quarter turn): cos(2 pi i / 512).
    CHECK(Fog::MathSinTableF32GetOffset(0) == 1.0f);
    CHECK(Fog::MathSinTableF32GetOffset(-128) == 0.0f);
    int nOff = 0;
    for (int32_t i = -512; i < 1024; i += 7) {
        const double fExpected = cos(2.0 * kPi * (double)i / 512.0);
        if (fabs((double)Fog::MathSinTableF32GetOffset(i) - fExpected) > 1e-6) {
            nOff++;
        }
    }
    CHECK(nOff == 0);
}

TEST_CASE("fog: the FogRoot stubs") {
    // No asynchronous file is ever counted (002eab34).
    CHECK(Fog::GetAsyncFileCount() == 0);
    CHECK(Fog::Unknown8() == 0);
    Fog::Unknown1();
    Fog::Unknown2();
    Fog::Unknown3();
    Fog::Unknown4();
    Fog::Unknown5();
    Fog::Unknown7();
    CHECK(Fog::GetAsyncFileCount() == 0);
}

TEST_CASE("fog: the critical-section thunks lock recursively") {
    CRITICAL_SECTION tLock;
    memset(&tLock, 0, sizeof(tLock));
    InitializeCriticalSection(&tLock);
    Fog::ThreadingEnterCriticalSectionThunk(&tLock);
    Fog::ThreadingEnterCriticalSectionThunk(&tLock);
    const long nHeld = tLock.RecursionCount;
    CHECK(nHeld == 2);
    Fog::ThreadingLeaveCriticalSectionThunk(&tLock);
    const long nOnce = tLock.RecursionCount;
    CHECK(nOnce == 1);
    Fog::ThreadingLeaveCriticalSectionThunk(&tLock);
    const long nFree = tLock.RecursionCount;
    CHECK(nFree == 0);
    Fog::ThreadingDeleteCriticalSectionThunk(&tLock);
}

TEST_CASE("fog: the executable folder is the module path up to its last separator") {
    char szModule[1024];
    const DWORD nLen = GetModuleFileNameA(nullptr, szModule, sizeof(szModule));
    REQUIRE(nLen > 0);
    REQUIRE(nLen < sizeof(szModule));
    char szFolder[1024];
    REQUIRE(Fog::Debug::FileToolsGetExecutableFolderPath(szFolder, sizeof(szFolder)) == TRUE);
    const size_t nFolder = strlen(szFolder);
    REQUIRE(nFolder > 0);
    REQUIRE(nFolder < nLen);
    CHECK(strncmp(szFolder, szModule, nFolder) == 0);
    const char cCut = szModule[nFolder];
    CHECK((cCut == '\\' || cCut == '/'));
    // No separator after it: it was the last.
    CHECK(strchr(szModule + nFolder + 1, '\\') == nullptr);
    CHECK(strchr(szModule + nFolder + 1, '/') == nullptr);
}

TEST_CASE("fog: freeing a module list gives every node back") {
    // Two nodes of the size class FreeModuleList's nodes are allocated in. Once it has freed them,
    // allocating that size again hands both slots back sooner or later: the pool is shared with
    // the other cases, so which free slot comes first is not fixed, only that these two are free.
    D2FogModuleNodeStrc * pFirst = (D2FogModuleNodeStrc *)Fog::Memory::AllocClientMemory(sizeof(D2FogModuleNodeStrc), gszFile, __LINE__, 0);
    D2FogModuleNodeStrc * pSecond = (D2FogModuleNodeStrc *)Fog::Memory::AllocClientMemory(sizeof(D2FogModuleNodeStrc), gszFile, __LINE__, 0);
    REQUIRE(pFirst != nullptr);
    REQUIRE(pSecond != nullptr);
    memset(pFirst, 0, sizeof(*pFirst));
    memset(pSecond, 0, sizeof(*pSecond));
    pFirst->pNext = pSecond;
    // The list's storage is taken before the free: growing it later would call the C allocator,
    // which (where client memory is the C heap) could take one of the two freed nodes itself.
    std::vector<void *> aTaken;
    aTaken.reserve(kMaxRefills);
    Fog::Debug::FreeModuleList(pFirst);
    Fog::Debug::FreeModuleList(nullptr);
    bool bFirst = false;
    bool bSecond = false;
    while (!(bFirst && bSecond) && aTaken.size() < kMaxRefills) {
        void * p = Fog::Memory::AllocClientMemory(sizeof(D2FogModuleNodeStrc), gszFile, __LINE__, 0);
        if (!p) {
            break;
        }
        aTaken.push_back(p);
        bFirst = bFirst || p == (void *)pFirst;
        bSecond = bSecond || p == (void *)pSecond;
    }
    CHECK(bFirst);
    CHECK(bSecond);
    for (size_t i = 0; i < aTaken.size(); i++) {
        Fog::Memory::FreeClientMemory(aTaken[i], gszFile, __LINE__, 0);
    }
}

TEST_CASE("fog: the system record is handed out once it is filled") {
    D2SystemInfoStrc * pInfo = SFile::GetGlobalPointer();
    if (pInfo) {
        const int bInit = pInfo->bInitialized;
        CHECK(bInit == 1);
#if !defined(_WIN32)
        // The POSIX error manager fills it as the Mac does: OS type 9.
        const uint32_t nOSType = pInfo->eOSType;
        CHECK(nOSType == 9u);
#endif
    } else {
        MESSAGE("the system record is not filled in");
    }
    CHECK(SFile::GetGlobalPointer() == pInfo);
}

TEST_CASE("fog: the buffer offset is 0x80c plus 0x400 per buffer") {
    CHECK(SFile::CalcBufferOffset(0, 0) == 0x80c);
    CHECK(SFile::CalcBufferOffset(0x10000, 2) == 0x10000 + 0x80c + 0x800);
    CHECK(SFile::CalcBufferOffset(0x100, -1) == 0x100 + 0x40c);
}

TEST_CASE("fog: Julian day numbers before year 1") {
    // Year -1 is 1 BC (there is no year 0). Before the reform the count is Julian:
    // 1 January 1 BC is JDN 1721058 and 1 January AD 1 is 1721424 (a leap year between).
    CHECK(SFile::JulianDayNumber(-1, 1, 1) == 1721058);
    CHECK(SFile::JulianDayNumber(1, 1, 1) == 1721424);
    CHECK(SFile::JulianDayNumber(-1, 12, 31) == 1721423);
    // The way back is always the proleptic Gregorian calendar (the reform test compares the day
    // number with 588829, not 2299161): JDN 1721058 is 30 December 2 BC there.
    int nYear = 0, nMonth = 0, nDay = 0;
    SFile::GregorianCalendarFromJulian(1721058, &nYear, &nMonth, &nDay);
    CHECK(nYear == -2);
    CHECK(nMonth == 12);
    CHECK(nDay == 30);
    // 1 January AD 1 (Gregorian) is JDN 1721426.
    SFile::GregorianCalendarFromJulian(1721426, &nYear, &nMonth, &nDay);
    CHECK(nYear == 1);
    CHECK(nMonth == 1);
    CHECK(nDay == 1);
    SFile::GregorianCalendarFromJulian(1721425, &nYear, &nMonth, &nDay);
    CHECK(nYear == -1);
    CHECK(nMonth == 12);
    CHECK(nDay == 31);
}

#if !defined(_WIN32) && (D2_MAC_CARBON || D2_BACKEND_POSIX)
TEST_CASE("fog: the Mac path helper appends one backslash when there is room") {
    char szPath[16] = "Save";
    CHECK(SFile::FOG_AppendBackslash(szPath, sizeof(szPath)) == TRUE);
    CHECK(strcmp(szPath, "Save\\") == 0);
    CHECK(SFile::FOG_AppendBackslash(szPath, sizeof(szPath)) == TRUE);
    CHECK(strcmp(szPath, "Save\\") == 0);
    char szFull[5] = "Save";
    CHECK(SFile::FOG_AppendBackslash(szFull, sizeof(szFull)) == FALSE);
    CHECK(strcmp(szFull, "Save") == 0);
    CHECK(SFile::FOG_AppendBackslash(nullptr, 4) == FALSE);
    CHECK(SFile::FOG_AppendBackslash(szPath, 0) == FALSE);
    char szEmpty[4] = "";
    CHECK(SFile::FOG_AppendBackslash(szEmpty, sizeof(szEmpty)) == TRUE);
    CHECK(strcmp(szEmpty, "\\") == 0);
}

TEST_CASE("fog: the Mac install path is the executable's directory with a backslash") {
    char szDir[1024];
    REQUIRE(SFile::GetExecutableDirectory(szDir, sizeof(szDir)) == 1);
    std::string sExpected(szDir);
    if (sExpected.empty() || sExpected[sExpected.size() - 1] != '\\') {
        sExpected += '\\';
    }
    char szInstall[1024];
    CHECK(SFile::FOG_GetInstallPath(szInstall, sizeof(szInstall)) == TRUE);
    CHECK(std::string(szInstall) == sExpected);
}
#endif
