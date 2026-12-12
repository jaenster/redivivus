// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's compression front end (SCOMP.CPP) and its codecs: compress-then-decompress round trips
// through SCompCompress/SCompDecompress for Huffman, zlib, PKWARE implode and the ADPCM pair, the
// published PKWARE DCL test vector, and the method-byte rules. No tables.
#include "Source/Storm/Source/SComp.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <math.h>
#include <string.h>

#include <vector>

namespace {

namespace C = Storm::Source::SComp;

// Text with repetition, as the MPQ's .txt tables are.
std::vector<uint8_t> StormTestText(size_t nSize) {
    static const char szLine[] = "Name\tlevel\tmindam\tmaxdam\tspeed\tStrBonus\tDexBonus\r\nShort Sword\t1\t2\t7\t0\t100\t0\r\n";
    std::vector<uint8_t> v(nSize);
    for (size_t i = 0; i < nSize; i++) {
        v[i] = (uint8_t)szLine[i % (sizeof(szLine) - 1)];
    }
    return v;
}

// Pseudo-random bytes (xorshift32) that no codec can shrink.
std::vector<uint8_t> StormTestNoise(size_t nSize, uint32_t nState) {
    std::vector<uint8_t> v(nSize);
    for (size_t i = 0; i < nSize; i++) {
        nState ^= nState << 13;
        nState ^= nState >> 17;
        nState ^= nState << 5;
        v[i] = (uint8_t)nState;
    }
    return v;
}

// SCompCompress (0041e570, MATCH) decides on its scratch buffer by testing the destination against the
// source, but its pass loop tests the destination plus its method byte: a source that starts exactly
// nSrcLen bytes after the destination gets no scratch buffer, and the codec writes through null. The
// game's callers never lay their buffers out that way; two vectors can, depending on the heap. So the
// cases compress from a copy kept in one allocation with the output, apart from it.
int StormCompress(std::vector<uint8_t> & vPacked, uint32_t * pnPacked, const uint8_t * pSrc, uint32_t nSrc, uint32_t nMethods,
    uint32_t nLevel, uint32_t dwUser) {
    const size_t nGap = 64;
    std::vector<uint8_t> vWork(vPacked.size() + nGap + nSrc);
    uint8_t * pCopy = vWork.data() + vPacked.size() + nGap;
    memcpy(pCopy, pSrc, nSrc);
    const int nResult = C::SCompCompress(vWork.data(), pnPacked, (uint32_t *)pCopy, nSrc, nMethods, nLevel, dwUser);
    memcpy(vPacked.data(), vWork.data(), vPacked.size());
    return nResult;
}

// Compresses with the methods, checks the method byte, decompresses and compares.
uint32_t StormTestRoundTrip(const std::vector<uint8_t> & vSrc, uint32_t nMethods, uint32_t nLevel, uint32_t dwUser) {
    std::vector<uint8_t> vPacked(vSrc.size() + 64);
    uint32_t nPacked = (uint32_t)vPacked.size();
    REQUIRE(StormCompress(vPacked, &nPacked, vSrc.data(), (uint32_t)vSrc.size(), nMethods, nLevel, dwUser) == 1);
    CHECK(nPacked < vSrc.size());
    CHECK((vPacked[0] & ~nMethods) == 0);
    std::vector<uint8_t> vOut(vSrc.size() + 16, 0xcd);
    uint32_t nOut = (uint32_t)vSrc.size();
    REQUIRE(C::SCompDecompress((uint32_t *)vOut.data(), &nOut, (uint32_t *)vPacked.data(), nPacked, nullptr) == 1);
    CHECK(nOut == vSrc.size());
    CHECK(memcmp(vOut.data(), vSrc.data(), vSrc.size()) == 0);
    return vPacked[0];
}

}  // namespace

TEST_CASE("storm: SCompCompress Huffman round trips text") {
    for (size_t nSize : {700u, 4096u}) {
        CHECK(StormTestRoundTrip(StormTestText(nSize), 0x01, 0, 0) == 0x01);
    }
}

TEST_CASE("storm: SCompCompress zlib round trips and writes a zlib stream") {
    std::vector<uint8_t> vSrc = StormTestText(4096);
    for (uint32_t nLevel : {0u, 1u, 2u}) {
        CHECK(StormTestRoundTrip(vSrc, 0x02, nLevel, 0) == 0x02);
    }
    // One spare byte: a destination exactly vSrc.size() long can end where vSrc starts, and then
    // zlib is handed no output buffer and the text is stored raw (hunt ST-1, see the case below).
    std::vector<uint8_t> vPacked(vSrc.size() + 1);
    uint32_t nPacked = (uint32_t)vPacked.size();
    REQUIRE(StormCompress(vPacked, &nPacked, vSrc.data(), (uint32_t)vSrc.size(), 0x02, 0, 0));
    // RFC 1950: CMF 0x78 is deflate with a 32K window, and CMF*256+FLG is a multiple of 31.
    CHECK(vPacked[1] == 0x78);
    CHECK(((vPacked[1] << 8) | vPacked[2]) % 31 == 0);
}

// 1.14d 0041e570 asks for its scratch buffer only when [pDst, pDst+n) overlaps the source, but a
// pass writes from pDst+1, so a source starting exactly n bytes after pDst overlaps the pass
// output without having got a buffer. The pass output becomes the null scratch pointer; zlib
// refuses a null next_out with Z_STREAM_ERROR, the pass is dropped and the source is stored raw,
// with no method byte. Two heap blocks of n bytes can sit like this by chance.
TEST_CASE("storm: SCompCompress zlib stores the source raw when it starts right after the destination") {
    std::vector<uint8_t> vSrc = StormTestText(4096);
    const uint32_t n = (uint32_t)vSrc.size();
    std::vector<uint8_t> vBuf(2 * n, 0xcd);
    memcpy(vBuf.data() + n, vSrc.data(), n);
    uint32_t nPacked = n;
    REQUIRE(C::SCompCompress(vBuf.data(), &nPacked, (uint32_t *)(vBuf.data() + n), n, 0x02, 0, 0) == 1);
    CHECK(nPacked == n);
    CHECK(memcmp(vBuf.data(), vSrc.data(), n) == 0);
    // One byte of room between them and zlib gets its output buffer again.
    std::vector<uint8_t> vBuf2(2 * n + 1, 0xcd);
    memcpy(vBuf2.data() + n + 1, vSrc.data(), n);
    nPacked = n;
    REQUIRE(C::SCompCompress(vBuf2.data(), &nPacked, (uint32_t *)(vBuf2.data() + n + 1), n, 0x02, 0, 0) == 1);
    CHECK(nPacked < n);
    CHECK(vBuf2[0] == 0x02);
    CHECK(vBuf2[1] == 0x78);
}

TEST_CASE("storm: SCompCompress PKWARE implode round trips binary and ASCII modes") {
    // Sizes on either side of the dictionary-size thresholds (0x600, 0xc00).
    for (size_t nSize : {200u, 0x700u, 0x2000u}) {
        CHECK(StormTestRoundTrip(StormTestText(nSize), 0x08, 0, 0) == 0x08);
        CHECK(StormTestRoundTrip(StormTestText(nSize), 0x08, 2, 0) == 0x08);
    }
}

TEST_CASE("storm: SCompDecompress explodes the published PKWARE DCL test vector") {
    // Mark Adler's blast.c test: 00 04 82 24 25 8f 80 7f explodes to "AIAIAIAIAIAIA".
    const uint8_t aPacked[] = {0x08, 0x00, 0x04, 0x82, 0x24, 0x25, 0x8f, 0x80, 0x7f};
    char aOut[32] = {0};
    uint32_t nOut = 13;
    REQUIRE(C::SCompDecompress((uint32_t *)aOut, &nOut, (uint32_t *)aPacked, sizeof(aPacked), nullptr) == 1);
    CHECK(nOut == 13);
    CHECK(memcmp(aOut, "AIAIAIAIAIAIA", 13) == 0);
}

TEST_CASE("storm: SCompCompress chains Huffman over PKWARE and undoes both") {
    std::vector<uint8_t> vSrc = StormTestText(3000);
    uint32_t nMethods = StormTestRoundTrip(vSrc, 0x09, 0, 0);
    CHECK((nMethods & 0x08) != 0);
}

TEST_CASE("storm: incompressible data is stored without a method byte") {
    std::vector<uint8_t> vSrc = StormTestNoise(512, 0x12345678);
    std::vector<uint8_t> vPacked(vSrc.size());
    uint32_t nPacked = (uint32_t)vPacked.size();
    REQUIRE(StormCompress(vPacked, &nPacked, vSrc.data(), (uint32_t)vSrc.size(), 0x02, 0, 0));
    CHECK(nPacked == vSrc.size());
    CHECK(memcmp(vPacked.data(), vSrc.data(), vSrc.size()) == 0);
    // Equal sizes are the stored case: decompress copies.
    std::vector<uint8_t> vOut(vSrc.size());
    uint32_t nOut = (uint32_t)vOut.size();
    REQUIRE(C::SCompDecompress((uint32_t *)vOut.data(), &nOut, (uint32_t *)vPacked.data(), nPacked, nullptr));
    CHECK(memcmp(vOut.data(), vSrc.data(), vSrc.size()) == 0);
}

TEST_CASE("storm: SCompCompress and SCompDecompress refuse unknown methods and bad arguments") {
    std::vector<uint8_t> vSrc = StormTestText(256);
    std::vector<uint8_t> vPacked(vSrc.size());
    uint32_t nPacked = (uint32_t)vPacked.size();
    CHECK(StormCompress(vPacked, &nPacked, vSrc.data(), (uint32_t)vSrc.size(), 0x04, 0, 0) == 0);
    CHECK(C::SCompCompress(nullptr, &nPacked, (uint32_t *)vSrc.data(), (uint32_t)vSrc.size(), 0x02, 0, 0) == 0);
    nPacked = 10;
    CHECK(StormCompress(vPacked, &nPacked, vSrc.data(), (uint32_t)vSrc.size(), 0x02, 0, 0) == 0);
    // Method byte 0x04 (no codec in this build) is refused.
    uint8_t aBad[] = {0x04, 1, 2, 3};
    uint8_t aOut[16];
    uint32_t nOut = sizeof(aOut);
    CHECK(C::SCompDecompress((uint32_t *)aOut, &nOut, (uint32_t *)aBad, sizeof(aBad), nullptr) == 0);
    nOut = 2;
    CHECK(C::SCompDecompress((uint32_t *)aOut, &nOut, (uint32_t *)aBad, sizeof(aBad), nullptr) == 0);
    CHECK(C::FreeTempBuffer() == 1);
}

TEST_CASE("storm: ADPCM keeps silence near silent and tracks a sine within a few percent") {
    for (uint32_t nMethod : {0x40u, 0x80u}) {
        const size_t nSamples = 2048;
        std::vector<int16_t> vPcm(nSamples, 0);
        std::vector<uint8_t> vSrc((uint8_t *)vPcm.data(), (uint8_t *)(vPcm.data() + nSamples));
        std::vector<uint8_t> vPacked(vSrc.size());
        uint32_t nPacked = (uint32_t)vPacked.size();
        REQUIRE(StormCompress(vPacked, &nPacked, vSrc.data(), (uint32_t)vSrc.size(), nMethod, 0, 1));
        CHECK(nPacked < vSrc.size() * 3 / 4);  // one byte per 16-bit sample plus a header
        std::vector<int16_t> vOut(nSamples + 8, 0x5555);
        uint32_t nOut = (uint32_t)vSrc.size();
        REQUIRE(C::SCompDecompress((uint32_t *)vOut.data(), &nOut, (uint32_t *)vPacked.data(), nPacked, nullptr));
        CHECK(nOut == vSrc.size());
        // Within the smallest IMA step (7) of zero: the predictor dithers by a unit at most.
        int nMaxAbs = 0;
        for (size_t i = 0; i < nSamples; i++) {
            int nAbs = vOut[i] < 0 ? -vOut[i] : vOut[i];
            nMaxAbs = nAbs > nMaxAbs ? nAbs : nMaxAbs;
        }
        CHECK(nMaxAbs < 7);

        // A 440 Hz tone at 22050 Hz, amplitude 8000; 4-bit ADPCM is lossy but follows it closely.
        for (size_t i = 0; i < nSamples; i++) {
            vPcm[i] = (int16_t)(8000.0 * sin(2.0 * 3.14159265358979 * 440.0 * (double)(nMethod == 0x80 ? i / 2 : i) / 22050.0));
        }
        memcpy(vSrc.data(), vPcm.data(), vSrc.size());
        nPacked = (uint32_t)vPacked.size();
        REQUIRE(StormCompress(vPacked, &nPacked, vSrc.data(), (uint32_t)vSrc.size(), nMethod, 0, 1));
        CHECK(nPacked < vSrc.size() * 3 / 4);
        nOut = (uint32_t)vSrc.size();
        REQUIRE(C::SCompDecompress((uint32_t *)vOut.data(), &nOut, (uint32_t *)vPacked.data(), nPacked, nullptr));
        CHECK(nOut == vSrc.size());
        double dErr = 0, dSig = 0;
        for (size_t i = 0; i < nSamples; i++) {
            dErr += (double)(vOut[i] - vPcm[i]) * (vOut[i] - vPcm[i]);
            dSig += (double)vPcm[i] * vPcm[i];
        }
        CHECK(dErr / dSig < 0.01);
    }
}

TEST_CASE("storm: ADPCM then Huffman, the MPQ WAVE method pair, round trips within ADPCM's loss") {
    const size_t nSamples = 4096;
    std::vector<int16_t> vPcm(nSamples);
    for (size_t i = 0; i < nSamples; i++) {
        vPcm[i] = (int16_t)(6000.0 * sin((double)i * 0.05));
    }
    std::vector<uint8_t> vPacked(nSamples * 2);
    uint32_t nPacked = (uint32_t)vPacked.size();
    REQUIRE(StormCompress(vPacked, &nPacked, (const uint8_t *)vPcm.data(), (uint32_t)(nSamples * 2), 0x41, 0, 1));
    CHECK((vPacked[0] & 0x40) != 0);
    std::vector<int16_t> vOut(nSamples);
    uint32_t nOut = (uint32_t)(nSamples * 2);
    REQUIRE(C::SCompDecompress((uint32_t *)vOut.data(), &nOut, (uint32_t *)vPacked.data(), nPacked, nullptr));
    CHECK(nOut == nSamples * 2);
    int nMaxErr = 0;
    for (size_t i = 0; i < nSamples; i++) {
        int nErr = vOut[i] - vPcm[i];
        nMaxErr = nErr < 0 ? (-nErr > nMaxErr ? -nErr : nMaxErr) : (nErr > nMaxErr ? nErr : nMaxErr);
    }
    CHECK(nMaxErr < 600);
}
