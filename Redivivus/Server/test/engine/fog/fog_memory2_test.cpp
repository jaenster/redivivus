// Redivivus' own code, not recovered from any Blizzard binary.
//
// More of Fog's pool allocator (Memory.cpp), in pool systems of the cases' own: the slot scan past
// the first eight usage words of a 4096-slot region, the partial last word of a two-slot region,
// and the sorted region array growing and shrinking by 32 entries. Pure: no tables.
#include "Source/Fog/Memory.h"
#include "Source/Fog/Memory.data.h"
#include "Source/Fog/D2MemoryManagerStrc.h"
#include "Source/Fog/D2PoolManagerStrc.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace {

namespace Memory = Fog::Memory;

char gszFile[] = "fog_memory2_test.cpp";

const uint32_t kSlot16 = 16;
// The largest size class there is room for (pool 14, 1 << 18): 2 slots in a 512 KB region,
// as 0x80000 / 0x40000 (InitPoolSystem).
const uint32_t kBigSlot = 0x40000;

D2PoolManagerStrc * NewPoolSystem(int32_t nMaxBlockSize) {
    if (!Memory::pGlobalPoolSystem.bInit) {
        void * p = Memory::AllocClientMemory(kSlot16, gszFile, __LINE__, 0);
        Memory::FreeClientMemory(p, gszFile, __LINE__, 0);
    }
    if (Memory::pGlobalPoolSystem.nManagers >= 8 && !Memory::pGlobalPoolSystem.nFreeManagerIndex) {
        return nullptr;
    }
    D2PoolManagerStrc * pManager = nullptr;
    Memory::InitPoolSystem(&pManager, (char *)"fog test pool 2", nMaxBlockSize, 0);
    return pManager;
}

// The packed fields, read by value (doctest binds its operands by reference).
uint32_t Regions(const D2PoolManagerStrc * pManager) { return pManager->nBlocks; }
uint32_t RegionSlots(const D2PoolManagerStrc * pManager) { return pManager->nTotalBlocks; }
uint32_t Pools(const D2PoolManagerStrc * pManager) { return pManager->nPools; }

void FreeIn(D2PoolManagerStrc * pManager, void * p) {
    Memory::Free(pManager, &p, gszFile, __LINE__);
}

}  // namespace

TEST_CASE("fog: a 16-byte region scans its usage words eight at a time") {
    D2PoolManagerStrc * pManager = NewPoolSystem(kSlot16);
    REQUIRE(pManager != nullptr);
    // 0x10000 / 16 = 4096 slots, 128 usage words.
    const uint32_t nSlots = pManager->pPools[0].nBlocks;
    CHECK(nSlots == 4096u);
    const int nCount = 300;
    uint8_t * apSlots[nCount];
    for (int i = 0; i < nCount; i++) {
        apSlots[i] = (uint8_t *)Memory::Alloc(pManager, kSlot16, gszFile, __LINE__);
        REQUIRE(apSlots[i] != nullptr);
    }
    CHECK(Regions(pManager) == 1u);
    uint8_t * pBase = apSlots[0];
    // A new region gives slot 0, then each scan takes words 7 down to 0 of the first group of
    // eight: word 7 (slots 224..255) first, word 0 (slots 1..31) last.
    CHECK(apSlots[1] == pBase + 224 * 16);
    CHECK(apSlots[32] == pBase + 255 * 16);
    CHECK(apSlots[33] == pBase + 192 * 16);
    CHECK(apSlots[225] == pBase + 1 * 16);
    CHECK(apSlots[255] == pBase + 31 * 16);
    // The first group is full: the next eight words, from their top word 15 (slots 480..511).
    CHECK(apSlots[256] == pBase + 480 * 16);
    CHECK(apSlots[257] == pBase + 481 * 16);
    CHECK(apSlots[288] == pBase + 448 * 16);
    // A slot freed in the first group is the next one taken.
    FreeIn(pManager, apSlots[100]);
    uint8_t * pAgain = (uint8_t *)Memory::Alloc(pManager, kSlot16, gszFile, __LINE__);
    CHECK(pAgain == apSlots[100]);
    for (int i = 0; i < nCount; i++) {
        FreeIn(pManager, apSlots[i]);
    }
    Memory::InitMemoryManagers(pManager);
    CHECK(Regions(pManager) == 0u);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: a two-slot region fills its partial usage word") {
    D2PoolManagerStrc * pManager = NewPoolSystem(kBigSlot);
    REQUIRE(pManager != nullptr);
    REQUIRE(Pools(pManager) == 15u);
    const uint32_t nSlots = pManager->pPools[14].nBlocks;
    CHECK(nSlots == 2u);
    const uint32_t nSlotSize = pManager->pPools[14].nBlockSize;
    CHECK(nSlotSize == kBigSlot);
    uint8_t * apSlots[5];
    for (int i = 0; i < 5; i++) {
        apSlots[i] = (uint8_t *)Memory::Alloc(pManager, kBigSlot, gszFile, __LINE__);
        REQUIRE(apSlots[i] != nullptr);
        apSlots[i][0] = (uint8_t)i;
        apSlots[i][kBigSlot - 1] = (uint8_t)~i;
    }
    // Slot 1 is the second half of the same region; then a new region each two.
    CHECK(apSlots[1] == apSlots[0] + kBigSlot);
    CHECK(apSlots[3] == apSlots[2] + kBigSlot);
    CHECK(Regions(pManager) == 3u);
    bool bKept = true;
    for (int i = 0; i < 5; i++) {
        bKept = bKept && apSlots[i][0] == (uint8_t)i && apSlots[i][kBigSlot - 1] == (uint8_t)~i;
    }
    CHECK(bKept);
    // The freed second slot of a full region is taken again.
    FreeIn(pManager, apSlots[1]);
    uint8_t * pAgain = (uint8_t *)Memory::Alloc(pManager, kBigSlot, gszFile, __LINE__);
    CHECK(pAgain == apSlots[1]);
    for (int i = 0; i < 5; i++) {
        FreeIn(pManager, apSlots[i]);
    }
    Memory::InitMemoryManagers(pManager);
    CHECK(Regions(pManager) == 0u);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: the region array grows by 32 entries and shrinks when 64 are spare") {
    D2PoolManagerStrc * pManager = NewPoolSystem(kBigSlot);
    REQUIRE(pManager != nullptr);
    // 65 regions of two slots: the array grows at regions 1, 33 and 65 (sAllocPoolBlock).
    const int nCount = 130;
    uint8_t * apSlots[nCount];
    for (int i = 0; i < nCount; i++) {
        apSlots[i] = (uint8_t *)Memory::Alloc(pManager, kBigSlot, gszFile, __LINE__);
        REQUIRE(apSlots[i] != nullptr);
    }
    CHECK(Regions(pManager) == 65u);
    CHECK(RegionSlots(pManager) == 96u);
    // The array stays sorted by region address.
    bool bSorted = true;
    for (uint32_t i = 1; i < Regions(pManager); i++) {
        bSorted = bSorted && pManager->pBlocks[i - 1].pCommit < pManager->pBlocks[i].pCommit;
    }
    CHECK(bSorted);
    for (int i = 0; i < nCount; i++) {
        FreeIn(pManager, apSlots[i]);
    }
    CHECK(Regions(pManager) == 65u);
    // Giving the regions back shrinks it once, when 31 are left (31 + 64 < 96).
    Memory::InitMemoryManagers(pManager);
    CHECK(Regions(pManager) == 0u);
    CHECK(RegionSlots(pManager) == 64u);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: the server heap hook is set and read back") {
    const pfnBlizzardError pSaved = Memory::gpServerMemHeap;
    Memory::SetServerMemHeap(nullptr);
    CHECK(Memory::gpServerMemHeap == nullptr);
    Memory::SetServerMemHeap(pSaved);
    CHECK(Memory::gpServerMemHeap == pSaved);
}
