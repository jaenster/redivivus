// Fog's pool allocator (Source/Fog/Memory.cpp) on a 64-bit target, run on the Win32Posix kernel.
//
//   ninja -C <modern build> d2_fogmem_test && <modern build>/d2_fogmem_test
//
// Fog hands out small blocks from pool regions and anything larger from malloc ("tracked"
// blocks on the overflow lists). ReAlloc and Free tell the two apart by finding the pool block
// with the highest base at or below the address and asking whether the slot quotient
// (address - base) / slot size is below the pool's slot count. On a 64-bit target a tracked block
// can lie so far above a pool region that the quotient does not fit 32 bits: truncated, it can
// name a slot of the pool, and the malloc'd block is then handled as a pool slot (a stray
// bitmap read, a short copy, a lost block). The escape key at the main menu reloads the excel
// tables, whose link arrays grow by ReAlloc, and crashed this way on arm64 macOS.
//
// The test reads one pool region as 1-byte slots based exactly 2^32 bytes below a tracked block,
// so the truncated quotient names slot 0 (in use), and checks that ReAlloc and Free still treat
// the block as tracked: ReAlloc keeps all its bytes, Free leaves the pool slot alone. Exits nonzero when a check fails.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Source/Fog/Memory.h"
#include "Source/Fog/D2MemoryManagerStrc.h"
#include "Source/Fog/Src/ErrorManager.h"
#include "Source/Storm/Source/SSTR.h"

namespace Fog::Memory {
extern D2MemoryManagerStrc pGlobalPoolSystem;
}  // namespace Fog::Memory

// Memory.cpp's few neighbours, reduced to what it asks of them.
namespace Fog::BitBuffer {
uint32_t gadwBitMasks[32];
uint32_t gadwInvBitMasks[32];
}  // namespace Fog::BitBuffer

namespace Fog::Src::ErrorManager {
void * __stdcall GetInstructionPointer() { return nullptr; }
void UnrecoverableInternalErrorHalt(char * szMessage, void * nAddress, int32_t nLine) {
    fprintf(stderr, "FAIL: Fog halted at line 0x%x\n", nLine);
    exit(2);
}
void ErrorHandler(eFOG_ErrorType eErrorType, char * szFile, int32_t nLine, char * szReasonFormat, ...) {
    fprintf(stderr, "FAIL: Fog error %u at line %d: %s\n", eErrorType, nLine, szReasonFormat);
    exit(2);
}
}  // namespace Fog::Src::ErrorManager

namespace Storm::Source::SSTR {
uint32_t __stdcall SStrCopy(char * szBufferOutput, char * szBufferInput, int32_t nBufferOutputLength) {
    snprintf(szBufferOutput, (size_t)nBufferOutputLength, "%s", szBufferInput);
    return (uint32_t)strlen(szBufferOutput);
}
}  // namespace Storm::Source::SSTR

using namespace Fog::Memory;

namespace {

int g_nChecks = 0;
int g_nFailures = 0;

void Check(bool bOk, const char* szWhat, int nLine) {
    ++g_nChecks;
    if (!bOk && ++g_nFailures <= 20) {
        fprintf(stderr, "FAIL line %d: %s\n", nLine, szWhat);
    }
}
#define CHECK(x) Check((x), #x, __LINE__)

char g_szFile[] = "FogMemoryTest.cpp";

bool IsTracked(D2PoolManagerStrc* pManager, void* pUser) {
    // The overflow header ahead of the user's bytes: 16 bytes, aligned, on a 64-bit target.
    uint8_t* pHeader = (uint8_t*)pUser - 16;
    for (int nBucket = 0; nBucket < 1023; ++nBucket) {
        for (uint8_t* pEntry = pManager->pOverflow[nBucket]; pEntry; pEntry = *(uint8_t**)pEntry) {
            if (pEntry == pHeader) {
                return true;
            }
        }
    }
    return false;
}

// A tracked block far above a pool region whose slot quotient truncates to slot 0.
void TestTrackedBlockAboveTruncatedSlot() {
    for (uint32_t i = 0; i < 32; ++i) {
        Fog::BitBuffer::gadwBitMasks[i] = 1u << i;
        Fog::BitBuffer::gadwInvBitMasks[i] = ~(1u << i);
    }

    D2PoolManagerStrc* pManager = nullptr;
    InitPoolSystem(nullptr, (char*)"Global Pool System", 0x40000, 0x8000);
    InitPoolSystem(&pManager, (char*)"FogMemoryTest", 0x40000, 0x8000);
    CHECK(pManager != nullptr);
    if (!pManager) {
        return;
    }

    // Slot 0 of the 16-byte pool: the manager's only pool region.
    void* pSlot = Alloc(pManager, 0x10, g_szFile, __LINE__);
    CHECK(pSlot != nullptr);
    CHECK(pManager->nBlocks == 1);
    D2PoolBlockStrc* pBlock = pManager->pBlocks[0].pBlock;
    CHECK(pBlock->pCommit == (BYTE*)pSlot);
    const int nBlockSize = (int)pBlock->pPool->nBlockSize;
    CHECK(nBlockSize == 0x10);

    // A tracked block, malloc'd. Larger than a slot, so a short copy shows.
    const int nOldSize = 0x40;
    const int nNewSize = 0x80;
    uint8_t* pTracked = (uint8_t*)PoolAllocOverflowBlock(pManager, nOldSize, g_szFile, __LINE__);
    CHECK(pTracked != nullptr);
    CHECK(IsTracked(pManager, pTracked));
    for (int i = 0; i < nOldSize; ++i) {
        pTracked[i] = (uint8_t)(i * 7 + 1);
    }

    // The region read as one of 1-byte slots whose base lies 2^32 bytes below the tracked
    // block: the slot quotient is 2^32, which a 32-bit index reads as slot 0 (in use). 1-byte
    // slots keep the distance at 4 GB, below every heap address of arm64 macOS (which maps
    // nothing under 4 GB), so there the case does not depend on where malloc puts the block.
#if UINTPTR_MAX <= 0xffffffffu
    printf("skip: a 32-bit address cannot lie 2^32 bytes above another\n");
    return;
#else
    const uintptr_t nDistance = (uintptr_t)1 << 32;
    if ((uintptr_t)pTracked <= nDistance) {
        // A heap under 4 GB (a non-PIE Linux executable's) cannot truncate this way.
        printf("skip: tracked block at %p lies below 4 GB\n", (void*)pTracked);
        return;
    }
    BYTE* pRealCommit = pBlock->pCommit;
    D2PoolStrc* pPool = pBlock->pPool;
    pPool->nBlockSize = 1;
    pBlock->pCommit = (BYTE*)((uintptr_t)pTracked - nDistance);
    pManager->pBlocks[0].pCommit = pBlock->pCommit;

    uint8_t* pGrown = (uint8_t*)ReAlloc(pManager, pTracked, nNewSize, g_szFile, __LINE__);
    CHECK(pGrown != nullptr);
    CHECK(IsTracked(pManager, pGrown));
    bool bKept = true;
    for (int i = 0; i < nOldSize; ++i) {
        bKept = bKept && pGrown[i] == (uint8_t)(i * 7 + 1);
    }
    CHECK(bKept);
    CHECK(pBlock->nBlocks == 1);
    CHECK((pBlock->pUsageTable[0] & 1) != 0);

    // The same guard on the way out.
    pBlock->pCommit = (BYTE*)((uintptr_t)pGrown - nDistance);
    pManager->pBlocks[0].pCommit = pBlock->pCommit;
    void* pFree = pGrown;
    Free(pManager, &pFree, g_szFile, __LINE__);
    CHECK(!IsTracked(pManager, pGrown));
    CHECK(pBlock->nBlocks == 1);
    CHECK((pBlock->pUsageTable[0] & 1) != 0);

    pPool->nBlockSize = (uint32_t)nBlockSize;
    pBlock->pCommit = pRealCommit;
    pManager->pBlocks[0].pCommit = pRealCommit;
    Free(pManager, &pSlot, g_szFile, __LINE__);
    CHECK(pBlock->nBlocks == 0);
#endif
}

}  // namespace

int main() {
#if REDIVIVUS_SANITIZE_MALLOC
    // Every Fog block comes from malloc in this build (Memory.cpp): there is no pool region.
    printf("skipped: REDIVIVUS_SANITIZE_MALLOC build\n");
    return 0;
#endif
    TestTrackedBlockAboveTruncatedSlot();
    printf("%d checks, %d failures\n", g_nChecks, g_nFailures);
    return g_nFailures ? 1 : 0;
}

#endif
