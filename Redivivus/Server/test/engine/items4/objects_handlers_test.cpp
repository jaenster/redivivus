// Redivivus' own code, not recovered from any Blizzard binary.
//
// Small ObjectsMode handlers no operate path of the earlier cases reached: the stat shrine helpers,
// the stamina expiry, the revival heal, the waypoint finish, the simple activator, the reward item
// spawner, the Arcane Sanctuary portal and the Act IV portal guards, the portal-link early outs and
// the chest drop roll, each called with the argument InteractWithObject builds.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace items4;

namespace {

namespace OMode = D2Game::Objects::ObjectsMode;
namespace StatsEx = D2Common::Stats::StatsEx;

int32_t Base(UNIT * pUnit, eD2UnitStat eStat) {
    return StatsEx::GetUnitStat(pUnit, eStat, 0);
}

}  // namespace

TEST_CASE("items4: the stat shrine helpers add their amount to strength, dexterity, vitality, energy and skill points") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4StatShr");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    // 0x005851c0 str (stat 0), 0x00585180 dex (2), 0x005851a0 vit (3), 0x00585160 energy (1),
    // 0x00585220 newskills: AddUnitStat(unit, stat, amount, 0), answering 1.
    struct Row {
        uint32_t(__fastcall * pfn)(::SGAMEDATA *, UNIT *, int32_t);
        eD2UnitStat eStat;
    };
    const Row aRows[5] = {{OMode::ObjmodeShrineStrengthBoost, STATS_STRENGTH},
                          {OMode::ObjmodeShrineDexterityBoost, STATS_DEXTERITY},
                          {OMode::ObjmodeShrineVitalityBoost, STATS_VITALITY},
                          {OMode::ObjmodeShrineEnergyBoost, STATS_ENERGY},
                          {OMode::ObjmodeShrineSkillPointBoost, STATS_NEWSKILLS}};
    for (const Row & r : aRows) {
        CAPTURE((int)r.eStat);
        const int32_t nBefore = Base(pUnit, r.eStat);
        CHECK(r.pfn(tPlayer.pGame, pUnit, 7) == 1u);
        CHECK(Base(pUnit, r.eStat) == nBefore + 7);
        StatsEx::SetUnitStat(pUnit, r.eStat, nBefore, 0);
    }
}

TEST_CASE("items4: the health refill helper raises life and maximum life to the maximum plus amount * 256") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4HpShr");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const int32_t nMax = Base(pUnit, STATS_MAXHP);
    const int32_t nHp = Base(pUnit, STATS_HITPOINTS);
    const int32_t nMaxLife = StatsEx::StatsGetCurrentMaxHP(pUnit);
    // 0x005851e0: v = StatsGetCurrentMaxHP + (amount << 8); SetUnitStat(hitpoints 6, v), (maxhp 7, v).
    CHECK(OMode::ObjmodeShrineHealthRefill(tPlayer.pGame, pUnit, 10) == 1u);
    CHECK(Base(pUnit, STATS_MAXHP) == nMaxLife + 10 * 256);
    CHECK(Base(pUnit, STATS_HITPOINTS) == nMaxLife + 10 * 256);
    StatsEx::SetUnitStat(pUnit, STATS_MAXHP, nMax, 0);
    StatsEx::SetUnitStat(pUnit, STATS_HITPOINTS, nHp, 0);
}

TEST_CASE("items4: the stamina shrine's expiry fills stamina to its maximum") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4StamShr");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const int32_t nMax = StatsEx::GetMaxStaminaFromUnit(pUnit);
    REQUIRE(nMax > 256);
    StatsEx::SetUnitStat(pUnit, STATS_STAMINA, 256, 0);
    // 0x00583a40: DefaultExpireFunc, then SetUnitStat(stamina, GetMaxStaminaFromUnit).
    OMode::ShrineOnStaminaExpire(pUnit, UNIT_STATE_STAMINA, nullptr);
    CHECK(Base(pUnit, STATS_STAMINA) == nMax);
}

TEST_CASE("items4: HandleUnitRevival heals to maximum life and reports it only when life was short") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Revive");
    REQUIRE(tPlayer.Ok());
    UNIT * pUnit = tPlayer.pUnit;
    const int32_t nMax = StatsEx::StatsGetCurrentMaxHP(pUnit);
    // 0x005856a0: hitpoints < StatsGetCurrentMaxHP sets them to it and the flag.
    StatsEx::SetUnitStat(pUnit, STATS_HITPOINTS, nMax / 2, 0);
    bool bRevived = false;
    OMode::HandleUnitRevival(tPlayer.pGame, nullptr, pUnit, &bRevived);
    CHECK(bRevived);
    CHECK(Base(pUnit, STATS_HITPOINTS) == nMax);
    bRevived = false;
    OMode::HandleUnitRevival(tPlayer.pGame, nullptr, pUnit, &bRevived);
    CHECK_FALSE(bRevived);
    CHECK(Base(pUnit, STATS_HITPOINTS) == nMax);
}

TEST_CASE("items4: a finished waypoint goes back to mode 0 and object 0x151 only drops its player link") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4WpFin");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    const int nWaypoint = d2game_objects::FirstWithOperateFn(EngineTest::kOperateFnWaypoint);
    REQUIRE(nWaypoint >= 0);
    REQUIRE(nWaypoint != 0x151);
    UNIT * pWp = d2game_objects::SpawnObject(tPlayer.pUnit, nWaypoint, 4, 4);
    REQUIRE(pWp != nullptr);
    D2Common::Units::ChangeAnimMode(pWp, OBJECT_MODE_OPENED);
    // 0x00585550: class != 0x151 -> ChangeAnimMode(unit, 0).
    OMode::ObjmodeOnWaypointFinish(tPlayer.pGame, pWp);
    CHECK(d2game_objects::ModeOf(pWp) == 0u);
    UNIT * p151 = d2game_objects::SpawnObject(tPlayer.pUnit, 0x151, -4, 4);
    REQUIRE(p151 != nullptr);
    D2Common::Units::ChangeAnimMode(p151, OBJECT_MODE_OPENED);
    OMode::ObjmodeOnWaypointFinish(tPlayer.pGame, p151);
    CHECK(d2game_objects::ModeOf(p151) == 2u);
}

TEST_CASE("items4: the simple activator turns Neutral to Operating and Operating back to Neutral") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Simple");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(13);
    REQUIRE(nClass >= 0);
    UNIT * pObj = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 4, 4);
    REQUIRE(pObj != nullptr);
    D2Common::Units::ChangeAnimMode(pObj, OBJECT_MODE_NEUTRAL);
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pObj);
    // 0x005843a0: switch on the mode, always answering 0.
    CHECK(OMode::OperateFuncActivateSimple(&tArg) == 0);
    CHECK(d2game_objects::ModeOf(pObj) == 1u);
    CHECK(OMode::OperateFuncActivateSimple(&tArg) == 0);
    CHECK(d2game_objects::ModeOf(pObj) == 0u);
    D2Common::Units::ChangeAnimMode(pObj, OBJECT_MODE_OPENED);
    CHECK(OMode::OperateFuncActivateSimple(&tArg) == 0);
    CHECK(d2game_objects::ModeOf(pObj) == 2u);
}

TEST_CASE("items4: the reward spawner drops a Wirt's Leg only from an unopened object") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4WirtLeg");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(33);
    REQUIRE(nClass >= 0);
    UNIT * pObj = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 4, 4);
    REQUIRE(pObj != nullptr);
    D2Common::Units::ChangeAnimMode(pObj, OBJECT_MODE_NEUTRAL);
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pObj);
    // 0x00583e70: only in mode 0 (Death in the object sense); dwDropItemCode 'leg ', RewardItemToDrop,
    // then mode 1. It always answers 1.
    CHECK(OMode::OperateFuncSpawnRewardItem(&tArg) == 1);
    CHECK(d2game_objects::ModeOf(pObj) == 1u);
    int nLegs = 0;
    for (UNIT * p : d2game_objects::AddedOfType(tScope, UNIT_ITEM)) {
        nLegs += p->nClassId == d2game_items::ClassIdOf("leg") ? 1 : 0;
    }
    CHECK(nLegs == 1);
    // Opened (mode 1): nothing more.
    CHECK(OMode::OperateFuncSpawnRewardItem(&tArg) == 1);
    nLegs = 0;
    for (UNIT * p : d2game_objects::AddedOfType(tScope, UNIT_ITEM)) {
        nLegs += p->nClassId == d2game_items::ClassIdOf("leg") ? 1 : 0;
    }
    CHECK(nLegs == 1);
}

TEST_CASE("items4: the Arcane Sanctuary portal opens from mode 0 and does nothing in another level") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4ArcPort");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(34);
    REQUIRE(nClass >= 0);
    UNIT * pObj = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 4, 4);
    REQUIRE(pObj != nullptr);
    D2Common::Units::ChangeAnimMode(pObj, OBJECT_MODE_NEUTRAL);
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pObj);
    // 0x005846b0: mode 0 -> mode 1 with the open event; otherwise only levels 74 and 54 warp.
    CHECK(OMode::OperateFuncA2Q4ArcaneSanctuaryPortal(&tArg) == 0);
    CHECK(d2game_objects::ModeOf(pObj) == 1u);
    CHECK(OMode::OperateFuncA2Q4ArcaneSanctuaryPortal(&tArg) == 0);
    CHECK(d2game_objects::ModeOf(pObj) == 1u);
    CHECK(LevelOf(tPlayer.pUnit) == LEVEL_RogueEncampment);
}

TEST_CASE("items4: the Hell portal to Act IV refuses a player without The Guardian done and a closed portal") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4HellPort");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(46);
    REQUIRE(nClass >= 0);
    UNIT * pObj = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 4, 4);
    REQUIRE(pObj != nullptr);
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pObj);
    // 0x00584750: mode 0 answers 0 at once; a new character has neither quest state of The Guardian.
    D2Common::Units::ChangeAnimMode(pObj, OBJECT_MODE_NEUTRAL);
    CHECK(OMode::OperateFuncPortalToAct4(&tArg) == 0);
    D2Common::Units::ChangeAnimMode(pObj, OBJECT_MODE_OPENED);
    D2BitBufferStrc * pQuests = D2Game::Quests::QUESTS::GetQuestBitBuffer(tPlayer.pGame, tPlayer.pUnit);
    REQUIRE(pQuests != nullptr);
    REQUIRE_FALSE(D2Common::QuestRecord::GetQuestState(pQuests, QUEST_TheGuardian, QUESTSTATE_Completed));
    CHECK(OMode::OperateFuncPortalToAct4(&tArg) == 0);
    CHECK(LevelOf(tPlayer.pUnit) == LEVEL_RogueEncampment);
}

TEST_CASE("items4: FinalizePortalLink leaves a missing, foreign or already linked portal alone") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4PortLink");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    // 0x00585580: the GUID must name an object of class 0x3b, not linked (portal flag 1).
    OMode::ObjmodeFinalizePortalLink(tPlayer.pGame, tPlayer.pUnit, 0x7ffffff0u, LEVEL_ColdPlains);
    const int nOther = d2game_objects::FirstWithOperateFn(1);
    REQUIRE(nOther >= 0);
    REQUIRE(nOther != 0x3b);
    UNIT * pOther = d2game_objects::SpawnObject(tPlayer.pUnit, nOther, 4, 4);
    REQUIRE(pOther != nullptr);
    const uint8_t nOtherShrine = pOther->uTypeData.pUnitDataObject->nShrineId;
    OMode::ObjmodeFinalizePortalLink(tPlayer.pGame, tPlayer.pUnit, pOther->dwId, LEVEL_ColdPlains);
    CHECK(pOther->uTypeData.pUnitDataObject->nShrineId == nOtherShrine);
    UNIT * pPortal = d2game_objects::SpawnObject(tPlayer.pUnit, 0x3b, -4, 4);
    REQUIRE(pPortal != nullptr);
    D2Common::Units::SetObjectPortalFlags(pPortal, 1);
    const uint8_t nShrine = pPortal->uTypeData.pUnitDataObject->nShrineId;
    OMode::ObjmodeFinalizePortalLink(tPlayer.pGame, tPlayer.pUnit, pPortal->dwId, LEVEL_ColdPlains);
    CHECK(pPortal->uTypeData.pUnitDataObject->nShrineId == nShrine);
    CHECK(D2Common::Units::GetObjectPortalFlags(pPortal) == 1);
}

TEST_CASE("items4: ObjmodeRollChestDrops rolls the chest treasure only on a seed roll of 20 or less out of 100") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4ChestRoll");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    const int nClass = d2game_objects::FirstWithOperateFn(1);
    REQUIRE(nClass >= 0);
    UNIT * pChest = d2game_objects::SpawnObject(tPlayer.pUnit, nClass, 4, 4);
    REQUIRE(pChest != nullptr);
    D2ObjectOperateFnArg tArg = OperateArg(tPlayer.pUnit, pChest);
    // A seed of our own, stepped until each side of the 0x00586680 gate (roll % 100 <= 0x14) comes up.
    D2SeedStrc tSeed;
    tArg.pSeed = &tSeed;
    bool bSawMiss = false;
    bool bSawHit = false;
    for (uint32_t n = 1; n < 400 && !(bSawMiss && bSawHit); n++) {
        D2Common::Seed::InitSeedParam666(&tSeed, (int32_t)(n * 7919u));
        D2SeedStrc tPeek = tSeed;
        const bool bHit = D2_SeedRoll(&tPeek) % 100 <= 0x14;
        if ((bHit && bSawHit) || (!bHit && bSawMiss)) {
            continue;
        }
        const size_t nItems = d2game_objects::AddedOfType(tScope, UNIT_ITEM).size();
        UNIT ** pResult = OMode::ObjmodeRollChestDrops(&tArg);
        if (bHit) {
            bSawHit = true;
            // RollChestDrops returns the first dropped item (or null when the class rolled NoDrop).
            if (pResult) {
                CHECK(d2game_objects::AddedOfType(tScope, UNIT_ITEM).size() > nItems);
            }
        } else {
            bSawMiss = true;
            CHECK(pResult == nullptr);
            CHECK(d2game_objects::AddedOfType(tScope, UNIT_ITEM).size() == nItems);
        }
    }
    CHECK(bSawHit);
    CHECK(bSawMiss);
}
