// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's string module (SSTR.CPP): the CRT-equivalent string calls checked against the C library,
// the tokenizer, the number parsers, the hashes (properties plus Bob Jenkins' published lookup2), the
// UTF-8/UTF-16 converters against hand-encoded Unicode, and the Latin code page tables. No tables.
#include "Source/Storm/Source/SSTR.h"
#include "Source/Storm/Source/SMem.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {

namespace S = Storm::Source::SSTR;

// Bob Jenkins' lookup2 hash(), transcribed from his published lookup2.c (1996).
uint32_t StormTestLookup2(const uint8_t * k, uint32_t length, uint32_t initval) {
    uint32_t a = 0x9e3779b9, b = 0x9e3779b9, c = initval, len = length;
#define STORM_TEST_MIX(a, b, c)                 \
    a -= b; a -= c; a ^= (c >> 13);             \
    b -= c; b -= a; b ^= (a << 8);              \
    c -= a; c -= b; c ^= (b >> 13);             \
    a -= b; a -= c; a ^= (c >> 12);             \
    b -= c; b -= a; b ^= (a << 16);             \
    c -= a; c -= b; c ^= (b >> 5);              \
    a -= b; a -= c; a ^= (c >> 3);              \
    b -= c; b -= a; b ^= (a << 10);             \
    c -= a; c -= b; c ^= (b >> 15);
    while (len >= 12) {
        a += k[0] + ((uint32_t)k[1] << 8) + ((uint32_t)k[2] << 16) + ((uint32_t)k[3] << 24);
        b += k[4] + ((uint32_t)k[5] << 8) + ((uint32_t)k[6] << 16) + ((uint32_t)k[7] << 24);
        c += k[8] + ((uint32_t)k[9] << 8) + ((uint32_t)k[10] << 16) + ((uint32_t)k[11] << 24);
        STORM_TEST_MIX(a, b, c);
        k += 12;
        len -= 12;
    }
    c += length;
    switch (len) {
        case 11: c += (uint32_t)k[10] << 24;
        case 10: c += (uint32_t)k[9] << 16;
        case 9: c += (uint32_t)k[8] << 8;
        case 8: b += (uint32_t)k[7] << 24;
        case 7: b += (uint32_t)k[6] << 16;
        case 6: b += (uint32_t)k[5] << 8;
        case 5: b += k[4];
        case 4: a += (uint32_t)k[3] << 24;
        case 3: a += (uint32_t)k[2] << 16;
        case 2: a += (uint32_t)k[1] << 8;
        case 1: a += k[0];
    }
    STORM_TEST_MIX(a, b, c);
#undef STORM_TEST_MIX
    return c;
}

uint32_t StormTestVPrintf(char * szOut, uint32_t nSize, const char * szFormat, ...) {
    va_list va;
    va_start(va, szFormat);
    uint32_t n = S::SStrVPrintf(szOut, nSize, (char *)szFormat, va);
    va_end(va);
    return n;
}

}  // namespace

TEST_CASE("storm: SStrLen matches strlen for every alignment and length") {
    char aBuf[80];
    for (int nAlign = 0; nAlign < 4; nAlign++) {
        for (int nLen = 0; nLen < 40; nLen++) {
            memset(aBuf, 0, sizeof(aBuf));
            memset(aBuf + nAlign, 'x', nLen);
            CHECK(S::SStrLen(aBuf + nAlign) == (uint32_t)nLen);
        }
    }
    CHECK(S::SStrLen(nullptr) == 0);
}

TEST_CASE("storm: SStrCopy truncates to the buffer and terminates") {
    char aSrc[64], aDst[64];
    for (int nAlign = 0; nAlign < 4; nAlign++) {
        strcpy(aSrc + nAlign, "The quick brown fox jumps");
        for (int nSize = 1; nSize < 30; nSize++) {
            memset(aDst, '#', sizeof(aDst));
            uint32_t n = S::SStrCopy(aDst + 1, aSrc + nAlign, nSize);
            size_t nExpect = strlen(aSrc + nAlign) < (size_t)(nSize - 1) ? strlen(aSrc + nAlign) : (size_t)(nSize - 1);
            CHECK(n == nExpect);
            CHECK(strncmp(aDst + 1, aSrc + nAlign, nExpect) == 0);
            CHECK(aDst[1 + nExpect] == '\0');
            CHECK(aDst[0] == '#');
        }
    }
    memset(aDst, '#', sizeof(aDst));
    CHECK(S::SStrCopy(aDst, (char *)"abc", 0) == 0);
    CHECK(aDst[0] == '#');
    CHECK(S::SStrCopy(nullptr, (char *)"abc", 4) == 0);
}

TEST_CASE("storm: SStrPack appends within the buffer like a bounded strcat") {
    char aDst[32];
    strcpy(aDst, "Hello");
    CHECK(S::SStrPack(aDst, (char *)", world", sizeof(aDst)) == 12);
    CHECK(strcmp(aDst, "Hello, world") == 0);
    // Total size 8: room for 7 characters, so only "Hel" + "lo, " fits.
    strcpy(aDst, "Hel");
    S::SStrPack(aDst, (char *)"lo, world", 8);
    CHECK(strcmp(aDst, "Hello, ") == 0);
    // A long destination crossing several aligned words.
    strcpy(aDst, "abcdefghijk");
    S::SStrPack(aDst + 1, (char *)"XYZ", 20);
    CHECK(strcmp(aDst, "abcdefghijkXYZ") == 0);
    CHECK(S::SStrPack(aDst, nullptr, 4) == 0);
}

TEST_CASE("storm: SStrChr and SStrChrR find the first and last occurrence") {
    char szText[] = "a/b/c/d";
    CHECK(S::SStrChr(szText, '/') == strchr(szText, '/'));
    CHECK(S::SStrChrR(szText, '/') == strrchr(szText, '/'));
    CHECK(S::SStrChr(szText, 'z') == nullptr);
    CHECK(S::SStrChrR(szText, 'z') == nullptr);
    CHECK(S::FindChar(szText, '/', 0) == szText + 1);
    CHECK(S::FindChar(szText, '/', 1) == szText + 5);
    CHECK(S::SStrChr(nullptr, 'a') == nullptr);
    CHECK(S::SStrChrR(nullptr, 'a') == nullptr);
    CHECK(S::FindChar(nullptr, 'a', 0) == nullptr);
}

TEST_CASE("storm: SStrCmp and SStrCmpI order like strncmp and a case-folded strncmp") {
    CHECK(S::SStrCmp((char *)"abc", (char *)"abc", 10) == 0);
    CHECK(S::SStrCmp((char *)"abc", (char *)"abd", 10) < 0);
    CHECK(S::SStrCmp((char *)"abd", (char *)"abc", 10) > 0);
    CHECK(S::SStrCmp((char *)"abcX", (char *)"abcY", 3) == 0);
    CHECK(S::SStrCmp((char *)"ABC", (char *)"abc", 10) != 0);
    CHECK(S::SStrCmpI((char *)"ABC", (char *)"abc", 10) == 0);
    CHECK(S::SStrCmpI((char *)"Data\\Global", (char *)"data\\global", 0x7fffffff) == 0);
    CHECK(S::SStrCmpI((char *)"abc", (char *)"ABD", 10) < 0);
}

TEST_CASE("storm: SStrPrintf formats like snprintf and clips at the buffer") {
    char aBuf[64];
    CHECK(S::SStrPrintf(aBuf, sizeof(aBuf), (char *)"%d-%s-%04x", 42, "x", 0xbeef) == 9);
    CHECK(strcmp(aBuf, "42-x-beef") == 0);
    // Clipped output: the last byte is the NUL and the count is size - 1.
    CHECK(S::SStrPrintf(aBuf, 6, (char *)"%s", "abcdefghij") == 5);
    CHECK(strcmp(aBuf, "abcde") == 0);
    CHECK(S::SStrPrintf(aBuf, 0, (char *)"%s", "abc") == 0);
    CHECK(StormTestVPrintf(aBuf, sizeof(aBuf), "%u/%c", 7u, 'q') == 3);
    CHECK(strcmp(aBuf, "7/q") == 0);
    CHECK(S::SStrPrintf(nullptr, 8, (char *)"x") == 0);
}

TEST_CASE("storm: SStrToInt and SStrToUnsigned parse leading decimal digits") {
    CHECK(S::SStrToInt((char *)"12345") == 12345);
    CHECK(S::SStrToInt((char *)"-987xyz") == -987);
    CHECK(S::SStrToInt((char *)"abc") == 0);
    CHECK(S::SStrToInt((char *)"2147483647") == 2147483647);
    CHECK(S::SStrToUnsigned((char *)"4294967295") == 4294967295u);
    CHECK(S::SStrToUnsigned((char *)"-5") == 0);
    CHECK(S::SStrToUnsigned((char *)"0042;") == 42);
    CHECK(S::SStrToInt(nullptr) == 0);
    CHECK(S::SStrToUnsigned(nullptr) == 0);
}

TEST_CASE("storm: SStrToInt64 parses values wider than 32 bits") {
    CHECK(S::SStrToInt64((char *)"0") == 0);
    CHECK(S::SStrToInt64((char *)"-77") == -77);
    CHECK(S::SStrToInt64((char *)"4294967296") == 4294967296LL);
    CHECK(S::SStrToInt64((char *)"1234567890123") == 1234567890123LL);
    CHECK(S::SStrToInt64((char *)"-9000000000000000000") == -9000000000000000000LL);
    CHECK(S::SStrToInt64(nullptr) == 0);
}

TEST_CASE("storm: SStrToDouble and SStrToFloat parse sign, fraction and exponent") {
    CHECK(S::SStrToDouble((char *)"3.25") == doctest::Approx(3.25));
    CHECK(S::SStrToDouble((char *)"-0.5") == doctest::Approx(-0.5));
    CHECK(S::SStrToDouble((char *)"1.5e3") == doctest::Approx(1500.0));
    CHECK(S::SStrToDouble((char *)"2E+2") == doctest::Approx(200.0));
    CHECK(S::SStrToDouble((char *)"12345678901234") == doctest::Approx(12345678901234.0));
    CHECK(S::SStrToDouble((char *)"0.0000000000000000000000125") == doctest::Approx(1.25e-23).epsilon(1e-6));
    CHECK(S::SStrToDouble((char *)"x") == 0.0);
    CHECK(S::SStrToFloat((char *)"-2.75") == doctest::Approx(-2.75f));
    CHECK(S::SStrToFloat((char *)"6.5e-1") == doctest::Approx(0.65f));
    CHECK(S::SStrToFloat((char *)"9876543210") == doctest::Approx(9876543210.0f));
    CHECK(S::SStrToDouble(nullptr) == 0.0);
    CHECK(S::SStrToFloat(nullptr) == 0.0f);
    CHECK(S::_Pow_int(10, 2.0) == 1024.0);
    CHECK(S::_Pow_int((uint32_t)-2, 2.0) == 0.25);
    CHECK(S::PowDoubleInt(10.0, 3) == 1000.0);
}

TEST_CASE("storm: SStrTokenize splits on delimiters and honours quotes") {
    char szLine[] = "  alpha beta,\"gamma delta\" omega";
    char * pCursor = szLine;
    char aTok[32];
    uint32_t bQuoted = 99;
    S::SStrTokenize(&pCursor, aTok, sizeof(aTok), (char *)" ,\"", &bQuoted);
    CHECK(strcmp(aTok, "alpha") == 0);
    CHECK(bQuoted == 0);
    S::SStrTokenize(&pCursor, aTok, sizeof(aTok), (char *)" ,\"", &bQuoted);
    CHECK(strcmp(aTok, "beta") == 0);
    S::SStrTokenize(&pCursor, aTok, sizeof(aTok), (char *)" ,\"", &bQuoted);
    CHECK(strcmp(aTok, "gamma delta") == 0);
    CHECK(bQuoted == 1);
    S::SStrTokenize(&pCursor, aTok, sizeof(aTok), (char *)" ,\"", &bQuoted);
    CHECK(strcmp(aTok, "omega") == 0);
    CHECK(*pCursor == '\0');
    // Without '"' among the delimiters a quote is an ordinary character; a short buffer truncates.
    char szTwo[] = "a\"b longtoken";
    pCursor = szTwo;
    S::SStrTokenize(&pCursor, aTok, sizeof(aTok), (char *)" ", nullptr);
    CHECK(strcmp(aTok, "a\"b") == 0);
    S::SStrTokenize(&pCursor, aTok, 5, (char *)" ", nullptr);
    CHECK(strcmp(aTok, "long") == 0);
}

TEST_CASE("storm: SStrHash folds case and slashes unless asked to be case sensitive") {
    uint32_t h = S::SStrHash((char *)"data/global/excel/armor.txt", 0, 0);
    CHECK(h == S::SStrHash((char *)"DATA\\GLOBAL\\EXCEL\\ARMOR.TXT", 0, 0));
    // Seed 0 stands for 0x7fed7fed (the MPQ hash seed).
    CHECK(h == S::SStrHash((char *)"DATA\\GLOBAL\\EXCEL\\ARMOR.TXT", 0, 0x7fed7fed));
    CHECK(h != S::SStrHash((char *)"data/global/excel/weapons.txt", 0, 0));
    CHECK(S::SStrHash((char *)"abc", 1, 0) != S::SStrHash((char *)"ABC", 1, 0));
    CHECK(S::SStrHash((char *)"ABC", 1, 0) == S::SStrHash((char *)"abc", 0, 0));
    // The empty string leaves the seed untouched.
    CHECK(S::SStrHash((char *)"", 0, 0) == 0x7fed7fedu);
    CHECK(S::SStrHash((char *)"", 1, 1234) == 1234u);
    CHECK(S::SStrHash(nullptr, 0, 0) == 0);
}

TEST_CASE("storm: SStrHash64 folds like SStrHash and never returns zero") {
    uint64_t h = S::SStrHash64((uint8_t *)"Data/Local/Font", 0, 0);
    CHECK(h == S::SStrHash64((uint8_t *)"DATA\\LOCAL\\FONT", 0, 0));
    CHECK(h == S::SStrHash64((uint8_t *)"DATA\\LOCAL\\FONT", 0, 0x7fed7fed7fed7fedULL));
    CHECK(S::SStrHash64((uint8_t *)"Data/Local/Font", 1, 0) != h);
    CHECK(S::SStrHash64((uint8_t *)"", 0, 0) == 0x7fed7fed7fed7fedULL);
    CHECK(S::SStrHash64((uint8_t *)"", 1, 5) == 5u);
    CHECK(S::SStrHash64(nullptr, 0, 0) == 0);
}

TEST_CASE("storm: Bjhash is Bob Jenkins' lookup2 and SStrHashHT hashes the folded key") {
    const char * aKeys[] = {"", "a", "abc", "Four score and seven years ago", "0123456789ab", "0123456789abcdefghijklm"};
    for (const char * szKey : aKeys) {
        uint32_t n = (uint32_t)strlen(szKey);
        CHECK(S::Bjhash((uint8_t *)szKey, n, 0) == StormTestLookup2((const uint8_t *)szKey, n, 0));
        CHECK(S::Bjhash((uint8_t *)szKey, n, 0xdeadbeef) == StormTestLookup2((const uint8_t *)szKey, n, 0xdeadbeef));
    }
    const char * szFolded = "DATA\\GLOBAL\\SFX";
    CHECK((uint32_t)S::SStrHashHT((uint8_t *)"data/Global/sfx") == StormTestLookup2((const uint8_t *)szFolded, (uint32_t)strlen(szFolded), 0));
}

TEST_CASE("storm: SStrUpper, SStrLower and SStrDup") {
    char szText[] = "MiXeD 123 z";
    S::SStrUpper(szText);
    CHECK(strcmp(szText, "MIXED 123 Z") == 0);
    S::SStrLower(szText);
    CHECK(strcmp(szText, "mixed 123 z") == 0);
    char * pDup = S::SStrDup((char *)"duplicate me");
    REQUIRE(pDup != nullptr);
    CHECK(strcmp(pDup, "duplicate me") == 0);
    Storm::Source::SMem::SMemFree(pDup, __FILE__, __LINE__, 0);
    CHECK(S::SStrDup(nullptr) == nullptr);
}

TEST_CASE("storm: UTF-16 to UTF-8 encodes one to four byte sequences") {
    // U+0041, U+00E9, U+20AC, U+1F600 (surrogates D83D DE00), NUL.
    uint16_t aUtf16[] = {0x41, 0xe9, 0x20ac, 0xd83d, 0xde00, 0};
    const uint8_t aExpect[] = {0x41, 0xc3, 0xa9, 0xe2, 0x82, 0xac, 0xf0, 0x9f, 0x98, 0x80, 0};
    int nRead = -1;
    CHECK(S::Utf16CalcUTF8Length(aUtf16, 0x7fffffff, &nRead) == (int)sizeof(aExpect));
    CHECK(nRead == 6);
    uint8_t aOut[32];
    int nWritten = -1;
    nRead = -1;
    CHECK(S::SUniConvertUTF16to8(aOut, sizeof(aOut), aUtf16, 0x7fffffff, &nWritten, &nRead) == 0);
    CHECK(nWritten == (int)sizeof(aExpect));
    // The NUL is written but not counted as read: 006c71d8 jumps out before the source advances.
    CHECK(nRead == 5);
    CHECK(memcmp(aOut, aExpect, sizeof(aExpect)) == 0);
    // Too small an output stops before the euro sign, returning the bytes it needed.
    CHECK(S::SUniConvertUTF16to8(aOut, 4, aUtf16, 0x7fffffff, &nWritten, &nRead) == 3);
    CHECK(nWritten == 3);
    CHECK(nRead == 2);
    // Input ending without a NUL is an input failure.
    CHECK(S::SUniConvertUTF16to8(aOut, sizeof(aOut), aUtf16, 2, &nWritten, &nRead) == -1);
    CHECK(S::Utf16CalcUTF8Length(aUtf16, 2, &nRead) == -1);
    CHECK(S::Utf16CalcUTF8Length(nullptr, 4, &nRead) == -1);
    CHECK(nRead == 0);
}

TEST_CASE("storm: UTF-8 to UTF-16 decodes and splits astral code points into surrogates") {
    const uint8_t aUtf8[] = {0x41, 0xc3, 0xa9, 0xe2, 0x82, 0xac, 0xf0, 0x9f, 0x98, 0x80, 0};
    // Utf8CalcUTF16Length indexes its byte-count table with a signed char (MOVSX at 006c7330), so a
    // lead byte >= 0x80 reads before the table in the original too; only ASCII is fed to it here.
    int nRead = -1;
    CHECK(S::Utf8CalcUTF16Length((char *)"abc", 0x7fffffff, &nRead) == 4);
    CHECK(nRead == 4);
    CHECK(S::Utf8CalcUTF16Length((char *)"abc", 2, &nRead) == -1);
    WCHAR aOut[16];
    int nWritten = -1;
    CHECK(S::Utf8ToUTF16(aOut, 16, (uint8_t *)aUtf8, 0x7fffffff, &nWritten, &nRead) == 0);
    CHECK(nWritten == 6);
    const uint16_t aExpect[] = {0x41, 0xe9, 0x20ac, 0xd83d, 0xde00, 0};
    CHECK(memcmp(aOut, aExpect, sizeof(aExpect)) == 0);
    // No room for the surrogate pair.
    CHECK(S::Utf8ToUTF16(aOut, 4, (uint8_t *)aUtf8, 0x7fffffff, &nWritten, &nRead) == 1);
    CHECK(nWritten == 3);
    // A sequence cut by the input length.
    CHECK(S::Utf8ToUTF16(aOut, 16, (uint8_t *)aUtf8, 2, &nWritten, &nRead) < 0);
    CHECK(S::Utf8CalcUTF16Length(nullptr, 4, &nRead) == -1);
}

TEST_CASE("storm: Utf8DecodeNextChar and SUniSPutUTF8 are inverses") {
    const uint32_t aCodepoints[] = {0x24, 0xa2, 0x939, 0x20ac, 0xd55c, 0x10348, 0x10ffff};
    const int aLengths[] = {1, 2, 3, 3, 3, 4, 4};
    for (int i = 0; i < 7; i++) {
        uint8_t aBuf[8];
        memset(aBuf, 0xee, sizeof(aBuf));
        S::SUniSPutUTF8(aCodepoints[i], aBuf);
        CHECK(aBuf[aLengths[i]] == 0);
        int nRead = 0;
        CHECK(S::Utf8DecodeNextChar(aBuf, &nRead) == aCodepoints[i]);
        CHECK(nRead == aLengths[i]);
    }
    // U+20AC is E2 82 AC (RFC 3629 example).
    uint8_t aEuro[4];
    S::SUniSPutUTF8(0x20ac, aEuro);
    CHECK(aEuro[0] == 0xe2);
    CHECK(aEuro[1] == 0x82);
    CHECK(aEuro[2] == 0xac);
    int nRead = 0;
    CHECK(S::Utf8DecodeNextChar((uint8_t *)"\x80", &nRead) == 0x80000000u);
    CHECK(S::Utf8DecodeNextChar((uint8_t *)"\xc3\x41", &nRead) == 0x80000000u);
    CHECK(S::Utf8DecodeNextChar((uint8_t *)"\xc3", &nRead) == 0xffffffffu);
    CHECK(S::Utf8DecodeNextChar((uint8_t *)"", &nRead) == 0xffffffffu);
    CHECK(S::Utf8DecodeNextChar(nullptr, &nRead) == 0xffffffffu);
}

TEST_CASE("storm: Utf8StepBack and StepForward land on character boundaries") {
    // "a" U+00E9 "b" U+20AC "c": offsets 0, 1, 3, 4, 7.
    uint8_t aText[] = {'a', 0xc3, 0xa9, 'b', 0xe2, 0x82, 0xac, 'c', 0};
    CHECK(S::Utf8StepForwardOneChar(aText, 0) == 1);
    CHECK(S::Utf8StepForwardOneChar(aText, 1) == 3);
    CHECK(S::Utf8StepForwardOneChar(aText, 4) == 7);
    CHECK(S::Utf8StepBackOneChar(aText, 2) == 1);
    CHECK(S::Utf8StepBackOneChar(aText, 6) == 4);
    CHECK(S::Utf8StepBackOneChar(aText, 3) == 3);
}

TEST_CASE("storm: the Latin-1 and Latin-2 tables map to Unicode and back") {
    // 0xE9 is U+00E9 in Latin-1. The table named Latin-2 is Mac OS Roman: 0xE8 is U+00CB and 0xA5 is
    // U+2022 there (Apple's ROMAN.TXT); ISO-8859-2 would give U+010D.
    uint8_t aSrc[] = {'A', 0xe9, 'z', 0};
    uint16_t aWide[8];
    CHECK(S::TransTblLatin1ToUnicode(aWide, aSrc, 8) == 4);
    CHECK(aWide[0] == 0x41);
    CHECK(aWide[1] == 0xe9);
    CHECK(aWide[2] == 0x7a);
    CHECK(aWide[3] == 0);
    uint8_t aBack[8];
    S::TransTblUnicodeToLatin1(aBack, aWide, 8);
    CHECK(memcmp(aBack, aSrc, 4) == 0);
    uint8_t aSrc2[] = {'B', 0xe8, 0xa5, 0};
    S::TransTblLatin2ToUnicode(aWide, aSrc2, 8);
    CHECK(aWide[0] == 0x42);
    CHECK(aWide[1] == 0xcb);
    CHECK(aWide[2] == 0x2022);
    S::TransTblUnicodeToLatin2(aBack, aWide, 8);
    CHECK(aBack[0] == 'B');
    CHECK(aBack[1] == 0xe8);
    CHECK(aBack[2] == 0xa5);
    CHECK(aBack[3] == 0);
    // A code point the table lacks becomes '?'.
    uint16_t aOdd[] = {0x4e2d, 0};
    S::TransTblUnicodeToLatin1(aBack, aOdd, 8);
    CHECK(aBack[0] == '?');
    // ASCII passes through the Korean table unchanged.
    uint8_t aAscii[] = {'h', 'i', 0};
    S::TransTblKoreanToUnicode(aWide, aAscii, 8);
    CHECK(aWide[0] == 'h');
    S::TransTblUnicodeToKorean(aBack, aWide, 8);
    CHECK(aBack[1] == 'i');
}
