// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's heap (SMEM.CPP) through its public calls: created heaps (alloc, free, realloc in place
// and moved, the zero and in-place-only flags, large blocks), the block and heap walkers, the
// named heaps SMemAlloc makes per caller, the debug signature and fill flags, and the dump. Each
// case destroys the heaps it creates and puts the debug flags back to off. No tables.
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/Source/SReg.h"
#include "Source/D2Client/D2Hell/Src/Archive.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SSTR.h"
#include "Source/Storm/WindowHandle.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

namespace stormfog4 {

namespace M = Storm::Source::SMem;

// Error codes Storm's Warning sets (SMEM.CPP; 1.14d 0041b0xx guard clauses).
const uint32_t kErrNullBlock = 0x85100081;
const uint32_t kErrBadSignature = 0x8510007c;
const uint32_t kErrBadParameter = 0x57;

// SMemSetDebugFlags bits: 1 debug memory (block signature), 4 protect memory (large blocks on
// their own pages), 8 fill (0xee on alloc, 0xdd on free).
const uint32_t kDebugMemory = 1;
const uint32_t kProtectMemory = 4;
const uint32_t kFill = 8;

// The flags SMemInitialize starts with: "Debug Memory" and "Protect Memory" under HKCU
// "...\Internal" (SMEM.CPP, read once at init), fill off. A Windows profile may have Debug Memory
// set (a debug block is 2 bytes longer), so cases that look at the layout force it off.
uint32_t InitialDebugFlags() {
    int32_t nDebug = 0, nProtect = 0;
    char szKey[] = "Internal";
    char szDebug[] = "Debug Memory";
    char szProtect[] = "Protect Memory";
    Storm::Source::SReg::SRegLoadValue(szKey, szDebug, 0, &nDebug);
    Storm::Source::SReg::SRegLoadValue(szKey, szProtect, 0, &nProtect);
    return (nDebug ? kDebugMemory : 0) | (nProtect ? kProtectMemory : 0);
}

// Sets debug flags 1, 4 and 8 for a case and puts the initial ones back at the end.
struct DebugFlags {
    explicit DebugFlags(uint32_t dwFlags) { M::SMemSetDebugFlags(dwFlags, 1 | 4 | 8); }
    ~DebugFlags() { M::SMemSetDebugFlags(InitialDebugFlags(), 1 | 4 | 8); }
};

struct Heap {
    HSHEAP h;
    explicit Heap(uint32_t nMaxSize = 0x1000) : h(M::SMemHeapCreate(0, nMaxSize, 0)) {}
    ~Heap() {
        if (h) {
            M::SMemHeapDestroy(h);
        }
    }
    uint8_t * Alloc(uint32_t n, uint32_t dwFlags = 0) { return (uint8_t *)M::SMemHeapAlloc(h, dwFlags, n); }
};

bool FindHeap(HSHEAP h, SMemHeapDetailsStrc * pDetails) {
    HSHEAP nCur = 0;
    for (int i = 0; i < 100000; i++) {
        memset(pDetails, 0, sizeof(*pDetails));
        pDetails->dwSize = sizeof(*pDetails);
        HSHEAP nNext = 0;
        if (!M::SMemFindNextHeap(nCur, &nNext, pDetails)) {
            return false;
        }
        if (nNext == h) {
            return true;
        }
        nCur = nNext;
    }
    return false;
}

struct Block {
    uint8_t * p;
    SMemBlockDetailsStrc t;
};

std::vector<Block> WalkBlocks(HSHEAP h) {
    std::vector<Block> a;
    uint8_t * pPrev = nullptr;
    for (int i = 0; i < 10000; i++) {
        Block b;
        memset(&b.t, 0xcc, sizeof(b.t));
        b.t.dwSize = sizeof(b.t);
        b.p = nullptr;
        if (!M::SMemFindNextBlock(h, pPrev, &b.p, (int *)&b.t)) {
            break;
        }
        a.push_back(b);
        pPrev = b.p;
    }
    return a;
}

bool AllBytes(const uint8_t * p, uint32_t n, uint8_t by) {
    for (uint32_t i = 0; i < n; i++) {
        if (p[i] != by) {
            return false;
        }
    }
    return true;
}

std::vector<std::string> gaDumpLines;
void __stdcall CollectDumpLine(void *, char * szLine) { gaDumpLines.push_back(szLine); }

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: SMemHeapCreate refuses a reserved argument and rounds the size to pages") {
    Storm::Source::SErr::SErrSetLastError(0);
    CHECK(M::SMemHeapCreate(1, 0x1000, 0) == 0u);
    CHECK(Storm::WindowHandle::SErrGetLastError() == kErrBadParameter);

    // Created heap ids count up from 0x80000000 (SMemHeapCreate 0041b8b0); named heaps are below.
    Heap tHeap(0x1801);
    REQUIRE(tHeap.h >= 0x80000000u);
    SMemHeapDetailsStrc t;
    REQUIRE(FindHeap(tHeap.h, &t));
    CHECK(t.hHeap == tHeap.h);
    CHECK(t.szFilename[0] == '\0');
    CHECK(t.nLineNumber == 0);
    // 0x1801 rounds up to two pages committed of a 0x10000 reservation (AllocateHeap's arguments).
    CHECK(t.dwCommittedBytes == 0x2000u);
    CHECK(t.dwReservedBytes == 0x10000u);
    CHECK(t.dwMaximumSize == 0x7fffffffu);
    CHECK(t.nAllocatedBlocks == 0u);

    // A size below one page is one page; the next heap gets the next id.
    Heap tSmall(1);
    REQUIRE(FindHeap(tSmall.h, &t));
    CHECK(t.dwCommittedBytes == 0x1000u);
    CHECK(tSmall.h != tHeap.h);

    // Destroyed, it is gone from the walk and a second destroy finds nothing.
    const HSHEAP h = tSmall.h;
    CHECK(M::SMemHeapDestroy(h) == 1);
    tSmall.h = 0;
    CHECK(!FindHeap(h, &t));
    CHECK(M::SMemHeapDestroy(h) == 0);

    // The walker checks its record size.
    HSHEAP nNext = 0;
    t.dwSize = 4;
    CHECK(M::SMemFindNextHeap(0, &nNext, &t) == 0);
    CHECK(M::SMemFindNextHeap(0, nullptr, &t) == 0);
}

TEST_CASE("storm: SMemHeapAlloc sizes, zeroes and frees blocks and knows their heap") {
    DebugFlags tPlain(0);
    Heap tHeap;
    Heap tOther;
    REQUIRE(tHeap.h);
    uint8_t * p = tHeap.Alloc(100, 8);
    REQUIRE(p != nullptr);
    // Flag 8 zeroes the block.
    CHECK(AllBytes(p, 100, 0));
    memset(p, 0x5a, 100);
    CHECK(M::SMemHeapSize(tHeap.h, 0, p) == 100);
    CHECK(M::SMemGetSize(p, nullptr, 0) == 100);
    CHECK(M::SMemGetHeapByPtr(p) == tHeap.h);
    // Data starts on 4 bytes: blocks are multiples of 8 with an 8-byte header, and the first one
    // follows the heap's name, which AllocateHeap rounds up to 4 (so on 32-bit it can sit at 4
    // modulo 8).
    CHECK(((uintptr_t)p & 3) == 0);
    // Another heap's id is refused by the heap calls.
    CHECK(M::SMemHeapSize(tOther.h, 0, p) == -1);
    CHECK(M::SMemHeapFree(tOther.h, 0, p) == 0);

    uint8_t * q = tHeap.Alloc(1);
    REQUIRE(q != nullptr);
    CHECK(q != p);
    CHECK(M::SMemHeapSize(tHeap.h, 0, q) == 1);

    SMemHeapDetailsStrc t;
    REQUIRE(FindHeap(tHeap.h, &t));
    CHECK(t.nAllocatedBlocks == 2u);
    CHECK(t.dwAllocatedBytes == 101u);

    CHECK(M::SMemHeapFree(tHeap.h, 0, p) == 1);
    // A freed block is refused: its free-list link is stored over the 0x6f6d signature word
    // (FreeHeapBlock), so the check fails on the signature before the free flag.
    Storm::Source::SErr::SErrSetLastError(0);
    CHECK(M::SMemHeapFree(tHeap.h, 0, p) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == kErrBadSignature);
    CHECK(M::SMemGetSize(p, nullptr, 0) == -1);
    CHECK(M::SMemGetHeapByPtr(p) == 0u);
    REQUIRE(FindHeap(tHeap.h, &t));
    CHECK(t.nAllocatedBlocks == 1u);
    CHECK(t.dwAllocatedBytes == 1u);

    // A null pointer and a pointer with no block signature.
    CHECK(M::SMemHeapFree(tHeap.h, 0, nullptr) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == kErrNullBlock);
    uint8_t aNotABlock[32] = {};
    CHECK(M::SMemHeapFree(tHeap.h, 0, aNotABlock + 16) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == kErrBadSignature);
    CHECK(M::SMemHeapSize(tHeap.h, 0, aNotABlock + 16) == -1);

    // The freed slot is handed out again for the same size.
    uint8_t * r = tHeap.Alloc(100);
    CHECK(r == p);
    CHECK(M::SMemHeapFree(tHeap.h, 0, r) == 1);
    CHECK(M::SMemHeapFree(tHeap.h, 0, q) == 1);
    REQUIRE(FindHeap(tHeap.h, &t));
    CHECK(t.nAllocatedBlocks == 0u);
}

TEST_CASE("storm: SMemFindNextBlock walks a heap's blocks with their sizes and state") {
    DebugFlags tPlain(0);
    Heap tHeap;
    uint8_t * a = tHeap.Alloc(16);
    uint8_t * b = tHeap.Alloc(40);
    uint8_t * c = tHeap.Alloc(3);
    REQUIRE((a && b && c));
    // The middle one freed stays in the walk as a free block.
    CHECK(M::SMemHeapFree(tHeap.h, 0, b) == 1);
    std::vector<Block> aBlocks = WalkBlocks(tHeap.h);
    REQUIRE(aBlocks.size() == 3u);
    CHECK(aBlocks[0].p == a);
    CHECK(aBlocks[0].t.pBlock == a);
    CHECK(aBlocks[0].t.bAllocated == 1);
    CHECK(aBlocks[0].t.bValid == 1);
    // A block of n bytes is n + 8 rounded up to 8: the data size is n, the overhead the rest.
    CHECK(aBlocks[0].t.nBlockSize == 16);
    CHECK(aBlocks[0].t.nOverhead == 8);
    CHECK(aBlocks[1].p == b);
    CHECK(aBlocks[1].t.bAllocated == 0);
    CHECK(aBlocks[1].t.bValid == 0);
    CHECK(aBlocks[1].t.nBlockSize + aBlocks[1].t.nOverhead == 48);
    CHECK(aBlocks[2].p == c);
    CHECK(aBlocks[2].t.nBlockSize == 3);
    CHECK(aBlocks[2].t.nOverhead == 13);
    CHECK(M::SMemHeapFree(tHeap.h, 0, a) == 1);
    CHECK(M::SMemHeapFree(tHeap.h, 0, c) == 1);
    // All freed, the heap is empty again.
    CHECK(WalkBlocks(tHeap.h).empty());

    // Bad arguments.
    uint8_t * pOut = nullptr;
    SMemBlockDetailsStrc t;
    t.dwSize = 4;
    CHECK(M::SMemFindNextBlock(tHeap.h, nullptr, &pOut, (int *)&t) == 0);
    t.dwSize = sizeof(t);
    CHECK(M::SMemFindNextBlock(0, nullptr, &pOut, (int *)&t) == 0);
    // A heap id nothing has.
    CHECK(M::SMemFindNextBlock(0x7ffffff0u, nullptr, &pOut, (int *)&t) == 0);
    CHECK(pOut == nullptr);
}

TEST_CASE("storm: SMemHeapReAlloc shrinks and grows in place and moves when it must") {
    Heap tHeap;
    uint8_t * p = tHeap.Alloc(64);
    REQUIRE(p);
    for (int i = 0; i < 64; i++) {
        p[i] = (uint8_t)i;
    }
    // Shrinking keeps the block.
    uint8_t * q = (uint8_t *)M::SMemHeapReAlloc(tHeap.h, 0, (uint32_t *)p, 20);
    CHECK(q == p);
    CHECK(M::SMemHeapSize(tHeap.h, 0, q) == 20);
    CHECK(q[19] == 19);
    // The last block grows in place at the write cursor, the new bytes zeroed with flag 8.
    q = (uint8_t *)M::SMemHeapReAlloc(tHeap.h, 8, (uint32_t *)q, 200);
    CHECK(q == p);
    CHECK(M::SMemHeapSize(tHeap.h, 0, q) == 200);
    CHECK(q[0] == 0);
    CHECK(q[19] == 19);
    CHECK(AllBytes(q + 20, 180, 0));

    // A block with a neighbour after it: in-place-only (0x10) fails and leaves it alone.
    uint8_t * pNext = tHeap.Alloc(8);
    REQUIRE(pNext);
    CHECK(M::SMemHeapReAlloc(tHeap.h, 0x10, (uint32_t *)q, 400) == nullptr);
    CHECK(M::SMemHeapSize(tHeap.h, 0, q) == 200);
    // Without it the block moves and keeps its bytes.
    uint8_t * r = (uint8_t *)M::SMemHeapReAlloc(tHeap.h, 0, (uint32_t *)q, 400);
    REQUIRE(r != nullptr);
    CHECK(r != q);
    CHECK(r[19] == 19);
    CHECK(M::SMemHeapSize(tHeap.h, 0, r) == 400);
    CHECK(M::SMemGetSize(q, nullptr, 0) == -1);

    // A small request takes the moved block's old space.
    uint8_t * s = tHeap.Alloc(8);
    REQUIRE(s);
    CHECK(M::SMemHeapFree(tHeap.h, 0, pNext) == 1);
    // A null block is an allocation; another heap's block is refused.
    uint8_t * t = (uint8_t *)M::SMemHeapReAlloc(tHeap.h, 8, nullptr, 24);
    REQUIRE(t);
    CHECK(AllBytes(t, 24, 0));
    Heap tOther;
    CHECK(M::SMemHeapReAlloc(tOther.h, 0, (uint32_t *)t, 30) == nullptr);
    CHECK(M::SMemHeapSize(tHeap.h, 0, t) == 24);
    CHECK(M::SMemHeapFree(tHeap.h, 0, t) == 1);
    CHECK(M::SMemHeapFree(tHeap.h, 0, s) == 1);
    CHECK(M::SMemHeapFree(tHeap.h, 0, r) == 1);
}

TEST_CASE("storm: a block grows in place over free neighbours and the bins are recombined") {
    Heap tHeap;
    uint8_t * a = tHeap.Alloc(24);
    uint8_t * b = tHeap.Alloc(24);
    uint8_t * c = tHeap.Alloc(24);
    uint8_t * d = tHeap.Alloc(24);
    REQUIRE((a && b && c && d));
    memset(a, 0x11, 24);
    // b and c freed: a can take both (32 + 32 bytes) without moving.
    CHECK(M::SMemHeapFree(tHeap.h, 0, b) == 1);
    CHECK(M::SMemHeapFree(tHeap.h, 0, c) == 1);
    uint8_t * a2 = (uint8_t *)M::SMemHeapReAlloc(tHeap.h, 0, (uint32_t *)a, 80);
    CHECK(a2 == a);
    CHECK(M::SMemHeapSize(tHeap.h, 0, a2) == 80);
    CHECK(AllBytes(a2, 24, 0x11));
    CHECK(M::SMemHeapFree(tHeap.h, 0, a2) == 1);
    CHECK(M::SMemHeapFree(tHeap.h, 0, d) == 1);

    // Many freed blocks between live ones fragment the heap; an allocation of a size whose bin
    // is empty then recombines (CombineFreeBlocks once nFragCount reaches 4).
    std::vector<uint8_t *> aLive;
    std::vector<uint8_t *> aGone;
    for (int i = 0; i < 12; i++) {
        uint8_t * p = tHeap.Alloc(24);
        REQUIRE(p);
        memset(p, i, 24);
        (i % 3 == 2 ? aLive : aGone).push_back(p);
    }
    for (uint8_t * p : aGone) {
        CHECK(M::SMemHeapFree(tHeap.h, 0, p) == 1);
    }
    // Two adjacent 32-byte free blocks combine to 64: a 50-byte request fits there.
    uint8_t * pBig = tHeap.Alloc(50);
    REQUIRE(pBig);
    CHECK(pBig == aGone[0]);
    memset(pBig, 0x77, 50);
    for (size_t i = 0; i < aLive.size(); i++) {
        CHECK(AllBytes(aLive[i], 24, (uint8_t)(i * 3 + 2)));
    }
    CHECK(M::SMemHeapFree(tHeap.h, 0, pBig) == 1);
    for (uint8_t * p : aLive) {
        CHECK(M::SMemHeapFree(tHeap.h, 0, p) == 1);
    }
}

TEST_CASE("storm: a heap past its reservation chains a bigger region and large blocks get pages") {
    Heap tHeap;
    // 0x10000 reserved: 40 blocks of 2000 bytes need another region.
    std::vector<uint8_t *> a;
    for (int i = 0; i < 40; i++) {
        uint8_t * p = tHeap.Alloc(2000);
        REQUIRE(p);
        memset(p, i + 1, 2000);
        a.push_back(p);
    }
    for (size_t i = 0; i < a.size(); i++) {
        CHECK(M::SMemGetHeapByPtr(a[i]) == tHeap.h);
        CHECK(AllBytes(a[i], 2000, (uint8_t)(i + 1)));
    }
    SMemHeapDetailsStrc t;
    REQUIRE(FindHeap(tHeap.h, &t));
    // The details sum every region with the heap's id: the first 0x10000 and a doubled 0x20000.
    CHECK(t.dwReservedBytes == 0x30000u);
    CHECK(t.nAllocatedBlocks == 40u);
    CHECK(t.dwAllocatedBytes == 80000u);

    // Past 0xfe87 bytes a block is large: its data lives in pages of its own.
    const uint32_t kLarge = 0x20000;
    uint8_t * pLarge = tHeap.Alloc(kLarge, 8);
    REQUIRE(pLarge);
    CHECK(AllBytes(pLarge, kLarge, 0));
    pLarge[kLarge - 1] = 0x42;
    CHECK(M::SMemHeapSize(tHeap.h, 0, pLarge) == (int32_t)kLarge);
    CHECK(M::SMemGetHeapByPtr(pLarge) == tHeap.h);
    CHECK(((uintptr_t)pLarge & 7) == 0);
    REQUIRE(FindHeap(tHeap.h, &t));
    CHECK(t.dwAllocatedBytes == 80000u + kLarge);
    // A large block is reallocated by moving.
    uint8_t * pLarger = (uint8_t *)M::SMemHeapReAlloc(tHeap.h, 0, (uint32_t *)pLarge, kLarge + 0x1000);
    REQUIRE(pLarger);
    CHECK(pLarger[kLarge - 1] == 0x42);
    CHECK(M::SMemHeapFree(tHeap.h, 0, pLarger) == 1);
    for (uint8_t * p : a) {
        CHECK(M::SMemHeapFree(tHeap.h, 0, p) == 1);
    }
}

TEST_CASE("storm: SMemHeapDestroy releases the blocks a created heap still holds") {
    // SMemHeapDestroy frees what is still allocated (DestroyHeap); flag 0x4000000 marks a block
    // that is allowed to outlive its heap without a leak warning.
    HSHEAP h = M::SMemHeapCreate(0, 0x1000, 0);
    REQUIRE(h);
    uint8_t * p = (uint8_t *)M::SMemHeapAlloc(h, 0x4000000, 32);
    uint8_t * q = (uint8_t *)M::SMemHeapAlloc(h, 0x4000000, 0x10000);
    REQUIRE((p && q));
    CHECK(M::SMemHeapDestroy(h) == 1);
    SMemHeapDetailsStrc t;
    CHECK(!FindHeap(h, &t));
}

TEST_CASE("storm: SMemAlloc keeps one heap per caller name and line and frees it when empty") {
    char szFile[] = "stormfog4_smem_caller.cpp";
    // The heap id is the case-insensitive SStrHash of the name seeded with the line, top bit
    // cleared (GetHandleByCaller 0041b420); no name hashes to 1.
    const uint32_t nId = Storm::Source::SSTR::SStrHash(szFile, 1, 77) & 0x7fffffff;
    CHECK(M::SMemGetHeapByCaller(szFile, 77) == (nId ? nId : 1u));
    CHECK(M::SMemGetHeapByCaller(nullptr, 5) == 1u);

    uint8_t * p = (uint8_t *)M::SMemAlloc(40, szFile, 77, 8);
    REQUIRE(p);
    CHECK(AllBytes(p, 40, 0));
    CHECK(M::SMemGetHeapByPtr(p) == nId);
    SMemHeapDetailsStrc t;
    REQUIRE(FindHeap(nId, &t));
    CHECK(strcmp(t.szFilename, szFile) == 0);
    CHECK(t.nLineNumber == 77);
    CHECK(t.nAllocatedBlocks == 1u);

    // The dump has one line per heap: name:line, blocks, then allocated/committed/reserved in
    // rounded kilobytes (DumpState's wsprintf format).
    gaDumpLines.clear();
    CHECK(M::DumpState(CollectDumpLine, nullptr) == 1);
    char szWant[128];
    snprintf(szWant, sizeof(szWant), "%s:77  blocks=1  0k/4k/64k", szFile);
    bool bFound = false;
    for (const std::string & s : gaDumpLines) {
        bFound |= s == szWant;
    }
    CHECK(bFound);
    CHECK(M::DumpState(nullptr, nullptr) == 0);

    // Realloc through the caller interface, grown with the new bytes zeroed.
    uint8_t * q = (uint8_t *)M::SMemReAlloc(p, 120, szFile, 77, 8);
    REQUIRE(q);
    CHECK(M::SMemGetSize(q, nullptr, 0) == 120);
    CHECK(AllBytes(q, 120, 0));
    // A null block allocates from the caller's heap.
    uint8_t * r = (uint8_t *)M::SMemReAlloc(nullptr, 8, szFile, 77, 0);
    REQUIRE(r);
    CHECK(M::SMemGetHeapByPtr(r) == nId);
    CHECK(M::SMemFree(r, szFile, 77, 0) == 1);
    CHECK(M::SMemFree(q, szFile, 77, 0) == 1);
    CHECK(M::SMemFree(q, szFile, 77, 0) == 0);
    CHECK(M::SMemFree(nullptr, szFile, 77, 0) == 0);

    // Its last block freed, the named heap is released by the next allocation from another heap.
    char szOther[] = "stormfog4_smem_other.cpp";
    uint8_t * pOther = (uint8_t *)M::SMemAlloc(8, szOther, 1, 0);
    REQUIRE(pOther);
    CHECK(!FindHeap(nId, &t));
    const uint32_t nOtherId = M::SMemGetHeapByPtr(pOther);
    CHECK(M::SMemFree(pOther, szOther, 1, 0) == 1);
    // And that one goes with an allocation from a created heap.
    Heap tHeap;
    uint8_t * pLast = tHeap.Alloc(8);
    REQUIRE(pLast);
    CHECK(!FindHeap(nOtherId, &t));
    CHECK(M::SMemHeapFree(tHeap.h, 0, pLast) == 1);
}

TEST_CASE("storm: debug memory signs each block and fill marks new and freed bytes") {
    Heap tHeap;
    {
        DebugFlags tFlags(kDebugMemory | kFill);
        uint8_t * p = tHeap.Alloc(10);
        REQUIRE(p);
        // Fill: a block not asked to be zeroed starts as 0xee.
        CHECK(AllBytes(p, 10, 0xee));
        // Debug memory adds the 2-byte signature 0x12b1 after the data, so the walk reports
        // 2 more bytes of overhead: 8 + 10 + 2 = 20, rounded to 24.
        std::vector<Block> a = WalkBlocks(tHeap.h);
        REQUIRE(a.size() == 1u);
        CHECK(a[0].t.nBlockSize == 10);
        CHECK(a[0].t.nOverhead == 14);
        CHECK(a[0].t.bValid == 1);
        uint16_t nSig;
        memcpy(&nSig, p + 10, 2);
        CHECK(nSig == 0x12b1);
        // Grown in place, the new bytes are filled too.
        uint8_t * q = (uint8_t *)M::SMemHeapReAlloc(tHeap.h, 0, (uint32_t *)p, 30);
        REQUIRE(q == p);
        CHECK(AllBytes(q + 10, 20, 0xee));
        memcpy(&nSig, q + 30, 2);
        CHECK(nSig == 0x12b1);
        uint8_t * pKeep = tHeap.Alloc(8);
        REQUIRE(pKeep);
        // Freed (not at the write cursor), the data is overwritten with 0xdd.
        CHECK(M::SMemHeapFree(tHeap.h, 0, q) == 1);
        CHECK(AllBytes(q, 30, 0xdd));
        CHECK(M::SMemHeapFree(tHeap.h, 0, pKeep) == 1);
    }
    {
        // Protect memory puts a large block at the end of its own pages.
        DebugFlags tFlags(kProtectMemory);
        uint8_t * p = tHeap.Alloc(100);
        REQUIRE(p);
        memset(p, 0x31, 100);
        CHECK(M::SMemHeapSize(tHeap.h, 0, p) == 100);
        std::vector<Block> a = WalkBlocks(tHeap.h);
        REQUIRE(a.size() == 1u);
        CHECK(a[0].t.nBlockSize == 100);
        CHECK(M::SMemHeapFree(tHeap.h, 0, p) == 1);
    }
    {
        DebugFlags tFlags(kDebugMemory);
        const uint32_t kLarge = 0x10000;
        uint8_t * p = tHeap.Alloc(kLarge);
        REQUIRE(p);
        memset(p, 0x32, kLarge);
        CHECK(M::SMemHeapSize(tHeap.h, 0, p) == (int32_t)kLarge);
        CHECK(M::SMemHeapFree(tHeap.h, 0, p) == 1);
    }
}

TEST_CASE("storm: the small SMem helpers") {
    // The bucket of a heap id is its low byte.
    CHECK(M::ExtractBucketIndex(0x80000123u) == 0x23u);
    CHECK(M::ExtractBucketIndex(0xffu) == 0xffu);
    CHECK(M::EnsureInitialized() == 1);
    M::SMemInitialize();
    // A block header with flag 4 points at its data; otherwise the data follows the header.
    uint8_t aHdr[16] = {};
    CHECK(M::GetPtrByBlockPtr(nullptr) == nullptr);
    CHECK(M::GetPtrByBlockPtr((D2FogHeapBlockHdrStrc *)aHdr) == aHdr + 8);
}
