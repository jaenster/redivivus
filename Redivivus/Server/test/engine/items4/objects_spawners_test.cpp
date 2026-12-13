// Redivivus' own code, not recovered from any Blizzard binary.
//
// The ObjectsMode trap spawners and the chest-type dispatch that routes to them
// (gapObjectOperateCallbacks at 0x00732cec, ObjmodeDispatchChestType at 0x005817a0), run on an object
// in the Cold Plains: the four siege spawners, the companion chests and the random trap monsters.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

using namespace items4;

namespace {

namespace OMode = D2Game::Objects::ObjectsMode;

// Monsters whose monstats.txt BaseId is that of nClass: SpawnMonsterBase spawns GetMonsterBaseId's
// level variant of the class it is given.
std::vector<D2UnitStrc *> AddedOfBase(const UnitScope & tScope, int nClass) {
    std::vector<D2UnitStrc *> tOut;
    const int nBase = d2game_units::MonStats(nClass)->BaseId;
    for (D2UnitStrc * p : d2game_objects::AddedOfType(tScope, UNIT_MONSTER)) {
        if (d2game_units::MonStats((int)p->nClassId)->BaseId == nBase) {
            tOut.push_back(p);
        }
    }
    return tOut;
}

std::vector<D2UnitStrc *> AddedOfClass(const UnitScope & tScope, int eType, int nClass) {
    std::vector<D2UnitStrc *> tOut;
    for (D2UnitStrc * p : d2game_objects::AddedOfType(tScope, eType)) {
        if ((int)p->nClassId == nClass) {
            tOut.push_back(p);
        }
    }
    return tOut;
}

// The level's cached trap monster (D2ObjectRngStrc::nMonClassId, read by GetTrapMonsterClassId),
// set for the scope and put back after.
struct TrapMonsterScope {
    int32_t * pSlot = nullptr;
    int32_t nSaved = 0;
    TrapMonsterScope(::SGAMEDATA * pGame, int32_t eLevel, int32_t nClass) {
        D2ObjectRngStrc * pRng = pGame->pObjectControl->aLevelsRng[eLevel];
        if (pRng) {
            pSlot = &pRng->nMonClassId;
            nSaved = *pSlot;
            *pSlot = nClass;
        }
    }
    ~TrapMonsterScope() {
        if (pSlot) {
            *pSlot = nSaved;
        }
    }
};

// A chest spawned a few tiles from the player, with nShrineId (the chest type) as given.
D2UnitStrc * Chest(D2UnitStrc * pUnit, uint8_t nType, int nDx = 4, int nDy = 4) {
    const int nClass = d2game_objects::FirstWithOperateFn(1);
    if (nClass < 0) {
        return nullptr;
    }
    D2UnitStrc * pChest = d2game_objects::SpawnObject(pUnit, nClass, nDx, nDy);
    if (pChest) {
        pChest->pUnitData.pUnitDataObject->nShrineId = nType;
    }
    return pChest;
}

}  // namespace

TEST_CASE("items4: the siege spawners put monsters 0x14a, 0x146, 0x149 and 0x171 beside the object") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Siege");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    D2UnitStrc * pChest = Chest(tPlayer.pUnit, 0);
    REQUIRE(pChest != nullptr);
    // 0x00582490..0x005824f0: each loads its class into EDI and calls sObjmodeSpawnMonsterAtObject.
    struct Row {
        void(__fastcall * pfn)(::SGAMEDATA *, D2UnitStrc *);
        int nClass;
    };
    const Row aRows[4] = {{OMode::ObjmodeSpawnSiegeMonsterA, 0x14a},
                          {OMode::ObjmodeSpawnSiegeMonsterB, 0x146},
                          {OMode::ObjmodeSpawnSiegeMonsterC, 0x149},
                          {OMode::ObjmodeSpawnSiegeMonsterD, 0x171}};
    for (const Row & r : aRows) {
        CAPTURE(r.nClass);
        r.pfn(tPlayer.pGame, pChest);
        std::vector<D2UnitStrc *> aNew = AddedOfClass(tScope, UNIT_MONSTER, r.nClass);
        REQUIRE(aNew.size() == 1u);
        // At the object's tile or, when that is taken, a free spot of the spiral search near it.
        CHECK(Distance(aNew[0], pChest) <= 8);
    }
}

TEST_CASE("items4: the companion chests are objects 0xa2 on the chest and 0xa0 one tile east, both sparkly 2") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Compan");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    D2UnitStrc * pChest = Chest(tPlayer.pUnit, 0);
    REQUIRE(pChest != nullptr);
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(pChest);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(pChest);
    // 0x00582380: CreateUnit(2, 0xa2, x, y) then, when x+1 is inside the room, CreateUnit(2, 0xa0, x+1, y);
    // SetSparklyChestFlag(2) on each.
    OMode::ObjmodeSpawnCompanionChests(tPlayer.pGame, pChest);
    std::vector<D2UnitStrc *> aA2 = AddedOfClass(tScope, UNIT_OBJECT, 0xa2);
    std::vector<D2UnitStrc *> aA0 = AddedOfClass(tScope, UNIT_OBJECT, 0xa0);
    REQUIRE(aA2.size() == 1u);
    REQUIRE(aA0.size() == 1u);
    CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(aA2[0]) == nX);
    CHECK(D2Common::Units::GetYPosFromDynamicPathUnit(aA2[0]) == nY);
    CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(aA0[0]) == nX + 1);
    CHECK(D2Common::Units::GetYPosFromDynamicPathUnit(aA0[0]) == nY);
    CHECK(D2Game::UNIT::SUnit::GetSparklyChestFlag(aA2[0]) == 2);
    CHECK(D2Game::UNIT::SUnit::GetSparklyChestFlag(aA0[0]) == 2);
}

TEST_CASE("items4: the random trap spawner makes one or two of the level's trap monster") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4TrapMon");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    D2UnitStrc * pChest = Chest(tPlayer.pUnit, 0);
    REQUIRE(pChest != nullptr);
    {
        // 0x005822f0: (roll & 1) + 1 monsters of GetTrapMonsterClassId, which returns the cached class,
        // through SpawnMonsterBase (the level's variant of the class's BaseId).
        TrapMonsterScope tTrap(tPlayer.pGame, LEVEL_ColdPlains, 5);
        REQUIRE(tTrap.pSlot != nullptr);
        OMode::ObjmodeSpawnRandomMonsters(tPlayer.pGame, pChest);
        const size_t nMade = AddedOfBase(tScope, 5).size();
        CHECK(nMade >= 1u);
        CHECK(nMade <= 2u);
        CHECK(d2game_objects::AddedOfType(tScope, UNIT_MONSTER).size() == nMade);
    }
    {
        // Class 0xea in Act I: sObjmodeSpawnMonsterFromObject returns before spawning.
        TrapMonsterScope tTrap(tPlayer.pGame, LEVEL_ColdPlains, 0xea);
        const size_t nBefore = d2game_objects::AddedOfType(tScope, UNIT_MONSTER).size();
        OMode::ObjmodeSpawnRandomMonsters(tPlayer.pGame, pChest);
        CHECK(d2game_objects::AddedOfType(tScope, UNIT_MONSTER).size() == nBefore);
    }
    {
        // A class past monstats.txt makes nothing.
        TrapMonsterScope tTrap(tPlayer.pGame, LEVEL_ColdPlains, 0x7fff);
        const size_t nBefore = d2game_objects::AddedOfType(tScope, UNIT_MONSTER).size();
        OMode::ObjmodeSpawnRandomMonsters(tPlayer.pGame, pChest);
        CHECK(d2game_objects::AddedOfType(tScope, UNIT_MONSTER).size() == nBefore);
    }
}

TEST_CASE("items4: the chest-type dispatch routes types 1..4 of Acts I-III to the second siege spawner") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Dispatch");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    TrapMonsterScope tTrap(tPlayer.pGame, LEVEL_ColdPlains, 5);
    REQUIRE(tTrap.pSlot != nullptr);
    // The table at 0x00732cec: 0, A, B, C, D, companion, B, companion, random, random; types 1, 3 and 4
    // below level 0x28 take entry 2 (B, 0x146) instead, type 8 only from level 0x4b.
    struct Row {
        uint8_t nType;
        int nMonster;
        int nObject;
    };
    const Row aRows[] = {{1, 0x146, -1}, {2, 0x146, -1}, {3, 0x146, -1}, {4, 0x146, -1}, {0x86, 0x146, -1},
                         {5, -1, 0xa2},  {7, -1, 0xa2},  {8, 5, -1},     {9, 5, -1}};
    for (const Row & r : aRows) {
        CAPTURE((int)r.nType);
        D2UnitStrc * pChest = Chest(tPlayer.pUnit, r.nType);
        REQUIRE(pChest != nullptr);
        const size_t nMon = 0;
        const size_t nObj = r.nObject >= 0 ? AddedOfClass(tScope, UNIT_OBJECT, r.nObject).size() : 0;
        OMode::ObjmodeDispatchChestType(tPlayer.pGame, pChest);
        if (r.nMonster >= 0) {
            // The random spawner goes through SpawnMonsterBase: compare by BaseId.
            CHECK((r.nType >= 8 ? AddedOfBase(tScope, r.nMonster) : AddedOfClass(tScope, UNIT_MONSTER, r.nMonster)).size() > nMon);
        }
        if (r.nObject >= 0) {
            CHECK(AddedOfClass(tScope, UNIT_OBJECT, r.nObject).size() == nObj + 1);
        }
        tScope.FreeAdded();
    }
    // Type 10 and above (past gnObjectOperateCallbackCount) do nothing.
    D2UnitStrc * pChest = Chest(tPlayer.pUnit, 10);
    REQUIRE(pChest != nullptr);
    const size_t nAll = d2game_units::AllUnits().size();
    OMode::ObjmodeDispatchChestType(tPlayer.pGame, pChest);
    CHECK(d2game_units::AllUnits().size() == nAll);
}
