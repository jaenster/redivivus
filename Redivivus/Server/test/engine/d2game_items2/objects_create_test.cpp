// Redivivus' own code, not recovered from any Blizzard binary.
//
// The random object makers (D2Game Objects InitUnitObject and the CreateRandomShrine, CreateRandomChest
// and CreateRandomSparklyChest it dispatches for the preset class ids 0x23e..0x246) and the theme
// grid populators PopulateGridObjects and PopulateGridItems, checked against the class tables and the
// placement bounds of their decompilation (mac addresses in the comments). The object-control seed and
// the room seed they advance are put back, and every unit made is freed.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Game/Objects/ObjectsRgn.h"

#include <algorithm>
#include <cstring>

using namespace d2game_objects;

namespace d2game_items2_objects {

namespace Obj = D2Game::Objects;

// Puts back the seeds the makers draw from (the object-control, room and game seeds). The game's
// spawned-unique bits start clear and are put back too: a unique spawns once per game (Drop.cpp marks
// fUniqueSpawn), so a case run earlier in the same game that spawned the unique an item rolls turns
// it into the rare fallback (RollUniqueItem, sFallbackToRareQuality), which writes its quality into
// the generation context.
struct SeedGuard {
    ::SGAMEDATA * pGame;
    ROOM * pRoom;
    D2SeedStrc sControl;
    D2SeedStrc sRoom;
    D2SeedStrc sGame;
    uint32_t aUniqueBits[sizeof(::SGAMEDATA::fUniqueSpawn) / sizeof(uint32_t)];
    SeedGuard(::SGAMEDATA * g, ROOM * r) : pGame(g), pRoom(r), sControl(g->pObjectControl->sSeed), sRoom(r->sSeed), sGame(g->pGameSeed) {
        memcpy(aUniqueBits, g->fUniqueSpawn, sizeof(aUniqueBits));
        memset(g->fUniqueSpawn, 0, sizeof(g->fUniqueSpawn));
    }
    ~SeedGuard() {
        pGame->pObjectControl->sSeed = sControl;
        pRoom->sSeed = sRoom;
        pGame->pGameSeed = sGame;
        memcpy(pGame->fUniqueSpawn, aUniqueBits, sizeof(aUniqueBits));
    }
};

bool Contains(const int * aIds, int nCount, int nId) {
    return std::find(aIds, aIds + nCount, nId) != aIds + nCount;
}

}  // namespace d2game_items2_objects

using namespace d2game_items2_objects;

TEST_CASE("d2game items2: InitUnitObject makes nothing outside the preset ids 0x23e..0x246") {
    OBJECTS_TEST_REQUIRE_TOWN();
    d2game_items::Where & w = d2game_items::Town();
    UnitScope tScope;
    // nMonStatsId <= 0x23d, or index >= gnObjectSpawnChanceInitVal (9): null.
    CHECK(Obj::InitUnitObject(w.pGame, w.pRoom, 0x23d, w.nX + 3, w.nY + 3, 0) == nullptr);
    CHECK(Obj::InitUnitObject(w.pGame, w.pRoom, 0x247, w.nX + 3, w.nY + 3, 0) == nullptr);
    CHECK(Obj::InitUnitObject(w.pGame, w.pRoom, 5, w.nX + 3, w.nY + 3, 0) == nullptr);
    CHECK(tScope.Added() == 0);
}

TEST_CASE("d2game items2: a random shrine of each band takes a shrines.txt row of the band") {
    OBJECTS_TEST_REQUIRE_TOWN();
    d2game_items::Where & w = d2game_items::Town();
    SeedGuard tSeeds(w.pGame, w.pRoom);
    // MakeRandomShrine (mac 001e97ac, win 0054f0d0): aOBJECTCLASSID {class, lo, hi} per band; the
    // row is lo + RandomRandomNumberSelector(hi - lo), so lo..hi-1 (lo when hi == lo), with 4 and 5
    // turned into 2.
    struct Band {
        int nId;
        int aRows[4];
        int nRows;
    };
    const Band kBands[] = {
        {0x23e, {2, 3}, 2},     // 2..5, 4 and 5 -> 2
        {0x23f, {7}, 1},        // 7..7
        {0x240, {8, 9, 10}, 3}, // 8..10
        {0x241, {12}, 1},       // 12..12
        {0x242, {1, 2, 3}, 3},  // 1..4, 4 -> 2
        {0x243, {14}, 1},       // 14..14
    };
    for (const Band & b : kBands) {
        CAPTURE(b.nId);
        bool aSeen[16] = {};
        for (int nTry = 0; nTry < 24; nTry++) {
            UnitScope tScope;
            D2UnitStrc * pShrine = Obj::InitUnitObject(w.pGame, w.pRoom, b.nId, w.nX + 4, w.nY + 4, 0);
            REQUIRE(pShrine != nullptr);
            // Class 0x88 for every band.
            CHECK(pShrine->eUnitType == UNIT_OBJECT);
            CHECK(pShrine->nClassId == 0x88);
            const int nRow = pShrine->pUnitData.pUnitDataObject->nShrineId;
            CHECK(Contains(b.aRows, b.nRows, nRow));
            aSeen[nRow & 15] = true;
        }
        // With one row the band always gives it.
        if (b.nRows == 1) {
            CHECK(aSeen[b.aRows[0]]);
        }
    }
}

TEST_CASE("d2game items2: an Act I random chest is one of the 13 default chest classes") {
    OBJECTS_TEST_REQUIRE_TOWN();
    d2game_items::Where & w = d2game_items::Town();
    SeedGuard tSeeds(w.pGame, w.pRoom);
    // CreateRandomChest (mac 001ee205): outside acts II and III the class is
    // aChestIds[roll % 13]; nMonStatsId 0x173 forces class 0x173.
    const int kDefault[13] = {5, 6, 0x8b, 0x8c, 0x8d, 0x90, 0xb0, 0xb1, 0xc6, 0xf0, 0xf1, 0xf2, 0xf3};
    int nDistinct = 0;
    bool aSeen[0x100] = {};
    for (int nTry = 0; nTry < 40; nTry++) {
        UnitScope tScope;
        D2UnitStrc * pChest = Obj::InitUnitObject(w.pGame, w.pRoom, 0x245, w.nX + 4, w.nY + 4, 0);
        REQUIRE(pChest != nullptr);
        CHECK(Contains(kDefault, 13, (int)pChest->nClassId));
        if (!aSeen[pChest->nClassId & 0xff]) {
            aSeen[pChest->nClassId & 0xff] = true;
            nDistinct++;
        }
    }
    CHECK(nDistinct > 1);
    UnitScope tScope;
    D2UnitStrc * pForced = Obj::CreateRandomChest(w.pGame, w.pRoom, 0x173, w.nX + 4, w.nY + 4, 0);
    REQUIRE(pForced != nullptr);
    CHECK(pForced->nClassId == 0x173);
}

TEST_CASE("d2game items2: a random sparkly chest outside the Maggot Lair is marked sparkly and pre-operated") {
    OBJECTS_TEST_REQUIRE_TOWN();
    d2game_items::Where & w = d2game_items::Town();
    SeedGuard tSeeds(w.pGame, w.pRoom);
    const int kDefault[13] = {5, 6, 0x8b, 0x8c, 0x8d, 0x90, 0xb0, 0xb1, 0xc6, 0xf0, 0xf1, 0xf2, 0xf3};
    for (int nTry = 0; nTry < 8; nTry++) {
        UnitScope tScope;
        // Index 6 of RandomObjectsInit: CreateRandomSparklyChest (mac 001ee131).
        D2UnitStrc * pChest = Obj::InitUnitObject(w.pGame, w.pRoom, 0x244, w.nX + 4, w.nY + 4, 0);
        REQUIRE(pChest != nullptr);
        CHECK(Contains(kDefault, 13, (int)pChest->nClassId));
        CHECK(D2Game::UNIT::SUnit::GetSparklyChestFlag(pChest) == 1);
        CHECK((pChest->eUnitFlags & UNITFLAG_OBJPREOPERATE) != 0);
        CHECK(ModeOf(pChest) == eD2ObjectAnimMode_ns::Neutral);
    }
}

TEST_CASE("d2game items2: PopulateGridObjects fills the grid on a 2-subtile stride inside its margins") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    int nX = 0;
    int nY = 0;
    ROOM * pRoom = EngineTest::PopulatedRoom(pGame, LEVEL_ColdPlains, &nX, &nY);
    REQUIRE(pRoom != nullptr);
    SeedGuard tSeeds(pGame, pRoom);
    UnitScope tScope;
    D2DrlgRoomCoordsStrc sBounds = {};
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &sBounds);
    REQUIRE(sBounds.nSizeGameX >= 8);
    REQUIRE(sBounds.nSizeGameY >= 8);
    // Always returns 1.
    CHECK(Obj::PopulateGridObjects(pGame, pRoom, &sBounds) == 1);
    // PopulateGridObjects (mac 001ec8dd): class 7 for three rolls in four, else 0xb, placed at
    // x = xStart + 2k, y = yStart + 2k where sRoomCheckSpawnCollisionSimple allows it, that is past
    // start + 2 and before start + size - objects.txt row 7's size; at most 32 objects.
    const D2ObjectsTxt * pRow7 = ObjTxt(7);
    const std::vector<D2UnitStrc *> tAdded = AddedOfType(tScope, UNIT_OBJECT);
    CHECK(tAdded.size() <= 32u);
    CHECK(tAdded.size() > 0u);
    for (D2UnitStrc * p : tAdded) {
        CAPTURE(p->nClassId);
        CHECK((p->nClassId == 7 || p->nClassId == 0xb));
        const int nObjX = D2Common::Units::GetXPosFromDynamicPathUnit(p);
        const int nObjY = D2Common::Units::GetYPosFromDynamicPathUnit(p);
        CHECK((nObjX - sBounds.nBackCornerGameX) % 2 == 0);
        CHECK((nObjY - sBounds.nBackCornerGameY) % 2 == 0);
        CHECK(nObjX > sBounds.nBackCornerGameX + 2);
        CHECK(nObjY > sBounds.nBackCornerGameY + 2);
        CHECK(nObjX < sBounds.nBackCornerGameX + sBounds.nSizeGameX - (int)pRow7->SizeX);
        CHECK(nObjY < sBounds.nBackCornerGameY + sBounds.nSizeGameY - (int)pRow7->SizeY);
    }
}

TEST_CASE("d2game items2: PopulateGridItems drops level-capped spawnable items on odd cells of the grid") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    int nX = 0;
    int nY = 0;
    ROOM * pRoom = EngineTest::PopulatedRoom(pGame, LEVEL_ColdPlains, &nX, &nY);
    REQUIRE(pRoom != nullptr);
    SeedGuard tSeeds(pGame, pRoom);
    UnitScope tScope;
    D2DrlgRoomCoordsStrc sBounds = {};
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &sBounds);
    CHECK(Obj::PopulateGridItems(pGame, pRoom, &sBounds) == 1);
    // SpawnRandomItemInRoom: item level = levels.txt MonLvl of the room's level less one (Cold Plains
    // normal: 2, so 1); sIsItemClassEligible keeps spawnable, non-quest rows with items.txt level
    // <= it (a level <= 0 counts as 1); a gold roll gives gold.
    const int32_t nMonLvl = D2Common::DATATBLS::LvlTbls::LevelsGetMonLvlForDifficulty(LEVEL_ColdPlains, pGame->nDifficulty, pGame->bExpansion);
    int32_t nItemLevel = nMonLvl > 1 ? nMonLvl - 1 : nMonLvl;
    if (nItemLevel <= 0) {
        nItemLevel = 1;
    }
    const int32_t nGold = d2game_items::ClassIdOf("gld");
    const std::vector<D2UnitStrc *> tAdded = AddedOfType(tScope, UNIT_ITEM);
    // PopulateGridItems (mac 001ecad8): cells from start + 1 on a stride of 2, at most 12 subtiles of
    // each axis, so at most 6 x 6 = 36 cells, and it stops at 32.
    CHECK(tAdded.size() > 0u);
    CHECK(tAdded.size() <= 32u);
    for (D2UnitStrc * p : tAdded) {
        CAPTURE(p->nClassId);
        CHECK(d2game_items::ModeOf(p) == eD2ItemAnimMode_ns::Ground);
        if ((int32_t)p->nClassId == nGold) {
            continue;
        }
        const D2ItemsTxt * pTxt = D2Common::DATATBLS::ItemTbls::ItemsGetLine(p->nClassId);
        REQUIRE(pTxt != nullptr);
        CHECK(pTxt->bSpawnable > 0);
        CHECK(pTxt->bQuest == 0);
        CHECK((int)pTxt->nLevel <= nItemLevel);
    }
}

TEST_CASE("d2game items2: SpawnRandomItemInRoom reports the generation context it used") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    int nX = 0;
    int nY = 0;
    ROOM * pRoom = EngineTest::PopulatedRoom(pGame, LEVEL_ColdPlains, &nX, &nY);
    REQUIRE(pRoom != nullptr);
    SeedGuard tSeeds(pGame, pRoom);
    // The room seed rolls the item class and the game seed the item's own seed (SetSeed), so both
    // start fixed: the values earlier cases leave behind can roll a unique that has no row at this
    // item level, whose rare fallback writes QUALITY_RARE into the context (12 of 2000 room seeds).
    D2Common::Seed::InitSeedParam666(&pRoom->sSeed, 1);
    D2Common::Seed::InitSeedParam666(&pGame->pGameSeed, 1);
    UnitScope tScope;
    const int32_t nMonLvl = D2Common::DATATBLS::LvlTbls::LevelsGetMonLvlForDifficulty(LEVEL_ColdPlains, pGame->nDifficulty, pGame->bExpansion);
    for (int i = 0; i < 6; i++) {
        POINT tAt = {nX, nY};
        D2ItemGenContextStrc sCtx;
        memset(&sCtx, 0, sizeof(sCtx));
        D2UnitStrc * pItem = D2Game::ITEMS::Items::Drop::SpawnRandomItemInRoom(pGame, pRoom, &tAt, &sCtx);
        REQUIRE(pItem != nullptr);
        // The context SpawnRandomItemInRoom fills: mode 3 (on the ground), quality QUALITY_INVALID
        // (rolled by CreateItemInstance), the item level from levels.txt, the rolled class.
        CHECK(sCtx.dwMode == 3);
        CHECK(sCtx.eQuality == QUALITY_INVALID);
        CHECK(sCtx.nItemLevel == (nMonLvl > 1 ? nMonLvl - 1 : nMonLvl));
        CHECK(sCtx.nItemClassid == (int32_t)pItem->nClassId);
        CHECK(sCtx.pGame == pGame);
        CHECK(d2game_items::ModeOf(pItem) == eD2ItemAnimMode_ns::Ground);
        // FindBestSpotToSpawnItem puts it at the spot written back.
        CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(pItem) == (int)sCtx.nPosX);
        CHECK(D2Common::Units::GetYPosFromDynamicPathUnit(pItem) == (int)sCtx.nPosY);
    }
}
