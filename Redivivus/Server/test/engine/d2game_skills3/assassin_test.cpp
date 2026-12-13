// Redivivus' own code, not recovered from any Blizzard binary.
//
// SkillAss beyond the cast sweeps: a monster Mind Blast converts and its expiry (sApplyConversionToUnit,
// OnConversionExpire), the charge-up damage a charge stat list adds to a hit (ApplyChargeUpDamage) and
// Blade Fury's start while its inferno state runs (SrvStFuncBladeFury). Expected values come from the
// decompiled branches (addresses on each case) and skills.txt.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Skills/SkillAss.h"

#include <string.h>

using namespace d2game_skills;

namespace d2game_skills3_ass {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Ass = D2Game::SKILLS::SkillAss;

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

}  // namespace d2game_skills3_ass

using namespace d2game_skills3_ass;

TEST_CASE("skills3: Mind Blast converts a higher monster down to the caster's level and its expiry restores it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(6, "SkMindBl", Loadout{"ktr", "ktr"});
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pUnit);
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pMonster != nullptr);
    const int32_t nCasterLevel = Stat(pUnit, UNITSTAT_level);
    const int32_t nMonsterLevel = nCasterLevel + 9;
    const int32_t nMaxHp = 900;
    // 0x005d7430: a convert above the caster's level keeps its level and maximum life in a
    // conversion_save list and drops to the caster's level, its life scaled by caster / own level.
    bool bConverted = false;
    for (int i = 0; i < 80 && !bConverted; i++) {
        SetStat(pMonster, UNITSTAT_level, nMonsterLevel);
        SetStat(pMonster, UNITSTAT_maxhp, nMaxHp << 8);
        SetStat(pMonster, UNITSTAT_hitpoints, nMaxHp << 8);
        Aim(pUnit, pMonster);
        Cast(pUnit, SKILL_MindBlast, 20);
        bConverted = HasState(pMonster, STATE_conversion);
        tPlayer.Reset();
    }
    REQUIRE(bConverted);
    CHECK(D2Common::Stats::StatsEx::StatsGetAlignment(pMonster) == 2);
    D2StatListExStrc * pSave = StatsEx::GetStatsByState(pMonster, STATE_conversion_save);
    REQUIRE(pSave != nullptr);
    CHECK(StatsEx::GetBaseStatValue(pSave, UNITSTAT_conversion_level, 0) == nMonsterLevel);
    CHECK(StatsEx::GetBaseStatValue(pSave, UNITSTAT_conversion_maxhp, 0) == nMaxHp);
    CHECK(Stat(pMonster, UNITSTAT_level) == nCasterLevel);
    const int32_t nScaledMax = nMaxHp * nCasterLevel / nMonsterLevel;
    CHECK(StatsEx::GetUnitStat(pMonster, UNITSTAT_maxhp, 0) == nScaledMax << 8);
    // The conversion list expires at its timeout; 0x005d7310 turns the monster hostile again and puts
    // back the saved level and maximum, its life scaled back by the same ratio.
    D2StatListExStrc * pConv = StatsEx::GetStatsByState(pMonster, STATE_conversion);
    REQUIRE(pConv != nullptr);
    const int nExpire = StatsEx::GetExpireFrame(pConv);
    REQUIRE(nExpire > (int)pGame->dwGameFrame);
    // Half its life the frame before (the monster regenerates meanwhile).
    d2game_units::Tick(nExpire - (int)pGame->dwGameFrame - 1);
    REQUIRE(HasState(pMonster, STATE_conversion));
    const int32_t nHpNow = 2;
    SetStat(pMonster, UNITSTAT_hitpoints, nHpNow << 8);
    d2game_units::Tick(2);
    CHECK_FALSE(HasState(pMonster, STATE_conversion));
    CHECK(D2Common::Stats::StatsEx::StatsGetAlignment(pMonster) == 0);
    CHECK(StatsEx::GetStatsByState(pMonster, STATE_conversion_save) == nullptr);
    CHECK(Stat(pMonster, UNITSTAT_level) == nMonsterLevel);
    CHECK(StatsEx::GetUnitStat(pMonster, UNITSTAT_maxhp, 0) == nMaxHp << 8);
    // Life: the saved maximum times life / current maximum, held to [1, current maximum] (the asm
    // clamps to the converted maximum, not the saved one), and then the maximum's rise rescales it
    // (ItemMode StatsListExFuncCallback, maxhp: life * new / old).
    int32_t nHpBack = nMaxHp * nHpNow / nScaledMax;
    nHpBack = nHpBack < 1 ? 1 : (nHpBack > nScaledMax ? nScaledMax : nHpBack);
    nHpBack = nHpBack * nMaxHp / nScaledMax;
    CHECK((StatsEx::GetUnitStat(pMonster, UNITSTAT_hitpoints, 0) >> 8) == nHpBack);
    Uncast(pUnit, aBefore);
}

TEST_CASE("skills3: ApplyChargeUpDamage adds the charge skill's damage and a Blades of Ice freeze") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(6, "SkChargeD", Loadout{"ktr", "ktr"});
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const int kBladesOfIce = 274;
    const D2SkillsTxt * pTxt = SkillTxt(kBladesOfIce);
    REQUIRE(pTxt->EType == ELEMENTAL_COLD);
    REQUIRE(pTxt->aurastat[0] >= 0);
    SkSrv::SetSkill(pUnit, (eD2Skills)kBladesOfIce, 5, 1);
    auto MakeList = [&](int nCharges) {
        D2StatListExStrc * p = (D2StatListExStrc *)StatsEx::AllocStatList(pGame->pMemoryPool, 0, 0, UNIT_PLAYER, (int32_t)pUnit->nUnitGUID);
        StatsEx::D2AddStatToStatsListEx(p, UNITSTAT_modifierlist_skill, kBladesOfIce, 0);
        StatsEx::D2AddStatToStatsListEx(p, UNITSTAT_modifierlist_level, 5, 0);
        StatsEx::D2AddStatToStatsListEx(p, (eD2UnitStat)pTxt->aurastat[0], nCharges, 0);
        return p;
    };
    // 0x005d3880: no charges -> nothing; one charge -> the skill's damage (SetDamageOnEvent) and result
    // flag 0x4000; a cold skill at two or three charges adds coldlength / GetSkilParam1 of freeze, which
    // reads +0x14c of the row (0x004efc20): the Param2 column.
    D2StatListExStrc * pNone = MakeList(0);
    D2DamageStrc tDmg;
    memset(&tDmg, 0, sizeof(tDmg));
    Ass::ApplyChargeUpDamage(pUnit, pNone, &tDmg);
    CHECK(tDmg.wResultFlags == 0);
    CHECK(tDmg.dwColdDmg == 0);
    StatsEx::FreeStatList(&pNone->sStatList);

    D2StatListExStrc * pOne = MakeList(1);
    memset(&tDmg, 0, sizeof(tDmg));
    Ass::ApplyChargeUpDamage(pUnit, pOne, &tDmg);
    CHECK((tDmg.wResultFlags & 0x4000) != 0);
    CHECK(tDmg.dwColdDmg > 0);
    CHECK(tDmg.dwFrzLength == 0);
    StatsEx::FreeStatList(&pOne->sStatList);

    REQUIRE(pTxt->Param[1] != 0);
    for (int nCharges : {2, 3}) {
        CAPTURE(nCharges);
        D2StatListExStrc * p = MakeList(nCharges);
        memset(&tDmg, 0, sizeof(tDmg));
        Ass::ApplyChargeUpDamage(pUnit, p, &tDmg);
        CHECK((tDmg.wResultFlags & 0x4000) != 0);
        CHECK(tDmg.dwColdLength > 0);
        CHECK(tDmg.dwFrzLength == tDmg.dwColdLength / pTxt->Param[1]);
        StatsEx::FreeStatList(&p->sStatList);
    }
}

TEST_CASE("skills3: Blade Fury starts its inferno state for 21 frames and a restart keeps it 7 more") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(6, "SkBFury", Loadout{"ktr", "ktr"});
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pUnit);
    SkSrv::SetSkill(pUnit, SKILL_BladeFury, 3, 1);
    D2UnitStrc * pTarget = SpawnNear(pUnit, 0, 5, 0);
    REQUIRE(pTarget != nullptr);
    Aim(pUnit, pTarget);
    // 0x005d69d0: no inferno list -> a list expiring 21 frames on, skill param1 0.
    REQUIRE(Ass::SrvStFuncBladeFury(pGame, pUnit, SKILL_BladeFury, 3) == 1);
    D2StatListExStrc * pList = StatsEx::GetStatsByState(pUnit, STATE_inferno);
    REQUIRE(pList != nullptr);
    CHECK(StatsEx::GetExpireFrame(pList) == (int)pGame->dwGameFrame + 21);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, SKILL_BladeFury);
    REQUIRE(pSkill != nullptr);
    CHECK(D2Common::Skills::GetParam1(pSkill) == 0);
    // With the list running the timeout moves to 7 frames on and the blade fires.
    d2game_units::Tick(2);
    SkSrv::SetSkill(pUnit, SKILL_BladeFury, 3, 1);
    const int32_t nMana = Stat(pUnit, UNITSTAT_mana);
    Ass::SrvStFuncBladeFury(pGame, pUnit, SKILL_BladeFury, 3);
    CHECK(StatsEx::GetStatsByState(pUnit, STATE_inferno) == pList);
    CHECK(StatsEx::GetExpireFrame(pList) == (int)pGame->dwGameFrame + 7);
    CHECK(Stat(pUnit, UNITSTAT_mana) <= nMana);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}
