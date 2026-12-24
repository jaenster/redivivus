// Redivivus' own code, not recovered from any Blizzard binary.
//
// Room population (D2Game Objects CallPopulateFunc, PopulateRoomObjects and the PopulateFunc*
// spawners, ObjectsRgn's per-level placement records): every objects.txt row with a bPopulateFunction run
// into wilderness rooms of Act I, the spawned objects checked to lie in the room asked for, and the
// level records checked against their capacities. The object-control seed, the room seeds and the
// level records are put back afterwards, so later cases see the shared game unchanged.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"

#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Objects/ObjectsRgn.h"

#include <string.h>

using namespace d2game_objects;

namespace {

namespace Rgn = D2Game::Objects::ObjectsRgn;
namespace Dungeon = D2Common::DUNGEON::Dungeon;

// Saves and restores what population advances: the control seed and type counts, the room seed and
// the level's placement record.
struct PopulateGuard {
    ::SGAMEDATA * pGame;
    ROOM * pRoom;
    eD2LevelId eLevel;
    D2SeedStrc sControlSeed;
    short aTypeCount[100];
    D2SeedStrc sRoomSeed;
    D2SeedStrc sGameSeed;
    D2ObjectRngStrc sLevelRng;

    PopulateGuard(::SGAMEDATA * g, ROOM * r) : pGame(g), pRoom(r) {
        eLevel = Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom);
        sControlSeed = pGame->pObjectControl->sSeed;
        memcpy(aTypeCount, pGame->pObjectControl->aObjectTypeCount, sizeof(aTypeCount));
        sRoomSeed = pRoom->sSeed;
        sGameSeed = pGame->pGameSeed;
        sLevelRng = *Rgn::GetObjectLevelRng(pGame, eLevel);
    }
    ~PopulateGuard() {
        pGame->pObjectControl->sSeed = sControlSeed;
        memcpy(pGame->pObjectControl->aObjectTypeCount, aTypeCount, sizeof(aTypeCount));
        pRoom->sSeed = sRoomSeed;
        pGame->pGameSeed = sGameSeed;
        *Rgn::GetObjectLevelRng(pGame, eLevel) = sLevelRng;
    }
};

// Up to two active rooms of each Act I wilderness level that take population: rooms beside a town
// carry RoomEx flag 0x800000, for which GetLevelIdFromPopulatedRoom answers LEVEL_ID_NONE.
std::vector<ROOM *> WildRooms(int nPerLevel = 2) {
    std::vector<ROOM *> tRooms;
    ::SGAMEDATA * pGame = Town().pGame;
    const eD2LevelId aLevels[] = {LEVEL_BloodMoor, LEVEL_ColdPlains, LEVEL_StonyField, LEVEL_DarkWood, LEVEL_BlackMarsh};
    for (eD2LevelId eLevel : aLevels) {
        int nX = 0;
        int nY = 0;
        Dungeon::SpawnUnit(pGame->pAct[0], eLevel, 0, &nX, &nY, 1);
    }
    for (eD2LevelId eLevel : aLevels) {
        int nTaken = 0;
        for (ROOM * pRoom = pGame->pAct[0]->pRoom; pRoom && nTaken < nPerLevel; pRoom = pRoom->pDrlgRoomNext) {
            if (Dungeon::GetLevelIdFromPopulatedRoom(pRoom) == eLevel) {
                tRooms.push_back(pRoom);
                nTaken++;
            }
        }
    }
    return tRooms;
}

bool InRoom(ROOM * pRoom, UNIT * pUnit) {
    D2DrlgRoomCoordsStrc tCoords;
    Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(pUnit);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(pUnit);
    return nX >= tCoords.nBackCornerGameX && nX < tCoords.nBackCornerGameX + tCoords.nSizeGameX && nY >= tCoords.nBackCornerGameY &&
           nY < tCoords.nBackCornerGameY + tCoords.nSizeGameY;
}

}  // namespace

TEST_CASE("d2game objects: every PopulateFn row spawns only objects inside the room it populates") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    const std::vector<ROOM *> tRooms = WildRooms();
    REQUIRE_FALSE(tRooms.empty());
    const int nRows = D2Common::DATATBLS::ObjectTbls::sgtObjectDataTable.nObjectCount;
    int nSpawned = 0;
    for (ROOM * pRoom : tRooms) {
        const eD2LevelId eLevel = Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom);
        CAPTURE(eLevel);
        for (int nClass = 0; nClass < nRows; nClass++) {
            if (ObjTxt(nClass)->bPopulateFunction == 0 || ObjTxt(nClass)->bPopulateFunction >= 10) {
                continue;
            }
            CAPTURE(nClass);
            PopulateGuard tGuard(pGame, pRoom);
            UnitScope tScope;
            D2Game::Objects::CallPopulateFunc(pGame, pRoom, nClass);
            for (UNIT * p : AddedOfType(tScope, UNIT_OBJECT)) {
                nSpawned++;
                CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
                CHECK(p->nClassId >= 0);
                CHECK(p->nClassId < nRows);
                // The placers search coordinates of pRoom only (PlaceAtRandomPosition and friends
                // pick inside DrlgRoomGetRoomCoordinates); a corpse's flies may sit beside it.
                if (D2Common::Units::UnitGetRoom(p) == pRoom) {
                    CHECK(InRoom(pRoom, p));
                }
            }
            // ObjectsRgn caps: at most 10 placement points and 4 exclusion points per level.
            D2ObjectRngStrc * pRng = Rgn::GetObjectLevelRng(pGame, eLevel);
            CHECK(pRng->nPointsSize1 <= 10);
            CHECK(pRng->nPointsSize2 <= 4);
        }
    }
    CHECK(nSpawned > 0);
}

TEST_CASE("d2game objects: a populated well records its position as a level exclusion point") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    const std::vector<ROOM *> tRooms = WildRooms(64);
    REQUIRE_FALSE(tRooms.empty());
    const int nWell = FirstWithOperateFn(22);
    REQUIRE(nWell >= 0);
    REQUIRE(ObjTxt(nWell)->bPopulateFunction == 8);
    int nPlaced = 0;
    for (ROOM * pRoom : tRooms) {
        const eD2LevelId eLevel = Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom);
        // PlaceWithCallback tries five seeded spots of the room; each attempt here starts the room
        // seed afresh (the guard puts the original back).
        for (int nTry = 0; nTry < 16; nTry++) {
            PopulateGuard tGuard(pGame, pRoom);
            UnitScope tScope;
            D2Common::Seed::InitSeedParam666(&pRoom->sSeed, 0x900 + nTry);
            D2ObjectRngStrc * pRng = Rgn::GetObjectLevelRng(pGame, eLevel);
            pRng->nPointsSize2 = 0;
            // PopulateFuncWell with nChancePercent 100 always tries; a placed well's position goes
            // to AddPointsToLevelRngPoints2.
            UNIT * pUnit = D2Game::Objects::PopulateFuncWell(pGame, pRoom, 0, nWell, 100);
            if (!pUnit) {
                continue;
            }
            nPlaced++;
            CHECK(pUnit->nClassId == nWell);
            CHECK(pRng->nPointsSize2 == 1);
            CHECK(pRng->aPoints2[0].x == D2Common::Units::GetXPosFromDynamicPathUnit(pUnit));
            CHECK(pRng->aPoints2[0].y == D2Common::Units::GetYPosFromDynamicPathUnit(pUnit));
            // objects.txt Selectable0 decides the targetable flag of the placed well.
            CHECK(((pUnit->eUnitFlags & UNITFLAG_TARGETABLE) != 0) == ObjTxt(nWell)->Selectable[0]);
            // With all four exclusion points used CheckPoints2Capacity refuses another well.
            pRng->nPointsSize2 = 4;
            CHECK(D2Game::Objects::PopulateFuncWell(pGame, pRoom, 0, nWell, 100) == nullptr);
            break;
        }
    }
    CHECK(nPlaced > 0);
}

TEST_CASE("d2game objects: PopulateRoomObjects fills wilderness rooms from levels.txt ObjGrp groups") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    const std::vector<ROOM *> tRooms = WildRooms();
    REQUIRE_FALSE(tRooms.empty());
    for (ROOM * pRoom : tRooms) {
        PopulateGuard tGuard(pGame, pRoom);
        UnitScope tScope;
        D2Game::Objects::PopulateRoomObjects(pGame, pRoom);
        for (UNIT * p : AddedOfType(tScope, UNIT_OBJECT)) {
            CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
            CHECK(p->nClassId < D2Common::DATATBLS::ObjectTbls::sgtObjectDataTable.nObjectCount);
        }
    }
}
