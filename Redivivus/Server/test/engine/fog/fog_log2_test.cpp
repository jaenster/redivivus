// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's log manager (Src/LogManager.cpp), second round: the size and range reads of a log that
// exists. The case writes a log file of its own (its name and date as the log folder gives them)
// with the CRT, reads it back through GetLogFileSize and ReadLogFileRange, and deletes it. Nothing
// goes through the writer thread or the open-file slots. Pure: no tables.
#include "Source/Fog/Src/LogManager.h"
#include "Source/Fog/Memory.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace {

namespace Log = Fog::Src::LogManager;

// A log name no run writes.
char gszOwnLog[] = "fogtestlog2";

// Today's date as YYMMDD, the part of a log name after its prefix.
void Today(char * szOut, size_t nOut) {
    SYSTEMTIME t;
    memset(&t, 0, sizeof(t));
    GetLocalTime(&t);
    snprintf(szOut, nOut, "%02u%02u%02u", (unsigned)(t.wYear % 100), (unsigned)t.wMonth, (unsigned)t.wDay);
}

// The log's text: 26 letters and a newline.
const char kText[] = "abcdefghijklmnopqrstuvwxyz\n";
const long kTextLen = (long)(sizeof(kText) - 1);

bool AllZero(const char * p, int n) {
    for (int i = 0; i < n; ++i) {
        if (p[i] != 0) {
            return false;
        }
    }
    return true;
}

}  // namespace

TEST_CASE("fog: a log that exists reads back its size and any byte range") {
    char szDateBefore[16];
    Today(szDateBefore, sizeof(szDateBefore));
    // The path a log of this name has today (folder, name, YYMMDD, .txt): asked for reading, so
    // nothing is created.
    char szPath[260];
    szPath[0] = 0;
    SYSTEMTIME tTime;
    FILE * pProbe = Log::OpenLogFileWithTimestamp(gszOwnLog, &tTime, (char *)"r", nullptr, szPath, sizeof(szPath));
    if (pProbe) {
        fclose(pProbe);
    }
    char szTail[32];
    snprintf(szTail, sizeof(szTail), "%s%s.txt", gszOwnLog, szDateBefore);
    const size_t nPath = strlen(szPath);
    const size_t nTail = strlen(szTail);
    REQUIRE(nPath >= nTail);
    CHECK(strcmp(szPath + nPath - nTail, szTail) == 0);

    FILE * pFile = fopen(szPath, "wb");
    if (!pFile) {
        MESSAGE("the log folder cannot be written: " << szPath);
        return;
    }
    fwrite(kText, 1, (size_t)kTextLen, pFile);
    fclose(pFile);

    const long nSize = Log::GetLogFileSize((uint8_t *)gszOwnLog);
    // [2, 9): "cdefghi", in a buffer of 9 - 2 + 1 bytes whose last stays zero.
    char * pRange = Log::ReadLogFileRange((uint8_t *)gszOwnLog, 2, 9);
    // A range running past the end reads what there is and leaves the rest zero.
    char * pTail = Log::ReadLogFileRange((uint8_t *)gszOwnLog, 24, 34);
    // A range past the end reads nothing.
    char * pPast = Log::ReadLogFileRange((uint8_t *)gszOwnLog, 100, 104);
    // The whole file.
    char * pAll = Log::ReadLogFileRange((uint8_t *)gszOwnLog, 0, (int32_t)kTextLen);

    char szDateAfter[16];
    Today(szDateAfter, sizeof(szDateAfter));
    DeleteFileA(szPath);
    if (strcmp(szDateBefore, szDateAfter) != 0) {
        MESSAGE("the date changed during the case");
    } else {
        CHECK(nSize == kTextLen);
        REQUIRE(pRange != nullptr);
        CHECK(memcmp(pRange, "cdefghi", 7) == 0);
        CHECK(pRange[7] == 0);
        REQUIRE(pTail != nullptr);
        CHECK(memcmp(pTail, "yz\n", 3) == 0);
        CHECK(AllZero(pTail + 3, 8));
        REQUIRE(pPast != nullptr);
        CHECK(AllZero(pPast, 5));
        REQUIRE(pAll != nullptr);
        CHECK(memcmp(pAll, kText, sizeof(kText)) == 0);  // with the zero after it
    }
    const char * apBufs[4] = {pRange, pTail, pPast, pAll};
    for (int i = 0; i < 4; ++i) {
        if (apBufs[i]) {
            Fog::Memory::FreeClientMemory((void *)apBufs[i], (char *)__FILE__, __LINE__, 0);
        }
    }
    // Deleted, it has size 0 again.
    CHECK(Log::GetLogFileSize((uint8_t *)gszOwnLog) == 0);
}

TEST_CASE("fog: an empty log has size 0 and an empty range") {
    char szPath[260];
    szPath[0] = 0;
    SYSTEMTIME tTime;
    // No copy left over from an interrupted run.
    FILE * pProbe = Log::OpenLogFileWithTimestamp(gszOwnLog, &tTime, (char *)"r", nullptr, szPath, sizeof(szPath));
    if (pProbe) {
        fclose(pProbe);
        DeleteFileA(szPath);
    }
    // Opened for appending when it does not exist, the file is created empty and reported new.
    int bNew = -1;
    FILE * pFile = Log::OpenLogFileWithTimestamp(gszOwnLog, &tTime, (char *)"a", &bNew, szPath, sizeof(szPath));
    if (!pFile) {
        MESSAGE("the log folder cannot be written: " << szPath);
        return;
    }
    fclose(pFile);
    CHECK(bNew == 1);
    // Opened again, it is no longer new.
    pFile = Log::OpenLogFileWithTimestamp(gszOwnLog, &tTime, (char *)"a", &bNew, nullptr, 0);
    if (pFile) {
        fclose(pFile);
    }
    CHECK(bNew == 0);
    const long nSize = Log::GetLogFileSize((uint8_t *)gszOwnLog);
    char * pRange = Log::ReadLogFileRange((uint8_t *)gszOwnLog, 0, 4);
    DeleteFileA(szPath);
    CHECK(nSize == 0);
    REQUIRE(pRange != nullptr);
    CHECK(AllZero(pRange, 5));
    Fog::Memory::FreeClientMemory(pRange, (char *)__FILE__, __LINE__, 0);
}
