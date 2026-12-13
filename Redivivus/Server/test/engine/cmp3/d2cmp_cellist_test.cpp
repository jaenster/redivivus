// Redivivus' own code, not recovered from any Blizzard binary.
//
// The CELLIST hash table (cases of redivivus_engine_test, engine_test.h): STORM.H's TSHashTableReuse
// as D2CMP instantiates it for its cel-list cache, driven on a table of the test's own so the
// global cache is never touched. New links a node at the head of its slot (InternalNew) and at the
// tail of the full list, Ptr returns the first node of the slot with the hash, MonitorFullness
// doubles the slot array (GrowListArray) once chains run long, up to 0x400 slots.
#include "Source/D2CMP/Src/CelCmp/CELLIST.h"
#include "Source/Storm/H/stpl.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <vector>

namespace d2cmp_cellist {

using Table = TSHashTableReuse<CELLIST, HASHKEY_NONE, 0>;

bool PowerOfTwoMask(uint32_t n) {
    return ((n + 1) & n) == 0;
}

// A list's first node: the terminator's next, when positive (a non-positive next marks the end).
CELLIST * Head(TSExplicitList<CELLIST, -572662307> * pList) {
    return pList->m_terminator.m_next > 0 ? (CELLIST *)pList->m_terminator.m_next : nullptr;
}

}  // namespace d2cmp_cellist

using namespace d2cmp_cellist;

TEST_CASE("d2cmp: the cel-list hash table finds every node by its hash and grows its slots") {
    Table t;
    HASHKEY_NONE tKey = {};
    // The constructor starts with four slots.
    CHECK(t.nSlotMask == 3u);
    CHECK(t.tSlotListArray.m_count == 4u);
    CHECK(t.Ptr(7, &tKey) == nullptr);

    std::vector<CELLIST *> aNodes;
    for (uint32_t h = 0; h < 96; h++) {
        CELLIST * p = t.New(h * 0x10001u, &tKey, 0, 0);
        REQUIRE(p != nullptr);
        CHECK(p->m_hashval == h * 0x10001u);
        p->nFrameCount = h;
        aNodes.push_back(p);
    }
    // 96 nodes over four slots chain far past the fullness limit: the slot array doubled.
    CHECK(t.nSlotMask > 3u);
    CHECK(t.nSlotMask <= 0x3ffu);
    CHECK(PowerOfTwoMask(t.nSlotMask));
    CHECK(t.tSlotListArray.m_count == t.nSlotMask + 1);
    for (uint32_t h = 0; h < 96; h++) {
        CAPTURE(h);
        CELLIST * p = t.Ptr(h * 0x10001u, &tKey);
        CHECK(p == aNodes[h]);
        CHECK(p->nFrameCount == h);
    }
    CHECK(t.Ptr(0x12345678, &tKey) == nullptr);

    // A second node with the same hash goes to the head of its slot, so Ptr returns it.
    CELLIST * pDup = t.New(5 * 0x10001u, &tKey, 32, 0);
    REQUIRE(pDup != nullptr);
    CHECK(t.Ptr(5 * 0x10001u, &tKey) == pDup);
    t.Delete(pDup);
    CHECK(t.Ptr(5 * 0x10001u, &tKey) == aNodes[5]);

    // Deleting the even ones leaves the odd ones findable.
    for (uint32_t h = 0; h < 96; h += 2) {
        t.Delete(aNodes[h]);
    }
    for (uint32_t h = 0; h < 96; h++) {
        CAPTURE(h);
        CHECK(t.Ptr(h * 0x10001u, &tKey) == (h & 1 ? aNodes[h] : nullptr));
    }
    // The full list keeps insertion order: the odd nodes, oldest first.
    uint32_t nWalk = 0;
    for (CELLIST * p = Head(&t.tFullList); p; p = t.tFullList.Next(p)) {
        CHECK(p == aNodes[2 * nWalk + 1]);
        nWalk++;
    }
    CHECK(nWalk == 48u);

    for (uint32_t h = 1; h < 96; h += 2) {
        t.Delete(aNodes[h]);
        CHECK(t.Ptr(h * 0x10001u, &tKey) == nullptr);
    }
    CHECK(Head(&t.tFullList) == nullptr);
    // The reuse table's Destroy clears the lists and keeps the grown slot array.
    t.Destroy();
    CHECK(Head(&t.tReuseList) == nullptr);
    CHECK(PowerOfTwoMask(t.nSlotMask));
}
