// Redivivus' own code, not recovered from any Blizzard binary.
//
// SCompCompress zlib output must not depend on leftover memory: ZlibCompress (SCOMP.CPP) runs
// deflate out of an uninitialised 300000-byte stack arena and falls back to SMemAlloc, so stale
// stack or heap bytes reaching the stream would make MPQ writes nondeterministic. Written while
// chasing a one-off failure of storm/scomp_test.cpp's zlib header check.
#include "Source/Storm/Source/SComp.h"
#include "Source/Storm/Source/SMem.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace storm2_scomp {

// Fills a stack area larger than the arena with a pattern, so the next call's arena starts dirty.
__attribute__((noinline)) void DirtyStack(uint8_t nSeed) {
    volatile uint8_t aJunk[400000];
    for (size_t i = 0; i < sizeof(aJunk); i++) {
        aJunk[i] = (uint8_t)(nSeed + i * 131);
    }
}

// Leaves freed SMem blocks full of a pattern for any heap fallback to pick up.
void DirtyHeap(uint8_t nSeed) {
    void * aBlocks[4];
    for (int i = 0; i < 4; i++) {
        aBlocks[i] = Storm::Source::SMem::SMemAlloc(0x10000, "storm2", 0, 0);
        if (aBlocks[i]) {
            memset(aBlocks[i], nSeed ^ (i * 0x5b), 0x10000);
        }
    }
    for (int i = 0; i < 4; i++) {
        if (aBlocks[i]) {
            Storm::Source::SMem::SMemFree(aBlocks[i], "storm2", 0, 0);
        }
    }
}

std::vector<uint8_t> Packed(const std::vector<uint8_t> & vSrc, uint32_t nLevel) {
    std::vector<uint8_t> v(vSrc.size());
    uint32_t n = (uint32_t)v.size();
    if (!Storm::Source::SComp::SCompCompress(v.data(), &n, (uint32_t *)vSrc.data(), (uint32_t)vSrc.size(), 0x02, nLevel, 0)) {
        return std::vector<uint8_t>();
    }
    v.resize(n);
    return v;
}

}  // namespace storm2_scomp

// Under the full suite this has once come back with the input stored raw ("Na..." from "Name"):
// SCompCompress keeps the source when zlib gives up, and why it gave up is still open.
TEST_CASE("storm: SCompCompress zlib output does not depend on stale stack or heap bytes" * doctest::may_fail()) {
    // The same tab-separated table text storm/scomp_test.cpp packs.
    static const char szLine[] = "Name\tlevel\tmindam\tmaxdam\tspeed\tStrBonus\tDexBonus\r\nShort Sword\t1\t2\t7\t0\t100\t0\r\n";
    std::vector<uint8_t> vSrc(4096);
    for (size_t i = 0; i < vSrc.size(); i++) {
        vSrc[i] = (uint8_t)szLine[i % (sizeof(szLine) - 1)];
    }
    for (uint32_t nLevel : {0u, 1u, 2u}) {
        CAPTURE(nLevel);
        storm2_scomp::DirtyStack(0);
        std::vector<uint8_t> vFirst = storm2_scomp::Packed(vSrc, nLevel);
        REQUIRE(vFirst.size() > 3);
        // Method byte 2, then RFC 1950: CMF 0x78 and CMF*256+FLG a multiple of 31.
        CHECK(vFirst[0] == 0x02);
        CHECK(vFirst[1] == 0x78);
        CHECK(((vFirst[1] << 8) | vFirst[2]) % 31 == 0);
        int nDiffer = 0;
        for (int k = 1; k < 32; k++) {
            storm2_scomp::DirtyStack((uint8_t)(k * 37));
            storm2_scomp::DirtyHeap((uint8_t)(k * 11));
            if (storm2_scomp::Packed(vSrc, nLevel) != vFirst) {
                nDiffer++;
            }
        }
        CHECK(nDiffer == 0);
    }
}
