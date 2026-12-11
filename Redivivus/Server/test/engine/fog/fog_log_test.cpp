// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's log manager (Src/LogManager.cpp) without its writer thread: the Storm list helpers the
// message queue is built from, on a list of the case's own; the log-file path table; the header
// lines a new log file starts with, written to an anonymous temporary file; the size and range
// reads of a log that does not exist (they only open for reading); and the CPU queries. Nothing is
// queued for the writer thread, so no log file is created. The old-log deletion runs on files of
// the case's own in the system temporary folder (GetTempPathA). Pure: no tables.
#include "Source/Fog/Src/LogManager.h"
#include "Source/Fog/Memory.h"
#include "Source/Fog/Source/SFile.h"
#include "Source/StormMac/Win32Posix/Win32PosixKernel.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>

namespace {

namespace Log = Fog::Src::LogManager;

// An element whose link is its first member: the list's link offset is 0.
struct Item {
    StormLinkStrc tLink;
    int32_t nValue;
};

// An empty list: zeroed first, as InsertListNode reads the link offset as a whole word.
struct OwnList {
    StormLinkedListStrc tList;
    OwnList() {
        memset(&tList, 0, sizeof(tList));
        Log::TSListInitTerminator(&tList);
    }
    intptr_t ** Head() { return (intptr_t **)&tList; }
};

void Clear(Item & tItem, int32_t nValue) {
    memset(&tItem, 0, sizeof(tItem));
    tItem.nValue = nValue;
}

// The values front to back, as a string of digits.
std::string ListValues(OwnList & l) {
    std::string s;
    intptr_t nNext = l.tList.head.pNext;
    Item * pItem = nNext > 0 ? (Item *)nNext : nullptr;
    int nGuard = 0;
    while (pItem && nGuard++ < 16) {
        s += (char)('0' + pItem->nValue);
        pItem = (Item *)Log::TSLinkNext(&pItem->tLink);
    }
    return s;
}

void Append(OwnList & l, Item & tItem) {
    Log::InsertListNode(l.Head(), (intptr_t **)&tItem, 2, nullptr);
}

void Prepend(OwnList & l, Item & tItem) {
    Log::InsertListNode(l.Head(), (intptr_t **)&tItem, 1, nullptr);
}

// The whole of a temporary file, from the start.
std::string ReadBack(FILE * pFile) {
    std::string s;
    fflush(pFile);
    rewind(pFile);
    char aBuf[256];
    size_t nRead;
    while ((nRead = fread(aBuf, 1, sizeof(aBuf), pFile)) > 0) {
        s.append(aBuf, nRead);
    }
    return s;
}

// The rule a log header starts and ends with: 63 dashes (002f0ca5).
const std::string kRule(63, '-');

// A log name no run writes.
char gszNoLog[] = "fogtestnolog";

const DWORD kNoAttributes = 0xffffffffu;

// An empty file at szPath, made through the SFile thunk (GENERIC_WRITE, CREATE_ALWAYS).
bool MakeFile(const std::string & sPath) {
    HANDLE h = Fog::Source::SFile::CreateFileAThunk(sPath.c_str(), 0x40000000u, 0, nullptr, 2, 0x80, nullptr);
    if (h == nullptr || h == (HANDLE)(intptr_t)-1) {
        return false;
    }
    Fog::Source::SFile::Win32CloseHandle(h);
    return true;
}

bool Exists(const std::string & sPath) {
    return GetFileAttributesA(sPath.c_str()) != kNoAttributes;
}

FILETIME FileTimeOf(int nYear, int nMonth, int nDay) {
    SYSTEMTIME tTime;
    memset(&tTime, 0, sizeof(tTime));
    tTime.wYear = (WORD)nYear;
    tTime.wMonth = (WORD)nMonth;
    tTime.wDay = (WORD)nDay;
    FILETIME tFile;
    memset(&tFile, 0, sizeof(tFile));
    SystemTimeToFileTime(&tTime, &tFile);
    return tFile;
}

}  // namespace

TEST_CASE("fog: an empty Storm list points its terminator at itself") {
    StormLinkedListStrc tList;
    memset(&tList, 0, sizeof(tList));
    const intptr_t nEnd = Log::TSListInitTerminator(&tList);
    CHECK(nEnd == ~(intptr_t)&tList.head);
    CHECK(tList.head.pPrevLink == &tList.head);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    // The end marker is negative, so there is no next element.
    CHECK(Log::TSLinkNext(&tList.head) == nullptr);
    CHECK(Log::CalcAbsoluteFromRelative(&tList.head, -1) == &tList.head);
}

TEST_CASE("fog: list insertion appends, prepends and inserts before a target") {
    OwnList l;
    Item a, b, c, d;
    Clear(a, 1);
    Clear(b, 2);
    Clear(c, 3);
    Clear(d, 4);
    Append(l, a);
    CHECK(ListValues(l) == "1");
    CHECK(l.tList.head.pPrevLink == &a.tLink);
    CHECK(a.tLink.pPrevLink == &l.tList.head);
    Append(l, b);
    Prepend(l, c);
    CHECK(ListValues(l) == "312");
    CHECK(l.tList.head.pPrevLink == &b.tLink);
    CHECK(b.tLink.pNext == ~(intptr_t)&l.tList.head);
    CHECK(a.tLink.pPrevLink == &c.tLink);
    // Mode 2 with a target puts the node in front of it.
    Log::InsertListNode(l.Head(), (intptr_t **)&d, 2, (intptr_t **)&b.tLink);
    CHECK(ListValues(l) == "3142");
    CHECK(b.tLink.pPrevLink == &d.tLink);
    // Mode 1 with a target puts it after.
    Log::RemoveListNode(&l.tList, &d.tLink);
    Log::InsertListNode(l.Head(), (intptr_t **)&d, 1, (intptr_t **)&c.tLink);
    CHECK(ListValues(l) == "3412");
}

TEST_CASE("fog: inserting a linked node moves it") {
    OwnList l;
    Item a, b, c;
    Clear(a, 1);
    Clear(b, 2);
    Clear(c, 3);
    Append(l, a);
    Append(l, b);
    Append(l, c);
    CHECK(ListValues(l) == "123");
    Append(l, a);
    CHECK(ListValues(l) == "231");
    Prepend(l, c);
    CHECK(ListValues(l) == "321");
    CHECK(l.tList.head.pPrevLink == &a.tLink);
}

TEST_CASE("fog: list links give the next element or the terminator") {
    OwnList l;
    Item a, b;
    Clear(a, 1);
    Clear(b, 2);
    Append(l, a);
    Append(l, b);
    CHECK(Log::TSLinkNext(&a.tLink) == &b);
    CHECK(Log::TSLinkNext(&b.tLink) == nullptr);
    // The link after a's: b's, found from the offset the previous link gives (0 here) or the one passed.
    CHECK(Log::CalcAbsoluteFromRelative(&a.tLink, -1) == &b.tLink);
    CHECK(Log::CalcAbsoluteFromRelative(&a.tLink, 0) == &b.tLink);
    // The last link leads back to the list's own.
    CHECK(Log::CalcAbsoluteFromRelative(&b.tLink, -1) == &l.tList.head);
}

TEST_CASE("fog: removing and unlinking list nodes") {
    OwnList l;
    Item a, b, c;
    Clear(a, 1);
    Clear(b, 2);
    Clear(c, 3);
    Append(l, a);
    Append(l, b);
    Append(l, c);
    Log::RemoveListNode(&l.tList, &b.tLink);
    CHECK(ListValues(l) == "13");
    CHECK(b.tLink.pPrevLink == nullptr);
    CHECK(b.tLink.pNext == 0);
    CHECK(c.tLink.pPrevLink == &a.tLink);
    // A node in no list is left alone.
    Log::RemoveListNode(&l.tList, &b.tLink);
    Log::LinkedListUnlinkSelf(&b.tLink);
    CHECK(ListValues(l) == "13");
    CHECK(b.tLink.pPrevLink == nullptr);

    Log::LinkedListUnlinkSelf(&a.tLink);
    CHECK(ListValues(l) == "3");
    CHECK(c.tLink.pPrevLink == &l.tList.head);
    Log::LinkedListUnlinkSelf(&c.tLink);
    CHECK(ListValues(l).empty());
    // Back to the empty list's state.
    CHECK(l.tList.head.pPrevLink == &l.tList.head);
    CHECK(l.tList.head.pNext == ~(intptr_t)&l.tList.head);
}

TEST_CASE("fog: the small list and record helpers") {
    uint32_t aWords[3] = {7, 8, 9};
    CHECK(Log::TSLinkConstruct(aWords) == aWords);
    CHECK(aWords[0] == 0u);
    CHECK(aWords[1] == 0u);
    CHECK(aWords[2] == 9u);
    // A null node stands for the list's own link at +4.
    CHECK(Log::NormalizeListNodePointer(0x1000, 0) == 0x1004);
    CHECK(Log::NormalizeListNodePointer(0x1000, 0x2468) == 0x2468);
    CHECK(Log::Unknown1(0x20) == 0x28);
    CHECK(Log::Unknown1(-8) == 0);
    CHECK(Log::Unknown2(11, 22) == 22u);
    CHECK(Log::GetLoggerState() == 0);
    Log::UnwindDestructor();
    Log::UnwindDestructor2();
    Log::UnwindDestructor3();
    Log::UnwindDestructor4();
    CHECK(Log::GetLoggerState() == 0);
}

TEST_CASE("fog: the log-file path table has 20 slots of 260 bytes") {
    uint8_t * apPaths[22];
    for (int i = 0; i < 22; i++) {
        apPaths[i] = (uint8_t *)(intptr_t)-1;
    }
    Log::InitLogFilePathPointers(apPaths, 0);
    CHECK(apPaths[0] == (uint8_t *)(intptr_t)-1);
    Log::InitLogFilePathPointers(apPaths, 3);
    CHECK(apPaths[1] == apPaths[0] + 260);
    CHECK(apPaths[2] == apPaths[0] + 520);
    CHECK(apPaths[3] == (uint8_t *)(intptr_t)-1);
    // Asked for 21 (the crash report does), it stops after the 20th.
    Log::InitLogFilePathPointers(apPaths, 21);
    bool bSpaced = true;
    for (int i = 1; i < 20; i++) {
        bSpaced = bSpaced && apPaths[i] == apPaths[0] + 260 * i;
    }
    CHECK(bSpaced);
    CHECK(apPaths[20] == (uint8_t *)(intptr_t)-1);
    CHECK(apPaths[21] == (uint8_t *)(intptr_t)-1);
}

TEST_CASE("fog: a new log file starts with the computer name and the date between rules") {
    FILE * pFile = tmpfile();
    if (!pFile) {
        MESSAGE("no temporary file");
        return;
    }
    SYSTEMTIME tTime;
    memset(&tTime, 0, sizeof(tTime));
    tTime.wYear = 2024;
    tTime.wMonth = 3;
    tTime.wDay = 7;
    tTime.wHour = 23;
    Log::WriteLogFileHeader(pFile, &tTime);
    const std::string s = ReadBack(pFile);
    fclose(pFile);
    const size_t nFirst = s.find('\n');
    REQUIRE(nFirst != std::string::npos);
    CHECK(s.substr(0, nFirst) == kRule);
    const size_t nSecond = s.find('\n', nFirst + 1);
    REQUIRE(nSecond != std::string::npos);
    const std::string sLine = s.substr(nFirst + 1, nSecond - nFirst - 1);
    // "%s %04d-%02d-%02d": the time of day is not written.
    REQUIRE(sLine.size() >= 11);
    CHECK(sLine.substr(sLine.size() - 11) == " 2024-03-07");
    CHECK(s.substr(nSecond + 1) == kRule + "\n");
}

TEST_CASE("fog: the realm-startup banner gives the startup time to the millisecond") {
    FILE * pFile = tmpfile();
    if (!pFile) {
        MESSAGE("no temporary file");
        return;
    }
    Log::WriteRealmStartupHeader(pFile);
    const std::string s = ReadBack(pFile);
    fclose(pFile);
    const size_t nFirst = s.find('\n');
    REQUIRE(nFirst != std::string::npos);
    CHECK(s.substr(0, nFirst) == kRule);
    const size_t nSecond = s.find('\n', nFirst + 1);
    REQUIRE(nSecond != std::string::npos);
    const std::string sLine = s.substr(nFirst + 1, nSecond - nFirst - 1);
    const size_t nAt = sLine.find(" Realm startup at ");
    REQUIRE(nAt != std::string::npos);
    // "%04d-%02d-%02d %02d:%02d:%02d.%03u": 23 characters, the separators in place.
    const std::string sStamp = sLine.substr(nAt + 18);
    REQUIRE(sStamp.size() == 23u);
    CHECK(sStamp[4] == '-');
    CHECK(sStamp[7] == '-');
    CHECK(sStamp[10] == ' ');
    CHECK(sStamp[13] == ':');
    CHECK(sStamp[16] == ':');
    CHECK(sStamp[19] == '.');
    CHECK(s.substr(nSecond + 1) == kRule + "\n");
}

TEST_CASE("fog: a log that does not exist has size 0 and reads as zeros") {
    CHECK(Log::GetLogFileSize((uint8_t *)gszNoLog) == 0);
    // nEnd - nStart + 1 bytes, zeroed, and nothing read into them.
    char * pRange = Log::ReadLogFileRange((uint8_t *)gszNoLog, 2, 9);
    REQUIRE(pRange != nullptr);
    bool bZero = true;
    for (int i = 0; i < 8; i++) {
        bZero = bZero && pRange[i] == 0;
    }
    CHECK(bZero);
    Fog::Memory::FreeClientMemory(pRange, (char *)__FILE__, __LINE__, 0);
    // Closing a log that is not open changes nothing.
    Log::CloseLogFileByName((uint8_t *)gszNoLog);
    CHECK(Log::GetLogFileSize((uint8_t *)gszNoLog) == 0);
}

TEST_CASE("fog: the CPU queries agree with each other") {
    // 0 unknown, 1 Intel, 2 AMD, 3 Cyrix (the cpuid vendor strings).
    const int nVendor = Log::DetectCpuVendor();
    CHECK(nVendor >= 0);
    CHECK(nVendor <= 3);
    CHECK(Log::DetectCpuVendor() == nVendor);
    CHECK(Log::GetCpuVersionInfo() == Log::GetCpuVersionInfo());
    CHECK(Log::DispatchCpuidCall(1) == Log::DispatchCpuidCall(1));
    // Only an Intel CPU reports a brand id.
    if (nVendor != 1) {
        CHECK(Log::GetCpuBrandId() == 0u);
    } else {
        CHECK(Log::GetCpuBrandId() == Log::GetCpuBrandId());
    }
}

TEST_CASE("fog: an old log file is deleted by the date in its name") {
    // The name ends in YYMMDD.txt; the file goes when the reference time is at least 0x4b7 units of
    // 2^32 * 100 ns (about 6 days) later (002f0e8e). Two-digit years above 90 are 19xx.
    char szDir[512];
    const DWORD nDir = GetTempPathA(sizeof(szDir), szDir);
    if (nDir == 0 || nDir >= sizeof(szDir)) {
        MESSAGE("no temporary folder");
        return;
    }
    const std::string sOld = std::string(szDir) + "d2fogtest240220.txt";
    const std::string sRecent = std::string(szDir) + "d2fogtest240306.txt";
    const std::string sLast = std::string(szDir) + "d2fogtest991231.txt";
    REQUIRE(MakeFile(sOld));
    REQUIRE(MakeFile(sRecent));
    REQUIRE(MakeFile(sLast));
    FILETIME tRef = FileTimeOf(2024, 3, 7);
    Log::DeleteOldLogFile(&tRef, (char *)sRecent.c_str());
    CHECK(Exists(sRecent));  // a day old
    Log::DeleteOldLogFile(&tRef, (char *)sOld.c_str());
    CHECK_FALSE(Exists(sOld));  // 16 days old
    // 31 December 1999, long before the reference.
    Log::DeleteOldLogFile(&tRef, (char *)sLast.c_str());
    CHECK_FALSE(Exists(sLast));
    // A reference before the file's date keeps it.
    REQUIRE(MakeFile(sOld));
    FILETIME tEarly = FileTimeOf(2024, 2, 1);
    Log::DeleteOldLogFile(&tEarly, (char *)sOld.c_str());
    CHECK(Exists(sOld));
    DeleteFileA(sOld.c_str());
    DeleteFileA(sRecent.c_str());
    // A name of 10 characters or less has no date to read.
    char szShort[] = "240220.txt";
    Log::DeleteOldLogFile(&tRef, szShort);
}
