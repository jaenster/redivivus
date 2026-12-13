// Redivivus' own code, not recovered from any Blizzard binary.
//
// SCOMP.CPP's stream codecs on harder input: zlib streams that inflate must refuse (bad header
// check, unknown method, too large a window, a preset dictionary, block type 3, a stored block
// whose length check fails, a wrong Adler-32, a stream cut short, too many code lengths), each of
// which leaves the output size as it was (InflateZlibStackArena writes it only on success); and
// PKWARE implode over large text, runs and noise at each dictionary size, checked by the DCL
// header (type byte, then 4/5/6 dictionary bits for 1/2/4 KB) and by exploding it back. No tables.
#include "Source/Storm/Source/SComp.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace stormfog4 {

namespace C = Storm::Source::SComp;

std::vector<uint8_t> StreamText(size_t nSize, uint32_t nState) {
    static const char * const aWords[] = {"Andariel", "Duriel", "Mephisto", "Diablo", "Baal", " ", "\r\n", "Act",
                                          "I", "II", "III", "IV", "V", "quest", "waypoint", "Rogue"};
    std::vector<uint8_t> v;
    while (v.size() < nSize) {
        nState = nState * 1103515245u + 12345u;
        const char * sz = aWords[(nState >> 16) & 15];
        v.insert(v.end(), sz, sz + strlen(sz));
    }
    v.resize(nSize);
    return v;
}

std::vector<uint8_t> StreamNoise(size_t nSize, uint32_t nState) {
    std::vector<uint8_t> v(nSize);
    for (size_t i = 0; i < nSize; i++) {
        nState ^= nState << 13;
        nState ^= nState >> 17;
        nState ^= nState << 5;
        v[i] = (uint8_t)nState;
    }
    return v;
}

const uint32_t kUntouched = 0x5a5a;

// Inflates and returns the size the codec left (kUntouched when it failed).
uint32_t InflateSize(const std::vector<uint8_t> & vIn) {
    std::vector<uint8_t> vOut(kUntouched);
    uint32_t nOut = kUntouched;
    C::Bzip2Decompress(vOut.data(), &nOut, (uint8_t *)vIn.data(), (uint32_t)vIn.size(), nullptr);
    return nOut;
}

std::vector<uint8_t> DeflateText(const std::vector<uint8_t> & vSrc) {
    std::vector<uint8_t> v(vSrc.size());
    uint32_t nOut = (uint32_t)vSrc.size() - 1;
    uint32_t nUser = 0;
    C::ZlibCompressWithLevel(v.data(), &nOut, (uint8_t *)vSrc.data(), (uint32_t)vSrc.size(), &nUser, 0);
    REQUIRE(nOut < vSrc.size() - 1);
    v.resize(nOut);
    return v;
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: the zlib decoder refuses broken streams and leaves the size alone") {
    const std::vector<uint8_t> vText = StreamText(20000, 5);
    const std::vector<uint8_t> vGood = DeflateText(vText);
    CHECK(InflateSize(vGood) == vText.size());

    // RFC 1950 header: CMF*256 + FLG must be a multiple of 31.
    CHECK(InflateSize({0x78, 0x9d, 0x01, 0x00, 0x00, 0xff, 0xff}) == kUntouched);
    // Method 9 with a good check (0x7918 = 31 * 1000).
    CHECK(InflateSize({0x79, 0x18, 0x01, 0x00, 0x00, 0xff, 0xff}) == kUntouched);
    // CINFO 8, a 64 KB window, with a good check (0x881c = 31 * 1124).
    CHECK(InflateSize({0x88, 0x1c, 0x01, 0x00, 0x00, 0xff, 0xff}) == kUntouched);
    // FDICT set (0x7820 is 31 * 992): the decoder wants a dictionary it is never given.
    CHECK(InflateSize({0x78, 0x20, 0x12, 0x34, 0x56, 0x78, 0x01, 0x00, 0x00, 0xff, 0xff}) == kUntouched);
    // Final block of type 3.
    CHECK(InflateSize({0x78, 0x9c, 0x07, 0x00, 0x00, 0x00, 0x00}) == kUntouched);
    // A stored block whose NLEN is not LEN's complement.
    CHECK(InflateSize({0x78, 0x9c, 0x01, 0x05, 0x00, 0x00, 0x00, 'a', 'b', 'c', 'd', 'e'}) == kUntouched);
    // A dynamic block declaring 257 + 30 literal/length codes (at most 29 extra are allowed).
    CHECK(InflateSize({0x78, 0x9c, 0xf5, 0xff, 0xff, 0xff, 0xff, 0xff}) == kUntouched);
    // A wrong Adler-32 after good data.
    std::vector<uint8_t> vBadSum = vGood;
    vBadSum.back() ^= 0x01;
    CHECK(InflateSize(vBadSum) == kUntouched);
    // Cut in the middle: the input ends before the final block does.
    std::vector<uint8_t> vCut(vGood.begin(), vGood.begin() + vGood.size() / 2);
    CHECK(InflateSize(vCut) == kUntouched);

    // A good stored block: LEN 5, NLEN ~5, the bytes, then Adler-32 of "abcde" (0x05c801f0).
    CHECK(InflateSize({0x78, 0x01, 0x01, 0x05, 0x00, 0xfa, 0xff, 'a', 'b', 'c', 'd', 'e', 0x05, 0xc8, 0x01, 0xf0}) == 5u);
}

TEST_CASE("storm: PKWARE implode picks the dictionary by size and explodes back for text, runs and noise") {
    // Dictionary 1 KB below 0x600 bytes, 2 KB below 0xc00, else 4 KB (PkwareCompress).
    const struct {
        size_t nSize;
        uint8_t byDictBits;
    } aSizes[] = {{0x500, 4}, {0xa00, 5}, {60000, 6}};
    for (auto & k : aSizes) {
        for (int nKind = 0; nKind < 3; nKind++) {
            for (int nMode : {0, 2}) {
                CAPTURE(k.nSize);
                CAPTURE(nKind);
                CAPTURE(nMode);
                std::vector<uint8_t> vSrc;
                if (nKind == 0) {
                    vSrc = StreamText(k.nSize, 9);
                } else if (nKind == 1) {
                    vSrc.assign(k.nSize, 'z');
                    for (size_t i = k.nSize / 3; i < k.nSize; i += 700) {
                        vSrc[i] = 'y';
                    }
                } else {
                    vSrc = StreamNoise(k.nSize, 0xbadc0de);
                }
                std::vector<uint8_t> vPacked(vSrc.size() * 2 + 64);
                uint32_t nPacked = (uint32_t)vPacked.size();
                int nModeIo = nMode;
                C::PkwareCompress(vPacked.data(), &nPacked, vSrc.data(), (uint32_t)vSrc.size(), &nModeIo, 0);
                CHECK(nModeIo == 0);
                REQUIRE(nPacked > 2u);
                // Type 1 (ASCII) only for mode 2.
                CHECK(vPacked[0] == (nMode == 2 ? 1 : 0));
                CHECK(vPacked[1] == k.byDictBits);
                if (nKind == 1) {
                    CHECK(nPacked < vSrc.size() / 20);
                }
                std::vector<uint8_t> vBack(vSrc.size() + 16, 0xcd);
                uint32_t nBack = (uint32_t)vSrc.size();
                C::PkwareDecompress(vBack.data(), &nBack, vPacked.data(), nPacked, nullptr);
                CHECK(nBack == vSrc.size());
                CHECK(memcmp(vBack.data(), vSrc.data(), vSrc.size()) == 0);
            }
        }
    }
}
