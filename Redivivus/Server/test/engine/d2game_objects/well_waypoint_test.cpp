// Redivivus' own code, not recovered from any Blizzard binary.
//
// Wells, waypoints and obelisks (D2Game ObjectsMode OperateFuncActivateHealingWell,
// OperateFuncActivateWaypoint, OperateFuncUseObelisk): the heal objects.txt Parm1 gives a well, its
// charges, the waypoint list packet, and the obelisk's gem check.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"

#include "Source/D2Common/Units/Units.h"

using namespace d2game_objects;

namespace {

namespace StatsEx = D2Common::Stats::StatsEx;

}  // namespace

TEST_CASE("d2game objects: a well heals Parm1/256 of maximum life and mana and spends a charge") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(1, "ObjWell");
    REQUIRE(tPlayer.Ok());
    const int nClass = FirstWithOperateFn(22);
    REQUIRE(nClass >= 0);
    D2ObjectsTxt * pTxt = ObjTxt(nClass);
    // objects.txt well: Parm0 750 (refill frames), Parm1 128 (heal / 256), Parm2 1, Parm3 3 (life and mana).
    CHECK(pTxt->Parm[1] == 128);
    CHECK(pTxt->Parm[3] == 3);
    UnitScope tScope;
    D2UnitStrc * pWell = SpawnObject(tPlayer.pUnit, nClass);
    REQUIRE(pWell != nullptr);
    // InitFuncWell: charges = Parm2 * 2.
    const uint8_t nCharges = pWell->pUnitData.pUnitDataObject->nShrineId;
    CHECK(nCharges == (uint8_t)(pTxt->Parm[2] * 2));

    D2UnitStrc * p = tPlayer.pUnit;
    const uint32_t nMaxLife = (uint32_t)StatsEx::GetMaxLifeFromUnit(p);
    const uint32_t nMaxMana = (uint32_t)StatsEx::GetMaxManaFromUnit(p);
    SetStat(p, UNITSTAT_hitpoints, 1 << 8);
    SetStat(p, UNITSTAT_mana, 0);
    Operate(p, pWell);
    // sObjmodeApplyWellHealing: current + (Parm1 * max >> 8), clamped to the maximum.
    uint32_t nLife = (1 << 8) + ((uint32_t)pTxt->Parm[1] * nMaxLife >> 8);
    uint32_t nMana = (uint32_t)pTxt->Parm[1] * nMaxMana >> 8;
    CHECK((uint32_t)Stat(p, UNITSTAT_hitpoints) == (nLife < nMaxLife ? nLife : nMaxLife));
    CHECK((uint32_t)Stat(p, UNITSTAT_mana) == (nMana < nMaxMana ? nMana : nMaxMana));
    CHECK(pWell->pUnitData.pUnitDataObject->nShrineId == nCharges - 1);

    // A player who needs nothing is not healed and spends no charge.
    SetStat(p, UNITSTAT_hitpoints, (int32_t)nMaxLife);
    SetStat(p, UNITSTAT_mana, (int32_t)nMaxMana);
    SetStat(p, UNITSTAT_stamina, StatsEx::GetMaxStaminaFromUnit(p));
    Operate(p, pWell);
    CHECK(pWell->pUnitData.pUnitDataObject->nShrineId == nCharges - 1);

    // The last charge spent; an empty well heals nothing.
    SetStat(p, UNITSTAT_hitpoints, 1 << 8);
    Operate(p, pWell);
    CHECK(pWell->pUnitData.pUnitDataObject->nShrineId == nCharges - 2);
    SetStat(p, UNITSTAT_hitpoints, 1 << 8);
    if (pWell->pUnitData.pUnitDataObject->nShrineId == 0) {
        Operate(p, pWell);
        CHECK(Stat(p, UNITSTAT_hitpoints) == 1 << 8);
    }
    // The refill event (event 2 at Parm0 + 1 frames) brings the fill back up over time.
    Tick(pTxt->Parm[0] + 2);
    CHECK(pWell->pUnitData.pUnitDataObject->nShrineId > 0);
}

TEST_CASE("d2game objects: a waypoint opens on first use and sends the waypoint list on the next") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "ObjWaypoint");
    REQUIRE(tPlayer.Ok());
    const int nClass = FirstWithOperateFn(23);
    REQUIRE(nClass >= 0);
    UnitScope tScope;
    D2UnitStrc * pWp = SpawnObject(tPlayer.pUnit, nClass);
    REQUIRE(pWp != nullptr);
    D2Common::Units::ChangeAnimMode(pWp, 0);
    tPlayer.Drain();
    CHECK(Operate(tPlayer.pUnit, pWp));
    // OperateFuncActivateWaypoint: Neutral -> Operating, no list yet.
    CHECK(ModeOf(pWp) == 1u);
    eD2UnitType eType = 0;
    uint32_t nGuid = 0;
    CHECK_FALSE(D2Game::UNIT::SUnit::GetInteractInfo(tPlayer.pUnit, &eType, &nGuid));
    CHECK(Operate(tPlayer.pUnit, pWp));
    // Operating: SCMD 0x63 with the waypoint's GUID, and the player interacts with it.
    REQUIRE(D2Game::UNIT::SUnit::GetInteractInfo(tPlayer.pUnit, &eType, &nGuid));
    CHECK(eType == UNIT_OBJECT);
    CHECK(nGuid == pWp->nUnitGUID);
    const std::vector<uint8_t> aStream = tPlayer.Drain();
    bool bFound = false;
    for (size_t i = 0; i + 5 <= aStream.size(); i++) {
        if (aStream[i] == 0x63 && D2GamePlayersTest::ReadU32(&aStream[i + 1]) == pWp->nUnitGUID) {
            bFound = true;
        }
    }
    CHECK(bFound);
    D2Game::UNIT::SUnit::ClearInteractInfo(tPlayer.pUnit);
}

TEST_CASE("d2game objects: an obelisk refuses a player with no gem in the pack") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "ObjObelisk");
    REQUIRE(tPlayer.Ok());
    const int nClass = FirstWithOperateFn(17);
    REQUIRE(nClass >= 0);
    UnitScope tScope;
    D2UnitStrc * pObelisk = SpawnObject(tPlayer.pUnit, nClass);
    REQUIRE(pObelisk != nullptr);
    D2Common::Units::ChangeAnimMode(pObelisk, 0);
    Operate(tPlayer.pUnit, pObelisk);
    // OperateFuncUseObelisk: without an item of type Gem only the sound plays; mode stays 0 and no
    // interaction starts.
    CHECK(ModeOf(pObelisk) == 0u);
    eD2UnitType eType = 0;
    uint32_t nGuid = 0;
    CHECK_FALSE(D2Game::UNIT::SUnit::GetInteractInfo(tPlayer.pUnit, &eType, &nGuid));
}
