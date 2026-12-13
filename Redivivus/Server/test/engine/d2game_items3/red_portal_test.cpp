// Redivivus' own code, not recovered from any Blizzard binary.
//
// The permanent red portal (objects.txt 60): Objects InitFuncPermanentPortal gives it the level it
// leads to from the level it stands in, and in the three Act V levels with a side area it arms the
// timer that opens the far end (ObjectsMode ObjmodeCreateRedPortal -> LinkPortal).
#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Common/Drlg/Drlg.h"

using namespace d2game_items3;

namespace {

constexpr int kRedPortal = 0x3c;

D2UnitStrc * SpawnIn(::SGAMEDATA * pGame, int32_t eLevel) {
    int nX = 0;
    int nY = 0;
    D2RoomStrc * pRoom = EngineTest::PopulatedRoom(pGame, eLevel, &nX, &nY);
    if (!pRoom) {
        // The level's entry spot, as InitLevel's SpawnUnit picks one.
        const int nAct = (int)D2Common::Drlg::GetActNoFromLevelNumber((eD2LevelId)eLevel);
        D2Game::GAME::Level::EnsureDrlgActLoaded(pGame, nAct);
        if (!pGame->pAct[nAct]) {
            return nullptr;
        }
        pRoom = D2Common::DUNGEON::Dungeon::SpawnUnit(pGame->pAct[nAct], (eD2LevelId)eLevel, 0, &nX, &nY, 1);
        if (!pRoom) {
            return nullptr;
        }
    }
    return D2Game::UNIT::SUnit::SpawnUnitByType(pGame, pRoom, UNIT_OBJECT, kRedPortal, nX, nY, 0, 0);
}

struct Link {
    int32_t eFrom;
    int32_t eTo;
};

}  // namespace

TEST_CASE("d2game items3: a red portal leads where its level's pair is") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    UnitScope tScope;
    // The pairs of the game: Canyon of the Magi and the Arcane Sanctuary both ways, the three
    // Nihlathak side areas back to the Act V levels they open from.
    const Link aLinks[] = {
        {LEVEL_ArcaneSanctuary, LEVEL_CanyonOfTheMagi},
        {LEVEL_CanyonOfTheMagi, LEVEL_ArcaneSanctuary},
        {LEVEL_Abaddon, LEVEL_FrigidHighlands},
        {LEVEL_PitOfAcheron, LEVEL_ArreatPlateau},
        {LEVEL_InfernalPit, LEVEL_FrozenTundra},
    };
    for (const Link & tLink : aLinks) {
        CAPTURE(tLink.eFrom);
        D2UnitStrc * pPortal = SpawnIn(pGame, tLink.eFrom);
        if (!pPortal) {
            MESSAGE("no room to spawn in");
            continue;
        }
        CHECK(LevelOf(pPortal) == tLink.eFrom);
        CHECK(pPortal->pUnitData.pUnitDataObject->nShrineId == tLink.eTo);
    }
    // The true Horadric tomb's portal leads to Duriel's Lair, and his lair's back to that tomb.
    const int32_t eTomb = (int32_t)D2Common::DUNGEON::Dungeon::GetHoradricStaffTombLevelId(pGame->pAct[1]);
    if (eTomb > 0) {
        D2UnitStrc * pTomb = SpawnIn(pGame, eTomb);
        REQUIRE(pTomb != nullptr);
        CHECK(pTomb->pUnitData.pUnitDataObject->nShrineId == LEVEL_DurielsLair);
        D2UnitStrc * pLair = SpawnIn(pGame, LEVEL_DurielsLair);
        if (pLair) {
            CHECK(pLair->pUnitData.pUnitDataObject->nShrineId == eTomb);
        }
    }
}

TEST_CASE("d2game items3: an Act V red portal opens its far end one frame later") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    UnitScope tScope;
    // Frigid Highlands -> Abaddon, Arreat Plateau -> Pit of Acheron, Frozen Tundra -> Infernal Pit.
    const Link aLinks[] = {
        {LEVEL_FrigidHighlands, LEVEL_Abaddon},
        {LEVEL_ArreatPlateau, LEVEL_PitOfAcheron},
        {LEVEL_FrozenTundra, LEVEL_InfernalPit},
    };
    for (const Link & tLink : aLinks) {
        CAPTURE(tLink.eFrom);
        D2UnitStrc * pPortal = SpawnIn(pGame, tLink.eFrom);
        REQUIRE(pPortal != nullptr);
        CHECK(pPortal->pUnitData.pUnitDataObject->nShrineId == tLink.eTo);
        const size_t nFar = ObjectsOf(kRedPortal, tLink.eTo).size();
        // Event 0xb at the next frame: ObjmodeCreateRedPortal links a portal in the far level,
        // flagged 3 (GetObjectPortalFlags | 3).
        d2game_objects::Tick(2);
        const std::vector<D2UnitStrc *> aFar = ObjectsOf(kRedPortal, tLink.eTo);
        CHECK(aFar.size() == nFar + 1);
        bool bFlagged = false;
        for (D2UnitStrc * p : aFar) {
            bFlagged = bFlagged || (D2Common::Units::GetObjectPortalFlags(p) & 3) == 3;
        }
        CHECK(bFlagged);
    }
}
