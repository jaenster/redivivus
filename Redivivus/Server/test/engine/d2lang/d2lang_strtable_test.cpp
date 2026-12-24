// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Lang's string tables (StrTable/strtable.cpp; cases of redivivus_engine_test, engine_test.h):
// the pure helpers (hash, CRC, language codes, number formats) and, with the tables the server
// loaded, lookups of known English strings by key and by index. The test data is the English
// install, whose language file (data\local\use) holds 0; the cases that read it check that first.
#include "Source/D2Lang/StrTable/strtable.h"
#include "Source/D2Lang/Unicode/UNISYS.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <string>

namespace {

namespace S = D2Lang::StrTable::strtable;
namespace U = D2Lang::Unicode::UNISYS;

std::string Narrow(const uint16_t * w) {
    std::string s;
    if (!w) {
        return "(null)";
    }
    for (; *w; w++) {
        s += *w < 0x80 ? (char)*w : '?';
    }
    return s;
}

bool WEq(const uint16_t * w, const char * s) {
    if (!w) {
        return false;
    }
    int i = 0;
    for (; s[i]; i++) {
        if (w[i] != (uint16_t)(uint8_t)s[i]) {
            return false;
        }
    }
    return w[i] == 0;
}

#define CHECK_WSTR(w, s) CHECK_MESSAGE(WEq((w), (s)), Narrow(w))

// The ELF (System V ABI) hash, which HashString computes before the modulus.
uint32_t ElfHash(const char * s) {
    uint32_t h = 0;
    for (; *s; s++) {
        h = (h << 4) + (uint32_t)(int32_t)*s;
        const uint32_t g = h & 0xf0000000u;
        if (g) {
            h ^= g >> 24;
        }
        h &= ~g;
    }
    return h;
}

// Looks a key up and checks the text and that the index leads back to the same string.
uint16_t LookUp(const char * szKey, const char * szText) {
    uint16_t * pText = nullptr;
    const uint16_t nIndex = S::FindString((uint8_t *)szKey, &pText);
    CHECK_WSTR(pText, szText);
    CHECK(S::StrGetStringByIndex(nIndex) == pText);
    CHECK(S::GetStringByKey((uint8_t *)szKey) == pText);
    return nIndex;
}

bool EnglishData() {
    if (S::GetLanguageCode() != 0) {
        MESSAGE("skipped: the test data is not the English install");
        return false;
    }
    return true;
}

}  // namespace

TEST_CASE("d2lang: HashString is the ELF hash modulo the bucket count") {
    // "abc": ((0x61 << 4) + 0x62) << 4) + 0x63 = 0x6783 = 26499.
    CHECK(S::HashString((char *)"abc", 1000) == 499);
    CHECK(S::HashString((char *)"abc", 0x10000) == 0x6783);
    CHECK(S::HashString((char *)"", 7) == 0);
    CHECK(S::HashString((char *)"a", 1000) == 0x61);
    // Long keys fold the top nibble back in.
    const char * aKeys[] = {"abcdefgh", "Rogue Encampment", "strUnique0123456789", "ModStr5x"};
    for (const char * szKey : aKeys) {
        CHECK(S::HashString((char *)szKey, 0xffffffffu) == ElfHash(szKey) % 0xffffffffu);
        CHECK(S::HashString((char *)szKey, 5381) == ElfHash(szKey) % 5381);
    }
}

TEST_CASE("d2lang: CalcCRC is CRC-16/CCITT-FALSE") {
    // The standard check value of CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) for "123456789".
    uint8_t aCheck[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    uint16_t wCRC = 0;
    S::CalcCRC(&wCRC, aCheck, 0, 9);
    CHECK(wCRC == 0x29b1);

    uint16_t wStep = 0;
    S::InitCRC(&wStep);
    CHECK(wStep == 0xffff);
    for (int i = 0; i < 9; i++) {
        S::UpdateCRC(&wStep, aCheck[i]);
    }
    CHECK(wStep == 0x29b1);

    // The range is [nOffset, nEndOffset): skipping the first byte is "23456789" alone.
    uint16_t wTail = 0;
    S::CalcCRC(&wTail, aCheck, 1, 9);
    uint16_t wTailStep = 0;
    S::InitCRC(&wTailStep);
    for (int i = 1; i < 9; i++) {
        S::UpdateCRC(&wTailStep, aCheck[i]);
    }
    CHECK(wTail == wTailStep);
    CHECK(wTail != 0x29b1);

    CHECK(S::Unknown1(0x1234) == 0x1234);
}

TEST_CASE("d2lang: GetLanguageId and NormalizeLanguageCode read the language table") {
    CHECK(S::GetLanguageId((char *)"ENU") == 0);
    CHECK(S::GetLanguageId((char *)"esp") == 1);
    CHECK(S::GetLanguageId((char *)"DEU") == 2);
    CHECK(S::GetLanguageId((char *)"fra") == 3);
    CHECK(S::GetLanguageId((char *)"POR") == 4);
    CHECK(S::GetLanguageId((char *)"ITA") == 5);
    CHECK(S::GetLanguageId((char *)"JPN") == 6);
    CHECK(S::GetLanguageId((char *)"KOR") == 7);
    CHECK(S::GetLanguageId((char *)"SIN") == 8);
    CHECK(S::GetLanguageId((char *)"CHI") == 9);
    CHECK(S::GetLanguageId((char *)"POL") == 10);
    CHECK(S::GetLanguageId((char *)"RUS") == 11);
    CHECK(S::GetLanguageId((char *)"XYZ") == 0);

    char sz[8];
    strcpy(sz, "enu");
    S::NormalizeLanguageCode(sz);
    CHECK(strcmp(sz, "ENG") == 0);
    strcpy(sz, "jpn");
    S::NormalizeLanguageCode(sz);
    CHECK(strcmp(sz, "JPN") == 0);
    strcpy(sz, "Esp");
    S::NormalizeLanguageCode(sz);
    CHECK(strcmp(sz, "ESP") == 0);
    // Unknown codes become English.
    strcpy(sz, "xyz");
    S::NormalizeLanguageCode(sz);
    CHECK(strcmp(sz, "ENG") == 0);
}

TEST_CASE("d2lang: FormatNumber groups thousands with commas") {
    uint16_t w[32];
    S::FormatNumber(w, 4294967295u, 32);
    CHECK_WSTR(w, "4,294,967,295");
    S::FormatNumber(w, 1000, 32);
    CHECK_WSTR(w, "1,000");
    S::FormatNumber(w, 999, 5);
    CHECK_WSTR(w, "999");
    S::FormatNumber(w, 0, 3);
    CHECK_WSTR(w, "0");
    // "1,000" needs 6 slots: a buffer of 5 gets "*".
    S::FormatNumber(w, 1000, 5);
    CHECK_WSTR(w, "*");
}

#if !D2_MAC_CARBON
TEST_CASE("d2lang: FormatInt64 groups thousands and keeps the sign") {
    uint16_t w[40];
    S::FormatInt64(w, 1234567890123ll, 40);
    CHECK_WSTR(w, "1,234,567,890,123");
    S::FormatInt64(w, -1000, 10);
    CHECK_WSTR(w, "-1,000");
    S::FormatInt64(w, 123, 10);
    CHECK_WSTR(w, "123");
    S::FormatInt64(w, 123456, 4);
    CHECK_WSTR(w, "*");
}
#endif

TEST_CASE("d2lang: FormatUInt64WithAbbrev drops whole thousands for a suffix") {
    // The suffixes are the defaults K, M, B, T, which the English table's strings 0x14D0-0x14D3
    // (sLoadAbbreviationSymbols) keep.
    if (EngineTest::DataLoaded() && S::GetLanguageCode() != 0) {
        MESSAGE("skipped: the test data is not the English install");
        return;
    }
    uint16_t w[40];
    S::FormatUInt64WithAbbrev(w, 0, 40);
    CHECK_WSTR(w, "0");
    S::FormatUInt64WithAbbrev(w, 1000, 40);
    CHECK_WSTR(w, "1,000");
    S::FormatUInt64WithAbbrev(w, 999999, 40);
    CHECK_WSTR(w, "999,999");
    S::FormatUInt64WithAbbrev(w, 1234567, 40);
    CHECK_WSTR(w, "1,234K");
    S::FormatUInt64WithAbbrev(w, 12345678901ull, 40);
    CHECK_WSTR(w, "12,345M");
    S::FormatUInt64WithAbbrev(w, 1234567890123ull, 40);
    CHECK_WSTR(w, "1,234B");
    // 20 digits: the suffix stops at T, leaving 8 digits.
    S::FormatUInt64WithAbbrev(w, 18446744073709551615ull, 40);
    CHECK_WSTR(w, "18,446,744T");
    // "1,234K" puts its suffix at slot 5, which must be below nMaxLen - 2: 7 is too few.
    S::FormatUInt64WithAbbrev(w, 1234567, 7);
    CHECK_WSTR(w, "*");
}

TEST_CASE("d2lang: the language is English and its codes follow") {
    ENGINE_TEST_REQUIRE_DATA();
    if (!EnglishData()) {
        return;
    }
    char sz[8];
    S::TablesGetLangAbbreviation(sz, 0);
    CHECK(strcmp(sz, "ENG") == 0);
    S::TablesGetLangAbbreviation(sz, 1);
    CHECK(strcmp(sz, "ENG") == 0);
    S::TablesGetLangAbbreviation(sz, 2);
    CHECK(strcmp(sz, "USA") == 0);
    S::TablesGetLangAbbreviation(sz, 3);
    CHECK(memcmp(sz, "SUne", 4) == 0);
#if !defined(_WIN32)
    // Off Windows there is no Control Panel language (002b9950's POSIX branch).
    CHECK(S::GetRegistryLanguage() == 0);
#endif
}

TEST_CASE("d2lang: CheckLineBreakPosition breaks after a space in English") {
    ENGINE_TEST_REQUIRE_DATA();
    if (!EnglishData()) {
        return;
    }
    uint16_t w[] = {'a', 'b', ' ', 'c', 'd', 0};
    CHECK(U::CheckLineBreakPosition(w, 0) == 1);
    CHECK(U::CheckLineBreakPosition(w, 1) == 0);
    CHECK(U::CheckLineBreakPosition(w, 2) == 0);
    CHECK(U::CheckLineBreakPosition(w, 3) == 1);
    CHECK(U::CheckLineBreakPosition(w, 4) == 0);
}

TEST_CASE("d2lang: string.tbl keys look up their English text") {
    ENGINE_TEST_REQUIRE_DATA();
    if (!EnglishData()) {
        return;
    }
    // Item names are keyed by item code (items.txt, weapons.txt, armor.txt, misc.txt).
    CHECK(LookUp("hax", "Hand Axe") < 10000);
    CHECK(LookUp("ssd", "Short Sword") < 10000);
    CHECK(LookUp("cap", "Cap") < 10000);
    CHECK(LookUp("isc", "Scroll of Identify") < 10000);
    CHECK(LookUp("tsc", "Scroll of Town Portal") < 10000);
    // Levels.txt LevelName and monstats.txt NameStr.
    CHECK(LookUp("Rogue Encampment", "Rogue Encampment") < 10000);
    CHECK(LookUp("Andariel", "Andariel") < 10000);
}

TEST_CASE("d2lang: expansion and patch keys come from their own tables") {
    ENGINE_TEST_REQUIRE_DATA();
    if (!EnglishData()) {
        return;
    }
    // Phase Blade and the runes exist only in Lord of Destruction: expansionstring.tbl, 20000 on.
    CHECK(LookUp("7cr", "Phase Blade") >= 20000);
    CHECK(LookUp("r01", "El Rune") >= 20000);
    // Patch 1.09 respelled the set (it was "Hsaru's Defense"): patchstring.tbl, 10000 to 19999.
    const uint16_t nIndex = LookUp("Hsarus' Defense", "Hsarus' Defense");
    CHECK(nIndex >= 10000);
    CHECK(nIndex < 20000);
}

TEST_CASE("d2lang: StrGetStringByIndex falls back to string 500 past the table's end") {
    ENGINE_TEST_REQUIRE_DATA();
    // string.tbl holds fewer than 10000 strings (patchstring.tbl starts there), and more than
    // 500 (Hand Axe is near 2000): an index past its end reads string 500 (GetStringByIndex).
    CHECK(S::StrGetStringByIndex(9999) == S::StrGetStringByIndex(500));
    CHECK(S::StrGetStringByIndex(500) != S::StrGetStringByIndex(501));
}

TEST_CASE("d2lang: an empty key is the empty string at index 0") {
    ENGINE_TEST_REQUIRE_DATA();
    uint16_t * pText = nullptr;
    CHECK(S::FindString((uint8_t *)"", &pText) == 0);
    REQUIRE(pText != nullptr);
    CHECK(pText[0] == 0);
}

TEST_CASE("d2lang: a missing key gets a cached not-translated text") {
    ENGINE_TEST_REQUIRE_DATA();
    // The key stays in the untranslated cache until the tables are freed.
    const char * szKey = "d2lang test: no such key";
    uint16_t * pText = nullptr;
    CHECK(S::FindString((uint8_t *)szKey, &pText) == 0);
    REQUIRE(pText != nullptr);
    // The key and s__not_xlated_call_ken_w_00730520 (" -not xlated call ken w").
    const std::string sText = Narrow(pText);
    const std::string sPrefix = std::string(szKey) + " -not xlated call ken";
    CHECK_MESSAGE(sText.compare(0, sPrefix.size(), sPrefix) == 0, sText);
    // The second lookup returns the cached text.
    uint16_t * pAgain = nullptr;
    CHECK(S::FindString((uint8_t *)szKey, &pAgain) == 0);
    CHECK(pAgain == pText);
    CHECK(S::GetStringByKey((uint8_t *)szKey) == pText);
}

TEST_CASE("d2lang: loading the tables again counts a reference") {
    ENGINE_TEST_REQUIRE_DATA();
    uint16_t * pBefore = S::GetStringByKey((uint8_t *)"hax");
    // Loaded already: the count goes up and nothing is read.
    CHECK(S::TablesLoadStrings(nullptr, nullptr, 1) == 1);
    // The matching free only drops the count back; the tables stay.
    S::StringTableFreeStringTables();
    CHECK(S::GetStringByKey((uint8_t *)"hax") == pBefore);
    CHECK_WSTR(pBefore, "Hand Axe");
}
