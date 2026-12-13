// Redivivus' own code, not recovered from any Blizzard binary.
//
// The waypoint request (C->S 0x49, ReceiveTakeWaypoint 0054c5d0 and its check
// sPlayerCanInteractWithWaypoint) and the object branch of InteractOrPick (00548b00): the hostile
// delay, the range (10 subtiles, 0x16 for class 1), the destination checks, and the walk or operate
// choice for an object.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"

#include "Source/D2Common/Units/Units.h"
#include "Source/D2Common/Waypoints.h"
#include "Source/D2Game/Player/PlayerMsg.h"

using namespace d2game_objects;

namespace player3_wp {

namespace PM = D2Game::PLAYER::PlayerMsg;

// levels.txt: Rogue Encampment 1 (waypoint 0), Blood Moor 2 (no waypoint), Cold Plains 3 (waypoint 1).
constexpr uint16_t kRogueEncampment = 1;
constexpr uint16_t kBloodMoor = 2;
constexpr uint16_t kColdPlains = 3;

eD2ServerIncomingStatus Take(D2UnitStrc * pPlayer, uint32_t nGuid, uint16_t nArea) {
    D2CCmdWarpToWaypointStrc t;
    memset(&t, 0, sizeof(t));
    t.nCmd = 0x49;
    t.nWaypointGUID = nGuid;
    t.nWaypointId = nArea;
    return PM::ReceiveTakeWaypoint(Town().pGame, pPlayer, &t, 9);
}

D2UnitStrc * Waypoint(D2UnitStrc * pPlayer, int nDx, int nDy) {
    const int nClass = FirstWithOperateFn(23);
    if (nClass < 0) {
        return nullptr;
    }
    D2UnitStrc * pWp = SpawnObject(pPlayer, nClass, nDx, nDy);
    if (pWp) {
        D2Common::Units::ChangeAnimMode(pWp, 0);
    }
    return pWp;
}

bool Interacting(D2UnitStrc * pPlayer, D2UnitStrc * pObject) {
    eD2UnitType eType = 0;
    uint32_t nGuid = 0;
    return D2Game::UNIT::SUnit::GetInteractInfo(pPlayer, &eType, &nGuid) && eType == UNIT_OBJECT && nGuid == pObject->nUnitGUID;
}

}  // namespace player3_wp

using namespace player3_wp;

TEST_CASE("player3: a waypoint request is checked for the hostile delay, the waypoint and the destination") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "P3Waypoint");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    D2UnitStrc * pWp = Waypoint(tPlayer.pUnit, 3, 3);
    REQUIRE(pWp != nullptr);
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(tPlayer.pUnit);
    REQUIRE(pData != nullptr);
    // Turned hostile less than 10 s ago: refused with BAD_TARGET.
    const DWORD nSavedDelay = pData->dwHostileDelayTick;
    pData->dwHostileDelayTick = GetTickCount();
    CHECK(Take(tPlayer.pUnit, pWp->nUnitGUID, kRogueEncampment) == SERVERSTATUS_BAD_TARGET);
    pData->dwHostileDelayTick = nSavedDelay;
    // No such object: the check answers 1 and the handler passes it on.
    CHECK((int)Take(tPlayer.pUnit, 0x7ffffff0u, kRogueEncampment) == 1);
    // A level number past levels.txt, and a level with no waypoint: BAD_PARAMS.
    CHECK(Take(tPlayer.pUnit, pWp->nUnitGUID, 1000) == SERVERSTATUS_BAD_PARAMS);
    CHECK(Take(tPlayer.pUnit, pWp->nUnitGUID, kBloodMoor) == SERVERSTATUS_BAD_PARAMS);
    // The Cold Plains waypoint not yet found: 2, and the interaction with this waypoint ends.
    D2WaypointStrc * pFound = PM::GetWaypointsForCurrentDifficulty(Town().pGame, tPlayer.pUnit);
    REQUIRE(pFound != nullptr);
    int16_t nColdPlainsWp = -1;
    REQUIRE(D2Common::Waypoints::FindWaypointIdByLevelId((eD2LevelId)kColdPlains, &nColdPlainsWp));
    CHECK(nColdPlainsWp == 1);
    REQUIRE_FALSE(D2Common::Waypoints::CheckWaypoint(pFound, (uint16_t)nColdPlainsWp));
    CHECK(Operate(tPlayer.pUnit, pWp));
    CHECK(Operate(tPlayer.pUnit, pWp));
    REQUIRE(Interacting(tPlayer.pUnit, pWp));
    tPlayer.Drain();
    CHECK((int)Take(tPlayer.pUnit, pWp->nUnitGUID, kColdPlains) == 2);
    CHECK_FALSE(Interacting(tPlayer.pUnit, pWp));
}

TEST_CASE("player3: a waypoint further than 10 subtiles is out of reach except for class 1") {
    OBJECTS_TEST_REQUIRE_TOWN();
    {
        TestPlayer tPlayer(0, "P3WpFar0");
        REQUIRE(tPlayer.Ok());
        UnitScope tScope;
        D2UnitStrc * pWp = Waypoint(tPlayer.pUnit, 14, 0);
        REQUIRE(pWp != nullptr);
        CHECK(Take(tPlayer.pUnit, pWp->nUnitGUID, kBloodMoor) == SERVERSTATUS_BAD_TARGET);
    }
    {
        TestPlayer tPlayer(1, "P3WpFar1");
        REQUIRE(tPlayer.Ok());
        UnitScope tScope;
        D2UnitStrc * pWp = Waypoint(tPlayer.pUnit, 14, 0);
        REQUIRE(pWp != nullptr);
        // In reach (0x16), so the destination check decides.
        CHECK(Take(tPlayer.pUnit, pWp->nUnitGUID, kBloodMoor) == SERVERSTATUS_BAD_PARAMS);
    }
}

// InteractOrPick, UNIT_OBJECT: an object in mode 8 or above is refused, one in interact range is
// operated (the player's path is cleared), one further away is walked to (sStartModeID).
TEST_CASE("player3: interacting with an object operates it in reach and refuses a dead one") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "P3Object");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    D2UnitStrc * pWp = Waypoint(tPlayer.pUnit, 2, 2);
    REQUIRE(pWp != nullptr);
    const uint32_t nMode = pWp->eAnimMode.eObjectMode;
    pWp->eAnimMode.eObjectMode = (decltype(pWp->eAnimMode.eObjectMode))8;
    CHECK(PM::InteractOrPick(tPlayer.pUnit, UNIT_OBJECT, pWp->nUnitGUID, 0, Town().pGame) == SERVERSTATUS_BAD_PARAMS);
    pWp->eAnimMode.eObjectMode = (decltype(pWp->eAnimMode.eObjectMode))nMode;
    CHECK(PM::InteractOrPick(tPlayer.pUnit, UNIT_OBJECT, pWp->nUnitGUID, 0, Town().pGame) == SERVERSTATUS_OK);
    // The waypoint opened (Neutral -> Operating), as a direct operate does.
    CHECK(ModeOf(pWp) == 1u);
    D2Game::UNIT::SUnit::ClearInteractInfo(tPlayer.pUnit);
}
