// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's pool allocator (Memory.cpp) and its data arrays (Src/DataArrays.cpp). The pool cases use a
// pool system of their own (InitPoolSystem, one of the 8 slots, given back with FreeMemoryPool),
// so the engine's pools are not touched. A pool system keeps one pool per power-of-two size class
// from 16 bytes up to its largest block size; a larger request, or any request while nPoolId is set,
// is a malloc'd block it tracks. Pure: no tables.
#include "Source/Fog/Memory.h"
#include "Source/Fog/Memory.data.h"
#include "Source/Fog/D2MemoryManagerStrc.h"
#include "Source/Fog/D2PoolManagerStrc.h"
#include "Source/Fog/D2DataArrayStrc.h"
#include "Source/Fog/Src/DataArrays.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace {

namespace Memory = Fog::Memory;
namespace DataArrays = Fog::Src::DataArrays;

char gszFile[] = "fog_memory_test.cpp";

// Request sizes: the 16-byte size class, a client block and a server block.
const uint32_t kSlot16 = 16;
const uint32_t kClientBytes = 24;
const uint32_t kServerBytes = 100;
const uint32_t kServerGrownBytes = 200;

// The global pool system is made by the first allocation; the cases' own needs it first.
void EnsureGlobalPoolSystem() {
    if (!Memory::pGlobalPoolSystem.bInit) {
        void * p = Memory::AllocClientMemory(kSlot16, gszFile, __LINE__, 0);
        Memory::FreeClientMemory(p, gszFile, __LINE__, 0);
    }
}

// A pool system of the cases' own, or null when all 8 are taken.
D2PoolManagerStrc * NewPoolSystem(int32_t nMaxBlockSize) {
    EnsureGlobalPoolSystem();
    if (Memory::pGlobalPoolSystem.nManagers >= 8 && !Memory::pGlobalPoolSystem.nFreeManagerIndex) {
        return nullptr;
    }
    D2PoolManagerStrc * pManager = nullptr;
    Memory::InitPoolSystem(&pManager, (char *)"fog test pool", nMaxBlockSize, 0);
    return pManager;
}

// The link word ahead of a tracked block: a pointer, padded to 16 bytes on 64-bit targets.
size_t OverflowHeaderSize() {
    return sizeof(void *) == 4 ? 4 : 16;
}

bool IsTracked(D2PoolManagerStrc * pManager, void * pUser) {
    uint8_t * pHeader = (uint8_t *)pUser - OverflowHeaderSize();
    for (int nBucket = 0; nBucket < 1023; ++nBucket) {
        for (uint8_t * pEntry = pManager->pOverflow[nBucket]; pEntry; pEntry = *(uint8_t **)pEntry) {
            if (pEntry == pHeader) {
                return true;
            }
        }
    }
    return false;
}

void FreeIn(D2PoolManagerStrc * pManager, void * p) {
    Memory::Free(pManager, &p, gszFile, __LINE__);
}

// The slot the k-th request takes in a fresh region of nSlots slots (nSlots a multiple of 32, at
// most 256). A new region hands out slot 0; after that sFindFreeSlotInBitmap scans the usage words
// of each group of eight from the highest down (a switch falling from the word count through to
// word 0), taking the lowest clear bit of the first word with one.
int ExpectedSlot(int k, int nSlots) {
    if (k == 0) {
        return 0;
    }
    const int nWords = nSlots / 32;
    int nLeft = k - 1;
    for (int nWord = nWords - 1; nWord > 0; nWord--) {
        if (nLeft < 32) {
            return nWord * 32 + nLeft;
        }
        nLeft -= 32;
    }
    return 1 + nLeft;
}

// The usage-bitmap bytes and the 0x18-byte header InitPoolSystem's block counts with
// (sInsertBlockIntoSortedArray): dwMemory grows by this for each pool region.
uint32_t BlockCost(const D2PoolStrc & tPool) {
    return tPool.nSize + 0x18 + ((tPool.nBlocks + 0x1f) >> 5) * 4;
}

}  // namespace

TEST_CASE("fog: a pool system has one pool per size class up to its largest block") {
    D2PoolManagerStrc * pManager = NewPoolSystem(0x1000);
    REQUIRE(pManager != nullptr);
    // 0x1000 is class 8: 16, 32, ... 4096.
    CHECK(pManager->nPools == 9u);
    // Slots per region: 64 KB for small slots, 256 slots from 256 bytes, 512 KB from 1 KB.
    const uint32_t aSlots[9] = {4096, 2048, 1024, 512, 256, 256, 512, 256, 128};
    for (int i = 0; i < 9; i++) {
        const uint32_t nBlockSize = i == 0 ? 16u : 1u << (i + 4);
        CHECK(pManager->pPools[i].nBlockSize == nBlockSize);
        CHECK((uint32_t)pManager->pPools[i].nBlocks == aSlots[i]);
        CHECK(pManager->pPools[i].nSize == nBlockSize * aSlots[i]);
    }
    CHECK(strcmp(pManager->szName, "fog test pool") == 0);
    CHECK(Memory::GetMemory(pManager) == 0u);
    CHECK(pManager->nBlocks == 0u);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: pool allocations take aligned slots of their size class in scan order") {
    D2PoolManagerStrc * pManager = NewPoolSystem(0x1000);
    REQUIRE(pManager != nullptr);

    uint8_t * pA = (uint8_t *)Memory::Alloc(pManager, 10, gszFile, __LINE__);
    uint8_t * pB = (uint8_t *)Memory::Alloc(pManager, 16, gszFile, __LINE__);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    // 4096 slots: the scan's first group is words 0-7, word 7 first (slot 224).
    CHECK(pB == pA + 224 * 16);
    CHECK(Memory::Alloc(pManager, 16, gszFile, __LINE__) == pA + 225 * 16);
    CHECK(((uintptr_t)pA & 15) == 0);
    CHECK(pManager->nBlocks == 1u);
    // One 16-byte region: 64 KB, its header and a 4096-bit usage map.
    CHECK(Memory::GetMemory(pManager) == BlockCost(pManager->pPools[0]));
    CHECK(Memory::GetMemory(pManager) == 0x10000u + 0x18u + 512u);

    // 17 bytes is the 32-byte class: a second region.
    uint8_t * pC = (uint8_t *)Memory::Alloc(pManager, 17, gszFile, __LINE__);
    REQUIRE(pC != nullptr);
    CHECK(((uintptr_t)pC & 31) == 0);
    CHECK(pManager->nBlocks == 2u);
    CHECK((pC < pA || pC >= pA + 0x10000));
    uint8_t * pD = (uint8_t *)Memory::Alloc(pManager, 32, gszFile, __LINE__);
    CHECK(pD == pC + 224 * 32);

    // A freed slot is the next one handed out.
    FreeIn(pManager, pB);
    CHECK(Memory::Alloc(pManager, 1, gszFile, __LINE__) == pB);

    // Every byte of a slot is the caller's.
    memset(pA, 0x11, kSlot16);
    memset(pB, 0x22, kSlot16);
    CHECK(pA[15] == 0x11);
    CHECK(pB[0] == 0x22);

    // Freeing null does nothing.
    FreeIn(pManager, nullptr);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: pool realloc keeps the slot when it fits and copies when it grows") {
    D2PoolManagerStrc * pManager = NewPoolSystem(0x1000);
    REQUIRE(pManager != nullptr);

    uint8_t * pA = (uint8_t *)Memory::Alloc(pManager, 16, gszFile, __LINE__);
    REQUIRE(pA != nullptr);
    for (int i = 0; i < 16; i++) {
        pA[i] = (uint8_t)(i * 3 + 1);
    }
    CHECK(Memory::ReAlloc(pManager, pA, 12, gszFile, __LINE__) == pA);
    CHECK(Memory::ReAlloc(pManager, pA, 16, gszFile, __LINE__) == pA);

    uint8_t * pGrown = (uint8_t *)Memory::ReAlloc(pManager, pA, 40, gszFile, __LINE__);
    REQUIRE(pGrown != nullptr);
    CHECK(pGrown != pA);
    CHECK(((uintptr_t)pGrown & 63) == 0);
    bool bKept = true;
    for (int i = 0; i < 16; i++) {
        bKept = bKept && pGrown[i] == (uint8_t)(i * 3 + 1);
    }
    CHECK(bKept);
    // The old slot was freed.
    CHECK((pManager->pPools[0].pBlocks->pUsage[0] & 1u) == 0);
    CHECK(pManager->pPools[0].pBlocks->nBlocks == 0u);

    // Realloc of null allocates.
    void * pNew = Memory::ReAlloc(pManager, nullptr, 20, gszFile, __LINE__);
    CHECK(pNew != nullptr);
    CHECK(((uintptr_t)pNew & 31) == 0);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: requests past the largest class are tracked blocks") {
    D2PoolManagerStrc * pManager = NewPoolSystem(0x1000);
    REQUIRE(pManager != nullptr);

    uint8_t * pBig = (uint8_t *)Memory::Alloc(pManager, 0x2000, gszFile, __LINE__);
    REQUIRE(pBig != nullptr);
    CHECK(IsTracked(pManager, pBig));
    CHECK(pManager->nBlocks == 0u);
    CHECK(Memory::GetMemory(pManager) == 0u);
    for (int i = 0; i < 0x2000; i++) {
        pBig[i] = (uint8_t)(i ^ (i >> 8));
    }

    uint8_t * pBigger = (uint8_t *)Memory::ReAlloc(pManager, pBig, 0x5000, gszFile, __LINE__);
    REQUIRE(pBigger != nullptr);
    CHECK(IsTracked(pManager, pBigger));
    bool bKept = true;
    for (int i = 0; i < 0x2000; i++) {
        bKept = bKept && pBigger[i] == (uint8_t)(i ^ (i >> 8));
    }
    CHECK(bKept);
    pBigger[0x4fff] = 1;

    FreeIn(pManager, pBigger);
    CHECK(!IsTracked(pManager, pBigger));

    // With a pool id set, every request is tracked, even a small one.
    Memory::SetPoolIdForMemoryManager(pManager, 7);
    CHECK(pManager->nPoolId == 7);
    void * pSmall = Memory::Alloc(pManager, 8, gszFile, __LINE__);
    CHECK(IsTracked(pManager, pSmall));
    CHECK(pManager->nBlocks == 0u);
    Memory::SetPoolIdForMemoryManager(pManager, 0);
    // FreeMemoryPool frees the tracked block left over.
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: a full region chains a new one and a freed slot in a full region is reused first") {
    D2PoolManagerStrc * pManager = NewPoolSystem(0x1000);
    REQUIRE(pManager != nullptr);

    // 4096-byte slots, 128 per region: 257 requests fill two regions and start a third.
    const int nCount = 257;
    uint8_t * apSlots[nCount];
    for (int i = 0; i < nCount; i++) {
        apSlots[i] = (uint8_t *)Memory::Alloc(pManager, 0x1000, gszFile, __LINE__);
        REQUIRE(apSlots[i] != nullptr);
        apSlots[i][0] = (uint8_t)i;
        apSlots[i][0xfff] = (uint8_t)~i;
    }
    CHECK(pManager->nBlocks == 3u);
    CHECK(Memory::GetMemory(pManager) == 3 * BlockCost(pManager->pPools[8]));
    for (int i = 1; i < 128; i++) {
        CHECK(apSlots[i] == apSlots[0] + ExpectedSlot(i, 128) * 0x1000);
        CHECK(apSlots[128 + i] == apSlots[128] + ExpectedSlot(i, 128) * 0x1000);
    }
    CHECK(apSlots[1] == apSlots[0] + 96 * 0x1000);
    CHECK(apSlots[127] == apSlots[0] + 31 * 0x1000);
    bool bKept = true;
    for (int i = 0; i < nCount; i++) {
        bKept = bKept && apSlots[i][0] == (uint8_t)i && apSlots[i][0xfff] == (uint8_t)~i;
    }
    CHECK(bKept);

    // A slot of the first region, behind a full one: it moves to the head and is taken next.
    FreeIn(pManager, apSlots[5]);
    uint8_t * pReused = (uint8_t *)Memory::Alloc(pManager, 0x1000, gszFile, __LINE__);
    CHECK(pReused == apSlots[5]);
    // Full again: the next request goes to the third region.
    uint8_t * pNext = (uint8_t *)Memory::Alloc(pManager, 0x1000, gszFile, __LINE__);
    CHECK(pNext == apSlots[256] + 96 * 0x1000);

    for (int i = 0; i < nCount; i++) {
        FreeIn(pManager, apSlots[i]);
    }
    FreeIn(pManager, pNext);
    CHECK(pManager->nBlocks == 3u);
    // The empty regions go back.
    Memory::InitMemoryManagers(pManager);
    CHECK(pManager->nBlocks == 0u);
    CHECK(pManager->pPools[8].pBlocks == nullptr);
    Memory::FreeMemoryPool(pManager);
}

// sRemoveBlockFromSortedArray subtracts sizeof(D2PoolBlockStrc) where sInsertBlockIntoSortedArray
// added the literal 0x18. They agree on i686 (0x18); on a 64-bit target the packed header is 0x2c,
// so every region given back takes 20 more bytes off dwMemory than it added, and GetMemory wraps
// below zero.
TEST_CASE("fog: giving back every region returns the memory count to zero" * doctest::may_fail()) {
    D2PoolManagerStrc * pManager = NewPoolSystem(0x1000);
    REQUIRE(pManager != nullptr);
    void * p = Memory::Alloc(pManager, 64, gszFile, __LINE__);
    CHECK(Memory::GetMemory(pManager) == BlockCost(pManager->pPools[2]));
    FreeIn(pManager, p);
    Memory::InitMemoryManagers(pManager);
    CHECK(pManager->nBlocks == 0u);
    CHECK(Memory::GetMemory(pManager) == 0u);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: client memory allocates, grows and frees through the global pool system") {
    uint8_t * p = (uint8_t *)Memory::AllocClientMemory(kClientBytes, gszFile, __LINE__, 0);
    REQUIRE(p != nullptr);
    for (uint32_t i = 0; i < kClientBytes; i++) {
        p[i] = (uint8_t)(0x40 + i);
    }
    uint8_t * pGrown = (uint8_t *)Memory::ReAllocClientMemory(p, 300, gszFile, __LINE__, 0);
    REQUIRE(pGrown != nullptr);
    bool bKept = true;
    for (uint32_t i = 0; i < kClientBytes; i++) {
        bKept = bKept && pGrown[i] == (uint8_t)(0x40 + i);
    }
    CHECK(bKept);
    CHECK(Memory::FreeClientMemory(pGrown, gszFile, __LINE__, 0) == 1);
}

TEST_CASE("fog: server memory uses the pool system given") {
    D2PoolManagerStrc * pManager = NewPoolSystem(0x1000);
    REQUIRE(pManager != nullptr);
    // gpServerMemHeap is non-null from the start (1), so the given pool system is used.
    REQUIRE(Memory::gpServerMemHeap != nullptr);
    uint8_t * p = (uint8_t *)Memory::AllocServerMemory(pManager, kServerBytes, gszFile, __LINE__, 0);
    REQUIRE(p != nullptr);
    CHECK(pManager->nBlocks == 1u);
    CHECK(p == (uint8_t *)pManager->pPools[3].pBlocks->pCommit);
    memset(p, 0x6b, kServerBytes);
    uint8_t * pGrown = (uint8_t *)Memory::ReAllocServerMemory(pManager, p, kServerGrownBytes, gszFile, __LINE__, 0);
    REQUIRE(pGrown != nullptr);
    CHECK(pGrown[0] == 0x6b);
    CHECK(pGrown[99] == 0x6b);
    CHECK(pManager->nBlocks == 2u);
    CHECK(Memory::FreeServerMemory(pManager, pGrown, gszFile, __LINE__, 0) == 1);
    CHECK(pManager->pPools[4].pBlocks->nBlocks == 0u);
    Memory::FreeMemoryPool(pManager);
}

TEST_CASE("fog: first free bit") {
    CHECK(Memory::FindFirstFreeBit(0) == 0);
    CHECK(Memory::FindFirstFreeBit(1) == 1);
    CHECK(Memory::FindFirstFreeBit(0x7fffffffu) == 31);
    CHECK(Memory::FindFirstFreeBit(0xfffffeffu) == 8);
    CHECK(Memory::FindFirstFreeBit(0x0000ffffu) == 16);
}

TEST_CASE("fog: a data array hands out handles of slot index and a wrapping id") {
    D2DataArrayStrc * pArray = DataArrays::CreateDataArray((char *)"fog test array", 4, 12);
    REQUIRE(pArray != nullptr);
    CHECK(strcmp(pArray->szName, "fog test array") == 0);
    CHECK(pArray->numObjects == 4);
    CHECK(pArray->nObjectSize == 12);
    CHECK(pArray->pData == (uint8_t *)(pArray + 1));
    CHECK(pArray->bInitialized == 0);
    DataArrays::CloseDataArray(pArray);
    CHECK(pArray->bInitialized == 1);
    CHECK(pArray->nHighestUsedIndex == -1);
    CHECK(pArray->nUsedCount == 0);

    // Ids start at 0x8000; the handle is the slot index in the high word.
    const uint32_t nFirst = DataArrays::GetMissileField(pArray);
    const uint32_t nSecond = DataArrays::GetMissileField(pArray);
    CHECK(nFirst == 0x00008000u);
    CHECK(nSecond == 0x00018001u);
    CHECK(pArray->nUsedCount == 2);
    CHECK(pArray->nHighestUsedIndex == 1);

    short * pEntry = DataArrays::GetDataArrayEntry(pArray, (int)nSecond);
    CHECK(pEntry == (short *)(pArray->pData + 12));
    CHECK((uint16_t)*pEntry == 0x8001);
    // Id 0 in the handle matches any id; a wrong id or an empty slot finds nothing.
    CHECK(DataArrays::GetDataArrayEntry(pArray, 0x00010000) == pEntry);
    CHECK(DataArrays::GetDataArrayEntry(pArray, 0x00018002) == nullptr);
    CHECK(DataArrays::GetDataArrayEntry(pArray, 0x00020000) == nullptr);
    CHECK(DataArrays::GetDataArrayEntry(pArray, -1) == nullptr);
    CHECK(DataArrays::GetDataArrayEntryOrHalt(pArray, (int)nFirst) == (short *)pArray->pData);

    // Freeing the last slot lowers the highest index; a freed slot is reused first.
    DataArrays::ArrayFreeAtIndex(pArray, (int)nSecond);
    CHECK(pArray->nUsedCount == 1);
    CHECK(pArray->nHighestUsedIndex == 0);
    CHECK(DataArrays::GetDataArrayEntry(pArray, (int)nSecond) == nullptr);
    DataArrays::ArrayFreeAtIndex(pArray, (int)nFirst);
    CHECK(pArray->nHighestUsedIndex == -1);
    CHECK(pArray->nNextFreeIndex == 0);
    CHECK(DataArrays::GetMissileField(pArray) == 0x00008002u);

    // Full: -1.
    DataArrays::GetMissileField(pArray);
    DataArrays::GetMissileField(pArray);
    const uint32_t nLast = DataArrays::GetMissileField(pArray);
    CHECK(nLast == 0x00038005u);
    CHECK(DataArrays::GetMissileField(pArray) == 0xffffffffu);

    // Freeing a middle slot leaves the highest index; the scan restarts there.
    DataArrays::ArrayFreeAtIndex(pArray, 0x00010000);
    CHECK(pArray->nHighestUsedIndex == 3);
    CHECK(pArray->nNextFreeIndex == 1);
    // The id after 0xffff is 0x8000 again, never 0.
    pArray->nMagic = -1;
    CHECK(DataArrays::GetMissileField(pArray) == 0x0001ffffu);
    CHECK((uint16_t)pArray->nMagic == 0x8000);

    // InitDataArray empties it.
    DataArrays::InitDataArray(pArray);
    CHECK(pArray->nUsedCount == 0);
    CHECK(DataArrays::GetDataArrayEntry(pArray, 0x00010000) == nullptr);
    DataArrays::FreeWeatherPointer(pArray);
}

TEST_CASE("fog: the curve fill blends a straight line and a power curve") {
    // fParam percent of min(i * offset/100 * max / (n-1), max), plus the rest of
    // (i / (n-1))^(100/offset) * max, truncated.
    uint32_t aDwords[5];
    DataArrays::FillArrayWithRandomInts(100, aDwords, 100.0, 4, 5, 100);
    CHECK(aDwords[0] == 0u);
    CHECK(aDwords[1] == 25u);
    CHECK(aDwords[2] == 50u);
    CHECK(aDwords[3] == 75u);
    CHECK(aDwords[4] == 100u);

    // Offset 200: the line reaches the maximum half way and stays there.
    uint16_t aWords[5];
    DataArrays::FillArrayWithRandomInts(200, (uint32_t *)aWords, 100.0, 2, 5, 100);
    CHECK(aWords[0] == 0);
    CHECK(aWords[1] == 50);
    CHECK(aWords[2] == 100);
    CHECK(aWords[3] == 100);
    CHECK(aWords[4] == 100);

    // fParam 0, offset 50: the square curve, 100 * (i/4)^2.
    uint8_t aBytes[8];
    memset(aBytes, 0xee, sizeof(aBytes));
    DataArrays::FillArrayWithRandomInts(50, (uint32_t *)aBytes, 0.0, 1, 5, 100);
    CHECK(aBytes[0] == 0);
    CHECK(aBytes[1] == 6);
    CHECK(aBytes[2] == 25);
    CHECK(aBytes[3] == 56);
    CHECK(aBytes[4] == 100);
    CHECK(aBytes[5] == 0xee);

    // Half and half: (25 + 6.25) / 2 at i = 1 of the 50 / 100 blend.
    DataArrays::FillArrayWithRandomInts(100, aDwords, 50.0, 4, 5, 100);
    CHECK(aDwords[1] == 25u);  // (25 * 50 + 25 * 50) / 100: offset 100 makes the curve a line
    DataArrays::FillArrayWithRandomInts(50, aDwords, 50.0, 4, 5, 100);
    CHECK(aDwords[1] == 9u);   // (12.5 * 50 + 6.25 * 50) / 100 = 9.375
    CHECK(aDwords[4] == 75u);  // (50 * 50 + 100 * 50) / 100
}
