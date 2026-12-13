// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's bignums beyond storm/sbig_test.cpp: SBigRand against a Python model of BigBufferRand
// (00424700), the stream layout of BigBufferToStream (00423770), the append and replace forms of the
// To*Array exports, the bitwise ops into fresh results of other lengths, and the TSGrowableArray
// helpers SBig.cpp instantiates, on arrays of the case's own. The array rules (chunk = the largest
// power of two not above the count, capped at 256 bytes of elements; capacity rounded up to the
// chunk) are the ones the oracle names for .CalcChunkSize / .RoundToChunk @10041a10 / @100419a0.
#include "Source/Storm/Source/SBig.h"
#include "Source/Storm/D2Srp.h"
#include "Source/Storm/Source/SMem.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <string>
#include <vector>

// Defined in SBig.cpp with no callers and no header declaration (00420e60, 00420e70).
namespace Storm::Source::SBig {
BigStack * __thiscall GetBigDataStack(BigData * pBigData);
BigStack * __thiscall GetBigDataStack2(BigData * pBigData);
TSGrowableArray_Uc * __thiscall GetBigDataOutBuffer(BigData * pBigData);
}  // namespace Storm::Source::SBig

namespace storm3_sbig {

namespace B = Storm::Source::SBig;

struct Big {
    BigData * p = nullptr;
    Big() { B::SBigNew(&p); }
    ~Big() { B::SBigDel(p); }
    Big(const Big &) = delete;
    Big & operator=(const Big &) = delete;
};

// Hex (most significant digit first) to little-endian bytes and back, independent of SBig.
std::vector<uint8_t> HexBytes(const char * szHex) {
    std::vector<uint8_t> v;
    int n = (int)strlen(szHex);
    for (int i = n; i > 0; i -= 2) {
        int nLo = i - 1, nHi = i - 2;
        auto Nib = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
        int nByte = Nib(szHex[nLo]) | (nHi >= 0 ? Nib(szHex[nHi]) << 4 : 0);
        v.push_back((uint8_t)nByte);
    }
    return v;
}

void SetHex(Big & b, const char * szHex) {
    std::vector<uint8_t> v = HexBytes(szHex);
    B::SBigFromBinary(b.p, v.data(), (uint32_t)v.size());
}

std::string Hex(Big & b) {
    uint8_t aBuf[256];
    uint32_t nLen = 0;
    B::SBigToBinaryBuffer(b.p, aBuf, sizeof(aBuf), &nLen);
    static const char szDigits[] = "0123456789abcdef";
    std::string s;
    for (uint32_t i = nLen; i > 0; i--) {
        s += szDigits[aBuf[i - 1] >> 4];
        s += szDigits[aBuf[i - 1] & 15];
    }
    while (s.size() > 1 && s[0] == '0') {
        s.erase(0, 1);
    }
    return s.empty() ? "0" : s;
}

std::string Dec(Big & b) {
    char aBuf[256];
    B::SBigToStrBuffer(b.p, aBuf, sizeof(aBuf));
    return aBuf;
}

// A TSGrowableArray of bytes or dwords in zeroed storage: the header is
// {capacity, count, data, chunk}; the BigBuffer form adds the start word.
template<class T>
struct Raw {
    alignas(8) unsigned char aBytes[sizeof(T)];
    Raw() { memset(aBytes, 0, sizeof(aBytes)); }
    ~Raw() {
        void * pData = *(void **)(aBytes + offsetof(TSGrowableArray_Ui, pData));
        if (pData) {
            Storm::Source::SMem::SMemFree(pData, "storm3", 0, 0);
        }
    }
    T * operator->() { return (T *)aBytes; }
    T * p() { return (T *)aBytes; }
};

std::string Str(TSGrowableArray_Uc * pArray) {
    return std::string((const char *)pArray->pData, pArray->nLen);
}

}  // namespace storm3_sbig

using namespace storm3_sbig;

// The values come from a Python model of 00424700: the state is the input's low 64 bits (or
// 0x159a55e51f123bb5 when it has under two words); per modulus word, state = state * 0x906900004650,
// state += state >> 16, state mod 2^64, q = (q << 32) + state + (state >> 32); the result is
// q mod modulus and the input receives the new state.
TEST_CASE("storm: SBigRand steps its 64-bit state once per modulus word and reduces") {
    Big mod, seed, r;
    B::SBigFromUnsigned(mod.p, 1000000007u);
    B::SBigFromUnsigned(seed.p, 0u);
    B::SBigRand(r.p, mod.p, seed.p);
    CHECK(Dec(r) == "425196375");
    CHECK(Hex(seed) == "162abf1d7d5bd896");
    B::SBigRand(r.p, mod.p, seed.p);
    CHECK(Dec(r) == "972513219");
    CHECK(Hex(seed) == "b1d0b12248f0fccc");
    // A one-word seed is replaced by the built-in one, like zero.
    B::SBigFromUnsigned(seed.p, 5u);
    B::SBigRand(r.p, mod.p, seed.p);
    CHECK(Dec(r) == "425196375");

    // Three modulus words: three steps from a two-word seed.
    SetHex(mod, "1000000000000000d");
    SetHex(seed, "123456789abcdef0");
    B::SBigRand(r.p, mod.p, seed.p);
    CHECK(Dec(r) == "3953464844174518973");
    CHECK(Hex(seed) == "526079418fc50f6b");
    B::SBigRand(r.p, mod.p, seed.p);
    CHECK(Dec(r) == "7105042731838297433");

    // A four-word modulus, 10^30 + 57.
    B::SBigFromStr(mod.p, (char *)"1000000000000000000000000000057");
    B::SBigFromUnsigned(seed.p, 0u);
    B::SBigRand(r.p, mod.p, seed.p);
    CHECK(Dec(r) == "381336435478809159840816656357");
    CHECK(Hex(seed) == "874032ef2675f252");
}

// 00423770: ToBinary into the out buffer, then the length as base-255 digits ending in 0xff
// appended (00421bd0), then the binary form appended again.
TEST_CASE("storm: SBigToStream lays out the binary form, its base-255 length and the binary form again") {
    Big a;
    SetHex(a, "090807060504030201");
    uint8_t aOut[64];
    size_t nOut = 0;
    B::SBigToStreamBuffer(a.p, aOut, sizeof(aOut), &nOut);
    const uint8_t aWant[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 0xff, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    REQUIRE(nOut == sizeof(aWant));
    CHECK(memcmp(aOut, aWant, sizeof(aWant)) == 0);
    // A short buffer takes the head only.
    B::SBigToStreamBuffer(a.p, aOut, 4, &nOut);
    CHECK(nOut == 4u);

    // 300 bytes: length 300 = 45 + 1 * 255, digits 45, 1, then 0xff.
    std::vector<uint8_t> vBig(300);
    for (int i = 0; i < 300; i++) {
        vBig[i] = (uint8_t)(i % 251 + 1);
    }
    B::SBigFromBinary(a.p, vBig.data(), (uint32_t)vBig.size());
    uint8_t * pStream = nullptr;
    uint32_t nStream = 0;
    B::SBigToStreamPtr(a.p, &pStream, &nStream);
    REQUIRE(nStream == 300u + 3u + 300u);
    CHECK(memcmp(pStream, vBig.data(), 300) == 0);
    CHECK(pStream[300] == 45);
    CHECK(pStream[301] == 1);
    CHECK(pStream[302] == 0xff);
    CHECK(memcmp(pStream + 303, vBig.data(), 300) == 0);

    // Zero has no binary bytes: the stream is the lone terminator.
    B::SBigSetZero(a.p);
    B::SBigToStreamBuffer(a.p, aOut, sizeof(aOut), &nOut);
    CHECK(nOut == 1u);
    CHECK(aOut[0] == 0xff);
}

// The decode (the inverse of 00421bd0) reads digits up to 0xff from the start and clamps the
// length to the bytes left, so a one-byte value's stream 05 01 ff 05 reads back as 5.
TEST_CASE("storm: SBigFromStream reads the length digits from the start and clamps to the bytes left") {
    Big a;
    uint8_t aStream[] = {0x05, 0x01, 0xff, 0x05};
    int nRead = 0;
    B::SBigFromStream(a.p, aStream, sizeof(aStream), &nRead);
    CHECK(nRead == 4);
    CHECK(Dec(a) == "5");
    // A real length prefix: 2 bytes, 0x1234.
    uint8_t aPrefixed[] = {0x02, 0xff, 0x34, 0x12, 0x99};
    B::SBigFromStream(a.p, aPrefixed, sizeof(aPrefixed), &nRead);
    CHECK(nRead == 4);
    CHECK(Hex(a) == "1234");
}

TEST_CASE("storm: the SBigTo*Array forms replace or append to a byte array") {
    Big a;
    B::SBigFromUnsigned(a.p, 0x030201u);
    Raw<TSGrowableArray_Uc> arr;
    B::SBigToBinaryArray(a.p, arr.p(), 0);
    REQUIRE(arr->nLen == 3u);
    CHECK(arr->pData[0] == 1);
    CHECK(arr->pData[2] == 3);
    B::SBigToBinaryArray(a.p, arr.p(), 1);
    CHECK(arr->nLen == 6u);
    CHECK(arr->pData[3] == 1);
    CHECK(arr->pData[5] == 3);
    B::SBigToBinaryArray(a.p, arr.p(), 0);
    CHECK(arr->nLen == 3u);

    // Decimal 197121 (0x030201), without a terminator when appended.
    Raw<TSGrowableArray_Uc> txt;
    B::SBigToStrArray(a.p, txt.p(), 0);
    CHECK(Str(txt.p()).substr(0, 6) == "197121");
    const uint32_t nFirst = txt->nLen;
    B::SBigToStrArray(a.p, txt.p(), 1);
    CHECK(txt->nLen == nFirst * 2);
    CHECK(Str(txt.p()).substr(nFirst, 6) == "197121");
    uint8_t * pStr = nullptr;
    B::SBigToStrPtr(a.p, &pStr);
    CHECK(std::string((const char *)pStr) == "197121");

    // Stream: 01 02 03, 03 ff, 01 02 03.
    Raw<TSGrowableArray_Uc> st;
    B::SBigToStreamArray(a.p, st.p(), 0);
    const uint8_t aWant[] = {1, 2, 3, 3, 0xff, 1, 2, 3};
    REQUIRE(st->nLen == sizeof(aWant));
    CHECK(memcmp(st->pData, aWant, sizeof(aWant)) == 0);
    B::SBigToStreamArray(a.p, st.p(), 1);
    REQUIRE(st->nLen == 2 * sizeof(aWant));
    CHECK(memcmp(st->pData + sizeof(aWant), aWant, sizeof(aWant)) == 0);
}

// Python: a = 0x0123456789abcdeffedcba9876543210, b = 0xffffffff00000000ffff.
TEST_CASE("storm: SBigAnd, SBigOr, SBigXor and SBigNot write fresh results of other lengths") {
    Big a, b;
    SetHex(a, "0123456789abcdeffedcba9876543210");
    SetHex(b, "ffffffff00000000ffff");
    {
        Big r;
        B::SBigAnd(r.p, a.p, b.p);
        CHECK(Hex(r) == "cdeffedc000000003210");
    }
    {
        Big r;
        B::SBigOr(r.p, a.p, b.p);
        CHECK(Hex(r) == "123456789abffffffffba987654ffff");
    }
    {
        Big r;
        B::SBigXor(r.p, a.p, b.p);
        CHECK(Hex(r) == "123456789ab32100123ba987654cdef");
    }
    {
        Big r;
        B::SBigOr(r.p, b.p, a.p);
        CHECK(Hex(r) == "123456789abffffffffba987654ffff");
        B::SBigXor(r.p, b.p, a.p);
        CHECK(Hex(r) == "123456789ab32100123ba987654cdef");
    }
    {
        // Not flips every word the source has: 4 words of a.
        Big r;
        B::SBigNot(r.p, a.p);
        CHECK(Hex(r) == "fedcba98765432100123456789abcdef");
    }
}

// 2^n into fresh results, and n - 1 across words.
TEST_CASE("storm: SBigSet2Exp and SBigDec grow a fresh result") {
    {
        Big r;
        B::SBigSet2Exp(r.p, 100);
        CHECK(Hex(r) == "10000000000000000000000000");
    }
    {
        Big r;
        B::SBigSet2Exp(r.p, 31);
        CHECK(Hex(r) == "80000000");
    }
    {
        Big a, r;
        SetHex(a, "100000000000000000000");
        B::SBigDec(r.p, a.p);
        CHECK(Hex(r) == "ffffffffffffffffffff");
    }
    {
        Big r;
        B::SBigFromUnsigned(r.p, 7u);
        CHECK(Dec(r) == "7");
    }
}

TEST_CASE("storm: the chunk-size and round-to-chunk helpers") {
    Raw<BigBuffer> big;
    // Below the cap: the largest power of two not above the count (at least 1), chunk untouched.
    CHECK(B::TSGrowableArrayUcCalcChunkSize(big.p(), 0) == 1u);
    CHECK(B::TSGrowableArrayUcCalcChunkSize(big.p(), 1) == 1u);
    CHECK(B::TSGrowableArrayUcCalcChunkSize(big.p(), 100) == 64u);
    CHECK(B::TSGrowableArrayUcCalcChunkSize(big.p(), 255) == 128u);
    CHECK(big->nGrowStep == 0u);
    // At the cap (256 one-byte elements): the cap, stored as the chunk.
    CHECK(B::TSGrowableArrayUcCalcChunkSize(big.p(), 256) == 256u);
    CHECK(big->nGrowStep == 256u);
    big->nGrowStep = 0;
    CHECK(B::TSGrowableArrayUcAltCalcChunkSize(big.p(), 3) == 2u);
    CHECK(B::TSGrowableArrayUcAltCalcChunkSize(big.p(), 1000) == 256u);
    CHECK(big->nGrowStep == 256u);
    // Round up to a multiple.
    CHECK(B::TSGrowableArrayUiRoundToChunk(10, 4) == 12u);
    CHECK(B::TSGrowableArrayUiRoundToChunk(12, 4) == 12u);
    CHECK(B::TSGrowableArrayUcRoundToChunk(1, 64) == 64u);
    CHECK(B::TSGrowableArrayUcAltRoundToChunk(129, 128) == 256u);
}

TEST_CASE("storm: the byte-array helpers grow by chunks and copy or append bytes") {
    const uint8_t aSrc[] = "abcdefghij";
    {
        Raw<TSGrowableArray_Uc> a;
        // 3 bytes: chunk 2, capacity 4; the return is where the bytes went.
        CHECK(B::ArrayByteAppendData(a.p(), 3, (uint8_t *)aSrc) == 0);
        CHECK(a->nLen == 3u);
        CHECK(a->nCapacity == 4u);
        CHECK(B::ArrayByteAppendData(a.p(), 2, (uint8_t *)aSrc + 3) == 3);
        // 5 bytes: chunk 4, capacity 8.
        CHECK(a->nCapacity == 8u);
        uint8_t c = 'z';
        B::ArrayByteAppendByte((uint32_t *)a.p(), &c);
        CHECK(Str(a.p()) == "abcdez");
        *B::TSGrowableArrayUcNew(a.p()) = 'y';
        CHECK(Str(a.p()) == "abcdezy");
        CHECK(*B::TSBaseArrayUcSubscript(a.p(), 2) == 'c');
        // SetCount: shrinking keeps the capacity; growing past it reallocates by chunk.
        B::TSGrowableArrayUcSetCount(a.p(), 2);
        CHECK(a->nLen == 2u);
        CHECK(a->nCapacity == 8u);
        B::TSGrowableArrayUcSetCount(a.p(), 20);
        CHECK(a->nLen == 20u);
        CHECK(a->nCapacity == 32u);
        CHECK(Str(a.p()).substr(0, 2) == "ab");
    }
    {
        Raw<TSGrowableArray_Uc> a;
        B::AppendBytes(a.p(), 4, (uint8_t *)aSrc);
        CHECK(B::AppendBytes(a.p(), 6, (uint8_t *)aSrc + 4) == 4);
        CHECK(Str(a.p()) == "abcdefghij");
        CHECK(a->nCapacity == 16u);
        // Copy replaces the contents with exactly the count as capacity.
        B::TSBaseArrayUcCopy(a.p(), 3, (uint8_t *)"XYZ");
        CHECK(Str(a.p()) == "XYZ");
        CHECK(a->nCapacity == 3u);
        B::TSBaseArrayUcAltCopy(a.p(), 2, (uint8_t *)"QR");
        CHECK(Str(a.p()) == "QR");
        CHECK(a->nCapacity == 2u);
    }
    {
        Raw<TSGrowableArray_Uc> a;
        // Reserve: room for len + n; rounded to the chunk only when asked.
        B::TSGrowableArrayUcReserve(a.p(), 5, 0);
        CHECK(a->nCapacity == 5u);
        B::TSGrowableArrayUcReserve(a.p(), 3, 0);
        CHECK(a->nCapacity == 5u);
        B::TSGrowableArrayUcReserve(a.p(), 9, 1);
        CHECK(a->nCapacity == 16u);
        a->nLen = 2;
        a->pData[0] = 'k';
        a->pData[1] = 'l';
        B::TSGrowableArrayUcAltReserve(a.p(), 30, 1);
        CHECK(a->nCapacity == 32u);
        CHECK(Str(a.p()) == "kl");
        // ReallocData and SetCapacity keep the first bytes.
        B::TSFixedArrayUcReallocData(a.p(), 40);
        CHECK(a->nCapacity == 40u);
        CHECK(Str(a.p()) == "kl");
        B::TSFixedArrayUcAltReallocData(a.p(), 50);
        CHECK(a->nCapacity == 50u);
        CHECK(Str(a.p()) == "kl");
        B::ArrayByteSetCapacity(a.p(), 60);
        CHECK(a->nCapacity == 60u);
        B::ArrayByteAltSetCapacity(a.p(), 70);
        CHECK(a->nCapacity == 70u);
        CHECK(Str(a.p()) == "kl");
        // An empty array with capacity 0 stays without data.
        Raw<TSGrowableArray_Uc> e;
        B::ArrayByteSetCapacity(e.p(), 0);
        B::ArrayByteAltSetCapacity(e.p(), 0);
        CHECK(e->pData == nullptr);
    }
    uint8_t x = 1, y = 2;
    B::SwapUc(&x, &y);
    CHECK(x == 2);
    CHECK(y == 1);
    B::ConstructCopyUc(&x, &y);
    CHECK(x == 1);
    y = 9;
    B::ConstructCopyUc2(&x, &y);
    CHECK(x == 9);
    B::ConstructCopyUc(nullptr, &y);
    uint32_t u = 0, v = 77;
    B::ConstructCopyUi(&u, &v);
    CHECK(u == 77u);
}

TEST_CASE("storm: the dword-array helpers grow, copy, assign and trim") {
    uint32_t aWords[5] = {10, 20, 30, 40, 50};
    {
        Raw<TSGrowableArray_Ui> a;
        CHECK(B::TSGrowableArrayUiConstructor(a.p()) == a.p());
        B::TSBaseArrayUiCopy(a.p(), 5, aWords);
        CHECK(a->nLen == 5u);
        CHECK(a->nCapacity == 5u);
        CHECK(*B::TSBaseArrayUiSubscript(a.p(), 3) == 40u);
        Raw<TSGrowableArray_Ui> b;
        B::TSGrowableArrayUiConstructor2(b.p());
        a->nGrowStep = 4;
        CHECK(B::TSGrowableArrayUiAssign(b.p(), a.p()) == b.p());
        CHECK(b->nLen == 5u);
        CHECK(b->pData[4] == 50u);
        CHECK(b->nGrowStep == 4u);
        // Self-assignment leaves it alone.
        B::TSGrowableArrayUiAssign(b.p(), b.p());
        CHECK(b->pData[0] == 10u);
        Raw<TSGrowableArray_Ui> c;
        CHECK(B::TSFixedArrayUiAssign((uint32_t *)c.p(), b.p()) == c.p());
        CHECK(c->nLen == 5u);
        CHECK(c->pData[2] == 30u);
        // Reserve: len 5 + 4 = 9; FixedArray assign copies no chunk, so the chunk is 8 and 9
        // rounds to 16. With chunk 4 set, 5 + 6 = 11 rounds to 12. Without rounding exactly 20.
        B::TSGrowableArrayUiReserve(c.p(), 4, 1);
        CHECK(c->nCapacity == 16u);
        c->nGrowStep = 4;
        B::TSGrowableArrayUiReserve(c.p(), 12, 1);
        CHECK(c->nCapacity == 20u);
        B::TSGrowableArrayUiReserve(c.p(), 6, 1);
        CHECK(c->nCapacity == 20u);
        c->nGrowStep = 0;
        B::TSGrowableArrayUiReserve(c.p(), 17, 0);
        CHECK(c->nCapacity == 22u);
        CHECK(c->pData[4] == 50u);
        B::DynArrayResize(c.p(), 6);
        CHECK(c->nCapacity == 6u);
        CHECK(c->pData[5 - 1] == 50u);
    }
    {
        Raw<BigBuffer> d;
        B::TSBaseArrayUiCopy((TSGrowableArray_Ui *)d.p(), 3, aWords);
        // EnsureCapacity makes index 6 valid, zero-filled when asked.
        B::EnsureCapacity(d.p(), 6, 1);
        CHECK(d->nCount == 7u);
        CHECK(d->pData[2] == 30u);
        CHECK(d->pData[6] == 0u);
        CHECK(d->nCapacity == 8u);
        B::EnsureCapacity(d.p(), 2, 1);
        CHECK(d->nCount == 7u);
        // SetCount.
        B::TSGrowableArrayUiSetCount(d.p(), 2);
        CHECK(d->nCount == 2u);
        B::TSGrowableArrayUiSetCount(d.p(), 9);
        CHECK(d->nCount == 9u);
        CHECK(d->nCapacity == 16u);
        CHECK(d->pData[1] == 20u);
        // Top is the last element; with count 0 there is none.
        d->pData[8] = 99;
        CHECK(*B::TSBaseArrayUiTop(d.p()) == 99u);
        // TrimLeadingZeros drops zero words from the top only.
        d->nCount = 5;
        d->pData[2] = 0;
        d->pData[3] = 0;
        d->pData[4] = 0;
        B::TrimLeadingZeros(d.p());
        CHECK(d->nCount == 2u);
        // With a start word, indices count from it.
        B::SetOffset(d.p(), 1);
        CHECK(d->nStartWord == 1u);
        CHECK(*B::GetPtrAtOffset(d.p(), 0) == 20u);
        uint32_t * pFar = B::GetPtrAtOffset(d.p(), 4);
        CHECK(pFar == d->pData + 5);
        CHECK(*pFar == 0u);
        CHECK(d->nCount == 6u);
        B::GrowToIndex(d.p(), 1);
        CHECK(d->nCount == 6u);
        B::TrimToOffset(d.p());
        CHECK(d->nCount == 1u);
        B::SetOffset(d.p(), 0);
        CHECK(d->nStartWord == 0u);
        Raw<BigBuffer> e;
        CHECK(B::CopyAssign(e.p(), d.p()) == e.p());
        CHECK(e->nCount == 1u);
        CHECK(e->pData[0] == 10u);
        B::TSFixedArrayUiReallocData(e.p(), 10);
        CHECK(e->nCapacity == 10u);
        CHECK(e->pData[0] == 10u);
        CHECK(B::BigBufferGetDataPtr(e.p()) == e->pData);
        CHECK(B::BigBufferGetDataPtr2(e.p()) == e->pData);
        CHECK(B::BigBufferGetDataPtr3(e.p()) == e->pData);
        e->nCount = 0;
        CHECK(B::TSBaseArrayUiTop(e.p()) == nullptr);
    }
}

TEST_CASE("storm: BigBuffer bit scans, word reads and compare") {
    Big a, b;
    SetHex(a, "80000000000000000000000000000100");
    BigBuffer * p = &a.p->sPrimary;
    // Highest set bit 127, lowest 8.
    CHECK(B::BigBufferFindHighestBit(p) == 127);
    CHECK(B::BigBufferFindLowestBit(p) == 8);
    CHECK(B::BigBufferIsLowestBitClearThunk(0, p) == TRUE);
    uint32_t nWord = 0;
    B::ArrayDwordReadAtCursor(0, p, &nWord);
    CHECK(nWord == 0x100u);
    CHECK(B::BigBufferGetWord(p, 3) == 0x80000000u);
    CHECK(B::BigBufferGetWord(p, 9) == 0u);
    B::SBigFromUnsigned(b.p, 3);
    CHECK(B::BigBufferIsLowestBitClearThunk(0, &b.p->sPrimary) == FALSE);
    CHECK(B::CompareBigBuffersForSha1(a.p, b.p) == 1);
    CHECK(B::CompareBigBuffersForSha1(b.p, a.p) == -1);
    CHECK(B::BigBufferCompare(p, p) == 0);
    B::SBigSetZero(b.p);
    CHECK(B::BigBufferFindHighestBit(&b.p->sPrimary) == 0);
    CHECK(B::BigBufferFindLowestBit(&b.p->sPrimary) == 0);
    CHECK(B::BigBufferIsLowestBitClearThunk(0, &b.p->sPrimary) == TRUE);
    nWord = 5;
    B::ArrayDwordReadAtCursor(0, &b.p->sPrimary, &nWord);
    CHECK(nWord == 0u);
    // The handle's own scratch stack and output buffer.
    CHECK(B::GetBigDataStack(a.p) == &a.p->sStack);
    CHECK(B::GetBigDataStack2(a.p) == &a.p->sStack);
    CHECK(B::GetBigDataOutBuffer(a.p) == &a.p->sOutBuffer);
    // CopyBigNumToTemp copies into a buffer taken from the stack and gives the slot back.
    BigStack * pStack = &a.p->sStack;
    const uint32_t nUsed = pStack->nUsed;
    BigBuffer * pTemp = &pStack->aBuffers[pStack->nUsed++];
    B::CopyBigNumToTemp(pStack, pTemp, p);
    CHECK(pStack->nUsed == nUsed);
    CHECK(B::BigBufferCompare(pTemp, p) == 0);
}

TEST_CASE("storm: the BigData destructor frees the handle only with the delete flag") {
    BigData * p = nullptr;
    B::SBigNew(&p);
    B::SBigFromUnsigned(p, 12345u);
    CHECK(B::Destructor(p, 1) == p);
    // Constructors and destructors of the small arrays.
    Raw<BigBuffer> bb;
    bb->nCapacity = 7;
    bb->nCount = 3;
    CHECK(B::TSBaseArrayUcConstructor(bb.p()) == bb.p());
    CHECK(bb->nCapacity == 0u);
    CHECK(bb->nCount == 0u);
    BigBuffer * (__fastcall *const apCtors[])(BigBuffer *) = {
        B::TSBaseArrayUcAltConstructor,  B::TSBaseArrayUcAltConstructor2, B::TSBaseArrayUcAltConstructor3,
        B::TSBaseArrayUcAltConstructor4, B::TSBaseArrayUcAltConstructor5, B::TSBaseArrayUcAltConstructor6,
        B::TSBaseArrayUcAltConstructor7, B::TSBaseArrayUcAltConstructor8, B::TSBaseArrayUcAltConstructor9};
    for (auto pfn : apCtors) {
        bb->nCapacity = 7;
        bb->nCount = 3;
        bb->pData = (uint32_t *)(uintptr_t)8;
        CHECK(pfn(bb.p()) == bb.p());
        CHECK(bb->nCapacity == 0u);
        CHECK(bb->nCount == 0u);
        CHECK(bb->pData == nullptr);
    }
    void (__fastcall *const apDtors[])(TSGrowableArray_Ui *) = {B::TSFixedArrayUiDestructor, B::TSFixedArrayUiDestructor2,
                                                       B::TSFixedArrayUiDestructor3, B::TSGrowableArrayUiDestructor};
    for (auto pfn : apDtors) {
        TSGrowableArray_Ui t;
        memset(&t, 0, sizeof(t));
        pfn(&t);
        uint32_t aW[2] = {1, 2};
        B::TSBaseArrayUiCopy(&t, 2, aW);
        REQUIRE(t.pData != nullptr);
        pfn(&t);
    }
}
