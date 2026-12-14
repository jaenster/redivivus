// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's old-log sweep (Src/ErrorManager.cpp DeleteOldLogFiles): in the executable's folder it deletes
// <prefix>YYMMDD.txt for the ten days from 5 to 14 days ago. The case makes empty files of its own
// prefix for days 4, 5, 14 and 15 back and deletes what is left. Pure: no tables.
#include "Source/Fog/Source/SFile.h"
#include "Source/Fog/Debug.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>

namespace {

namespace SFile = Fog::Source::SFile;

// The Win32 values (WinBase.h / WinNT.h).
const DWORD kGenericWrite = 0x40000000u;
const DWORD kCreateAlways = 2;
const DWORD kAttributeNormal = 0x80;
const DWORD kNoAttributes = 0xffffffffu;

char gszPrefix[] = "rdfogsweep";

// Days since 1970-01-01 of a civil date, and back (the proleptic Gregorian calendar).
int64_t DaysFromCivil(int64_t y, int64_t m, int64_t d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void CivilFromDays(int64_t z, int * pY, int * pM, int * pD) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int64_t d = doy - (153 * mp + 2) / 5 + 1;
    const int64_t m = mp + (mp < 10 ? 3 : -9);
    *pY = (int)(yoe + era * 400 + (m <= 2));
    *pM = (int)m;
    *pD = (int)d;
}

int64_t Today() {
    SYSTEMTIME t;
    memset(&t, 0, sizeof(t));
    GetLocalTime(&t);
    return DaysFromCivil(t.wYear, t.wMonth, t.wDay);
}

// <exe folder>\<prefix>YYMMDD.txt for the day nBack days before nToday, spelled as the sweep spells it.
std::string LogPath(const std::string & sDir, int64_t nToday, int nBack) {
    int nY, nM, nD;
    CivilFromDays(nToday - nBack, &nY, &nM, &nD);
    char szName[64];
    snprintf(szName, sizeof(szName), "%s%02d%02d%02d.txt", gszPrefix, nY % 100, nM, nD);
    return sDir + szName;
}

bool Exists(const std::string & sPath) {
    return GetFileAttributesA(sPath.c_str()) != kNoAttributes;
}

bool MakeEmpty(const std::string & sPath) {
    HANDLE h = CreateFileA(sPath.c_str(), kGenericWrite, 0, nullptr, kCreateAlways, kAttributeNormal, nullptr);
    if (h == nullptr || h == (HANDLE)(intptr_t)-1) {
        return false;
    }
    CloseHandle(h);
    return true;
}

}  // namespace

TEST_CASE("fog: DeleteOldLogFiles deletes a prefix's logs from 5 to 14 days old") {
    char szDir[1024];
    szDir[0] = 0;
    if (!Fog::Debug::FileToolsGetExecutableFolderPath(szDir, sizeof(szDir))) {
        MESSAGE("no executable folder");
        return;
    }
    const std::string sDir = std::string(szDir) + "\\";
    const int aBack[] = {4, 5, 14, 15};
    const int64_t nToday = Today();
    std::string asPath[4];
    bool bMade = true;
    for (int i = 0; i < (int)_countof(aBack); i++) {
        asPath[i] = LogPath(sDir, nToday, aBack[i]);
        bMade = MakeEmpty(asPath[i]) && bMade;
    }
    if (bMade) {
        SFile::DeleteOldLogFiles(gszPrefix);
        if (Today() == nToday) {
            CHECK(Exists(asPath[0]));
            CHECK_FALSE(Exists(asPath[1]));
            CHECK_FALSE(Exists(asPath[2]));
            CHECK(Exists(asPath[3]));
        } else {
            MESSAGE("the date changed during the case");
        }
    } else {
        MESSAGE("the executable folder cannot be written: " << sDir);
    }
    for (int i = 0; i < (int)_countof(aBack); i++) {
        DeleteFileA(asPath[i].c_str());
        CHECK_FALSE(Exists(asPath[i]));
    }
}
