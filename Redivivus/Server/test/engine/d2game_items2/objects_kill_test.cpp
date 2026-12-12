// Redivivus' own code, not recovered from any Blizzard binary.
//
// Objects broken and timed (D2Game ObjectsMode KillUnit, the object timer 9; MissleKilled, what a
// tower-chest missile does to the object it breaks; ObjmodeDropItemAtPosition) and the potion codes
// Drop's UnitGetMaxAvailableHPCharCode and MPCharCode pick for them, in a Cold Plains room of the
// shared normal game. Expected values come from the decompiled branches and objects.txt.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Objects/ObjectsRgn.h"

using namespace d2game_objects;

namespace d2game_items2_kill {

namespace OMode = D2Game::Objects::ObjectsMode;

struct Spot {
    ::SGAMEDATA * pGame = nullptr;
    D2RoomStrc * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
};

Spot ColdPlains() {
    Spot t;
    t.pGame = d2game_items::Town().pGame;
    t.pRoom = EngineTest::PopulatedRoom(t.pGame, LEVEL_ColdPlains, &t.nX, &t.nY);
    return t;
}

D2UnitStrc * SpawnAt(const Spot & t, int nClass) {
    return D2Game::UNIT::SUnit::SpawnUnitByType(t.pGame, t.pRoom, UNIT_OBJECT, nClass, t.nX, t.nY, 0, 0);
}

// The first objects.txt row that a plain object can be made of, with or without a Mode[1] (opening)
// animation; rows with an init function are left out so nothing besides the object is made.
int FirstPlainRow(bool bWithOpenMode) {
    const int nRows = D2Common::DATATBLS::ObjectTbls::nTxtObjectsSize;
    for (int i = 1; i < nRows; i++) {
        D2ObjectsTxt * p = ObjTxt(i);
        if (p->InitFn == 0 && p->OperateFn == 0 && p->PopulateFn == 0 && (p->Mode[1] != 0) == bWithOpenMode) {
            return i;
        }
    }
    return -1;
}

int CountOfClass(const std::vector<D2UnitStrc *> & tItems, int32_t nClass) {
    int n = 0;
    for (D2UnitStrc * p : tItems) {
        n += (int32_t)p->nClassId == nClass ? 1 : 0;
    }
    return n;
}

struct ControlSeedGuard {
    ::SGAMEDATA * pGame;
    D2SeedStrc sSeed;
    explicit ControlSeedGuard(::SGAMEDATA * g) : pGame(g), sSeed(g->pObjectControl->sSeed) {}
    ~ControlSeedGuard() { pGame->pObjectControl->sSeed = sSeed; }
};

}  // namespace d2game_items2_kill

using namespace d2game_items2_kill;

TEST_CASE("d2game items2: in Act I normal the drop potion codes are hp1 and mp1") {
    OBJECTS_TEST_REQUIRE_TOWN();
    Spot t = ColdPlains();
    REQUIRE(t.pRoom != nullptr);
    UnitScope tScope;
    const int nRow = FirstPlainRow(false);
    REQUIRE(nRow > 0);
    D2UnitStrc * pObject = SpawnAt(t, nRow);
    REQUIRE(pObject != nullptr);
    // HPLIST/MPLIST index = act (0 for Act I), + 2 above normal: 'hp1 ' and 'mp1 '.
    CHECK((uint32_t)D2Game::ITEMS::Items::Drop::UnitGetMaxAvailableHPCharCode(pObject) == 0x20317068u);
    CHECK((uint32_t)D2Game::ITEMS::Items::Drop::UnitGetMaxAvailableMPCharCode(pObject) == 0x2031706du);
}

TEST_CASE("d2game items2: KillUnit times an operating object, counts an opened one and ends Special1") {
    OBJECTS_TEST_REQUIRE_TOWN();
    Spot t = ColdPlains();
    REQUIRE(t.pRoom != nullptr);
    ControlSeedGuard tSeed(t.pGame);
    UnitScope tScope;
    const int nRow = FirstPlainRow(false);
    REQUIRE(nRow > 0);
    D2UnitStrc * pObject = SpawnAt(t, nRow);
    REQUIRE(pObject != nullptr);
    const uint32_t nFrame = t.pGame->dwGameFrame;

    // Neutral: no case of the switch, nothing changes.
    D2Common::Units::ChangeAnimMode(pObject, eD2ObjectAnimMode_ns::Neutral);
    OMode::KillUnit(t.pGame, pObject);
    CHECK(ModeOf(pObject) == eD2ObjectAnimMode_ns::Neutral);

    // Operating: timer 9 again 10 frames on.
    D2Common::Units::ChangeAnimMode(pObject, eD2ObjectAnimMode_ns::Operating);
    OMode::KillUnit(t.pGame, pObject);
    CHECK(D2Game::GAME::Event::GetTimerFrame(t.pGame, pObject, 9) == nFrame + 10);

    // Opened, first hit (a second object, without the timer above): the hit count in the object
    // data byte goes 0 -> 1, timer 9 at + 0x19.
    D2UnitStrc * pOpened = SpawnAt(t, nRow);
    REQUIRE(pOpened != nullptr);
    D2Common::Units::ChangeAnimMode(pOpened, eD2ObjectAnimMode_ns::Opened);
    pOpened->pUnitData.pUnitDataObject->nShrineId = 0;
    OMode::KillUnit(t.pGame, pOpened);
    CHECK(pOpened->pUnitData.pUnitDataObject->nShrineId == 1);
    CHECK(D2Game::GAME::Event::GetTimerFrame(t.pGame, pOpened, 9) == nFrame + 0x19);
    CHECK(ModeOf(pOpened) == eD2ObjectAnimMode_ns::Opened);

    // Special1: ChangeAnimMode(4).
    D2Common::Units::ChangeAnimMode(pObject, eD2ObjectAnimMode_ns::Special1);
    OMode::KillUnit(t.pGame, pObject);
    CHECK(ModeOf(pObject) == eD2ObjectAnimMode_ns::Special2);
}

TEST_CASE("d2game items2: a missile-broken object drops two hp1 and two mp1 and stops being targetable") {
    OBJECTS_TEST_REQUIRE_TOWN();
    Spot t = ColdPlains();
    REQUIRE(t.pRoom != nullptr);
    ControlSeedGuard tSeed(t.pGame);
    const int32_t nHp1 = d2game_items::ClassIdOf("hp1");
    const int32_t nMp1 = d2game_items::ClassIdOf("mp1");
    for (int nWithOpen = 0; nWithOpen < 2; nWithOpen++) {
        CAPTURE(nWithOpen);
        UnitScope tScope;
        const int nRow = FirstPlainRow(nWithOpen != 0);
        REQUIRE(nRow > 0);
        D2UnitStrc * pObject = SpawnAt(t, nRow);
        REQUIRE(pObject != nullptr);
        pObject->eUnitFlags |= UNITFLAG_TARGETABLE;
        D2ObjectOperateFnArg sKill = {};
        sKill.sArg.pGame = t.pGame;
        sKill.sArg.pVictim = pObject;
        sKill.pSeed = D2Game::Objects::ObjectsRgn::GetObjectControlSeed(t.pGame, t.pRoom);
        sKill.nObjectClassId = nRow;

        // Not in mode 0 (the player Death value the check compares with): nothing is done.
        D2Common::Units::ChangeAnimMode(pObject, eD2ObjectAnimMode_ns::Special1);
        OMode::MissleKilled(&sKill);
        CHECK(AddedOfType(tScope, UNIT_ITEM).empty());
        CHECK(ModeOf(pObject) == eD2ObjectAnimMode_ns::Special1);

        D2Common::Units::ChangeAnimMode(pObject, eD2ObjectAnimMode_ns::Neutral);
        OMode::MissleKilled(&sKill);
        // Two RewardItemToDrop calls with dwDropItemCode 'hp1 ', two with 'mp1 ' (Act I normal),
        // besides whatever the three magic RollChestDrops give.
        const std::vector<D2UnitStrc *> tItems = AddedOfType(tScope, UNIT_ITEM);
        CHECK(CountOfClass(tItems, nHp1) >= 2);
        CHECK(CountOfClass(tItems, nMp1) >= 2);
        CHECK(pObject->dwDropItemCode == 0x2031706du);
        // objects.txt Mode[1] set: mode 1 (with a timer), else mode 2; targetable cleared either way.
        CHECK(ModeOf(pObject) == (uint32_t)(nWithOpen ? eD2ObjectAnimMode_ns::Operating : eD2ObjectAnimMode_ns::Opened));
        CHECK((pObject->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
        if (nWithOpen) {
            const uint32_t nWant = (ObjTxt(nRow)->FrameCnt[1] >> 8) + 1 + t.pGame->dwGameFrame;
            CHECK(D2Game::GAME::Event::GetTimerFrame(t.pGame, pObject, 1) == nWant);
        }
    }
}

TEST_CASE("d2game items2: ObjmodeDropItemAtPosition drops the asked class and quality beside the object") {
    OBJECTS_TEST_REQUIRE_TOWN();
    Spot t = ColdPlains();
    REQUIRE(t.pRoom != nullptr);
    UnitScope tScope;
    const int nRow = FirstPlainRow(false);
    D2UnitStrc * pObject = SpawnAt(t, nRow);
    REQUIRE(pObject != nullptr);
    // A negative class: null, nothing made.
    CHECK(OMode::ObjmodeDropItemAtPosition(t.pGame, pObject, -1, (eD2ItemTypes)QUALITY_NORMAL) == nullptr);
    CHECK(AddedOfType(tScope, UNIT_ITEM).empty());

    const int32_t nCap = d2game_items::ClassIdOf("cap");
    D2UnitStrc * pItem = OMode::ObjmodeDropItemAtPosition(t.pGame, pObject, nCap, (eD2ItemTypes)QUALITY_MAGIC);
    REQUIRE(pItem != nullptr);
    CHECK((int32_t)pItem->nClassId == nCap);
    // The fourth argument is the generation context's eQuality.
    CHECK(D2Common::ITEMS::Items::GetItemQuality(pItem) == QUALITY_MAGIC);
    CHECK(d2game_items::ModeOf(pItem) == eD2ItemAnimMode_ns::Ground);
    // FindBestSpotToSpawnItem with radius 1 around the object.
    const int nDx = D2Common::Units::GetXPosFromDynamicPathUnit(pItem) - D2Common::Units::GetXPosFromDynamicPathUnit(pObject);
    const int nDy = D2Common::Units::GetYPosFromDynamicPathUnit(pItem) - D2Common::Units::GetYPosFromDynamicPathUnit(pObject);
    CHECK(nDx * nDx + nDy * nDy <= 8 * 8);
}
