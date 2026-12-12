// Redivivus' own code, not recovered from any Blizzard binary.
//
// Shrines (D2Game ObjectsMode OperateFuncActivateShrine and the Shrines*Func handlers): a shrine
// object set to each shrines.txt row, operated by a player, checked against the row's Arg0, Arg1 and
// duration and the effect the handler's decompilation gives.
#include "Redivivus/Server/test/engine/d2game_objects/objects_fixture.h"

#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Monsters/Spawn.h"

using namespace d2game_objects;

namespace {

namespace StatsEx = D2Common::Stats::StatsEx;

D2ShrinesTxt * ShrineRow(int nCode) {
    return D2Common::DATATBLS::ObjectTbls::ShrinesGetLine(nCode);
}

// A shrine object (objects.txt OperateFn 2) set to the shrines.txt row, in mode 0 as the init leaves it.
D2UnitStrc * SpawnShrine(D2UnitStrc * pPlayer, int nCode) {
    const int nClass = FirstWithOperateFn(2);
    if (nClass < 0) {
        return nullptr;
    }
    D2UnitStrc * pShrine = SpawnObject(pPlayer, nClass);
    if (!pShrine) {
        return nullptr;
    }
    D2Common::Units::SetShrineTxtRecordInObjectData(pShrine, ShrineRow(nCode));
    pShrine->pUnitData.pUnitDataObject->nShrineId = (uint8_t)nCode;
    pShrine->pUnitData.pUnitDataObject->nActivatingPlayerGUID = 0;
    D2Common::Units::ChangeAnimMode(pShrine, 0);
    return pShrine;
}

// Life and mana at half, so the refills and exchanges have room to move.
void HalfLifeAndMana(D2UnitStrc * pPlayer) {
    SetStat(pPlayer, UNITSTAT_hitpoints, StatsEx::GetMaxLifeFromUnit(pPlayer) / 2);
    SetStat(pPlayer, UNITSTAT_mana, StatsEx::GetMaxManaFromUnit(pPlayer) / 2);
}

}  // namespace

TEST_CASE("d2game objects: shrines.txt has the 23 1.14d shrines with their Arg0 and Arg1") {
    ENGINE_TEST_REQUIRE_DATA();
    // shrines.txt 1.14d: rows 0 (None) .. 22 (Poison Shrine), code equal to the row.
    CHECK(D2Common::DATATBLS::ObjectTbls::GetShrinesSize() == 23);
    CHECK(ShrineRow(4)->dwArg0 == 50);
    CHECK(ShrineRow(4)->dwArg1 == 500);
    CHECK(ShrineRow(8)->dwArg0 == 75);
    CHECK(ShrineRow(8)->dwDurationInFrames == 3600);
    for (int i = 0; i < 23; i++) {
        CHECK(ShrineRow(i)->nCode == i);
    }
}

TEST_CASE("d2game objects: a refill shrine fills life and mana and marks the shrine used by the player") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(1, "ObjShrine1");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, 1);
    REQUIRE(pShrine != nullptr);
    HalfLifeAndMana(tHero.pUnit);
    CHECK(Operate(tHero.pUnit, pShrine));
    CHECK(Stat(tHero.pUnit, UNITSTAT_hitpoints) == StatsEx::GetMaxLifeFromUnit(tHero.pUnit));
    CHECK(Stat(tHero.pUnit, UNITSTAT_mana) == StatsEx::GetMaxManaFromUnit(tHero.pUnit));
    // OperateFuncActivateShrine: activating GUID + 1, mode 1 (operating), the update flag.
    CHECK(pShrine->pUnitData.pUnitDataObject->nActivatingPlayerGUID == (int32_t)tHero.pUnit->nUnitGUID + 1);
    CHECK(ModeOf(pShrine) == 1);
    CHECK((pShrine->eUnitFlags & UNITFLAG_DOUPDATE) != 0);
    CHECK(pShrine->pHoverText != nullptr);
    // A used shrine refuses a second activation (the nActivatingPlayerGUID guard).
    HalfLifeAndMana(tHero.pUnit);
    CHECK_FALSE(Operate(tHero.pUnit, pShrine));
    CHECK(Stat(tHero.pUnit, UNITSTAT_hitpoints) == StatsEx::GetMaxLifeFromUnit(tHero.pUnit) / 2);
}

TEST_CASE("d2game objects: health and mana boost shrines top up their own pool only") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(1, "ObjShrine1");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pHealth = SpawnShrine(tHero.pUnit, 2);
    D2UnitStrc * pMana = SpawnShrine(tHero.pUnit, 3);
    REQUIRE(pHealth != nullptr);
    REQUIRE(pMana != nullptr);
    const int32_t nMaxLife = StatsEx::GetMaxLifeFromUnit(tHero.pUnit);
    const int32_t nMaxMana = StatsEx::GetMaxManaFromUnit(tHero.pUnit);
    HalfLifeAndMana(tHero.pUnit);
    CHECK(Operate(tHero.pUnit, pHealth));
    // ShrinesHealthBoostFunc adds max - current life; mana untouched.
    CHECK(Stat(tHero.pUnit, UNITSTAT_hitpoints) == nMaxLife);
    CHECK(Stat(tHero.pUnit, UNITSTAT_mana) == nMaxMana / 2);
    HalfLifeAndMana(tHero.pUnit);
    CHECK(Operate(tHero.pUnit, pMana));
    CHECK(Stat(tHero.pUnit, UNITSTAT_mana) == nMaxMana);
    CHECK(Stat(tHero.pUnit, UNITSTAT_hitpoints) == nMaxLife / 2);
}

TEST_CASE("d2game objects: the exchange shrines move Arg0 percent of one pool times Arg1 percent into the other") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(1, "ObjShrine1");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pHealthEx = SpawnShrine(tHero.pUnit, 4);
    D2UnitStrc * pManaEx = SpawnShrine(tHero.pUnit, 5);
    REQUIRE(pHealthEx != nullptr);
    REQUIRE(pManaEx != nullptr);

    // ShrinesHealthExchangeFunc: delta = (Arg0 * (hp >> 8) / 100) << 8 off life, Arg1 * delta / 100
    // onto mana, with AddUnitStat and no clamp (shrines.txt: "gives 5 times that number to current mana").
    SetStat(tHero.pUnit, UNITSTAT_hitpoints, 40 << 8);
    SetStat(tHero.pUnit, UNITSTAT_mana, 0);
    CHECK(Operate(tHero.pUnit, pHealthEx));
    const int32_t nDelta = (50 * 40 / 100) << 8;
    CHECK(Stat(tHero.pUnit, UNITSTAT_hitpoints) == (40 << 8) - nDelta);
    const int32_t nManaGain = 500 * nDelta / 100;
    CHECK(Stat(tHero.pUnit, UNITSTAT_mana) == nManaGain);

    // ShrinesManaExchangeFunc: Arg0 percent of mana off, Arg1 percent of that onto life.
    SetStat(tHero.pUnit, UNITSTAT_mana, 10 << 8);
    SetStat(tHero.pUnit, UNITSTAT_hitpoints, 1 << 8);
    CHECK(Operate(tHero.pUnit, pManaEx));
    const int32_t nManaDelta = 50 * (10 << 8) / 100;
    CHECK(Stat(tHero.pUnit, UNITSTAT_mana) == (10 << 8) - nManaDelta);
    CHECK(Stat(tHero.pUnit, UNITSTAT_hitpoints) == (1 << 8) + 500 * nManaDelta / 100);
}

TEST_CASE("d2game objects: booster shrines put their states.txt shrine state and stat on the player") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(1, "ObjShrine1");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    // shrines.txt code -> states.txt state (shrine_armor 128 .. shrine_experience 137) and the stat
    // the description names, raised by Arg0 (sObjmodeGetModifiedStatValueFromShrine returns Arg0
    // unchanged for these stats).
    struct Case {
        int nCode;
        eD2States eState;
        eD2UnitStat eStat;
    };
    const Case aCases[] = {
        {6, STATE_shrine_armor, UNITSTAT_skill_armor_percent},
        {8, STATE_shrine_resist_fire, UNITSTAT_fireresist},
        {9, STATE_shrine_resist_cold, UNITSTAT_coldresist},
        {10, STATE_shrine_resist_lightning, UNITSTAT_lightresist},
        {11, STATE_shrine_resist_poison, UNITSTAT_poisonresist},
        {13, STATE_shrine_mana_regen, UNITSTAT_manarecoverybonus},
        {15, STATE_shrine_experience, UNITSTAT_item_addexperience},
    };
    for (const Case & c : aCases) {
        CAPTURE(c.nCode);
        const int32_t nBefore = Stat(tHero.pUnit, c.eStat);
        D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, c.nCode);
        REQUIRE(pShrine != nullptr);
        CHECK(Operate(tHero.pUnit, pShrine));
        CHECK(StatsEx::GetStatsByState(tHero.pUnit, c.eState) != nullptr);
        CHECK(Stat(tHero.pUnit, c.eStat) == nBefore + (int32_t)ShrineRow(c.nCode)->dwArg0);
    }
}

TEST_CASE("d2game objects: combat, skill and stamina shrines set their states") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(0, "ObjShrine0");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pCombat = SpawnShrine(tHero.pUnit, 7);
    D2UnitStrc * pSkill = SpawnShrine(tHero.pUnit, 12);
    D2UnitStrc * pStamina = SpawnShrine(tHero.pUnit, 14);
    REQUIRE(pCombat != nullptr);
    REQUIRE(pSkill != nullptr);
    REQUIRE(pStamina != nullptr);
    const int32_t nDamagePct = Stat(tHero.pUnit, UNITSTAT_damagepercent);
    CHECK(Operate(tHero.pUnit, pCombat));
    CHECK(StatsEx::GetStatsByState(tHero.pUnit, STATE_shrine_combat) != nullptr);
    // ShrinesCombatBoostFunc: damagepercent + Arg1 (200).
    CHECK(Stat(tHero.pUnit, UNITSTAT_damagepercent) == nDamagePct + 200);
    CHECK(Operate(tHero.pUnit, pSkill));
    CHECK(StatsEx::GetStatsByState(tHero.pUnit, STATE_shrine_skill) != nullptr);
    SetStat(tHero.pUnit, UNITSTAT_stamina, 0);
    CHECK(Operate(tHero.pUnit, pStamina));
    CHECK(StatsEx::GetStatsByState(tHero.pUnit, STATE_shrine_stamina) != nullptr);
    // ShrinesStaminaBoostFunc fills stamina to the maximum first, and adds staminarecoverybonus 1000.
    CHECK(Stat(tHero.pUnit, UNITSTAT_stamina) >= StatsEx::GetMaxStaminaFromUnit(tHero.pUnit));
    CHECK(Stat(tHero.pUnit, UNITSTAT_staminarecoverybonus) >= 1000);
}

TEST_CASE("d2game objects: the shrine of Enirhs reverses the character's name") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(2, "abcdef");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(tHero.pUnit);
    REQUIRE(pData != nullptr);
    std::string sName = pData->szCharName;
    REQUIRE(sName.size() > 1);
    D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, 16);
    REQUIRE(pShrine != nullptr);
    CHECK(Operate(tHero.pUnit, pShrine));
    CHECK(std::string(pData->szCharName) == std::string(sName.rbegin(), sName.rend()));
}

TEST_CASE("d2game objects: exploding and poison shrines drop Arg0..Arg1 potions of their kind") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(3, "ObjShrine3");
    REQUIRE(tHero.Ok());
    // Exploding shrine: "opm " (exploding potion); poison shrine: "gpm " (the decompiled item codes).
    struct Case {
        int nCode;
        const char * szCode;
    };
    const Case aCases[] = {{21, "opm"}, {22, "gpm"}};
    for (const Case & c : aCases) {
        CAPTURE(c.nCode);
        UnitScope tScope;
        D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, c.nCode);
        REQUIRE(pShrine != nullptr);
        CHECK(Operate(tHero.pUnit, pShrine));
        const int32_t nClass = d2game_items::ClassIdOf(c.szCode);
        int nPotions = 0;
        for (D2UnitStrc * p : AddedOfType(tScope, UNIT_ITEM)) {
            nPotions += p->nClassId == nClass ? 1 : 0;
        }
        CHECK(nPotions >= (int)ShrineRow(c.nCode)->dwArg0);
        CHECK(nPotions <= (int)ShrineRow(c.nCode)->dwArg1);
        // The ring of six missiles (aMissileOffsets) fired around the shrine.
        CHECK(AddedOfType(tScope, UNIT_MISSILE).size() >= 6);
    }
}

TEST_CASE("d2game objects: a gem shrine with no gem in the pack gives a chipped gem") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(4, "ObjShrine4");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, 18);
    REQUIRE(pShrine != nullptr);
    CHECK(Operate(tHero.pUnit, pShrine));
    // ShrinesGemShrineFunc: one of gcw/gcr/gcg/gcb/gcy/gcv.
    const char * aChipped[] = {"gcw", "gcr", "gcg", "gcb", "gcy", "gcv"};
    int nGems = 0;
    for (D2UnitStrc * p : AddedOfType(tScope, UNIT_ITEM)) {
        for (const char * sz : aChipped) {
            nGems += p->nClassId == d2game_items::ClassIdOf(sz) ? 1 : 0;
        }
    }
    CHECK(nGems == 1);
}

TEST_CASE("d2game objects: a storm shrine takes Arg0 percent of the player's life and fires fireballs") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(5, "ObjShrine5");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, 19);
    REQUIRE(pShrine != nullptr);
    const int32_t nMaxLife = StatsEx::GetMaxLifeFromUnit(tHero.pUnit);
    SetStat(tHero.pUnit, UNITSTAT_hitpoints, nMaxLife);
    CHECK(Operate(tHero.pUnit, pShrine));
    // Storm shrine: "all players and monsters lose 1/2 current HP" (shrines.txt Arg0 50).
    const int32_t nLife = Stat(tHero.pUnit, UNITSTAT_hitpoints);
    CHECK(nLife < nMaxLife);
    CHECK(nLife >= nMaxLife / 2 - 256);
    const std::vector<D2UnitStrc *> tMissiles = AddedOfType(tScope, UNIT_MISSILE);
    CHECK_FALSE(tMissiles.empty());
    for (D2UnitStrc * p : tMissiles) {
        CHECK(p->nClassId == MISSILE_Fireball);
    }
}

TEST_CASE("d2game objects: a portal shrine used in town opens no portal") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(6, "ObjShrine6");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, 17);
    REQUIRE(pShrine != nullptr);
    CHECK(Operate(tHero.pUnit, pShrine));
    // ShrinesPortalShrineFunc asks SpawnPortal for objects.txt 0x3b (59, Portal), which refuses a
    // caster standing in town (DrlgRoomIsRoomInTown) for any destination but the cow level and
    // Uber rooms with class 0x3c. The shrine itself is used all the same.
    int nPortals = 0;
    for (D2UnitStrc * p : AddedOfType(tScope, UNIT_OBJECT)) {
        nPortals += p->nClassId == 0x3b ? 1 : 0;
    }
    CHECK(nPortals == 0);
    CHECK(pShrine->pUnitData.pUnitDataObject->nActivatingPlayerGUID == (int32_t)tHero.pUnit->nUnitGUID + 1);
}

TEST_CASE("d2game objects: a shrine reset event returns it to mode 0 after nResetTimeInMins") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tHero(1, "ObjShrine1");
    REQUIRE(tHero.Ok());
    UnitScope tScope;
    D2UnitStrc * pShrine = SpawnShrine(tHero.pUnit, 1);
    REQUIRE(pShrine != nullptr);
    CHECK(Operate(tHero.pUnit, pShrine));
    CHECK(pShrine->pUnitData.pUnitDataObject->nActivatingPlayerGUID != 0);
    // Refill: reset time 2 minutes = 2 * 0x4b0 frames + 1 (OperateFuncActivateShrine's event 5).
    Tick(2 * 0x4b0 + 2);
    CHECK(pShrine->pUnitData.pUnitDataObject->nActivatingPlayerGUID == 0);
}

TEST_CASE("d2game objects: CanTargetMonster accepts only a hostile living monster standing or walking") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "ObjTarget");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * p = tPlayer.pUnit;
    UnitScope tScope;
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(p);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(p);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(Town().pGame, D2Common::Units::UnitGetRoom(p), 0, nX + 2, nY, 1);
    REQUIRE(pMon != nullptr);
    using D2Game::Objects::ObjectsMode::CanTargetMonster;
    // The checks in order: not itself, a monster, not an ally, alignment 0, alive, mode 0 or 2.
    CHECK(CanTargetMonster(pMon, pMon) == 0u);
    CHECK(CanTargetMonster(p, pMon) == 0u);
    const uint32_t nBase = CanTargetMonster(pMon, p);
    // monstats fallen (row 0): a plain hostile monster, so every check passes.
    CHECK(nBase == 1u);
    D2Common::Units::ChangeAnimMode(pMon, 4);
    CHECK(CanTargetMonster(pMon, p) == 0u);
    D2Common::Units::ChangeAnimMode(pMon, 2);
    CHECK(CanTargetMonster(pMon, p) == nBase);
    D2Common::Units::ChangeAnimMode(pMon, 1);
    D2Game::UNIT::SUnit::SetAlignment(pMon, 2, 0);
    CHECK(CanTargetMonster(pMon, p) == 0u);
}

TEST_CASE("d2game objects: the monster shrine makes the nearest hostile monster unique") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "ObjMonShrine");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * p = tPlayer.pUnit;
    UnitScope tScope;
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(p);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(p);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(Town().pGame, D2Common::Units::UnitGetRoom(p), 0, nX + 2, nY + 1, 1);
    REQUIRE(pMon != nullptr);
    REQUIRE(D2Game::Objects::ObjectsMode::CanTargetMonster(pMon, p) == 1u);
    REQUIRE((pMon->pUnitData.pUnitDataMonster->eMonsterType & 1) == 0);
    // OBJECTSHRINEFUNCTION[20] is ShrinesWarpingShrineFunc (shrines.txt Monster shrine).
    D2UnitStrc * pShrine = SpawnShrine(p, 20);
    REQUIRE(pShrine != nullptr);
    Operate(p, pShrine);
    // GetNearestTestedUnit with CanTargetMonster finds it; PromoteToUnique sets the unique type bit
    // (eMonsterType |= 1) and the summoner flag.
    CHECK((pMon->pUnitData.pUnitDataMonster->eMonsterType & 1) != 0);
    CHECK((pMon->eUnitFlags & UNITFLAG_SUMMONER) != 0);
    // A unique is a boss now, which CanTargetMonster turns away.
    CHECK(D2Game::Objects::ObjectsMode::CanTargetMonster(pMon, p) == 0u);
}
