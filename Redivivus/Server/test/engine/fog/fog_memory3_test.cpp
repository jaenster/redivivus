// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's tracked (overflow) allocations (Memory.cpp) given a block the pool system never handed out,
// in a pool system of the case's own: ReallocTrackedAllocation refuses it and leaves the tracked
// blocks alone, FreeTrackedAllocation frees it without unlinking anything. Pure: no tables.
#include "Source/Fog/Memory.h"
#include "Source/Fog/Memory.data.h"
#include "Source/Fog/D2MemoryManagerStrc.h"
#include "Source/Fog/D2PoolManagerStrc.h"
#include "Redivivus/Server/test/engine/fog/fog_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace {

namespace Memory = Fog::Memory;

char gszFile[] = "fog_memory3_test.cpp";

const int32_t kSlot16 = 16;
const int32_t kTracked = 40;
const size_t kForeign = 32;
const int32_t kGrown = 64;

// The link word ahead of a tracked block: a pointer, padded to 16 bytes on 64-bit targets.
size_t OverflowHeaderSize() {
    return sizeof(void *) == 4 ? 4 : 16;
}

int TrackedCount(const D2PoolManagerStrc * pManager) {
    int nCount = 0;
    for (int nBucket = 0; nBucket < (int)_countof(pManager->pOverflow); ++nBucket) {
        for (uint8_t * pEntry = pManager->pOverflow[nBucket]; pEntry; pEntry = *(uint8_t **)pEntry) {
            ++nCount;
        }
    }
    return nCount;
}

}  // namespace

TEST_CASE("fog: tracked allocations ignore a block they never handed out") {
    D2PoolManagerStrc * pManager = FogNewPoolSystem("fog test pool 3", kSlot16);
    REQUIRE(pManager != nullptr);
    CHECK(TrackedCount(pManager) == 0);
    uint8_t * pTracked = (uint8_t *)Memory::PoolAllocOverflowBlock(pManager, kTracked, gszFile, __LINE__);
    REQUIRE(pTracked != nullptr);
    memset(pTracked, 0x5a, kTracked);
    CHECK(TrackedCount(pManager) == 1);

    // A block of the case's own, with room for the link word in front, as malloc gives it.
    uint8_t * pForeign = (uint8_t *)malloc(OverflowHeaderSize() + kForeign);
    REQUIRE(pForeign != nullptr);
    // Not on any bucket's list: no realloc, nothing unlinked (Memory.cpp 0x421 path not taken).
    CHECK(Memory::ReallocTrackedAllocation(pManager, pForeign + OverflowHeaderSize(), kGrown, gszFile, __LINE__) == nullptr);
    CHECK(TrackedCount(pManager) == 1);
    // Freed all the same (free of the link word's address), the tracked list untouched.
    Memory::FreeTrackedAllocation(pManager, pForeign + OverflowHeaderSize(), gszFile, __LINE__);
    CHECK(TrackedCount(pManager) == 1);

    // The tracked block still grows and frees as one.
    uint8_t * pGrown = (uint8_t *)Memory::ReallocTrackedAllocation(pManager, pTracked, kGrown, gszFile, __LINE__);
    REQUIRE(pGrown != nullptr);
    CHECK(pGrown[0] == 0x5a);
    CHECK(pGrown[kTracked - 1] == 0x5a);
    CHECK(TrackedCount(pManager) == 1);
    Memory::FreeTrackedAllocation(pManager, pGrown, gszFile, __LINE__);
    CHECK(TrackedCount(pManager) == 0);
    Memory::FreeMemoryPool(pManager);
}
