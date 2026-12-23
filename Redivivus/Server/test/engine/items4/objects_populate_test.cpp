// Redivivus' own code, not recovered from any Blizzard binary.
//
// Objects.cpp spawners no population pass of the earlier cases reached: the armor stand and weapon
// rack rows, one objgroup.txt group rolled into a room, the random chest per act, and the init
// function that sets a Rogue Encampment object's timer.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

#include "Source/D2Game/D2ObjectInitFnArg.h"
#include "Source/D2Game/Game/Event.h"

using namespace items4;

namespace {

namespace Objects = D2Game::Objects;

bool Inside(D2UnitStrc * p, const D2DrlgRoomCoordsStrc & c) {
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(p);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(p);
    return nX >= c.nBackCornerGameX && nX < c.nBackCornerGameX + c.nSizeGameX && nY >= c.nBackCornerGameY && nY < c.nBackCornerGameY + c.nSizeGameY;
}

}  // namespace

TEST_CASE("items4: the armor stand and weapon rack rows line one rack class along a room edge") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Racks");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    ROOM * pRoom = tField.Room();
    REQUIRE(pRoom != nullptr);
    D2DrlgRoomCoordsStrc tCoords;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
    // sSpawnArmorStandOrWeaponRack (0x00552200): RackType {0x68, 0x69, 0x6a, 0x6b}; the seed's low bit
    // picks the horizontal row (y = YStart + 1) or the vertical one (x = XStart + 1); both answer 1.
    struct Row {
        int32_t(__fastcall * pfn)(::SGAMEDATA *, ROOM *, D2DrlgRoomCoordsStrc *);
        int nClassA;
        int nClassB;
    };
    const Row aRows[2] = {{Objects::RollArmorStand, 0x68, 0x69}, {Objects::RollWeaponRack, 0x6a, 0x6b}};
    for (int nTry = 0; nTry < 4; nTry++) {
        for (const Row & r : aRows) {
            CAPTURE(r.nClassA);
            UnitScope tScope;
            CHECK(r.pfn(tPlayer.pGame, pRoom, &tCoords) == 1);
            std::vector<D2UnitStrc *> aNew = d2game_objects::AddedOfType(tScope, UNIT_OBJECT);
            if (aNew.empty()) {
                continue;
            }
            const int nClass = (int)aNew[0]->nClassId;
            CHECK((nClass == r.nClassA || nClass == r.nClassB));
            const int nX0 = D2Common::Units::GetXPosFromDynamicPathUnit(aNew[0]);
            const int nY0 = D2Common::Units::GetYPosFromDynamicPathUnit(aNew[0]);
            const bool bRow = nY0 == (int)tCoords.nBackCornerGameY + 1;
            const bool bColumn = nX0 == (int)tCoords.nBackCornerGameX + 1;
            CHECK((bRow || bColumn));
            for (D2UnitStrc * p : aNew) {
                CHECK((int)p->nClassId == nClass);
                CHECK(Inside(p, tCoords));
                if (bRow) {
                    CHECK(D2Common::Units::GetYPosFromDynamicPathUnit(p) == nY0);
                } else {
                    CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(p) == nX0);
                }
            }
        }
    }
}

TEST_CASE("items4: PopulateFromObjGroup runs the entry its seed roll lands on, or nothing past the last") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4ObjGrp");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    ROOM * pRoom = tField.Room();
    REQUIRE(pRoom != nullptr);
    // 0x005528e0: roll % 100 against the running sum of PROB0..7; the first entry whose sum passes the
    // roll runs its objects.txt PopulateFn with DENSITY; an ID of 0 ends the group.
    int nRan = 0;
    for (int nGroup = 0; nGroup < 64; nGroup++) {
        const D2ObjGroupTxt * pGroup = D2Common::DATATBLS::ObjectTbls::GetObjGroupTxtRecord(nGroup);
        if (!pGroup) {
            break;
        }
        D2SeedStrc tPeek = *D2Game::Objects::ObjectsRgn::GetObjectControlSeed(tPlayer.pGame, pRoom);
        const int nRoll = (int)(D2_SeedRoll(&tPeek) % 100);
        int nPick = -1;
        int nSum = 0;
        for (int i = 0; i < 8 && pGroup->dwId[i]; i++) {
            nSum += pGroup->nProbability[i];
            if (nRoll < nSum) {
                nPick = i;
                break;
            }
        }
        CAPTURE(nGroup);
        UnitScope tScope;
        Objects::PopulateFromObjGroup(tPlayer.pGame, pRoom, nGroup);
        std::vector<D2UnitStrc *> aNew = d2game_objects::AddedOfType(tScope, UNIT_OBJECT);
        if (nPick < 0) {
            CHECK(aNew.empty());
            continue;
        }
        nRan++;
        // The populate function places its objects (some, as the urns and caskets, choose their own
        // classes) inside the room it was given.
        D2DrlgRoomCoordsStrc tCoords;
        D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
        for (D2UnitStrc * p : aNew) {
            CHECK(Inside(p, tCoords));
        }
    }
    CHECK(nRan > 0);
}

TEST_CASE("items4: a random chest in Act I is one of its 13 classes and 0x173 when the monstats id asks for it") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4RndChest");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    // 0x0054f180: Acts I, IV and V draw roll % 13 of {5, 6, 0x8b, 0x8c, 0x8d, 0x90, 0xb0, 0xb1, 0xc6,
    // 0xf0, 0xf1, 0xf2, 0xf3}; a nMonStatsId of 0x173 overrides the class.
    const int aAct1[13] = {5, 6, 0x8b, 0x8c, 0x8d, 0x90, 0xb0, 0xb1, 0xc6, 0xf0, 0xf1, 0xf2, 0xf3};
    for (int i = 0; i < 6; i++) {
        D2UnitStrc * pChest = Objects::CreateRandomChest(tPlayer.pGame, tField.Room(), 0, tField.X() + 3 + i, tField.Y() + 3, 0);
        if (!pChest) {
            continue;
        }
        bool bListed = false;
        for (int c : aAct1) {
            bListed = bListed || (int)pChest->nClassId == c;
        }
        CHECK(bListed);
    }
    D2UnitStrc * p173 = Objects::CreateRandomChest(tPlayer.pGame, tField.Room(), 0x173, tField.X() - 3, tField.Y() - 3, 0);
    if (p173) {
        CHECK(p173->nClassId == 0x173u);
    }
}

TEST_CASE("items4: the Act II and III random chests come from their own class lists") {
    OBJECTS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = d2game_items::Town().pGame;
    UnitScope tScope;
    struct Row {
        int32_t eLevel;
        int nCount;
        int aClasses[4];
    };
    // 0x0054f180: Act II {0x57, 0x58} (Arcane Sanctuary {0x183, 0x185, 0x186, 0x187}), Act III
    // {0xb5, 0xb7} (Travincal {0x149, 0x14a, 0x14b, 0x14c}).
    const Row aRows[4] = {{LEVEL_RockyWaste, 2, {0x57, 0x58, 0, 0}},
                          {LEVEL_ArcaneSanctuary, 4, {0x183, 0x185, 0x186, 0x187}},
                          {LEVEL_SpiderForest, 2, {0xb5, 0xb7, 0, 0}},
                          {LEVEL_Travincal, 4, {0x149, 0x14a, 0x14b, 0x14c}}};
    for (const Row & r : aRows) {
        CAPTURE(r.eLevel);
        int nX = 0;
        int nY = 0;
        ROOM * pRoom = EngineTest::PopulatedRoom(pGame, r.eLevel, &nX, &nY);
        if (!pRoom) {
            continue;
        }
        for (int i = 0; i < 4; i++) {
            D2UnitStrc * pChest = Objects::CreateRandomChest(pGame, pRoom, 0, nX, nY, 0);
            if (!pChest) {
                continue;
            }
            bool bListed = false;
            for (int k = 0; k < r.nCount; k++) {
                bListed = bListed || (int)pChest->nClassId == r.aClasses[k];
            }
            CHECK(bListed);
            D2Common::Units::RemoveCollisionVector(pChest);
            D2Game::UNIT::SUnit::FreeServerUnit(pGame, pChest);
        }
    }
}

TEST_CASE("items4: InitFuncUnknown1 times a town object and opens one in the field") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4InitFn1");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(1);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pTown = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 4, 4);
    REQUIRE(pTown != nullptr);
    D2Common::Units::ChangeAnimMode(pTown, 0);
    D2ObjectInitFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = tPlayer.pGame;
    tArg.pObject = pTown;
    tArg.pRoom = D2Common::Units::UnitGetRoom(pTown);
    // 0x0054f860: in the Rogue Encampment, timer 8 at frame + 0x3c and no mode change.
    D2Game::Objects::InitFuncUnknown1(&tArg);
    CHECK(d2game_objects::ModeOf(pTown) == 0u);
    CHECK(D2Game::GAME::Event::GetTimerFrame(tPlayer.pGame, pTown, (eD2TimerTypeDWORD)8) == tPlayer.pGame->dwGameFrame + 0x3c);
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    D2UnitStrc * pField = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 4, 4);
    REQUIRE(pField != nullptr);
    D2Common::Units::ChangeAnimMode(pField, 0);
    tArg.pObject = pField;
    tArg.pRoom = D2Common::Units::UnitGetRoom(pField);
    // Elsewhere: mode 2 and timer 0 at frame + 0x19.
    D2Game::Objects::InitFuncUnknown1(&tArg);
    CHECK(d2game_objects::ModeOf(pField) == 2u);
    CHECK(D2Game::GAME::Event::GetTimerFrame(tPlayer.pGame, pField, (eD2TimerTypeDWORD)0) == tPlayer.pGame->dwGameFrame + 0x19);
}
