// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's registry calls (SREG.CPP): the base key, saving and loading strings, numbers and raw
// data under the current user, the string and number conversions on load, and deleting values.
// Every value goes under the existing Diablo II key with a name of this file's own and is deleted
// before the case ends (directly: SRegDeleteValue cannot delete on Windows, see its case); nothing
// is written under HKEY_LOCAL_MACHINE. No tables.
#include "Source/Storm/Source/SReg.h"
#include "Source/Storm/WindowHandle.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace stormfog4 {

namespace R = Storm::Source::SReg;

char gszKey[] = "Diablo II";
char gszString[] = "stormfog4 string";
char gszNumber[] = "stormfog4 number";
char gszData[] = "stormfog4 data";
char gszMissing[] = "stormfog4 never written";

// SReg flag bits (SREG.CPP): 1 current user only, 2 the Battle.net base key, 4 local machine
// only, 8 flush after writing, 0x10 the key is a full path, 0x80 REG_MULTI_SZ for SRegSaveData.
const uint32_t kUserOnly = 1;
const uint32_t kBattleNet = 2;
const uint32_t kFlush = 8;
const uint32_t kFullPath = 0x10;

// Deletes one of this file's values from HKCU with a key opened for KEY_SET_VALUE (2).
void DeleteOwnValue(const char * szName) {
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Blizzard Entertainment\\Diablo II", 0, 2, &hKey) == 0) {
        RegDeleteValueA(hKey, szName);
        RegCloseKey(hKey);
    }
}

bool HasValue(char * szName) {
    char sz[64];
    return R::SRegLoadString(gszKey, szName, kUserOnly, sz, sizeof(sz)) == 1;
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: SRegGetBaseKey names the Blizzard or the Battle.net software key") {
    char sz[64];
    CHECK(R::SRegGetBaseKey(0, sz, sizeof(sz)) == 1);
    CHECK(strcmp(sz, "Software\\Blizzard Entertainment\\") == 0);
    CHECK(R::SRegGetBaseKey(kBattleNet, sz, sizeof(sz)) == 1);
    CHECK(strcmp(sz, "Software\\Battle.net\\") == 0);
    // Clipped to the buffer like SStrCopy.
    CHECK(R::SRegGetBaseKey(0, sz, 9) == 1);
    CHECK(strcmp(sz, "Software") == 0);
    CHECK(R::SRegGetBaseKey(0, nullptr, 9) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    CHECK(R::SRegGetBaseKey(0, sz, 0) == 0);
}

TEST_CASE("storm: SRegSaveString and SRegLoadString round trip and clip to the buffer") {
    char szValue[] = "C:\\Diablo II\\Save\\";
    REQUIRE(R::SRegSaveString(gszKey, gszString, kFlush, szValue) == 1);
    char sz[64];
    memset(sz, 'x', sizeof(sz));
    CHECK(R::SRegLoadString(gszKey, gszString, 0, sz, sizeof(sz)) == 1);
    CHECK(strcmp(sz, szValue) == 0);
    // The full path under flag 0x10 names the same value.
    char szFull[] = "Software\\Blizzard Entertainment\\Diablo II";
    memset(sz, 'x', sizeof(sz));
    CHECK(R::SRegLoadString(szFull, gszString, kFullPath | kUserOnly, sz, sizeof(sz)) == 1);
    CHECK(strcmp(sz, szValue) == 0);
    // A string read as a number is parsed with strtoul base 0: not a number here, so 0.
    int32_t n = -1;
    CHECK(R::SRegLoadValue(gszKey, gszString, 0, &n) == 1);
    CHECK(n == 0);
    char szHex[] = "0x2a";
    REQUIRE(R::SRegSaveString(gszKey, gszString, 0, szHex));
    CHECK(R::SRegLoadValue(gszKey, gszString, kUserOnly, &n) == 1);
    CHECK(n == 42);
    // Raw data gives back the bytes with the terminator and their count.
    uint8_t aRaw[16] = {};
    DWORD nRead = 0;
    CHECK(R::SRegLoadData(gszKey, gszString, 0, aRaw, sizeof(aRaw), &nRead) == 1);
    CHECK(nRead == 5u);
    CHECK(memcmp(aRaw, "0x2a", 5) == 0);
    // A null count is allowed.
    CHECK(R::SRegLoadData(gszKey, gszString, 0, aRaw, sizeof(aRaw), nullptr) == 1);

    DeleteOwnValue(gszString);
    CHECK(R::SRegLoadString(gszKey, gszString, kUserOnly, sz, sizeof(sz)) == 0);
}

TEST_CASE("storm: SRegSaveValue and SRegLoadValue keep a dword and SRegLoadString prints it") {
    REQUIRE(R::SRegSaveValue(gszKey, gszNumber, 0, -2) == 1);
    int32_t n = 0;
    CHECK(R::SRegLoadValue(gszKey, gszNumber, 0, &n) == 1);
    CHECK(n == -2);
    // A dword loaded as a string is printed unsigned (wsprintf "%u").
    char sz[16];
    CHECK(R::SRegLoadString(gszKey, gszNumber, 0, sz, sizeof(sz)) == 1);
    CHECK(strcmp(sz, "4294967294") == 0);
    REQUIRE(R::SRegSaveValue(gszKey, gszNumber, kFlush, 1234));
    CHECK(R::SRegLoadValue(gszKey, gszNumber, kUserOnly, &n) == 1);
    CHECK(n == 1234);
    DeleteOwnValue(gszNumber);

    // Missing values fail and leave the output alone.
    n = 77;
    CHECK(R::SRegLoadValue(gszKey, gszMissing, 0, &n) == 0);
    CHECK(n == 77);
    CHECK(R::SRegLoadString(gszKey, gszMissing, 0, sz, sizeof(sz)) == 0);
    DWORD nRead = 5;
    CHECK(R::SRegLoadData(gszKey, gszMissing, kUserOnly, (LPBYTE)sz, sizeof(sz), &nRead) == 0);
    // The key opened, so the count was set to the buffer size before the query that failed
    // (InternalLoadEntry 00414b00); a missing value leaves it there.
    CHECK(nRead == sizeof(sz));
}

TEST_CASE("storm: SRegSaveData stores binary or multi-string data by the flags") {
    const uint8_t aBytes[6] = {1, 0, 2, 0xff, 0x80, 0};
    REQUIRE(R::SRegSaveData(gszKey, gszData, 0, (BYTE *)aBytes, sizeof(aBytes)) == 1);
    uint8_t aRead[16];
    memset(aRead, 0xcc, sizeof(aRead));
    DWORD nRead = 0;
    CHECK(R::SRegLoadData(gszKey, gszData, kUserOnly, aRead, sizeof(aRead), &nRead) == 1);
    CHECK(nRead == sizeof(aBytes));
    CHECK(memcmp(aRead, aBytes, sizeof(aBytes)) == 0);
    // Neither a string nor a dword: SRegLoadValue succeeds but stores nothing.
    int32_t n = 99;
    CHECK(R::SRegLoadValue(gszKey, gszData, 0, &n) == 1);
    CHECK(n == 99);
    // A null data pointer stores the empty string in its place.
    REQUIRE(R::SRegSaveData(gszKey, gszData, 0x80, nullptr, 1) == 1);
    nRead = 9;
    CHECK(R::SRegLoadData(gszKey, gszData, 0, aRead, sizeof(aRead), &nRead) == 1);
    CHECK(nRead == 1u);
    CHECK(aRead[0] == 0);
    DeleteOwnValue(gszData);
    CHECK(!HasValue(gszData));
}

// InternalDeleteEntry opens HKCU and then HKLM with 0x20019 (KEY_READ: PUSH 0x20019 at 004149fc
// and 00414a62) before RegDeleteValueA, which needs KEY_SET_VALUE. On Windows every delete fails
// with ERROR_ACCESS_DENIED and the value stays: ORIGINAL. The one 1.14d call (Load 0051875b,
// Battle.net "Configuration" key, flags 2) ignores the result, so the value is never removed.
// The Win32Posix registry does not check access masks, so the mac build deletes; only the parts
// both share are asserted there.
TEST_CASE("storm: SRegDeleteValue opens the key read-only and fails on a missing value") {
    char szValue[] = "doomed";
    REQUIRE(R::SRegSaveString(gszKey, gszString, 0, szValue) == 1);
    const BOOL bDeleted = R::SRegDeleteValue(gszKey, gszString, kUserOnly);
#ifdef _WIN32
    CHECK(bDeleted == 0);
    CHECK(HasValue(gszString));
#else
    (void)bDeleted;
#endif
    DeleteOwnValue(gszString);
    CHECK(!HasValue(gszString));
    // Nothing to delete: both hives fail.
    CHECK(R::SRegDeleteValue(gszKey, gszString, kUserOnly) == 0);
    CHECK(R::SRegDeleteValue(gszKey, gszMissing, 0) == 0);
}

// The VC8 build keeps 1.14d's eager evaluation of both the pointer and
// its first byte. Other builds can reject null names before reading them.
#if !defined(_MSC_VER) || _MSC_VER != 1400
TEST_CASE("storm: SRegLoadValue rejects null names before reading them") {
    int32_t n = 123;
    CHECK(R::SRegLoadValue(nullptr, gszNumber, kUserOnly, &n) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    CHECK(R::SRegLoadValue(gszKey, nullptr, kUserOnly, &n) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    CHECK(n == 123);
}
#endif

TEST_CASE("storm: the SReg calls refuse empty key and value names") {
    char szEmpty[] = "";
    char sz[8] = "x";
    int32_t n;
    DWORD nRead;
    CHECK(R::SRegSaveString(szEmpty, gszString, 0, sz) == 0);
    CHECK(R::SRegSaveString(gszKey, szEmpty, 0, sz) == 0);
    CHECK(R::SRegSaveString(gszKey, gszString, 0, nullptr) == 0);
    CHECK(R::SRegSaveValue(szEmpty, gszNumber, 0, 1) == 0);
    CHECK(R::SRegSaveData(gszKey, szEmpty, 0, (BYTE *)sz, 1) == 0);
    CHECK(R::SRegLoadValue(gszKey, gszNumber, 0, nullptr) == 0);
    CHECK(R::SRegLoadValue(szEmpty, gszNumber, 0, &n) == 0);
    CHECK(R::SRegLoadString(gszKey, gszString, 0, sz, 0) == 0);
    CHECK(R::SRegLoadString(gszKey, szEmpty, 0, sz, sizeof(sz)) == 0);
    CHECK(R::SRegLoadData(szEmpty, gszData, 0, (LPBYTE)sz, sizeof(sz), &nRead) == 0);
    CHECK(R::SRegDeleteValue(szEmpty, gszData, 0) == 0);
    CHECK(R::SRegDeleteValue(gszKey, szEmpty, 0) == 0);
    CHECK(R::SRegSaveValue(gszKey, szEmpty, 0, 1) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
}
