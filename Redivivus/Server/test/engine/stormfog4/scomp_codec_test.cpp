// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's codecs below SCompCompress (SCOMP.CPP): the zlib pair at the three levels SComp maps to
// (each checked by its RFC 1950 header and by inflating it back) over large text, runs and noise so
// deflate's fast and lazy paths, window slides and stored blocks all run; ADPCM decoding of hand-made
// streams worked out from the IMA step and index tables; the ADPCM encoder's other bit widths and
// its short-buffer answers; and a two-method chain large enough to grow the shared scratch buffer.
// No tables.
#include "Source/Storm/Source/SComp.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace stormfog4 {

namespace C = Storm::Source::SComp;

// Words picked by an LCG: text with matches at every distance, as the MPQ's tables have.
std::vector<uint8_t> WordText(size_t nSize, uint32_t nState) {
    static const char * const aWords[] = {"Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian", "Druid",
                                          "Assassin", "\t", "\r\n", "0", "1", "25", "100", "mindam", "maxdam"};
    std::vector<uint8_t> v;
    v.reserve(nSize + 16);
    while (v.size() < nSize) {
        nState = nState * 1103515245u + 12345u;
        const char * sz = aWords[(nState >> 16) % 15];
        v.insert(v.end(), sz, sz + strlen(sz));
    }
    v.resize(nSize);
    return v;
}

std::vector<uint8_t> Noise(size_t nSize, uint32_t nState) {
    std::vector<uint8_t> v(nSize);
    for (size_t i = 0; i < nSize; i++) {
        nState ^= nState << 13;
        nState ^= nState >> 17;
        nState ^= nState << 5;
        v[i] = (uint8_t)nState;
    }
    return v;
}

// SComp's level 1 is zlib 9, 2 is zlib 1, anything else the default 6 (ZlibCompressWithLevel). The
// second header byte carries FLEVEL ((level - 1) >> 1, at most 3) and the FCHECK bits (RFC 1950):
// 0x78 0xda for 9, 0x78 0x01 for 1, 0x78 0x9c for 6.
struct ZLevel {
    int32_t nSCompLevel;
    uint8_t byFlg;
};
const ZLevel kLevels[] = {{1, 0xda}, {2, 0x01}, {0, 0x9c}};

// Compresses with the zlib codec into a buffer of the source's size minus one (as SCompCompress
// gives it), and returns the packed size, or 0 when it did not fit.
uint32_t Deflate(std::vector<uint8_t> & vOut, const std::vector<uint8_t> & vSrc, int32_t nLevel) {
    vOut.assign(vSrc.size(), 0);
    uint32_t nOut = (uint32_t)vSrc.size() - 1;
    uint32_t nUser = 0x55;
    C::ZlibCompressWithLevel(vOut.data(), &nOut, (uint8_t *)vSrc.data(), (uint32_t)vSrc.size(), &nUser, nLevel);
    CHECK(nUser == 0u);
    return nOut < vSrc.size() - 1 ? nOut : 0;
}

void Inflate(const std::vector<uint8_t> & vPacked, uint32_t nPacked, const std::vector<uint8_t> & vSrc) {
    std::vector<uint8_t> vBack(vSrc.size() + 8, 0xcd);
    uint32_t nBack = (uint32_t)vBack.size();
    C::Bzip2Decompress(vBack.data(), &nBack, (uint8_t *)vPacked.data(), nPacked, nullptr);
    CHECK(nBack == vSrc.size());
    CHECK(memcmp(vBack.data(), vSrc.data(), vSrc.size()) == 0);
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: the zlib codec writes the header of each level and inflates back over large text") {
    // 200 KB is more than twice deflate's 32 KB window, so the window slides several times.
    const std::vector<uint8_t> vSrc = WordText(200000, 7);
    for (const ZLevel & k : kLevels) {
        CAPTURE(k.nSCompLevel);
        std::vector<uint8_t> vPacked;
        const uint32_t nPacked = Deflate(vPacked, vSrc, k.nSCompLevel);
        REQUIRE(nPacked > 2);
        CHECK(nPacked < vSrc.size() / 2);
        CHECK(vPacked[0] == 0x78);
        CHECK(vPacked[1] == k.byFlg);
        CHECK(((vPacked[0] << 8) | vPacked[1]) % 31 == 0);
        Inflate(vPacked, nPacked, vSrc);
    }
}

TEST_CASE("storm: the zlib codec packs long runs to a few hundred bytes at every level") {
    std::vector<uint8_t> vSrc(150000, 'a');
    // A second run and a repeating period so the match finder meets both.
    for (size_t i = 70000; i < vSrc.size(); i++) {
        vSrc[i] = (uint8_t)("D2" [i & 1]);
    }
    for (const ZLevel & k : kLevels) {
        CAPTURE(k.nSCompLevel);
        std::vector<uint8_t> vPacked;
        const uint32_t nPacked = Deflate(vPacked, vSrc, k.nSCompLevel);
        REQUIRE(nPacked > 2);
        // Matches are at most 258 bytes, about two bytes each: ~1200 bytes for 150000 at worst.
        CHECK(nPacked < 2000u);
        CHECK(vPacked[1] == k.byFlg);
        Inflate(vPacked, nPacked, vSrc);
    }
}

TEST_CASE("storm: the zlib codec does not fit noise into a buffer smaller than the source") {
    // Stored blocks cost 5 bytes per 64 KB plus the header and Adler-32, so noise never fits in
    // the source size minus one: the codec reports failure by leaving the size alone.
    const std::vector<uint8_t> vSrc = Noise(100000, 0x2468ace1);
    for (const ZLevel & k : kLevels) {
        CAPTURE(k.nSCompLevel);
        std::vector<uint8_t> vPacked;
        CHECK(Deflate(vPacked, vSrc, k.nSCompLevel) == 0u);
    }
    // Noise with a text tail shrinks a little: the noise goes out stored and the text compressed.
    std::vector<uint8_t> vMixed = Noise(40000, 0x13579bdf);
    const std::vector<uint8_t> vText = WordText(60000, 3);
    vMixed.insert(vMixed.end(), vText.begin(), vText.end());
    for (const ZLevel & k : kLevels) {
        CAPTURE(k.nSCompLevel);
        std::vector<uint8_t> vPacked;
        const uint32_t nPacked = Deflate(vPacked, vMixed, k.nSCompLevel);
        REQUIRE(nPacked > 40000u);
        CHECK(nPacked < 80000u);
        Inflate(vPacked, nPacked, vMixed);
    }
    // One byte: header, a fixed block and the checksum - 9 bytes, more than the byte itself.
    std::vector<uint8_t> vOne(1, 'x');
    std::vector<uint8_t> vPacked(16);
    uint32_t nOut = 16;
    uint32_t nUser = 1;
    C::ZlibCompressWithLevel(vPacked.data(), &nOut, vOne.data(), 1, &nUser, 0);
    CHECK(nOut == 9u);
    CHECK(vPacked[0] == 0x78);
    CHECK(vPacked[1] == 0x9c);
}

TEST_CASE("storm: SCompCompress chains Huffman over zlib for 200 KB and undoes both") {
    const std::vector<uint8_t> vSrc = WordText(200000, 11);
    // The source lives apart from the output in one allocation (see storm/scomp_test.cpp on why).
    std::vector<uint8_t> vWork(vSrc.size() * 2 + 64);
    uint8_t * pCopy = vWork.data() + vSrc.size() + 64;
    memcpy(pCopy, vSrc.data(), vSrc.size());
    uint32_t nPacked = (uint32_t)vSrc.size();
    REQUIRE(C::SCompCompress(vWork.data(), &nPacked, (uint32_t *)pCopy, (uint32_t)vSrc.size(), 0x03, 0, 0) == 1);
    CHECK(nPacked < vSrc.size() / 2);
    // Huffman over zlib output rarely gains, so the method byte holds zlib and maybe Huffman.
    CHECK((vWork[0] & 0x02) != 0);
    CHECK((vWork[0] & ~0x03) == 0);
    std::vector<uint8_t> vOut(vSrc.size());
    uint32_t nOut = (uint32_t)vOut.size();
    REQUIRE(C::SCompDecompress((uint32_t *)vOut.data(), &nOut, (uint32_t *)vWork.data(), nPacked, nullptr) == 1);
    CHECK(nOut == vSrc.size());
    CHECK(memcmp(vOut.data(), vSrc.data(), vSrc.size()) == 0);
    CHECK(C::FreeTempBuffer() == 1);
}

// Worked by hand from ADPCMDecode (SCOMP.CPP) with the IMA tables in it: steps 7..32767 (index 43 is
// 449, 51 is 963, 88 is 32767, 0 is 7) and index changes {-1, 0, -1, 4, ...} by the code's low bits.
// The delta is step >> header[1] plus step >> n for each code bit n; the step index starts at 0x2c.
TEST_CASE("storm: ADPCM mono decoding follows the step table, the control codes and the clamps") {
    const uint8_t aStream[] = {
        0x00, 0x03,  // header: byte 1 is the shift for the base delta
        0x10, 0x00,  // first sample 16
        0x80,        // repeat: index 44 -> 43, out 16
        0x81, 0x82,  // index +8 then -8: 43
        0x83,        // unknown control code: skipped
        0x01,        // step 449: 56 + 449 = 505 -> 521, index +0
        0x41,        // the same down -> 16
        0x03,        // 56 + 449 + 224 = 729 -> 745, index +4 -> 47
        0x81, 0x81, 0x81, 0x81, 0x81, 0x81,  // index 95, clamped to 88
        0x01,        // step 32767: 4095 + 32767 -> clamped to 32767
        0x41,        // 32767 - 36862 = -4095
        0x41,        // -40957, clamped to -32768
        0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82,  // index 0
        0x80,        // repeat at index 0: stays 0, out -32768
        0x01,        // step 7: 0 + 7 -> -32761
    };
    const short aExpect[] = {16, 16, 521, 16, 745, 32767, -4095, -32768, -32768, -32761};
    short aOut[16];
    memset(aOut, 0, sizeof(aOut));
    uint32_t nOut = sizeof(aOut);
    C::AdpcmMonoDecompress(aOut, &nOut, (uint8_t *)aStream, (int32_t)sizeof(aStream), nullptr);
    REQUIRE(nOut == sizeof(aExpect));
    for (size_t i = 0; i < sizeof(aExpect) / sizeof(aExpect[0]); i++) {
        CAPTURE(i);
        CHECK(aOut[i] == aExpect[i]);
    }
    // The output size stops it: room for three samples gives three.
    nOut = 6;
    C::AdpcmMonoDecompress(aOut, &nOut, (uint8_t *)aStream, (int32_t)sizeof(aStream), nullptr);
    CHECK(nOut == 6u);
    nOut = 1;
    C::AdpcmMonoDecompress(aOut, &nOut, (uint8_t *)aStream, (int32_t)sizeof(aStream), nullptr);
    CHECK(nOut == 0u);
}

TEST_CASE("storm: ADPCM stereo decoding alternates channels and a step code keeps the channel") {
    const uint8_t aStream[] = {
        0x00, 0x03,
        0x64, 0x00,  // left 100
        0x9c, 0xff,  // right -100
        0x80,        // left repeat: index 43
        0x80,        // right repeat: index 43
        0x81,        // left index 51; the next code is the left channel again
        0x01,        // left step 963: 120 + 963 = 1083 -> 1183
        0x41,        // right step 449: 56 + 449 = 505 down -> -605
    };
    const short aExpect[] = {100, -100, 100, -100, 1183, -605};
    short aOut[8];
    uint32_t nOut = sizeof(aOut);
    C::AdpcmStereoDecompress(aOut, &nOut, (uint8_t *)aStream, (int32_t)sizeof(aStream), nullptr);
    REQUIRE(nOut == sizeof(aExpect));
    for (size_t i = 0; i < 6; i++) {
        CAPTURE(i);
        CHECK(aOut[i] == aExpect[i]);
    }
}

TEST_CASE("storm: the ADPCM encoder's bit widths by level and its short-buffer answers") {
    // A ramp with a jump so the encoder emits step codes as well as samples.
    short aPcm[400];
    for (int i = 0; i < 400; i++) {
        aPcm[i] = (short)(i < 200 ? i * 40 : -8000 + (i - 200) * 30);
    }
    // SelectADPCMParams: levels 1 and 2 use 4 bits, 3 uses 6, others 5; the header's second byte
    // is bits - 1 and the first sample follows raw.
    const struct {
        uint32_t nLevel;
        uint8_t byShift;
        uint32_t nStepShift;
    } aLevels[] = {{2, 3, 6}, {3, 5, 8}, {4, 4, 7}, {9, 4, 7}};
    for (auto & k : aLevels) {
        CAPTURE(k.nLevel);
        uint8_t aPacked[1024];
        uint32_t nPacked = sizeof(aPacked);
        uint32_t nUser = 0;
        C::AdpcmMonoCompress((short *)aPacked, &nPacked, aPcm, sizeof(aPcm), &nUser, k.nLevel);
        CHECK(nUser == k.nStepShift);
        REQUIRE(nPacked > 4u);
        // One byte per sample after the first, plus the header and step codes.
        CHECK(nPacked >= 4u + 399u);
        CHECK(aPacked[0] == 0);
        CHECK(aPacked[1] == k.byShift);
        CHECK(aPacked[2] == 0);
        CHECK(aPacked[3] == 0);
        short aBack[400];
        uint32_t nBack = sizeof(aBack);
        C::AdpcmMonoDecompress(aBack, &nBack, aPacked, (int32_t)nPacked, nullptr);
        CHECK(nBack == sizeof(aBack));
        int nWorst = 0;
        for (int i = 0; i < 400; i++) {
            const int nErr = aBack[i] > aPcm[i] ? aBack[i] - aPcm[i] : aPcm[i] - aBack[i];
            nWorst = nErr > nWorst ? nErr : nWorst;
        }
        // The jump at 200 takes a few samples to follow; nothing is off by more than the jump.
        CHECK(nWorst < 8000);
    }
    // Less than the header: it asks for 2. Room for the header but not the first sample: it asks
    // for 4 (mono) or 6 (stereo). Room up to the first sample: the next code would not fit, so 6.
    uint8_t aSmall[8];
    uint32_t n = 1, nUser = 0;
    C::AdpcmMonoCompress((short *)aSmall, &n, aPcm, sizeof(aPcm), &nUser, 2);
    CHECK(n == 2u);
    n = 3;
    C::AdpcmMonoCompress((short *)aSmall, &n, aPcm, sizeof(aPcm), &nUser, 2);
    CHECK(n == 4u);
    n = 5;
    C::AdpcmStereoCompress((short *)aSmall, &n, aPcm, sizeof(aPcm), &nUser, 2);
    CHECK(n == 6u);
    n = 4;
    C::AdpcmMonoCompress((short *)aSmall, &n, aPcm, sizeof(aPcm), &nUser, 2);
    CHECK(n == 6u);
}
