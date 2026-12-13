// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's string calls (SSTR.CPP) past the plain cases: the word-at-a-time copy, append and length
// scans over bytes with the high bit set (the zero-byte test's false positives) at every alignment,
// the UTF-16 length and conversion edges (lone and cut surrogates), the five- and six-byte UTF-8
// forms, and the code-page tables' reverse search with its '?' for what they lack. The single-byte
// expectations are Windows-1252 and code page 437, which the Latin-1 and Korean tables hold. No
// tables.
#include "Source/Storm/Source/SSTR.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace stormfog4 {

namespace S = Storm::Source::SSTR;

// Fills with bytes that make the zero-byte word test fire without a zero: 0x80..0xff and 0x01.
void HighBytes(char * p, int nLen, int nSeed) {
    for (int i = 0; i < nLen; i++) {
        const int n = (nSeed * 7 + i * 13) % 130;
        p[i] = (char)(n < 128 ? 0x80 + n : 0x01);
    }
    p[nLen] = '\0';
}

size_t RefLen(const char * p) {
    size_t n = 0;
    while (p[n]) {
        n++;
    }
    return n;
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: SStrLen and SStrCopy handle high-bit bytes at every alignment like strlen and strlcpy") {
    char aSrc[96], aDst[96];
    for (int nAlign = 0; nAlign < 4; nAlign++) {
        for (int nLen = 0; nLen < 24; nLen++) {
            memset(aSrc, 0x7f, sizeof(aSrc));
            HighBytes(aSrc + nAlign, nLen, nLen + nAlign);
            CAPTURE(nAlign);
            CAPTURE(nLen);
            CHECK(S::SStrLen(aSrc + nAlign) == (uint32_t)nLen);
            for (int nDstAlign = 0; nDstAlign < 4; nDstAlign++) {
                for (int nSize = 1; nSize < 28; nSize += 3) {
                    memset(aDst, '#', sizeof(aDst));
                    const uint32_t n = S::SStrCopy(aDst + nDstAlign, aSrc + nAlign, nSize);
                    const size_t nExpect = (size_t)nLen < (size_t)(nSize - 1) ? (size_t)nLen : (size_t)(nSize - 1);
                    CHECK(n == nExpect);
                    CHECK(memcmp(aDst + nDstAlign, aSrc + nAlign, nExpect) == 0);
                    CHECK(aDst[nDstAlign + nExpect] == '\0');
                    CHECK(aDst[nDstAlign + nSize] == '#');
                }
            }
            // The unbounded size copies all of it.
            memset(aDst, '#', sizeof(aDst));
            CHECK(S::SStrCopy(aDst + 1, aSrc + nAlign, 0x7fffffff) == (uint32_t)nLen);
            CHECK(RefLen(aDst + 1) == (size_t)nLen);
        }
    }
}

TEST_CASE("storm: SStrPack appends high-bit bytes at every alignment like a bounded strcat") {
    char aSrc[64], aDst[96], aExpect[96];
    for (int nSrcAlign = 0; nSrcAlign < 4; nSrcAlign++) {
        for (int nDstAlign = 0; nDstAlign < 4; nDstAlign++) {
            for (int nHead = 0; nHead < 10; nHead += 3) {
                for (int nTail = 0; nTail < 20; nTail += 3) {
                    for (int nSize = 1; nSize < 36; nSize += 4) {
                        memset(aSrc, 0x7f, sizeof(aSrc));
                        HighBytes(aSrc + nSrcAlign, nTail, nTail);
                        memset(aDst, '#', sizeof(aDst));
                        HighBytes(aDst + nDstAlign, nHead, nHead + 5);
                        // The reference: the destination is first cut at nSize - 1, then the
                        // source appended while it fits.
                        memcpy(aExpect, aDst, sizeof(aDst));
                        char * pE = aExpect + nDstAlign;
                        pE[nSize - 1] = '\0';
                        size_t nOut = RefLen(pE);
                        for (int i = 0; i < nTail && nOut < (size_t)(nSize - 1); i++) {
                            pE[nOut++] = aSrc[nSrcAlign + i];
                        }
                        pE[nOut] = '\0';
                        CAPTURE(nSrcAlign);
                        CAPTURE(nDstAlign);
                        CAPTURE(nHead);
                        CAPTURE(nTail);
                        CAPTURE(nSize);
                        CHECK(S::SStrPack(aDst + nDstAlign, aSrc + nSrcAlign, nSize) == (uint32_t)nOut);
                        CHECK(memcmp(aDst + nDstAlign, pE, nOut + 1) == 0);
                    }
                }
            }
        }
    }
    // The unbounded size appends everything and leaves the rest of the buffer alone.
    memset(aDst, '#', sizeof(aDst));
    strcpy(aDst + 2, "\x81\x82\x83");
    CHECK(S::SStrPack(aDst + 2, (char *)"\xfe\x01\xff\x80\x90", 0x7fffffff) == 8u);
    CHECK(strcmp(aDst + 2, "\x81\x82\x83\xfe\x01\xff\x80\x90") == 0);
    CHECK(aDst[11] == '#');
    CHECK(S::SStrPack(aDst, (char *)"x", 0) == 0u);
}

TEST_CASE("storm: UTF-16 conversion keeps a lone high surrogate as a code point and stops at a cut one") {
    // A high surrogate followed by a letter is encoded as itself: U+D800 is ED A0 80.
    uint16_t aLone[] = {0xd800, 0x41, 0};
    int nRead = -1;
    CHECK(S::Utf16CalcUTF8Length(aLone, 0x7fffffff, &nRead) == 5);
    CHECK(nRead == 3);
    uint8_t aOut[16];
    int nWritten = -1;
    CHECK(S::SUniConvertUTF16to8(aOut, sizeof(aOut), aLone, 0x7fffffff, &nWritten, &nRead) == 0);
    CHECK(nWritten == 5);
    CHECK(aOut[0] == 0xed);
    CHECK(aOut[1] == 0xa0);
    CHECK(aOut[2] == 0x80);
    CHECK(aOut[3] == 0x41);
    CHECK(aOut[4] == 0);
    // A high surrogate as the last unit of the input is a failure in both.
    uint16_t aCut[] = {0x41, 0xdbff};
    CHECK(S::Utf16CalcUTF8Length(aCut, 2, &nRead) == -1);
    CHECK(S::SUniConvertUTF16to8(aOut, sizeof(aOut), aCut, 2, &nWritten, &nRead) == -1);
    CHECK(nWritten == 1);
    CHECK(nRead == 1);
    // No room for the terminator: the NUL needs one byte.
    uint16_t aA[] = {0x41, 0};
    CHECK(S::SUniConvertUTF16to8(aOut, 1, aA, 0x7fffffff, &nWritten, nullptr) == 1);
    CHECK(nWritten == 1);
    CHECK(S::Utf16CalcUTF8Length(aA, 0, &nRead) == -1);
    CHECK(nRead == 0);
    CHECK(S::Utf16CalcUTF8Length(aA, 0x7fffffff, nullptr) == 2);
    // The UTF-8 length of plain ASCII counts the terminator, and fails when cut before it. Only
    // ASCII: Utf8CalcUTF16Length indexes its byte-count table with a sign-extended byte (MOVSX at
    // 006c7330, ORIGINAL; nothing in 1.14d calls it), so a byte from 0x80 reads before the table.
    // Utf8ToUTF16 zero-extends (MOVZX at 006c7460) and is fine.
    char szAscii[] = "abc";
    CHECK(S::Utf8CalcUTF16Length(szAscii, 0x7fffffff, &nRead) == 4);
    CHECK(nRead == 4);
    CHECK(S::Utf8CalcUTF16Length(szAscii, 2, &nRead) == -1);
    CHECK(nRead == 2);
    CHECK(S::Utf8CalcUTF16Length(nullptr, 4, &nRead) == -1);
    CHECK(nRead == 0);
}

TEST_CASE("storm: the five and six byte UTF-8 forms and the decoder's refusals") {
    // SUniSPutUTF8 writes five bytes below 0x400000 and six below 0x80000000.
    uint8_t a[8];
    S::SUniSPutUTF8(0x200000, a);
    const uint8_t a5[] = {0xf8, 0x88, 0x80, 0x80, 0x80, 0};
    CHECK(memcmp(a, a5, sizeof(a5)) == 0);
    S::SUniSPutUTF8(0x400000, a);
    const uint8_t a6[] = {0xfc, 0x80, 0x90, 0x80, 0x80, 0x80, 0};
    CHECK(memcmp(a, a6, sizeof(a6)) == 0);
    int nRead = 0;
    CHECK(S::Utf8DecodeNextChar((uint8_t *)a5, &nRead) == 0x200000u);
    CHECK(nRead == 5);
    CHECK(S::Utf8DecodeNextChar((uint8_t *)a6, &nRead) == 0x400000u);
    CHECK(nRead == 6);
    S::SUniSPutUTF8(0x7fffffff, a);
    CHECK(a[0] == 0xfd);
    CHECK(S::Utf8DecodeNextChar(a, &nRead) == 0x7fffffffu);
    // From 0x80000000 nothing is written but the terminator.
    a[0] = 'x';
    S::SUniSPutUTF8(0x80000000u, a);
    CHECK(a[0] == 0);
    S::SUniSPutUTF8(0x41, nullptr);

    // A continuation byte as a lead, or a lead followed by a non-continuation, is 0x80000000; a
    // sequence cut by the terminator, an empty string or a null pointer is -1.
    uint8_t aBare[] = {0x80, 0};
    CHECK(S::Utf8DecodeNextChar(aBare, &nRead) == 0x80000000u);
    CHECK(nRead == 1);
    uint8_t aBad[] = {0xe2, 0x41, 0x41, 0};
    CHECK(S::Utf8DecodeNextChar(aBad, &nRead) == 0x80000000u);
    CHECK(nRead == 2);
    uint8_t aShort[] = {0xf0, 0x9f, 0};
    CHECK(S::Utf8DecodeNextChar(aShort, &nRead) == 0xffffffffu);
    CHECK(nRead == 2);
    uint8_t aEmpty[] = {0};
    CHECK(S::Utf8DecodeNextChar(aEmpty, &nRead) == 0xffffffffu);
    CHECK(nRead == 0);
    CHECK(S::Utf8DecodeNextChar(nullptr, &nRead) == 0xffffffffu);
    CHECK(S::Utf8DecodeNextChar(aBare, nullptr) == 0x80000000u);
}

TEST_CASE("storm: the Windows-1252 and code page 437 tables search back and give ? for what they lack") {
    // Windows-1252: U+20AC is 0x80, U+0192 0x83, U+201E 0x84, U+0152 0x8C, U+0178 0x9F - one at
    // each of the five places the reverse search looks per step. U+0080 and U+0100 are not there.
    uint16_t aWide[] = {0x20ac, 0x192, 0x201e, 0x152, 0x178, 0x41, 0x80, 0x100, 0x4e00, 0};
    uint8_t aOut[16];
    memset(aOut, 0xcc, sizeof(aOut));
    S::TransTblUnicodeToLatin1(aOut, aWide, sizeof(aOut));
    const uint8_t aExpect[] = {0x80, 0x83, 0x84, 0x8c, 0x9f, 0x41, '?', '?', '?', 0};
    CHECK(memcmp(aOut, aExpect, sizeof(aExpect)) == 0);
    // The count stops it without a terminator; a count of 0 writes nothing.
    memset(aOut, 0xcc, sizeof(aOut));
    S::TransTblUnicodeToLatin1(aOut, aWide, 3);
    CHECK(aOut[2] == 0x84);
    CHECK(aOut[3] == 0xcc);
    S::TransTblUnicodeToLatin1(aOut, aWide, 0);
    CHECK(aOut[0] == 0x80);

    // Code page 437: U+00C7 is 0x80, U+2514 0xC0, U+0192 0x9F; U+20AC is not there.
    uint16_t aDos[] = {0xc7, 0x2514, 0x192, 0x20ac, 0};
    memset(aOut, 0xcc, sizeof(aOut));
    S::TransTblUnicodeToKorean(aOut, aDos, sizeof(aOut));
    const uint8_t aDosExpect[] = {0x80, 0xc0, 0x9f, '?', 0};
    CHECK(memcmp(aOut, aDosExpect, sizeof(aDosExpect)) == 0);
    uint16_t aBack[8];
    memset(aBack, 0xcc, sizeof(aBack));
    S::TransTblKoreanToUnicode(aBack, aOut, 8);
    CHECK(aBack[0] == 0xc7);
    CHECK(aBack[1] == 0x2514);
    CHECK(aBack[2] == 0x192);
    CHECK(aBack[3] == '?');
    CHECK(aBack[4] == 0);
    // Single byte to Unicode stops at the count too, and a count of 0 returns 0.
    uint8_t aCp[] = {0x80, 0x9f, 0x41, 0};
    memset(aBack, 0xcc, sizeof(aBack));
    CHECK(S::TransTblLatin1ToUnicode(aBack, aCp, 2) == 2);
    CHECK(aBack[0] == 0x20ac);
    CHECK(aBack[1] == 0x178);
    CHECK(aBack[2] == 0xcccc);
    CHECK(S::TransTblLatin1ToUnicode(aBack, aCp, 0) == 0);
    CHECK(S::TransTblLatin1ToUnicode(aBack, aCp, 4) == 4);
    CHECK(aBack[3] == 0);
}

TEST_CASE("storm: SStrToDouble keeps precision over thirty digits and SStrToInt64 over nineteen") {
    S::SStrInitialize();
    const double d = S::SStrToDouble((char *)"123456789012345678901234567890");
    CHECK(d == doctest::Approx(1.2345678901234568e29).epsilon(1e-12));
    CHECK(S::SStrToDouble((char *)"-98765432109876543210.5") == doctest::Approx(-9.8765432109876543e19).epsilon(1e-12));
    CHECK(S::SStrToFloat((char *)"123456789012345678901234567890") == doctest::Approx(1.2345679e29f));
    CHECK(S::SStrToInt64((char *)"9223372036854775807") == 9223372036854775807LL);
    CHECK(S::SStrToInt64((char *)"-1234567890123456789") == -1234567890123456789LL);
    CHECK(S::SStrToInt64((char *)"x12") == 0);
}
