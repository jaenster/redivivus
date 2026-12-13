// Redivivus' own code, not recovered from any Blizzard binary.
//
// The QServer game table of D2Game Game/stpl_SGAMEDATA.cpp (TSExportTableSync<SGAMEDATA>): handles
// handed out in sequence, lookups and locks by handle, the bucket array doubling as it fills, the
// handle counter's wrap, and deletion. Each case builds a table of its own, as the server host
// does with its file-static one, so the live game table is never touched.
#include "Redivivus/Server/test/engine/engine_test.h"

#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/Storm/H/stpl.h"
#include "Source/Storm/Storm.h"

#include <new>
#include <vector>

namespace units4_table {

using GameTable = TSExportTableSync<::SGAMEDATA, HSGAMEDATA__*, HSGAMEDATALOCK__*, CCritSect, 0>;
using SimpleTable = TSExportTableSimple<::SGAMEDATA, HSGAMEDATA__*, 0>;
using HashTable = TSHashTable<::SGAMEDATA, HASHKEY_NONE>;

// The table's own operator delete frees through SMemFree (stpl.h), so the storage comes from
// SMemAlloc, as Storm's operator new hands it out, never from the global operator new.
GameTable * NewGameTable() {
    void * pMem = Storm::Source::SMem::SMemAlloc(sizeof(GameTable), __FILE__, __LINE__, 0);
    return pMem ? new (pMem) GameTable() : nullptr;
}

bool PowerOfTwoMask(uint32_t nMask) {
    return ((nMask + 1) & nMask) == 0;
}

}  // namespace units4_table

using namespace units4_table;

TEST_CASE("units4: the game table hands out handles in sequence and locks games by handle") {
    ENGINE_TEST_REQUIRE_DATA();
    GameTable * pTable = NewGameTable();
    REQUIRE(pTable != nullptr);
    // A new table has four buckets (the Mac's TSHashTableSGAMEDATA_Initialize 001af228).
    CHECK(pTable->nSlotMask == 3u);
    const uint32_t nFirst = pTable->nSequence + 1;

    // NewLock (stpl_SGAMEDATA.cpp 325): the next handle, the game hashed under it, the lock held for
    // writing (1).
    uint32_t nHandle = 0;
    int32_t nLock = 0;
    ::SGAMEDATA * pGame = pTable->NewLock(&nHandle, &nLock);
    REQUIRE(pGame != nullptr);
    CHECK(nHandle == nFirst);
    CHECK(nLock == 1);
    CHECK(pGame->m_hashval == nHandle);
    pTable->Unlock(nLock);

    // Lock for reading marks the handle -1; a handle that is not there returns null and handle 0.
    int32_t nRead = 0;
    CHECK(pTable->Lock(nHandle, &nRead, 0) == pGame);
    CHECK(nRead == -1);
    pTable->Unlock(nRead);
    int32_t nMiss = 5;
    CHECK(pTable->Lock(nHandle + 0x1000, &nMiss, 1) == nullptr);
    CHECK(nMiss == 0);
    pTable->Unlock(0);
    pTable->SyncLeaveLock(0);

    // TSExportTableSimple::New takes the next handle without a lock.
    uint32_t nNext = 0;
    ::SGAMEDATA * pSecond = static_cast<SimpleTable *>(pTable)->New(&nNext);
    REQUIRE(pSecond != nullptr);
    CHECK(nNext == nHandle + 1);
    CHECK(static_cast<SimpleTable *>(pTable)->Ptr(nNext) == pSecond);
    CHECK(static_cast<SimpleTable *>(pTable)->Ptr(nNext + 7) == nullptr);

    // Deleting unhooks the game from its bucket.
    int32_t nWrite = 0;
    REQUIRE(pTable->Lock(nHandle, &nWrite, 1) == pGame);
    pTable->DeleteUnlock(pGame, nWrite);
    CHECK(static_cast<SimpleTable *>(pTable)->Ptr(nHandle) == nullptr);
    static_cast<SimpleTable *>(pTable)->Delete(pSecond);
    CHECK(static_cast<SimpleTable *>(pTable)->Ptr(nNext) == nullptr);
    delete pTable;
}

TEST_CASE("units4: a filling game table doubles its buckets and keeps every game findable") {
    ENGINE_TEST_REQUIRE_DATA();
    GameTable * pTable = NewGameTable();
    REQUIRE(pTable != nullptr);
    std::vector<std::pair<uint32_t, ::SGAMEDATA *>> aGames;
    // MonitorFullness (stpl_SGAMEDATA.cpp 247) grows the array once a bucket walk pushes the
    // fullness count past 13; GrowListArray (208) doubles it and rehashes each game by
    // handle & new mask.
    for (int i = 0; i < 96; i++) {
        uint32_t nHandle = 0;
        int32_t nLock = 0;
        ::SGAMEDATA * p = pTable->NewLock(&nHandle, &nLock);
        REQUIRE(p != nullptr);
        pTable->Unlock(nLock);
        aGames.push_back(std::make_pair(nHandle, p));
    }
    CHECK(pTable->nSlotMask > 3u);
    CHECK(PowerOfTwoMask(pTable->nSlotMask));
    for (size_t i = 0; i < aGames.size(); i++) {
        CHECK(static_cast<SimpleTable *>(pTable)->Ptr(aGames[i].first) == aGames[i].second);
    }
    // Deleted in hash-table order (TSHashTable::Delete: unlink, then the reuse table's delete).
    for (size_t i = 0; i < aGames.size(); i++) {
        static_cast<HashTable *>(pTable)->Delete(aGames[i].second);
        CHECK(static_cast<SimpleTable *>(pTable)->Ptr(aGames[i].first) == nullptr);
    }
    delete pTable;
}

TEST_CASE("units4: the game table's handle counter skips 0 when it wraps and then checks for clashes") {
    ENGINE_TEST_REQUIRE_DATA();
    GameTable * pTable = NewGameTable();
    REQUIRE(pTable != nullptr);
    // GenerateUniqueHandle (stpl_SGAMEDATA.cpp 141): ++counter; 0 sets the wrapped flag and goes
    // round again; once wrapped, a handle in use is skipped.
    pTable->nSequence = 0xffffffffu;
    pTable->bWrapped = 0;
    uint32_t nHandle = 0;
    int32_t nLock = 0;
    ::SGAMEDATA * p1 = pTable->NewLock(&nHandle, &nLock);
    REQUIRE(p1 != nullptr);
    pTable->Unlock(nLock);
    CHECK(nHandle == 1u);
    CHECK(pTable->bWrapped == 1);
    uint32_t nHandle2 = 0;
    ::SGAMEDATA * p2 = static_cast<SimpleTable *>(pTable)->New(&nHandle2);
    REQUIRE(p2 != nullptr);
    CHECK(nHandle2 == 2u);
    // Back to 1 with 1 and 2 taken: the next free handle is 3.
    pTable->nSequence = 0;
    uint32_t nHandle3 = 0;
    ::SGAMEDATA * p3 = static_cast<SimpleTable *>(pTable)->New(&nHandle3);
    REQUIRE(p3 != nullptr);
    CHECK(nHandle3 == 3u);
    static_cast<HashTable *>(pTable)->Delete(p1);
    static_cast<HashTable *>(pTable)->Delete(p2);
    static_cast<HashTable *>(pTable)->Delete(p3);
    delete pTable;
}
