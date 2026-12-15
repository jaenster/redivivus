// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's file helpers (Src/ErrorManager.cpp) and its synchronous async-data reads (Src/AsyncData.cpp):
// the calendar conversions and path helpers without the tables, then reading PlayerClass.txt from
// the MPQs through the Storm thunks, through AllocAsyncDataLine0x128 with bAsync 0 (no thread is
// involved: the read happens in the call), and through the txt parser.
#include "Source/Fog/Source/SFile.h"
#include "Source/Fog/Src/AsyncData.h"
#include "Source/Fog/Src/Excel/Excel.h"
#include "Source/Fog/Memory.h"
#include "Source/D2Common/D2BinFieldExcelStrc.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace SFile = Fog::Source::SFile;
namespace AsyncData = Fog::Src::AsyncData;

char gszFile[] = "fog_file_test.cpp";
char gszPlayerClass[] = "DATA\\GLOBAL\\EXCEL\\PlayerClass.txt";

// PlayerClass.txt (1.13c and 1.14d alike): a "Player Class" and a "Code" column, the five classes,
// an Expansion row, then the druid and the assassin.
const char * const gaClassCodes[] = {"ama", "sor", "nec", "pal", "bar", "dru", "ass"};

uint32_t gnCallbackCalls = 0;
uint32_t gnCallbackSize = 0;

uint32_t __stdcall CountingCallback(void * pReadBuffer, uint32_t nReadSize, D2AsyncDataCallbackStrc * pCallback) {
    (void)pCallback;
    gnCallbackCalls++;
    gnCallbackSize = nReadSize;
    return pReadBuffer != nullptr;
}

// The result buffers the callback and SetResult hand over (8 and 4 bytes with the NUL).
const char kSwapped[] = "swapped";
const char kNew[] = "new";

// Hands back a buffer of its own, which takes the read buffer's place.
uint32_t __stdcall ReplacingCallback(void * pReadBuffer, uint32_t nReadSize, D2AsyncDataCallbackStrc * pCallback) {
    (void)pReadBuffer;
    (void)nReadSize;
    char * pNew = (char *)Fog::Memory::AllocServerMemory(nullptr, sizeof(kSwapped), gszFile, __LINE__, 0);
    memcpy(pNew, kSwapped, sizeof(kSwapped));
    pCallback->pResultBuffer = pNew;
    pCallback->nResultSize = sizeof(kSwapped);
    return 1;
}

}  // namespace

TEST_CASE("fog: Julian day numbers of known dates") {
    CHECK(SFile::JulianDayNumber(2000, 1, 1) == 2451545);
    CHECK(SFile::JulianDayNumber(1970, 1, 1) == 2440588);
    CHECK(SFile::JulianDayNumber(2001, 3, 1) == 2451970);
    // The Gregorian reform: 4 October 1582 (Julian) was followed by 15 October 1582.
    CHECK(SFile::JulianDayNumber(1582, 10, 15) == 2299161);
    CHECK(SFile::JulianDayNumber(1582, 10, 4) == 2299160);
    // Year 0 does not exist.
    CHECK(SFile::JulianDayNumber(0, 5, 5) == 0);
}

TEST_CASE("fog: Julian day numbers convert back to their date") {
    int nYear = 0, nMonth = 0, nDay = 0;
    SFile::GregorianCalendarFromJulian(2451545, &nYear, &nMonth, &nDay);
    CHECK(nYear == 2000);
    CHECK(nMonth == 1);
    CHECK(nDay == 1);
    SFile::GregorianCalendarFromJulian(2451604, &nYear, &nMonth, &nDay);  // 2000 is a leap year
    CHECK(nYear == 2000);
    CHECK(nMonth == 2);
    CHECK(nDay == 29);

    const int aDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int nFailures = 0;
    int nPrevious = 0;
    for (int y = 1600; y <= 2400; y += 7) {
        for (int m = 1; m <= 12; m++) {
            const bool bLeap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
            const int nDays = aDays[m - 1] + (m == 2 && bLeap ? 1 : 0);
            for (int d = 1; d <= nDays; d += 3) {
                const int nJulian = SFile::JulianDayNumber(y, m, d);
                SFile::GregorianCalendarFromJulian(nJulian, &nYear, &nMonth, &nDay);
                if (nYear != y || nMonth != m || nDay != d || nJulian <= nPrevious) {
                    nFailures++;
                }
                nPrevious = nJulian;
            }
        }
    }
    CHECK(nFailures == 0);
}

TEST_CASE("fog: a path gets one trailing backslash when there is room") {
    char szPath[16] = "C:\\Diablo";
    CHECK(SFile::EnsurePathEndsWithBackslash(szPath, sizeof(szPath)) == 1);
    CHECK(strcmp(szPath, "C:\\Diablo\\") == 0);
    CHECK(SFile::EnsurePathEndsWithBackslash(szPath, sizeof(szPath)) == 1);
    CHECK(strcmp(szPath, "C:\\Diablo\\") == 0);
    // "abc" in 4 bytes has no room for it.
    char szFull[4] = "abc";
    CHECK(SFile::EnsurePathEndsWithBackslash(szFull, 4) == 0);
    CHECK(strcmp(szFull, "abc") == 0);
    CHECK(SFile::EnsurePathEndsWithBackslash(nullptr, 4) == 0);
    CHECK(SFile::EnsurePathEndsWithBackslash(szFull, 0) == 0);
    char szEmpty[4] = "";
    CHECK(SFile::EnsurePathEndsWithBackslash(szEmpty, 4) == 1);
    CHECK(strcmp(szEmpty, "\\") == 0);
}

TEST_CASE("fog: the bounded printf always terminates") {
    char szBuf[8];
    memset(szBuf, 'x', sizeof(szBuf));
    CHECK(SFile::ErrorManagerSnprintfTerminated(szBuf, sizeof(szBuf), (char *)"%s-%d", "level", 12345) == szBuf);
    CHECK(strcmp(szBuf, "level-1") == 0);
    char szWide[32];
    CHECK(strcmp(SFile::ErrorManagerSprintfToBuffer(szWide, (char *)"%03d/%s", 7, "ok"), "007/ok") == 0);
}

TEST_CASE("fog: the small SFile record helpers") {
    uint32_t aData[5] = {1, 2, 3, 4, 5};
    CHECK(SFile::Unknown1(aData) == aData);
    CHECK(aData[0] == 0);
    CHECK(aData[3] == 0);
    CHECK(aData[4] == 5);
    char aPath[16];
    CHECK(SFile::Unknown2(aPath) == aPath + 8);
    CHECK(SFile::Unknown3(0x100) == 0x508);
    uint8_t aRecord[0x80c];
    const int32_t nValue = 0x1234567;
    memcpy(aRecord + 0x808, &nValue, sizeof(nValue));
    CHECK(SFile::Unknown4((intptr_t)aRecord) == 0x1234567);
}

TEST_CASE("fog: SFile reads a known txt from the MPQs") {
    ENGINE_TEST_REQUIRE_DATA();
    D2MPQFileStrc * pFile = nullptr;
    REQUIRE(SFile::SFileOpenFileThunk(gszPlayerClass, &pFile) != 0);
    REQUIRE(pFile != nullptr);
    const DWORD dwSize = SFile::ErrorManagerFGetFileSize(pFile, nullptr);
    CHECK(dwSize > 60u);
    CHECK(dwSize < 4096u);

    char szHead[16];
    memset(szHead, 0, sizeof(szHead));
    uint32_t nRead = 0;
    CHECK(SFile::ErrorManagerFReadFile(pFile, szHead, 13, &nRead, nullptr, nullptr, 0) != 0);
    CHECK(nRead == 13u);
    CHECK(strcmp(szHead, "Player Class\t") == 0);

    // Seek to the second column's name.
    SFile::SetFilePointerThunk(pFile, 13, nullptr, 0);
    memset(szHead, 0, sizeof(szHead));
    CHECK(SFile::ErrorManagerFReadFile(pFile, szHead, 4, &nRead, nullptr, nullptr, 0) != 0);
    CHECK(strncmp(szHead, "Code", 4) == 0);
    SFile::ErrorManagerFCloseFile(pFile);

    D2MPQFileStrc * pMissing = nullptr;
    CHECK(SFile::SFileOpenFileThunk((char *)"DATA\\GLOBAL\\EXCEL\\NoSuchTable.txt", &pMissing) == 0);
}

TEST_CASE("fog: a synchronous async-data read loads the whole file") {
    ENGINE_TEST_REQUIRE_DATA();
    D2AsyncDataCallbackStrc tCallback;
    memset(&tCallback, 0, sizeof(tCallback));
    tCallback.pfnCallback = CountingCallback;
    gnCallbackCalls = 0;
    gnCallbackSize = 0;
    D2AsyncData_Line0x128 * pData = AsyncData::AllocAsyncDataLine0x128(nullptr, gszPlayerClass, 0, 0, 0, nullptr, &tCallback, 0, gszFile, __LINE__);
    REQUIRE(pData != nullptr);
    CHECK(AsyncData::IsComplete(pData) == 1u);
    const uint32_t nSize = AsyncData::GetReadSize(pData);
    CHECK(nSize > 60u);
    CHECK(gnCallbackCalls == 1u);
    CHECK(gnCallbackSize == nSize);
    const char * pText = (const char *)AsyncData::GetResult(pData);
    REQUIRE(pText != nullptr);
    CHECK(strncmp(pText, "Player Class\tCode\r\nAmazon\tama", 29) == 0);
    // Every class code is in the file.
    const std::string sText(pText, nSize);
    for (const char * szCode : gaClassCodes) {
        CHECK(sText.find(std::string("\t") + szCode) != std::string::npos);
    }
    CHECK(sText.find("Expansion") != std::string::npos);

    // Priority changes, applied at once and deferred.
    AsyncData::SetPriority(pData, -2);
    CHECK(pData->nPriority == -2);
    AsyncData::DeferPriorityUpdates(1);
    AsyncData::SetPriority(pData, -5);
    AsyncData::SetPriority(pData, -9);
    CHECK(pData->nPriority == -5);
    CHECK(pData->nPriorityBeforeDefer == -2);
    CHECK((pData->nFlags & 8) != 0);
    AsyncData::DeferPriorityUpdates(0);
    CHECK((pData->nFlags & 8) == 0);
    CHECK(pData->nPriorityBeforeDefer == 0);
    CHECK(pData->pNextDeferred == nullptr);

    // Freed while still on the deferred list: it is taken off.
    AsyncData::DeferPriorityUpdates(1);
    AsyncData::SetPriority(pData, -1);
    AsyncData::WaitForCompletion(pData);
    AsyncData::Free(pData);
    AsyncData::DeferPriorityUpdates(0);
}

TEST_CASE("fog: an async-data read at an offset fills the caller's buffer") {
    ENGINE_TEST_REQUIRE_DATA();
    char szBuf[8];
    memset(szBuf, 0, sizeof(szBuf));
    D2AsyncData_Line0x128 * pData = AsyncData::AllocAsyncDataLine0x128(nullptr, gszPlayerClass, 0, 13, 4, szBuf, nullptr, 0, gszFile, __LINE__);
    REQUIRE(pData != nullptr);
    CHECK(AsyncData::GetResult(pData) == szBuf);
    CHECK(AsyncData::GetReadSize(pData) == 4u);
    CHECK(strcmp(szBuf, "Code") == 0);
    // The caller's buffer is not freed with it.
    AsyncData::Free(pData);
    CHECK(strcmp(szBuf, "Code") == 0);

    CHECK(AsyncData::AllocAsyncDataLine0x128(nullptr, (char *)"DATA\\GLOBAL\\EXCEL\\NoSuchTable.txt", 0, 0, 0, nullptr, nullptr, 0, gszFile, __LINE__) == nullptr);
    CHECK(AsyncData::IsComplete(nullptr) == 0u);
}

TEST_CASE("fog: an async-data callback can replace the result") {
    ENGINE_TEST_REQUIRE_DATA();
    D2AsyncDataCallbackStrc tCallback;
    memset(&tCallback, 0, sizeof(tCallback));
    tCallback.pfnCallback = ReplacingCallback;
    D2AsyncData_Line0x128 * pData = AsyncData::AllocAsyncDataLine0x128(nullptr, gszPlayerClass, 0, 0, 0, nullptr, &tCallback, 0, gszFile, __LINE__);
    REQUIRE(pData != nullptr);
    CHECK(AsyncData::GetReadSize(pData) == 8u);
    CHECK(strcmp((const char *)AsyncData::GetResult(pData), "swapped") == 0);
    // SetResult frees the current buffer and takes another.
    char * pOther = (char *)Fog::Memory::AllocServerMemory(nullptr, sizeof(kNew), gszFile, __LINE__, 0);
    memcpy(pOther, kNew, sizeof(kNew));
    AsyncData::SetResult(pData, pOther, sizeof(kNew));
    CHECK(AsyncData::GetReadSize(pData) == 4u);
    CHECK(AsyncData::GetResult(pData) == pOther);
    AsyncData::Free(pData);
}

TEST_CASE("fog: PlayerClass.txt parses into the seven class codes") {
    ENGINE_TEST_REQUIRE_DATA();
    D2AsyncData_Line0x128 * pData = AsyncData::AllocAsyncDataLine0x128(nullptr, gszPlayerClass, 0, 0, 0, nullptr, nullptr, 0, gszFile, __LINE__);
    REQUIRE(pData != nullptr);
    const uint32_t nSize = AsyncData::GetReadSize(pData);
    char * pText = (char *)Fog::Memory::AllocClientMemory(nSize + 1, gszFile, __LINE__, 0);
    memcpy(pText, AsyncData::GetResult(pData), nSize);
    pText[nSize] = 0;
    AsyncData::Free(pData);

    D2BinFieldExcelStrc * pExcel = Fog::Src::Excel::CreateBinFieldExcelAndFillData(pText, nSize);
    REQUIRE(pExcel != nullptr);
    // The Expansion row is dropped: the 7 classes remain.
    REQUIRE(Fog::Src::Excel::GetLinesCountFromBinFieldExcel(pExcel) == 7u);
    D2TxtLinkStrc * pLink = Fog::Src::Excel::CreateTxtLinkStrc(gszFile, __LINE__);
    D2BinFieldInputStrc aFields[3];
    memset(aFields, 0, sizeof(aFields));
    aFields[0].szName = (char *)"code";
    aFields[0].eType = FIELDTYPE_CODE4;
    aFields[0].nOffset = 0;
    aFields[0].fpLinker = &pLink;
    aFields[1].szName = (char *)"Player Class";
    aFields[1].eType = FIELDTYPE_ASCII;
    aFields[1].nSize = 15;
    aFields[1].nOffset = 4;
    aFields[2].szName = (char *)"end";
    aFields[2].eType = FIELDTYPE_END;
    char aRecords[7][20];
    memset(aRecords, 0, sizeof(aRecords));
    Fog::Src::Excel::ParseDataAndPutIntoStructure(pExcel, aFields, (char *)aRecords, 7, 20);
    for (int i = 0; i < 7; i++) {
        char szCode[5] = {0};
        memcpy(szCode, aRecords[i], strlen(gaClassCodes[i]));
        CHECK(std::string(szCode) == gaClassCodes[i]);
        CHECK(aRecords[i][3] == ' ');
        uint32_t dwCode;
        memcpy(&dwCode, aRecords[i], sizeof(dwCode));
        CHECK(Fog::Src::Excel::GetClassIdFromName(pLink, dwCode, 0) == i);
    }
    CHECK(strcmp(aRecords[0] + 4, "Amazon") == 0);
    CHECK(strcmp(aRecords[6] + 4, "Assassin") == 0);
    Fog::Src::Excel::FreeBinFieldExcel(pExcel);
    Fog::Src::Excel::FreeTxtLink(pLink);
}
