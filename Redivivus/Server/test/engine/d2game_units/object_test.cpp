// Redivivus' own code, not recovered from any Blizzard binary.
//
// Objects (D2Game Objects/Objects, Objects/ObjectsMode, Unit/SUnit): every objects.txt row spawned
// through SpawnUnitByType into the shared game's Blood Moor, run for a second of timers, checked
// against its objects.txt row, and freed.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Game/Objects/Objects.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_units;

namespace {

// jerhyn (121, 122) and the Dummy rows 378, 379, 382: their init functions read the quest record,
// which halts (QUESTS.cpp 0x82c) in a game whose quest set is not picked.
bool InitNeedsQuests(int nClass) {
    return nClass == 121 || nClass == 122 || nClass == 378 || nClass == 379 || nClass == 382;
}

UNIT * SpawnObject(int nClass, int nDx = 4, int nDy = 4) {
    World * pWorld = GetWorld();
    return D2Game::UNIT::SUnit::SpawnUnitByType(pWorld->pGame, pWorld->pRoom, UNIT_OBJECT, nClass, pWorld->nX + nDx, pWorld->nY + nDy, 0, 0);
}

}  // namespace

TEST_CASE("units: every objects.txt row spawns with its row, in a mode the row has, and is gone once freed") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    const int nRows = D2Common::DATATBLS::ObjectTbls::nTxtObjectsSize;
    CHECK(nRows == 573);  // objects.txt 1.14d: 573 rows
    int nSpawned = 0;
    for (int nClass = 0; nClass < nRows; nClass++) {
        if (InitNeedsQuests(nClass)) {
            continue;
        }
        CAPTURE(nClass);
        UnitScope tScope;
        ResetSeed(0x3000 + nClass);
        UNIT * pUnit = SpawnObject(nClass);
        if (!pUnit) {
            continue;
        }
        nSpawned++;
        const uint32_t nGuid = pUnit->dwId;
        CHECK(pUnit->eType == UNIT_OBJECT);
        CHECK(pUnit->nClassId == nClass);
        D2ObjectsTxt * pTxt = D2Common::DATATBLS::ObjectTbls::ObjectsGetLine(nClass);
        CHECK(pUnit->uTypeData.pUnitDataObject->pTxtObjectsLine == pTxt);
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_OBJECT, nGuid) == pUnit);
        ROOM * pRoom = D2Common::Units::UnitGetRoom(pUnit);
        REQUIRE(pRoom != nullptr);
        CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) == pWorld->eLevel);

        Tick(25);
        pUnit = D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_OBJECT, nGuid);
        if (pUnit) {
            // objects.txt Mode0..Mode7 list the modes the object has; one spawned in mode 0 that it
            // has stays in modes it has, and a row with none set never leaves mode 0. (Portal, 59,
            // lacks mode 0: the portal skill creates it operating.)
            bool bAnyMode = false;
            for (int i = 0; i < 8; i++) {
                bAnyMode = bAnyMode || pTxt->Mode[i];
            }
            const uint32_t eMode = pUnit->eAnimMode.eObjectMode;
            REQUIRE(eMode < 8);
            if (bAnyMode && pTxt->Mode[0]) {
                CHECK(pTxt->Mode[eMode]);
            } else if (!bAnyMode) {
                CHECK(eMode == OBJECT_MODE_NEUTRAL);
            }
        }
        tScope.FreeAdded();
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_OBJECT, nGuid) == nullptr);
    }
    CHECK(nSpawned > 0);
}
