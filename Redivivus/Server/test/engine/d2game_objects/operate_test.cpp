// Redivivus' own code, not recovered from any Blizzard binary.
//
// Operating objects (D2Game ObjectsMode InteractWithObject and the OperateFunc* handlers it
// dispatches through objects.txt bOperateFunction): every row of the handlers that need no quest state and
// move no player, operated once from mode 0 by a joined player, checked against the mode and
// targetable flag the handler's decompilation sets, then run for a second of timers.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"

#include "Source/D2Common/Units/Units.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_objects;

namespace {

// What a handler leaves on an object it operated from mode 0.
struct Expect {
    int nOperateFn;
    int nMode;         // the mode it sets, or -1 when it depends on a roll
    bool bUntargeted;  // it clears UNITFLAG_TARGETABLE
    bool bDropsItem;   // it always puts an item on the ground
};

// From the OperateFunc* bodies in ObjectsMode.cpp (1.14d mac addresses in their comments).
const Expect kExpect[] = {
    {1, -1, false, false},  // OpenChestSpawnMonster: mode 1 only when RollChestDrops gave an item
    {3, 1, true, false},    // OpenChestNoMonster
    {4, -2, true, false},   // OpenSparklyChest: objects.txt Mode1 ? Operating : Opened, unless locked
    {5, 1, true, false},    // OpenTrapChestSkillTrigger
    {7, 1, true, false},    // DetonateExplosiveBarrel
    {8, 2, false, false},   // ToggleDoor: Neutral -> Opened
    {11, 1, true, false},   // Unknown1
    {13, 1, false, false},  // ActivateSimple
    {14, 1, true, false},   // OpenContainer
    {18, 1, true, false},   // OpenSecretDoor
    {19, 2, true, true},    // SpawnArmorDrop
    {20, 2, true, true},    // SpawnWeaponDrop
    {26, 2, true, true},    // SearchBookshelf: one of isc, tsc, ibk, tbk
    {29, 1, false, false},  // OpenSlimeDoor: targetable from objects.txt Selectable1
    {30, 1, false, false},  // ExplodingTrap
    {48, -1, false, false}, // OpenUnlockedChest: mode 5 with loot, 1 when empty
    {51, 1, true, false},   // TimedDestructible
    {61, 1, false, false},  // OpenTimedDoor
    {68, -1, false, false}, // OpenBossChestSpawnUniques: mode 1 only with loot
};

const Expect * ExpectFor(int nOperateFn) {
    for (const Expect & e : kExpect) {
        if (e.nOperateFn == nOperateFn) {
            return &e;
        }
    }
    return nullptr;
}

// Rows whose init reads the quest record, which halts in a game whose quest set is not picked
// (d2game_units object_test).
bool InitNeedsQuests(int nClass) {
    return nClass == 121 || nClass == 122 || nClass == 378 || nClass == 379 || nClass == 382;
}

}  // namespace

TEST_CASE("d2game objects: every quest-free operate handler sets the mode objects.txt OperateFn gives it") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "ObjOperate");
    REQUIRE(tPlayer.Ok());
    const int nRows = D2Common::DATATBLS::ObjectTbls::nTxtObjectsSize;
    int nOperated = 0;
    for (int nClass = 0; nClass < nRows; nClass++) {
        D2ObjectsTxt * pTxt = ObjTxt(nClass);
        const Expect * pExpect = ExpectFor((uint8_t)pTxt->bOperateFunction);
        if (!pExpect || InitNeedsQuests(nClass)) {
            continue;
        }
        CAPTURE(nClass);
        CAPTURE(pExpect->nOperateFn);
        UnitScope tScope;
        d2game_units::ResetSeed(0x5000 + nClass);
        UNIT * pObject = SpawnObject(tPlayer.pUnit, nClass);
        if (!pObject || ModeOf(pObject) != OBJECT_MODE_NEUTRAL) {
            continue;
        }
        nOperated++;
        const uint32_t nGuid = pObject->dwId;
        pObject->eUnitFlags |= UNITFLAG_TARGETABLE;
        const bool bLocked = (pObject->uTypeData.pUnitDataObject->nShrineId & 0x80) != 0;
        Operate(tPlayer.pUnit, pObject);
        const uint32_t eMode = ModeOf(pObject);
        if (pExpect->nOperateFn == 4) {
            // A locked chest (nShrineId bit 0x80) needs a key, which the barbarian lacks.
            CHECK(eMode == (bLocked ? OBJECT_MODE_NEUTRAL : (pTxt->Mode[1] ? OBJECT_MODE_OPERATING : OBJECT_MODE_OPENED)));
            if (!bLocked) {
                CHECK((pObject->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
            }
        } else if (pExpect->nMode >= 0) {
            CHECK(eMode == (uint32_t)pExpect->nMode);
        } else if (pExpect->nOperateFn == 48) {
            CHECK((eMode == OBJECT_MODE_OPERATING || eMode == OBJECT_MODE_SPECIAL2));
        } else {
            CHECK((eMode == OBJECT_MODE_NEUTRAL || eMode == OBJECT_MODE_OPERATING));
        }
        if (pExpect->bUntargeted && pExpect->nOperateFn != 4) {
            CHECK((pObject->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
        }
        if (pExpect->nOperateFn == 29) {
            CHECK(((pObject->eUnitFlags & UNITFLAG_TARGETABLE) != 0) == pTxt->Selectable[1]);
        }
        if (pExpect->bDropsItem) {
            CHECK_FALSE(AddedOfType(tScope, UNIT_ITEM).empty());
        }
        if (pExpect->nOperateFn == 26) {
            for (UNIT * pItem : AddedOfType(tScope, UNIT_ITEM)) {
                const int32_t c = pItem->nClassId;
                CHECK((c == d2game_items::ClassIdOf("isc") || c == d2game_items::ClassIdOf("tsc") ||
                       c == d2game_items::ClassIdOf("ibk") || c == d2game_items::ClassIdOf("tbk")));
            }
        }

        Tick(25);
        pObject = D2Game::UNIT::SUnit::FindUnitFromTable(Town().pGame, UNIT_OBJECT, nGuid);
        if (pObject) {
            CHECK(ModeOf(pObject) < 8);
        }
    }
    CHECK(nOperated > 50);
}

TEST_CASE("d2game objects: a locked chest stays shut for a player without a key but opens for an assassin") {
    OBJECTS_TEST_REQUIRE_TOWN();
    const int nClass = FirstWithOperateFn(4);
    REQUIRE(nClass >= 0);
    D2ObjectsTxt * pTxt = ObjTxt(nClass);
    // OperateFuncOpenSparklyChest: bit 0x80 of nShrineId is the lock; an assassin opens it without
    // ConsumeKey, anyone else needs a key in the pack.
    for (int nClassOfPlayer : {0, 6}) {
        CAPTURE(nClassOfPlayer);
        TestPlayer tPlayer((uint8_t)nClassOfPlayer, nClassOfPlayer ? "ObjLockAsn" : "ObjLockAma");
        REQUIRE(tPlayer.Ok());
        UnitScope tScope;
        UNIT * pChest = SpawnObject(tPlayer.pUnit, nClass);
        REQUIRE(pChest != nullptr);
        D2Common::Units::ChangeAnimMode(pChest, OBJECT_MODE_NEUTRAL);
        pChest->uTypeData.pUnitDataObject->nShrineId |= 0x80;
        Operate(tPlayer.pUnit, pChest);
        if (nClassOfPlayer == 6) {
            CHECK(ModeOf(pChest) == (pTxt->Mode[1] ? 1u : 2u));
        } else {
            CHECK(ModeOf(pChest) == 0u);
            CHECK(AddedOfType(tScope, UNIT_ITEM).empty());
        }
    }
}

TEST_CASE("d2game objects: a door opens, then closes again once its debounce has passed") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "ObjDoor");
    REQUIRE(tPlayer.Ok());
    const int nClass = FirstWithOperateFn(8);
    REQUIRE(nClass >= 0);
    UnitScope tScope;
    UNIT * pDoor = SpawnObject(tPlayer.pUnit, nClass, 6, 0);
    REQUIRE(pDoor != nullptr);
    D2Common::Units::ChangeAnimMode(pDoor, OBJECT_MODE_NEUTRAL);
    Operate(tPlayer.pUnit, pDoor);
    CHECK(ModeOf(pDoor) == 2u);
    // OperateFuncToggleDoor ignores a second operation within 500 ms of GetTickCount.
    Operate(tPlayer.pUnit, pDoor);
    CHECK(ModeOf(pDoor) == 2u);
    // Past the debounce an open door with nothing in its way closes (mode 0, collision back).
    pDoor->dwTickCount -= 1000;
    Operate(tPlayer.pUnit, pDoor);
    CHECK(ModeOf(pDoor) == 0u);
}

TEST_CASE("d2game objects: every object's state goes to a client as a 12-byte SCMD 0x0E") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "ObjState");
    REQUIRE(tPlayer.Ok());
    const int nRows = D2Common::DATATBLS::ObjectTbls::nTxtObjectsSize;
    int nSent = 0;
    for (int nClass = 0; nClass < nRows; nClass++) {
        if (InitNeedsQuests(nClass)) {
            continue;
        }
        CAPTURE(nClass);
        UnitScope tScope;
        d2game_units::ResetSeed(0x5800 + nClass);
        UNIT * pObject = SpawnObject(tPlayer.pUnit, nClass);
        if (!pObject) {
            continue;
        }
        tPlayer.Drain();
        D2Game::Objects::ObjectsMode::SendStateToClient(pObject, tPlayer.pClient);
        const std::vector<uint8_t> a = tPlayer.Drain();
        // SendStateToClient: SendUnitChangeID(0x0e, type 2, GUID, message 3, targetable, mode),
        // 12 bytes (docs/packets/scmd-world.md); a portal subclass (bit 4) adds its warp packet.
        REQUIRE(a.size() >= 12);
        nSent++;
        CHECK(a[0] == 0x0e);
        CHECK(a[1] == UNIT_OBJECT);
        CHECK(D2GamePlayersTest::ReadU32(&a[2]) == pObject->dwId);
        CHECK(a[6] == 3);
        CHECK(a[7] == ((pObject->eUnitFlags & UNITFLAG_TARGETABLE) ? 1 : 0));
        CHECK(D2GamePlayersTest::ReadU32(&a[8]) == ModeOf(pObject));
        if (!(ObjTxt(nClass)->SubClass & 4)) {
            CHECK(a.size() == 12);
        }
        // PacketUpdateForClient sends the same state for an object with the update flag.
        pObject->eUnitFlags |= UNITFLAG_DOUPDATE;
        D2Game::Objects::ObjectsMode::PacketUpdateForClient(Town().pGame, pObject, tPlayer.pClient);
        const std::vector<uint8_t> b = tPlayer.Drain();
        CHECK(b.size() >= 12);
        if (b.size() >= 12) {
            CHECK(b[0] == 0x0e);
        }
    }
    CHECK(nSent > 400);
}
