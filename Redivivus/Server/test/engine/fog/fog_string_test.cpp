// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's string helpers (Src/String/FogString.cpp), its SMem bit and name hashes (SMem.cpp) and the
// .d2s checksum and number encodings (Save.cpp). All pure: they run without the tables.
#include "Source/Fog/Src/String/FogString.h"
#include "Source/Fog/SMem.h"
#include "Source/Fog/Save.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace FogString = Fog::Src::String::FogString;

std::string TitleCase(const char * szText) {
    char szBuf[128];
    strcpy(szBuf, szText);
    FogString::SMemTitleCaseString(szBuf);
    return szBuf;
}

std::string Fold(const char * szText, int32_t nMaxLen) {
    char szBuf[128];
    strcpy(szBuf, szText);
    FogString::SMemStringToUppercase(szBuf, nMaxLen);
    return szBuf;
}

std::string Escape(const char * szText, uint32_t nBufSize, uint8_t byQuote) {
    char szBuf[128];
    memset(szBuf, 0x5a, sizeof(szBuf));
    uint8_t * pResult = FogString::SMemEscapeString((uint8_t *)szBuf, (uint8_t *)szText, nBufSize, byQuote);
    CHECK(pResult == (uint8_t *)szBuf);
    return szBuf;
}

std::string Separated(uint32_t nWidth, int64_t nValue) {
    char szBuf[64];
    memset(szBuf, 0, sizeof(szBuf));
    char * pResult = FogString::SMemFormat64BitWithSeparators(szBuf, nWidth, nValue);
    CHECK(pResult == szBuf);
    return szBuf;
}

// The .d2s checksum as the save format documents it: rotate left by one, then add the byte.
uint32_t RotateAddChecksum(const uint8_t * pData, int nSize) {
    uint32_t dwSum = 0;
    for (int i = 0; i < nSize; i++) {
        dwSum = ((dwSum << 1) | (dwSum >> 31)) + pData[i];
    }
    return dwSum;
}

int PopCount(const uint8_t * pData, int nSize) {
    int nBits = 0;
    for (int i = 0; i < nSize; i++) {
        for (int b = 0; b < 8; b++) {
            nBits += (pData[i] >> b) & 1;
        }
    }
    return nBits;
}

}  // namespace

TEST_CASE("fog: title case capitalises each word and lowers the rest") {
    CHECK(TitleCase("hELLO wORLD") == "Hello World");
    CHECK(TitleCase("the  BLACK   marsh") == "The  Black   Marsh");
    CHECK(TitleCase(" lead") == " Lead");
    CHECK(TitleCase("x") == "X");
    CHECK(TitleCase("") == "");
    // Only a space starts a word: digits and punctuation do not.
    CHECK(TitleCase("act2-LUT GHOLEIN") == "Act2-lut Gholein");
    FogString::SMemTitleCaseString(nullptr);
}

TEST_CASE("fog: the link-key fold maps letters to one case within the length") {
    // The fold table (gaLowestSetBitIndex + 0x400, 1.14d data) maps 'A'..'Z' to 'a'..'z' and
    // leaves every other byte below 0x80 as it is.
    CHECK(Fold("Cow King", 32) == "cow king");
    CHECK(Fold("abc123_Z!", 32) == "abc123_z!");
    CHECK(Fold("ABCDEF", 3) == "abcDEF");
    CHECK(Fold("ABC", 0) == "ABC");
    CHECK(Fold("", 8) == "");
    CHECK(Fold("FIRE", 32) == Fold("fire", 32));
    CHECK(Fold(Fold("MiXeD", 32).c_str(), 32) == Fold("MiXeD", 32));
}

TEST_CASE("fog: escape quotes a string and spells control bytes") {
    CHECK(Escape("plain", 64, 0) == "plain");
    CHECK(Escape("plain", 64, '"') == "\"plain\"");
    CHECK(Escape("a\tb\r\nc", 64, 0) == "a\\tb\\r\\nc");
    // Other bytes below a space are \x and two upper-case hex digits.
    CHECK(Escape("\x01|\x1b|\x1f", 64, '\'') == "'\\x01|\\x1B|\\x1F'");
    CHECK(Escape(nullptr, 64, '"') == "<NULL>");
}

TEST_CASE("fog: escape stays within the buffer size") {
    // nBufSize counts the NUL: at most nBufSize - 1 characters.
    CHECK(Escape("abcdef", 4, 0) == "abc");
    // The opening quote takes one; the closing one is dropped when nothing is left.
    CHECK(Escape("abcdef", 4, '"') == "\"ab");
    CHECK(Escape("ab", 5, '"') == "\"ab\"");
    // An escape that does not fit whole: "\t" needs 2, "\x01" needs 4.
    CHECK(Escape("\t", 3, 0) == "\\t");
    CHECK(Escape("\t", 2, 0) == "\\");
    CHECK(Escape("\x01", 5, 0) == "\\x01");
    CHECK(Escape("\x01", 4, 0) == "\\");
    // A zero size writes nothing at all.
    char szBuf[4] = {'q', 'q', 'q', 0};
    FogString::SMemEscapeString((uint8_t *)szBuf, (uint8_t *)"abc", 0, '"');
    CHECK(strcmp(szBuf, "qqq") == 0);
}

// SMemFormat64BitWithSeparators (00411540, a byte match of 1.14d) copies its digit buffer back with
// `while (pWrite >= szTempBuf) { pWrite--; ... }`, one step too many: after the digits it copies
// szTempBuf[-1], a stack byte, then the NUL. So only the digits are checked, and the NUL one byte
// further on. 0 has no digits and prints that byte alone; it is left out.
TEST_CASE("fog: thousands separators group digits by three") {
    const char * aExpected[] = {"7", "1,234,567", "100,000", "4,294,967,296"};
    const int64_t aValues[] = {7, 1234567, 100000, 0x100000000ll};
    for (int i = 0; i < 4; i++) {
        char szBuf[64];
        memset(szBuf, 'Z', sizeof(szBuf));
        FogString::SMemFormat64BitWithSeparators(szBuf, 32, aValues[i]);
        const size_t nLen = strlen(aExpected[i]);
        CHECK(std::string(szBuf, nLen) == aExpected[i]);
        CHECK(szBuf[nLen + 1] == '\0');
    }
}

TEST_CASE("fog: thousands separators fill the width with stars when the value is too long") {
    // Width 5 leaves four characters: "1,234,567" does not fit.
    CHECK(Separated(5, 1234567) == "****");
    CHECK(Separated(2, 99) == "*");
}

TEST_CASE("fog: lowest set bit index") {
    CHECK(Fog::SMem::GetLowestSetBitIndex(0) == -1);
    for (int i = 0; i < 32; i++) {
        CHECK(Fog::SMem::GetLowestSetBitIndex(1u << i) == i);
        CHECK(Fog::SMem::GetLowestSetBitIndex(0xffffffffu << i) == i);
    }
    CHECK(Fog::SMem::GetLowestSetBitIndex(0x00a00000u) == 21);
    CHECK(Fog::SMem::GetLowestSetBitIndex(0x60u) == 5);
}

TEST_CASE("fog: name hash is the case-blind CRC-16 step of the 0x1021 table") {
    // Worked by hand from the CCITT (0x1021) table the function holds: w = (w >> 2) ^ T[(c ^ w) & 0xff],
    // from 0xffff, over the lower-cased bytes.
    CHECK(Fog::SMem::HashForName((char *)"") == 0xffff);
    CHECK(Fog::SMem::HashForName((char *)"a") == 0x5d88);
    CHECK(Fog::SMem::HashForName((char *)"fire") == 0x7d2e);
    CHECK(Fog::SMem::HashForName((char *)"Diablo II") == 0x71c7);
    CHECK(Fog::SMem::HashForName((char *)"FIRE") == Fog::SMem::HashForName((char *)"fire"));
    CHECK(Fog::SMem::HashForName((char *)"fire") != Fog::SMem::HashForName((char *)"fira"));
}

TEST_CASE("fog: tick count does not run backwards") {
    const DWORD dwFirst = Fog::SMem::SMemGetTickCount();
    const DWORD dwSecond = Fog::SMem::SMemGetTickCount();
    CHECK(dwSecond - dwFirst < 1000u);
}

TEST_CASE("fog: save checksum rotates left and adds each byte") {
    const uint8_t aBytes[] = {1, 2, 3};
    // ((1 << 1) + 2) << 1 + 3
    CHECK(Fog::Save::CalcChecksum((uint8_t *)aBytes, 3) == 11u);
    CHECK(Fog::Save::CalcChecksum((uint8_t *)aBytes, 0) == 0u);
    // Enough 0xff bytes to carry the top bit round.
    uint8_t aData[200];
    for (int i = 0; i < (int)sizeof(aData); i++) {
        aData[i] = (uint8_t)(0xff - i * 7);
    }
    CHECK(Fog::Save::CalcChecksum(aData, (int32_t)sizeof(aData)) == RotateAddChecksum(aData, (int)sizeof(aData)));
    const uint8_t aHigh[] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                             0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                             0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    CHECK(Fog::Save::CalcChecksum((uint8_t *)aHigh, (int32_t)sizeof(aHigh)) == RotateAddChecksum(aHigh, (int)sizeof(aHigh)));
}

TEST_CASE("fog: the second save checksum counts the set bits") {
    const uint8_t aBytes[] = {0x00, 0x01, 0x03, 0x80, 0xff, 0x55};
    CHECK(Fog::Save::CalcChecksum2((uint8_t *)aBytes, 6) == 0 + 1 + 2 + 1 + 8 + 4);
    uint8_t aAll[256];
    for (int i = 0; i < 256; i++) {
        aAll[i] = (uint8_t)i;
    }
    // Every byte value once: 8 bits * 128 on average.
    CHECK(Fog::Save::CalcChecksum2(aAll, 256) == 1024);
    CHECK(Fog::Save::CalcChecksum2(aAll, 256) == PopCount(aAll, 256));
    CHECK(Fog::Save::CalcChecksum2(aAll, 0) == 0);
}

TEST_CASE("fog: the 14-bit save number round-trips with the high bits set") {
    const uint32_t aValues[] = {0, 1, 0x7f, 0x80, 1000, 0x2aaa, 0x3fff};
    for (uint32_t nValue : aValues) {
        uint8_t aBuf[2] = {0, 0};
        Fog::Save::WriteEncodedInt14Bit(aBuf, nValue);
        CHECK((aBuf[0] & 0x80) != 0);
        CHECK((aBuf[1] & 0x80) != 0);
        CHECK(Fog::Save::ReadEncodedInt14Bit(aBuf) == (int)nValue);
    }
    uint8_t aBuf[2];
    Fog::Save::WriteEncodedInt14Bit(aBuf, 0x0123);
    CHECK(aBuf[0] == (0x23 | 0x80));
    CHECK(aBuf[1] == (0x02 | 0x80));
}

TEST_CASE("fog: the base-255 save number never writes a zero byte and round-trips") {
    // Four digits base 255, each stored + 1; the reader's 0xfe0200 is 255^3 + 255^2 + 255 + 1.
    const uint32_t aValues[] = {0, 1, 254, 255, 256, 65024, 65025, 1234567, 16581374, 16581375, 0xf0000000u};
    for (uint32_t nValue : aValues) {
        char aBuf[4];
        const uint32_t nOver = Fog::Save::ParseStringValue(aBuf, nValue);
        CHECK(aBuf[0] != 0);
        CHECK(aBuf[1] != 0);
        CHECK(aBuf[2] != 0);
        CHECK(aBuf[3] != 0);
        CHECK(nOver == nValue / 255u / 255u / 255u / 255u);
        if (nValue < 255u * 255u * 255u * 255u) {
            CHECK((uint32_t)Fog::Save::ReadEncodedInt32Bit((uint8_t *)aBuf) == nValue);
        }
    }
    char aBuf[4];
    Fog::Save::ParseStringValue(aBuf, 300);
    // 300 = 1 * 255 + 45
    CHECK((uint8_t)aBuf[0] == 46);
    CHECK((uint8_t)aBuf[1] == 2);
    CHECK((uint8_t)aBuf[2] == 1);
    CHECK((uint8_t)aBuf[3] == 1);
}
