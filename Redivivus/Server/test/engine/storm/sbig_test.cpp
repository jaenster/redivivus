// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's bignums (SBig.cpp, SBig_Mul.cpp) through the exported SBig* API, the SHA-1 in Crypt.cpp and
// zlib's crc32/adler32 as Storm links them. Expected values are arithmetic facts (worked in decimal
// by hand or a reference calculator), textbook RSA, and the published FIPS 180 / CRC test vectors.
#include "Source/Storm/Source/SBig.h"
#include "Source/Storm/Source/SSignature.h"
#include "Source/Storm/3rdparty/zlib/adler32.h"
#include "Source/Storm/3rdparty/zlib/crc32.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <string>
#include <vector>

namespace {

namespace B = Storm::Source::SBig;

// An owned bignum.
struct StormTestBig {
    BigData * p = nullptr;
    StormTestBig() { B::SBigNew(&p); }
    explicit StormTestBig(const char * szDecimal) {
        B::SBigNew(&p);
        B::SBigFromStr(p, (char *)szDecimal);
    }
    explicit StormTestBig(uint32_t n) {
        B::SBigNew(&p);
        B::SBigFromUnsigned(p, n);
    }
    ~StormTestBig() { B::SBigDel(p); }
    StormTestBig(const StormTestBig &) = delete;
    StormTestBig & operator=(const StormTestBig &) = delete;
    std::string Str() const {
        char aBuf[512];
        B::SBigToStrBuffer(p, aBuf, sizeof(aBuf));
        return aBuf;
    }
};

std::string StormTestHex(const uint8_t * p, size_t n) {
    static const char szHex[] = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        s += szHex[p[i] >> 4];
        s += szHex[p[i] & 15];
    }
    return s;
}

std::string StormTestSha1(const void * pData, uint32_t nLen) {
    D2Sha1ContextStrc tCtx;
    Storm::Source::SSignature::Sha1Init(&tCtx);
    Storm::Source::SSignature::Sha1Append(&tCtx, (uint8_t *)pData, nLen);
    uint8_t aDigest[20];
    Storm::Source::SSignature::Sha1Finalize(&tCtx, aDigest);
    return StormTestHex(aDigest, sizeof(aDigest));
}

const char * const kA = "12345678901234567890";
const char * const kB = "98765432109876543210";

}  // namespace

TEST_CASE("storm: SBig decimal strings round trip and small values print") {
    StormTestBig a(kA);
    CHECK(a.Str() == kA);
    StormTestBig z(0u);
    CHECK(z.Str() == "0");
    CHECK(B::SBigIsZero(z.p));
    StormTestBig n(4294967295u);
    CHECK(n.Str() == "4294967295");
    CHECK(B::SBigIsOdd(n.p));
    B::SBigSetOne(n.p);
    CHECK(B::SBigIsOne(n.p));
    B::SBigSetZero(n.p);
    CHECK(B::SBigIsZero(n.p));
    uint8_t * pStr = nullptr;
    B::SBigToStrPtr(a.p, &pStr);
    REQUIRE(pStr != nullptr);
    CHECK(strcmp((char *)pStr, kA) == 0);
}

TEST_CASE("storm: SBigAdd, SBigSub, SBigInc and SBigDec carry across words") {
    StormTestBig a(kA), b(kB), r;
    B::SBigAdd(r.p, a.p, b.p);
    CHECK(r.Str() == "111111111011111111100");
    B::SBigSub(r.p, b.p, a.p);
    CHECK(r.Str() == "86419753208641975320");
    StormTestBig m(4294967295u);
    B::SBigInc(r.p, m.p);
    CHECK(r.Str() == "4294967296");
    B::SBigDec(m.p, r.p);
    CHECK(m.Str() == "4294967295");
    StormTestBig big("18446744073709551616");  // 2^64
    B::SBigDec(r.p, big.p);
    CHECK(r.Str() == "18446744073709551615");
}

TEST_CASE("storm: SBigMul, SBigSquare and SBigPow multiply exactly") {
    StormTestBig a(kA), b(kB), r;
    B::SBigMul(r.p, a.p, b.p);
    CHECK(r.Str() == "1219326311370217952237463801111263526900");
    B::SBigSquare(r.p, a.p);
    CHECK(r.Str() == "152415787532388367501905199875019052100");
    StormTestBig three(3u);
    B::SBigPow(r.p, three.p, 100);
    CHECK(r.Str() == "515377520732011331036461129765621272702107522001");
}

TEST_CASE("storm: SBigDiv and SBigMod give quotient and remainder") {
    StormTestBig a(kA), b(kB), r;
    B::SBigDiv(r.p, b.p, a.p);
    CHECK(r.Str() == "8");
    B::SBigMod(r.p, b.p, a.p);
    CHECK(r.Str() == "900000000090");
    StormTestBig x("1000000000000000000000000000000"), seven(7u);
    B::SBigDiv(r.p, x.p, seven.p);
    CHECK(r.Str() == "142857142857142857142857142857");
    B::SBigMod(r.p, x.p, seven.p);
    CHECK(r.Str() == "1");
    StormTestBig ab("1219326311370217952237463801111263526900"), p(1000000007u);
    B::SBigMod(r.p, ab.p, p.p);
    CHECK(r.Str() == "774706380");
}

TEST_CASE("storm: SBigShl, SBigShr and SBigSet2Exp shift by bits") {
    StormTestBig x("1000000000000000000000000000000"), r;
    B::SBigShr(r.p, x.p, 37);
    CHECK(r.Str() == "7275957614183425903");
    B::SBigShl(r.p, x.p, 45);
    CHECK(r.Str() == "35184372088832000000000000000000000000000000");
    B::SBigSet2Exp(r.p, 128);
    CHECK(r.Str() == "340282366920938463463374607431768211456");
    B::SBigSet2Exp(r.p, 0);
    CHECK(B::SBigIsOne(r.p));
}

TEST_CASE("storm: SBigAnd, SBigOr and SBigXor work bitwise") {
    // 0xF0F0F0F0F0F0F0F0F0 and 0xFF00FF00FF00FF00FF in decimal.
    StormTestBig a("4444580219171430789360"), b("4703991516010230251775"), f(15u), r;
    B::SBigAnd(r.p, a.p, b.p);
    CHECK(r.Str() == "4427286132715510825200");
    B::SBigOr(r.p, a.p, f.p);
    CHECK(r.Str() == "4444580219171430789375");
    B::SBigXor(r.p, a.p, b.p);
    CHECK(r.Str() == "293999469750639390735");
    // Not is an involution.
    StormTestBig n, nn;
    B::SBigNot(n.p, a.p);
    B::SBigNot(nn.p, n.p);
    CHECK(nn.Str() == a.Str());
}

TEST_CASE("storm: SBigPowMod, SBigInvMod and SBigMulMod do textbook RSA") {
    // Modular exponentiation example: 4^13 mod 497 = 445.
    StormTestBig four(4u), thirteen(13u), m497(497u), r;
    B::SBigPowMod(r.p, four.p, thirteen.p, m497.p);
    CHECK(r.Str() == "445");
    // RSA with p=61, q=53: n=3233, e=17, d=17^-1 mod 3120=2753; 65 encrypts to 2790 and back.
    StormTestBig e(17u), phi(3120u), n(3233u), msg(65u), d, c, back;
    B::SBigInvMod(d.p, e.p, phi.p);
    CHECK(d.Str() == "2753");
    B::SBigPowMod(c.p, msg.p, e.p, n.p);
    CHECK(c.Str() == "2790");
    B::SBigPowMod(back.p, c.p, d.p, n.p);
    CHECK(back.Str() == "65");
    StormTestBig a(kA), b(kB), p(1000000007u);
    B::SBigMulMod(r.p, a.p, b.p, p.p);
    CHECK(r.Str() == "774706380");
}

TEST_CASE("storm: SBigGcd and SBigIsPrime") {
    StormTestBig a(1071u), b(462u), r;
    B::SBigGcd(r.p, a.p, b.p);
    CHECK(r.Str() == "21");
    StormTestBig m61("2305843009213693951");  // 2^61 - 1, a Mersenne prime
    CHECK(B::SBigIsPrime(m61.p));
    StormTestBig m61p("2305843009213693953");  // 2^61 + 1, divisible by 3
    CHECK(!B::SBigIsPrime(m61p.p));
    StormTestBig carmichael(561u);  // 3 * 11 * 17, fools Fermat base 2
    CHECK(!B::SBigIsPrime(carmichael.p));
    StormTestBig p(1000000007u);
    CHECK(B::SBigIsPrime(p.p));
}

TEST_CASE("storm: SBigFindPrime finds a prime of the asked size coprime to the given value") {
    StormTestBig lower(0u), three(3u), r, g, rm1;
    B::SBigFindPrime(r.p, 64, lower.p, three.p);
    CHECK(B::SBigIsPrime(r.p));
    // Within [2^62, 2^64).
    StormTestBig lo("4611686018427387904"), hi("18446744073709551616"), d;
    B::SBigDiv(d.p, r.p, lo.p);
    CHECK(!B::SBigIsZero(d.p));
    B::SBigDiv(d.p, r.p, hi.p);
    CHECK(B::SBigIsZero(d.p));
    B::SBigDec(rm1.p, r.p);
    B::SBigGcd(g.p, rm1.p, three.p);
    CHECK(B::SBigIsOne(g.p));
}

TEST_CASE("storm: SBig binary and stream forms are little-endian and round trip") {
    const uint8_t aBytes[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09};
    StormTestBig a;
    B::SBigFromBinary(a.p, (void *)aBytes, sizeof(aBytes));
    // 0x090807060504030201 in decimal.
    CHECK(a.Str() == "166599134359138271745");
    uint8_t aOut[16] = {0};
    uint32_t nOut = 0;
    B::SBigToBinaryBuffer(a.p, aOut, sizeof(aOut), &nOut);
    CHECK(nOut == sizeof(aBytes));
    CHECK(memcmp(aOut, aBytes, sizeof(aBytes)) == 0);
    uint8_t * pBin = nullptr;
    uint32_t nBin = 0;
    B::SBigToBinaryPtr(a.p, &pBin, &nBin);
    CHECK(nBin == sizeof(aBytes));
    CHECK(memcmp(pBin, aBytes, sizeof(aBytes)) == 0);

    uint8_t aStream[32] = {0};
    size_t nStream = 0;
    B::SBigToStreamBuffer(a.p, aStream, sizeof(aStream), &nStream);
    CHECK(nStream > sizeof(aBytes));
    StormTestBig back;
    int nRead = 0;
    B::SBigFromStream(back.p, aStream, (uint32_t)nStream, &nRead);
    CHECK(nRead == (int)nStream);
    CHECK(back.Str() == a.Str());
    uint8_t * pStream = nullptr;
    uint32_t nStreamPtr = 0;
    B::SBigToStreamPtr(a.p, &pStream, &nStreamPtr);
    CHECK(nStreamPtr == nStream);
    CHECK(memcmp(pStream, aStream, nStream) == 0);

    StormTestBig c;
    B::SBigCopy(c.p, a.p);
    CHECK(c.Str() == a.Str());
}

TEST_CASE("storm: Sha1 matches the FIPS 180 test vectors") {
    CHECK(StormTestSha1("abc", 3) == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(StormTestSha1("", 0) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    const char * szTwoBlock = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    CHECK(StormTestSha1(szTwoBlock, (uint32_t)strlen(szTwoBlock)) == "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
    // A million 'a', fed in uneven pieces.
    std::vector<uint8_t> v(1000, 'a');
    D2Sha1ContextStrc tCtx;
    Storm::Source::SSignature::Sha1Init(&tCtx);
    for (int i = 0; i < 1000; i++) {
        Storm::Source::SSignature::Sha1Append(&tCtx, v.data(), 999);
        Storm::Source::SSignature::Sha1Append(&tCtx, v.data(), 1);
    }
    uint8_t aDigest[20];
    Storm::Source::SSignature::Sha1Finalize(&tCtx, aDigest);
    CHECK(StormTestHex(aDigest, 20) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
}

TEST_CASE("storm: zlib crc32 and adler32 give the published check values") {
    // The CRC-32 check value of "123456789" is 0xcbf43926; Adler-32 of "Wikipedia" is 0x11e60398.
    CHECK(Storm::_3rdparty::zlib::crc32::crc32(0, (uint8_t *)"123456789", 9) == 0xcbf43926u);
    CHECK(Storm::_3rdparty::zlib::crc32::crc32(0, nullptr, 0) == 0u);
    uint32_t nPart = Storm::_3rdparty::zlib::crc32::crc32(0, (uint8_t *)"1234", 4);
    CHECK(Storm::_3rdparty::zlib::crc32::crc32(nPart, (uint8_t *)"56789", 5) == 0xcbf43926u);
    CHECK(Storm::_3rdparty::zlib::adler32::adler32(1, (uint8_t *)"Wikipedia", 9) == 0x11e60398u);
}
