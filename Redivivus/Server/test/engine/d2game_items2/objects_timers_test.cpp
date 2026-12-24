// Redivivus' own code, not recovered from any Blizzard binary.
//
// Object timers and mode updates (D2Game ObjectsMode ObjmodeUpdateDayNightState, timer 8, and
// UpdateCollisionOnModeChange): the day-and-night lights follow the act's period of day, object 399
// flickers on its own timer, and a gate-like object closes over a unit standing in it. Expected
// values come from the decompiled branches and objects.txt; the objects live in a Cold Plains room
// and are freed again, and the collision a case adds is taken out.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Environment.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_objects;

namespace d2game_items2_timers {

namespace OMode = D2Game::Objects::ObjectsMode;

struct Spot {
    ::SGAMEDATA * pGame = nullptr;
    ROOM * pRoom = nullptr;
    int nX = 0;
    int nY = 0;
};

Spot ColdPlains() {
    Spot t;
    t.pGame = d2game_items::Town().pGame;
    t.pRoom = EngineTest::PopulatedRoom(t.pGame, LEVEL_ColdPlains, &t.nX, &t.nY);
    return t;
}

UNIT * SpawnAt(const Spot & t, int nClass) {
    return D2Game::UNIT::SUnit::SpawnUnitByType(t.pGame, t.pRoom, UNIT_OBJECT, nClass, t.nX, t.nY, 0, 0);
}

// A row with no init, operate or populate function, so making it makes nothing else.
int PlainRow() {
    const int nRows = D2Common::DATATBLS::ObjectTbls::nTxtObjectsSize;
    for (int i = 1; i < nRows; i++) {
        D2ObjectsTxt * p = ObjTxt(i);
        if (p->bInitFunction == 0 && p->bOperateFunction == 0 && p->bPopulateFunction == 0) {
            return i;
        }
    }
    return -1;
}

uint32_t Timer(const Spot & t, UNIT * pUnit, int nType) {
    return D2Game::GAME::Event::GetTimerFrame(t.pGame, pUnit, (eD2TimerTypeDWORD)nType);
}

struct ControlSeedGuard {
    ::SGAMEDATA * pGame;
    D2SeedStrc sSeed;
    explicit ControlSeedGuard(::SGAMEDATA * g) : pGame(g), sSeed(g->pObjectControl->sSeed) {}
    ~ControlSeedGuard() { pGame->pObjectControl->sSeed = sSeed; }
};

}  // namespace d2game_items2_timers

using namespace d2game_items2_timers;

TEST_CASE("d2game items2: a day-night object follows the act's period of day on timer 8") {
    OBJECTS_TEST_REQUIRE_TOWN();
    Spot t = ColdPlains();
    REQUIRE(t.pRoom != nullptr);
    const int nRow = PlainRow();
    REQUIRE(nRow > 0);
    const int nPeriod = D2Common::Environment::DrlgEnvGetPeriodOfDayFromAct(t.pGame->pAct[0], nullptr);
    CAPTURE(nPeriod);
    const uint32_t nFrame = t.pGame->dwGameFrame;
    const int aStart[3] = {OBJECT_MODE_NEUTRAL, OBJECT_MODE_OPERATING, OBJECT_MODE_OPENED};
    for (int i = 0; i < 3; i++) {
        CAPTURE(aStart[i]);
        UnitScope tScope;
        UNIT * pLight = SpawnAt(t, nRow);
        REQUIRE(pLight != nullptr);
        D2Common::Units::ChangeAnimMode(pLight, aStart[i]);
        OMode::ObjmodeUpdateDayNightState(t.pGame, pLight);
        if (nPeriod == 0) {
            // Period 0: a lit (opened or operating) light goes out; timer 8 in 1000 frames.
            CHECK(ModeOf(pLight) == (uint32_t)OBJECT_MODE_NEUTRAL);
            CHECK(Timer(t, pLight, 8) == nFrame + 1000);
        } else if (nPeriod >= 1 && nPeriod <= 3) {
            // Periods 1..3: an unlit light starts operating (timer 1 after objects.txt FrameCnt[1]
            // frames); timer 8 in 1000.
            if (aStart[i] == OBJECT_MODE_NEUTRAL) {
                CHECK(ModeOf(pLight) == (uint32_t)OBJECT_MODE_OPERATING);
                CHECK(Timer(t, pLight, 1) == (ObjTxt(nRow)->FrameCnt[1] >> 8) + nFrame + 1);
            } else {
                CHECK(ModeOf(pLight) == (uint32_t)aStart[i]);
            }
            CHECK(Timer(t, pLight, 8) == nFrame + 1000);
        } else {
            // Any other period: only the timer, 600 frames.
            CHECK(ModeOf(pLight) == (uint32_t)aStart[i]);
            CHECK(Timer(t, pLight, 8) == nFrame + 600);
        }
    }
}

TEST_CASE("d2game items2: object 399 starts operating from neutral or opened on a 25..274 frame timer") {
    OBJECTS_TEST_REQUIRE_TOWN();
    Spot t = ColdPlains();
    REQUIRE(t.pRoom != nullptr);
    ControlSeedGuard tSeed(t.pGame);
    REQUIRE(D2Common::DATATBLS::ObjectTbls::nTxtObjectsSize > 399);
    const uint32_t nFrame = t.pGame->dwGameFrame;
    const int aStart[3] = {OBJECT_MODE_NEUTRAL, OBJECT_MODE_OPENED, OBJECT_MODE_SPECIAL0};
    for (int i = 0; i < 3; i++) {
        CAPTURE(aStart[i]);
        UnitScope tScope;
        UNIT * pObject = D2Game::UNIT::SUnit::CreateUnit(UNIT_OBJECT, 399, t.nX, t.nY, t.pGame, t.pRoom, 1, OBJECT_MODE_NEUTRAL, 0);
        REQUIRE(pObject != nullptr);
        D2Common::Units::ChangeAnimMode(pObject, aStart[i]);
        OMode::ObjmodeUpdateDayNightState(t.pGame, pObject);
        if (aStart[i] == OBJECT_MODE_SPECIAL0) {
            // Not neutral or opened: nothing.
            CHECK(ModeOf(pObject) == (uint32_t)OBJECT_MODE_SPECIAL0);
            continue;
        }
        // Class 399: timer 8 at frame + roll % 250 + 25, mode Operating, timer 1 after FrameCnt[1].
        CHECK(ModeOf(pObject) == (uint32_t)OBJECT_MODE_OPERATING);
        const uint32_t nAt = Timer(t, pObject, 8);
        CHECK(nAt >= nFrame + 25);
        CHECK(nAt < nFrame + 25 + 250);
        CHECK(Timer(t, pObject, 1) == (ObjTxt(399)->FrameCnt[1] >> 8) + nFrame + 1);
    }
}

TEST_CASE("d2game items2: an opened object closes over a standing unit and opens again once it is clear") {
    OBJECTS_TEST_REQUIRE_TOWN();
    Spot t = ColdPlains();
    REQUIRE(t.pRoom != nullptr);
    UnitScope tScope;
    const int nRow = PlainRow();
    UNIT * pObject = SpawnAt(t, nRow);
    REQUIRE(pObject != nullptr);
    POINT tAt = {};
    D2Common::Units::GetCoords(pObject, &tAt);
    ROOM * pRoom = D2Common::Units::UnitGetRoom(pObject);
    REQUIRE(pRoom != nullptr);
    const uint32_t nSizeX = D2Common::Units::UnitCalculateSizeX(pObject);
    const uint32_t nSizeY = D2Common::Units::UnitCalculateSizeY(pObject);
    // The case needs the object's own footprint free of players, monsters and corpses (0x8180).
    REQUIRE(D2Common::Collision::CheckCollisionVector(pRoom, tAt.x, tAt.y, nSizeX, nSizeY, 0x8180) == COLBIT_NONE);

    // Special3 with nothing in the way: mode 2 (Opened).
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_SPECIAL2);
    OMode::UpdateCollisionOnModeChange(t.pGame, nullptr, pObject->dwId);
    CHECK(ModeOf(pObject) == (uint32_t)OBJECT_MODE_OPENED);
    // Opened and clear: stays.
    OMode::UpdateCollisionOnModeChange(t.pGame, nullptr, pObject->dwId);
    CHECK(ModeOf(pObject) == (uint32_t)OBJECT_MODE_OPENED);

    // A monster's collision bit on the footprint: Opened goes to mode 5 (Special3).
    D2Common::Collision::AddCollision(pRoom, tAt.x, tAt.y, COLBIT_MONSTER);
    OMode::UpdateCollisionOnModeChange(t.pGame, nullptr, pObject->dwId);
    CHECK(ModeOf(pObject) == (uint32_t)OBJECT_MODE_SPECIAL2);
    // Special3 still blocked: stays.
    OMode::UpdateCollisionOnModeChange(t.pGame, nullptr, pObject->dwId);
    CHECK(ModeOf(pObject) == (uint32_t)OBJECT_MODE_SPECIAL2);
    // Neutral: only the check, no mode change.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
    OMode::UpdateCollisionOnModeChange(t.pGame, nullptr, pObject->dwId);
    CHECK(ModeOf(pObject) == (uint32_t)OBJECT_MODE_NEUTRAL);
    D2Common::Collision::RemoveCollision(pRoom, tAt.x, tAt.y, COLBIT_MONSTER);
}
