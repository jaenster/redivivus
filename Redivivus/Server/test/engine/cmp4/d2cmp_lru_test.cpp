// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP's LRU cache (cases of redivivus_engine_test, engine_test.h) on a cache of the test's own:
// Init threads every node onto the free list, GetOrAlloc takes the free head onto the LRU tail and
// evicts from the LRU head while the count or the byte budget is full, MoveToFront moves a node to
// the tail, FreeEntry gives a node back to the free tail (calling the free callback when the node
// carries user data), ForEach walks the LRU list head to tail until the callback returns 0.
#include "Source/D2CMP/Src/LRUCache.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>

#include <vector>

namespace cmp4_lru {

namespace LRU = D2CMP::SRC::LRUCache;

std::vector<void *> gFreed;

void __fastcall OnFree(void * pEntry) {
    gFreed.push_back(pEntry);
}

std::vector<D2LRUCacheNodeStrc *> gSeen;

BOOL __fastcall Visit(D2LRUCacheNodeStrc * pEntry, uint32_t nStopAfter) {
    gSeen.push_back(pEntry);
    return gSeen.size() < nStopAfter;
}

// The LRU list head to tail, checking the back links on the way.
std::vector<D2LRUCacheNodeStrc *> Order(D2LRUCacheStrc * pCache) {
    std::vector<D2LRUCacheNodeStrc *> v;
    D2LRUCacheNodeStrc * pPrev = nullptr;
    for (D2LRUCacheNodeStrc * p = pCache->pLRUHead; p && v.size() < 64; p = p->pNext) {
        if (p->pPrev != pPrev) {
            v.push_back(nullptr);  // a broken back link fails the comparison
        }
        v.push_back(p);
        pPrev = p;
    }
    if (pCache->pLRUTail != pPrev) {
        v.push_back(nullptr);
    }
    return v;
}

int FreeCount(D2LRUCacheStrc * pCache) {
    int n = 0;
    for (D2LRUCacheNodeStrc * p = pCache->pFreeHead; p && n < 64; p = p->pNext) {
        n++;
    }
    return n;
}

}  // namespace cmp4_lru

using namespace cmp4_lru;

TEST_CASE("d2cmp: the LRU cache evicts its oldest entry when the count or the budget runs out") {
    D2LRUCacheStrc tCache = {};
    gFreed.clear();
    LRU::Init(&tCache, nullptr, 0x100, OnFree, 4);
    REQUIRE(tCache.pNodeBuffer != nullptr);
    CHECK(tCache.nCount == 0);
    CHECK(tCache.pFreeHead == &tCache.pNodeBuffer[0]);
    CHECK(tCache.pFreeTail == &tCache.pNodeBuffer[3]);
    CHECK(tCache.pNodeBuffer[1].pPrev == &tCache.pNodeBuffer[0]);
    CHECK(tCache.pNodeBuffer[1].pNext == &tCache.pNodeBuffer[2]);
    CHECK(tCache.pNodeBuffer[3].pNext == nullptr);
    CHECK(FreeCount(&tCache) == 4);

    // Each allocation takes the free head and appends it to the LRU tail.
    int aUser[8] = {};
    D2LRUCacheNodeStrc * a = LRU::GetOrAlloc(&tCache, 0x10, &aUser[0]);
    D2LRUCacheNodeStrc * b = LRU::GetOrAlloc(&tCache, 0x20, &aUser[1]);
    D2LRUCacheNodeStrc * c = LRU::GetOrAlloc(&tCache, 0x30, nullptr);
    D2LRUCacheNodeStrc * d = LRU::GetOrAlloc(&tCache, 0x40, &aUser[3]);
    CHECK(a == &tCache.pNodeBuffer[0]);
    CHECK(d == &tCache.pNodeBuffer[3]);
    CHECK(a->nBufSize == 0x10);
    CHECK(a->pUserData == &aUser[0]);
    CHECK(a->pBuf != nullptr);
    CHECK(tCache.nCount == 4);
    CHECK(tCache.nBytesUsed == 0xa0);
    CHECK(tCache.nMissCount == 4);
    CHECK(tCache.pFreeHead == nullptr);
    CHECK(tCache.pFreeTail == nullptr);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{a, b, c, d}));

    // MoveToFront moves a node to the tail: from the middle, from the head, and the tail itself.
    LRU::MoveToFront(&tCache, b);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{a, c, d, b}));
    LRU::MoveToFront(&tCache, a);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{c, d, b, a}));
    LRU::MoveToFront(&tCache, a);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{c, d, b, a}));
    CHECK(tCache.nHitCount == 4 + 3);

    // ForEach walks head to tail and stops when the callback returns 0.
    gSeen.clear();
    LRU::ForEach(&tCache, Visit, 100);
    CHECK(gSeen == (std::vector<D2LRUCacheNodeStrc *>{c, d, b, a}));
    gSeen.clear();
    LRU::ForEach(&tCache, Visit, 2);
    CHECK(gSeen == (std::vector<D2LRUCacheNodeStrc *>{c, d}));

    // The count is full: the next allocation evicts the head, c, which has no user data, so the
    // free callback is not called for it.
    D2LRUCacheNodeStrc * e = LRU::GetOrAlloc(&tCache, 0x08, &aUser[4]);
    CHECK(e == c);
    CHECK(gFreed.empty());
    CHECK(tCache.nCount == 4);
    CHECK(tCache.nBytesUsed == 0xa0 - 0x30 + 0x08);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{d, b, a, e}));

    // Count and budget: the count is full, so d (0x40, user data) goes first; then 0x38 + 0xd0
    // is still over 0x100, so b (0x20) goes too.
    D2LRUCacheNodeStrc * f = LRU::GetOrAlloc(&tCache, 0xd0, nullptr);
    CHECK(gFreed == (std::vector<void *>{d, b}));
    CHECK(f == d);
    CHECK(tCache.nCount == 3);
    CHECK(tCache.nBytesUsed == 0x10 + 0x08 + 0xd0);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{a, e, f}));
    CHECK(FreeCount(&tCache) == 1);
    CHECK(tCache.pFreeHead == b);

    // FreeEntry on a given node: the tail, then the middle, back to the free list's tail.
    gFreed.clear();
    LRU::FreeEntry(&tCache, f);
    CHECK(gFreed.empty());
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{a, e}));
    CHECK(tCache.pFreeTail == f);
    CHECK(f->pBuf == nullptr);
    CHECK(f->nBufSize == 0);
    LRU::MoveToFront(&tCache, a);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{e, a}));
    D2LRUCacheNodeStrc * g = LRU::GetOrAlloc(&tCache, 0x04, nullptr);
    CHECK(g == b);
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{e, a, g}));
    LRU::FreeEntry(&tCache, a);
    CHECK(gFreed == (std::vector<void *>{a}));
    CHECK(Order(&tCache) == (std::vector<D2LRUCacheNodeStrc *>{e, g}));
    CHECK(tCache.nCount == 2);
    CHECK(tCache.nBytesUsed == 0x08 + 0x04);
    CHECK(FreeCount(&tCache) == 2);

    // FreeAll empties the cache and frees the node buffer.
    gFreed.clear();
    LRU::FreeAll(&tCache);
    CHECK(gFreed == (std::vector<void *>{e}));
    CHECK(tCache.nCount == 0);
    CHECK(tCache.nBytesUsed == 0);
    CHECK(tCache.pNodeBuffer == nullptr);
    // An empty cache: FreeEntry and MoveToFront do nothing.
    LRU::FreeEntry(&tCache, nullptr);
    LRU::MoveToFront(&tCache, e);
    CHECK(tCache.nCount == 0);
    CHECK(tCache.nHitCount == 7 + 2 + 1 + 1);
}
