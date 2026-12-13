// Redivivus' own code, not recovered from any Blizzard binary.
//
// Travelling through objects: the 0x49 waypoint packet (ReceiveTakeWaypoint -> ObjectsMode
// TakeWaypoint) and a town portal opened from the belt with 0x26 (UseItemAtCoords ->
// TownPortalScrollSpell) and walked through both ways (OperateFuncPortal), by a joined player.
#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Waypoints.h"
#include "Source/D2Game/Player/Player.h"
#include "Source/D2Game/Player/PlayerMsg.h"

using namespace d2game_items3;

namespace {

// objects.txt: 59 (0x3b) is the town portal OperateFuncPortal special-cases.
constexpr int kTownPortal = 0x3b;

int16_t WaypointId(eD2LevelId eLevel) {
    int16_t nId = -1;
    REQUIRE(D2Common::Waypoints::FindWaypointIdByLevelId(eLevel, &nId));
    return nId;
}

Pkt TakeWaypoint(uint32_t nGuid, uint32_t nLevel) {
    return Pkt(0x49).U32(nGuid).U16(nLevel).U16(0);
}

}  // namespace

TEST_CASE("d2game items3: 0x49 takes an enabled waypoint to its level and back to town") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "I3Waypoint");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    REQUIRE(LevelOf(pUnit) == LEVEL_RogueEncampment);
    const int nClass = d2game_objects::FirstWithOperateFn(EngineTest::kOperateFnWaypoint);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pWp = d2game_objects::SpawnObject(pUnit, nClass, 2, 2);
    REQUIRE(pWp != nullptr);
    D2WaypointStrc * pWaypoints = D2Game::PLAYER::PlayerMsg::GetWaypointsForCurrentDifficulty(tPlayer.pGame, pUnit);
    REQUIRE(pWaypoints != nullptr);
    const int16_t nColdPlains = WaypointId(LEVEL_ColdPlains);
    // levels.txt: the Cold Plains carry waypoint 1, the first after the Rogue Encampment's 0.
    CHECK(nColdPlains == 1);
    CHECK(WaypointId(LEVEL_RogueEncampment) == 0);

    // sPlayerCanInteractWithWaypoint: an unknown GUID is bad target, a level past levels.txt bad
    // params, a waypoint the player has not found bad data (CheckWaypoint answers 0).
    CHECK(Send(tPlayer, TakeWaypoint(0x7fffff00, LEVEL_ColdPlains)) == kBadTarget);
    CHECK(Send(tPlayer, TakeWaypoint(pWp->nUnitGUID, 0x7fff)) == kBadParams);
    if (!D2Common::Waypoints::CheckWaypoint(pWaypoints, (uint16_t)nColdPlains)) {
        CHECK(Send(tPlayer, TakeWaypoint(pWp->nUnitGUID, LEVEL_ColdPlains)) == kBadData);
        CHECK(LevelOf(pUnit) == LEVEL_RogueEncampment);
    }
    // A wrong packet size is bad params before anything else.
    {
        Pkt tShort(0x49);
        tShort.U32(pWp->nUnitGUID).U16(LEVEL_ColdPlains);
        CHECK(Send(tPlayer, tShort) == kBadParams);
    }
    D2Common::Waypoints::EnableWaypoint(pWaypoints, (uint16_t)WaypointId(LEVEL_RogueEncampment));
    // The waypoint's own level: TakeWaypoint returns without moving (eCurLevel == eLevel).
    CHECK(Send(tPlayer, TakeWaypoint(pWp->nUnitGUID, LEVEL_RogueEncampment)) == kOk);
    CHECK(LevelOf(pUnit) == LEVEL_RogueEncampment);

    D2Common::Waypoints::EnableWaypoint(pWaypoints, (uint16_t)nColdPlains);
    CHECK(Send(tPlayer, TakeWaypoint(pWp->nUnitGUID, LEVEL_ColdPlains)) == kOk);
    // InitLevel moved the player into the Cold Plains.
    CHECK(LevelOf(pUnit) == LEVEL_ColdPlains);

    // A waypoint in the Cold Plains takes it back: a town level warps with spawn mask 0xd.
    D2UnitStrc * pWp2 = d2game_objects::SpawnObject(pUnit, nClass, 2, 2);
    REQUIRE(pWp2 != nullptr);
    CHECK(LevelOf(pWp2) == LEVEL_ColdPlains);
    CHECK(Send(tPlayer, TakeWaypoint(pWp2->nUnitGUID, LEVEL_RogueEncampment)) == kOk);
    CHECK(LevelOf(pUnit) == LEVEL_RogueEncampment);
    D2Game::UNIT::SUnit::ClearInteractInfo(pUnit);
}

TEST_CASE("d2game items3: a belt town portal scroll opens a portal pair that carries the owner both ways") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "I3Portal");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    REQUIRE(LevelOf(pUnit) == LEVEL_ColdPlains);
    REQUIRE(ObjectsOf(kTownPortal).empty());

    // The starter tsc (grid 9,3) swaps with the belt's first hp1 (0x19, 0x25), the potion goes to the grid.
    D2UnitStrc * pTsc = FindCarried(pUnit, "tsc");
    REQUIRE(pTsc != nullptr);
    const uint32_t nTsc = UnitGetId(pTsc);
    D2UnitStrc * pPotion = nullptr;
    for (D2UnitStrc * p = D2Common::INVENTORY::Inventory::GetFirstItem(pUnit->pInventory); p;
         p = D2Common::INVENTORY::Inventory::GetNextItem(p)) {
        if (UnitGetMode(p) == eD2ItemAnimMode_ns::Belt) {
            pPotion = p;
            break;
        }
    }
    REQUIRE(pPotion != nullptr);
    REQUIRE(Send(tPlayer, Pkt(0x19).U32(nTsc)) == kOk);
    REQUIRE(Send(tPlayer, Pkt(0x25).U32(nTsc).U32(UnitGetId(pPotion))) == kOk);
    REQUIRE(UnitGetMode(pTsc) == eD2ItemAnimMode_ns::Belt);
    REQUIRE(HandItem(pUnit) == pPotion);
    REQUIRE(Send(tPlayer, Pkt(0x18).U32(UnitGetId(pPotion)).U32(0).U32(0).U32(0)) == kOk);

    // 0x26 on the scroll: UseItemAtCoords casts misc.txt tsc's pSpell 2 and uses the scroll up.
    CHECK(Send(tPlayer, Pkt(0x26).U32(nTsc).U32(0).U32(0)) == kOk);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nTsc) == nullptr);
    const std::vector<D2UnitStrc *> aField = ObjectsOf(kTownPortal, LEVEL_ColdPlains);
    const std::vector<D2UnitStrc *> aTown = ObjectsOf(kTownPortal, LEVEL_RogueEncampment);
    REQUIRE(aField.size() == 1);
    REQUIRE(aTown.size() == 1);
    const uint32_t nFieldGuid = aField[0]->nUnitGUID;
    const uint32_t nTownGuid = aTown[0]->nUnitGUID;
    // The player remembers its field portal (GetPlayerUniqueId), which OperateFuncPortal compares.
    CHECK(D2Game::PLAYER::Player::GetPlayerUniqueId(pUnit) == nFieldGuid);
    // Each portal's objects.txt nShrineId slot holds the level it leads to.
    CHECK(aField[0]->pUnitData.pUnitDataObject->nShrineId == LEVEL_RogueEncampment);
    CHECK(aTown[0]->pUnitData.pUnitDataObject->nShrineId == LEVEL_ColdPlains);

    // Through the field portal: beside the town one, marked just_portaled for 75 frames.
    tPlayer.Drain();
    d2game_objects::Operate(pUnit, aField[0]);
    CHECK(LevelOf(pUnit) == LEVEL_RogueEncampment);
    CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, STATE_just_portaled));
    // The portal's flags gain 5 (GetObjectPortalFlags | 5).
    CHECK((D2Common::Units::GetObjectPortalFlags(aField[0]) & 5) == 5);

    // Back through the town portal: the owner taking its own pair back closes both.
    D2UnitStrc * pTownPortal = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_OBJECT, nTownGuid);
    REQUIRE(pTownPortal != nullptr);
    d2game_objects::Operate(pUnit, pTownPortal);
    CHECK(LevelOf(pUnit) == LEVEL_ColdPlains);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_OBJECT, nFieldGuid) == nullptr);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_OBJECT, nTownGuid) == nullptr);
    D2Game::UNIT::SUnit::ClearInteractInfo(pUnit);
}
