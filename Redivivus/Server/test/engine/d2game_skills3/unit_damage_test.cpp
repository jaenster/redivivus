// Redivivus' own code, not recovered from any Blizzard binary.
//
// SUnitDmg branches the skill casts leave out: the passive dodge, avoid, evade and claw block rolls
// (DamageCheckBlockAndEvasion), the damage conversion and the bypass and poison stats of
// DamageCalcOffensiveDamage, a player victim's reaction in GetHitCalculation and a mercenary raised
// to a level (DamageSetUnitToLevel). Expected values come from the decompiled branches (addresses on
// each case), hireling.txt and the stat values the cases set; a passive chance of 100 always wins
// its roll (roll % 100 < 100).
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Merc.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Monster/MonsterAI.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Unit/SUNITNPC.h"

#include <string.h>

using namespace d2game_skills;

namespace d2game_skills3_dmg {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Dmg = D2Game::UNIT::SUnitDmg;

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    StatsEx::SetUnitStat(pUnit, eStat, nValue, nLayer);
}

int Mode(D2UnitStrc * pUnit) {
    return (int)pUnit->eAnimMode.ePlayerMode;
}

}  // namespace d2game_skills3_dmg

using namespace d2game_skills3_dmg;

TEST_CASE("skills3: a player's passive dodge, avoid and evade win their rolls at 100") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkDodge");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    // 0x0057dd60 for a standing player: melee rolls passive_dodge (4), a missile passive_avoid (2);
    // a walking or running one only passive_evade (8). No block roll asked (bRollBlock 0).
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, pUnit, 0, 0) == 0);
    SetStat(pUnit, UNITSTAT_passive_dodge, 100);
    SetStat(pUnit, UNITSTAT_passive_avoid, 100);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, pUnit, 0, 0) == 4);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, pUnit, 1, 0) == 2);
    D2Common::Units::ChangeAnimMode(pUnit, eD2PlayerAnimMode_ns::Run);
    REQUIRE(Mode(pUnit) == eD2PlayerAnimMode_ns::Run);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, pUnit, 0, 0) == 0);
    SetStat(pUnit, UNITSTAT_passive_evade, 100);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, pUnit, 0, 0) == 8);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, pUnit, 1, 0) == 8);
    D2Common::Units::ChangeAnimMode(pUnit, eD2PlayerAnimMode_ns::Neutral);
    SetStat(pUnit, UNITSTAT_passive_dodge, 0);
    SetStat(pUnit, UNITSTAT_passive_avoid, 0);
    SetStat(pUnit, UNITSTAT_passive_evade, 0);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, pUnit, 0, 0) == 0);
}

TEST_CASE("skills3: the weapon block stat blocks only with two claws in hand") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tClaws(6, "SkWBlock", Loadout{"ktr", "ktr"});
    FieldPlayer tAxe(4, "SkWBlockA", Loadout{"hax", nullptr});
    REQUIRE(tClaws.Ok());
    REQUIRE(tAxe.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pSkeleton = SpawnNear(tClaws.Unit(), 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    // 0x0057dca0: stat 348 (passive_weaponblock) with item type 0 applies to any weapon; 0x0057dd60
    // rolls it only when the weapon class is 13 (ht2, a claw in each hand) and then returns 0x10.
    SetStat(tClaws.Unit(), UNITSTAT_passive_weaponblock, 100);
    SetStat(tAxe.Unit(), UNITSTAT_passive_weaponblock, 100);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, tClaws.Unit(), 0, 0) == 0x10);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, tClaws.Unit(), 1, 0) == 0x10);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pSkeleton, tAxe.Unit(), 0, 0) == 0);
    SetStat(tClaws.Unit(), UNITSTAT_passive_weaponblock, 0);
    SetStat(tAxe.Unit(), UNITSTAT_passive_weaponblock, 0);
}

TEST_CASE("skills3: a monster's passive rolls follow its mode as a player's do") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkMonDodge");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    D2Common::Units::ChangeAnimMode(pSkeleton, eD2MonsterAnimMode_ns::Neutral);
    SetStat(pSkeleton, UNITSTAT_passive_dodge, 100);
    SetStat(pSkeleton, UNITSTAT_passive_avoid, 100);
    SetStat(pSkeleton, UNITSTAT_passive_evade, 100);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pUnit, pSkeleton, 0, 0) == 4);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pUnit, pSkeleton, 1, 0) == 2);
    D2Common::Units::ChangeAnimMode(pSkeleton, eD2MonsterAnimMode_ns::Walk);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, pUnit, pSkeleton, 0, 0) == 8);
}

TEST_CASE("skills3: DamageCalcOffensiveDamage moves the conversion share of physical damage to its element") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkConvert", Loadout{"hax", nullptr});
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    // 0x0057b7d0: with hit flag 1 the physical damage is left as given; nConvType moves dwConvPct of
    // it (D2ApplyPercent) to the element, a cold, poison, burning or freeze conversion holding at
    // least 50 frames of its length and poison getting an eighth.
    struct Row {
        uint8_t nType;
        int D2DamageStrc::*pField;
        int nDivisor;
        int D2DamageStrc::*pLength;
    };
    const Row aRows[] = {
        {ELEMENTAL_FIRE, &D2DamageStrc::dwFireDmg, 1, nullptr},
        {ELEMENTAL_LIGHTNING, &D2DamageStrc::dwLtngDamage, 1, nullptr},
        {ELEMENTAL_MAGIC, &D2DamageStrc::dwMagDamage, 1, nullptr},
        {ELEMENTAL_COLD, &D2DamageStrc::dwColdDmg, 1, &D2DamageStrc::dwColdLength},
        {ELEMENTAL_POISON, &D2DamageStrc::dwPoisDamage, 8, &D2DamageStrc::dwPoisLength},
        {ELEMENTAL_BURNING, &D2DamageStrc::dwFireDmg, 1, &D2DamageStrc::dwBurnLen},
        {ELEMENTAL_FREEZE, &D2DamageStrc::dwColdDmg, 1, &D2DamageStrc::dwFrzLength},
    };
    for (const Row & r : aRows) {
        CAPTURE((int)r.nType);
        D2DamageStrc tDmg;
        memset(&tDmg, 0, sizeof(tDmg));
        tDmg.dwHitFlags = 1;
        tDmg.wResultFlags = 0x20;  // no attack events
        tDmg.dwPhysDamage = 1000;
        tDmg.nConvType = r.nType;
        tDmg.dwConvPct = 40;
        Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tDmg, 0, 0);
        CHECK(tDmg.dwPhysDamage == 600);
        CHECK(tDmg.*(r.pField) == 400 / r.nDivisor);
        if (r.pLength) {
            CHECK(tDmg.*(r.pLength) >= 50);
        }
        CHECK((tDmg.dwHitFlags & 0x20) != 0);
    }
    // A conversion of 100 leaves no physical damage at all.
    D2DamageStrc tAll;
    memset(&tAll, 0, sizeof(tAll));
    tAll.dwHitFlags = 1;
    tAll.wResultFlags = 0x20;
    tAll.dwPhysDamage = 512;
    tAll.nConvType = ELEMENTAL_LIGHTNING;
    tAll.dwConvPct = 100;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tAll, 0, 0);
    CHECK(tAll.dwPhysDamage == 0);
    CHECK(tAll.dwLtngDamage == 512);
    // The random conversion lands all of it in one of fire, lightning, magic, cold or poison.
    D2DamageStrc tRandom;
    memset(&tRandom, 0, sizeof(tRandom));
    tRandom.dwHitFlags = 1;
    tRandom.wResultFlags = 0x20;
    tRandom.dwPhysDamage = 800;
    tRandom.nConvType = ELEMENTAL_RANDOM;
    tRandom.dwConvPct = 50;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tRandom, 0, 0);
    CHECK(tRandom.dwPhysDamage == 400);
    const int nElem = tRandom.dwFireDmg + tRandom.dwLtngDamage + tRandom.dwMagDamage + tRandom.dwColdDmg + tRandom.dwPoisDamage * 8;
    CHECK(nElem == 400);
}

TEST_CASE("skills3: DamageCalcOffensiveDamage sets the bypass flags and the poison length stats") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "SkBypass");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    // 0x0057b7d0, player attacker: skill_bypass_undead/demons/beasts set hit flags 0x100/0x200/0x400.
    SetStat(pUnit, UNITSTAT_skill_bypass_undead, 1);
    SetStat(pUnit, UNITSTAT_skill_bypass_demons, 1);
    SetStat(pUnit, UNITSTAT_skill_bypass_beasts, 1);
    // Poison min = max = 64: the roll is 64, the length poisonlength / poison_count.
    SetStat(pUnit, UNITSTAT_poisonmindam, 64);
    SetStat(pUnit, UNITSTAT_poisonmaxdam, 64);
    SetStat(pUnit, UNITSTAT_poisonlength, 90);
    SetStat(pUnit, UNITSTAT_poison_count, 3);
    D2DamageStrc tDmg;
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.dwHitFlags = 1;
    tDmg.wResultFlags = 0x20;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tDmg, 0, 0);
    CHECK((tDmg.dwHitFlags & 0x700) == 0x700);
    CHECK(tDmg.dwPoisDamage == 64);
    CHECK(tDmg.dwPoisLength == 30);
    // The override length replaces both.
    SetStat(pUnit, UNITSTAT_skill_poison_override_length, 25);
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.dwHitFlags = 1;
    tDmg.wResultFlags = 0x20;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tDmg, 0, 0);
    CHECK(tDmg.dwPoisLength == 25);
    // Half scale (0x40) halves the poison roll.
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.dwHitFlags = 1;
    tDmg.wResultFlags = 0x20;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tDmg, 0, 0x40);
    CHECK(tDmg.dwPoisDamage == 32);
    for (eD2UnitStat e : {UNITSTAT_skill_bypass_undead, UNITSTAT_skill_bypass_demons, UNITSTAT_skill_bypass_beasts, UNITSTAT_poisonmindam,
                          UNITSTAT_poisonmaxdam, UNITSTAT_poisonlength, UNITSTAT_poison_count, UNITSTAT_skill_poison_override_length}) {
        SetStat(pUnit, e, 0);
    }
}

TEST_CASE("skills3: deadly strike at 100 doubles the physical roll it would have made") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkDeadly", Loadout{"hax", nullptr});
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    // 0x0057b7d0: the physical roll comes first, then the critical chances; item_deadlystrike 100
    // doubles the roll and sets result flag 0x2000. The same unit seed gives the same roll.
    const D2SeedStrc tSeed = pUnit->sSeed;
    D2DamageStrc tPlain;
    memset(&tPlain, 0, sizeof(tPlain));
    tPlain.wResultFlags = 0x20;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tPlain, 1, 0);
    REQUIRE(tPlain.dwPhysDamage > 0);
    CHECK_FALSE((tPlain.wResultFlags & 0x2000) != 0);
    pUnit->sSeed = tSeed;
    SetStat(pUnit, UNITSTAT_item_deadlystrike, 100);
    D2DamageStrc tDeadly;
    memset(&tDeadly, 0, sizeof(tDeadly));
    tDeadly.wResultFlags = 0x20;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tDeadly, 1, 0);
    CHECK(tDeadly.dwPhysDamage == 2 * tPlain.dwPhysDamage);
    CHECK((tDeadly.wResultFlags & 0x2000) != 0);
    SetStat(pUnit, UNITSTAT_item_deadlystrike, 0);
    // passive_critical_strike 100 does the same.
    pUnit->sSeed = tSeed;
    SetStat(pUnit, UNITSTAT_passive_critical_strike, 100);
    D2DamageStrc tCrit;
    memset(&tCrit, 0, sizeof(tCrit));
    tCrit.wResultFlags = 0x20;
    Dmg::DamageCalcOffensiveDamage(pGame, pUnit, pSkeleton, &tCrit, 1, 0);
    CHECK(tCrit.dwPhysDamage == 2 * tPlain.dwPhysDamage);
    CHECK((tCrit.wResultFlags & 0x2000) != 0);
    SetStat(pUnit, UNITSTAT_passive_critical_strike, 0);
}

TEST_CASE("skills3: GetHitCalculation blocks a player once per block recovery") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "SkBlockHit");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    // 0x0057cee0, player victim with result flag 0x10 (blocked): the Block mode (9) and lastblockframe
    // the current frame, unless fewer than fasterblockrate / 8 + 15 frames passed since the last block.
    SetStat(pUnit, UNITSTAT_lastblockframe, 0);
    D2DamageStrc tDmg;
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.wResultFlags = 0x10;
    Dmg::GetHitCalculation(pGame, pSkeleton, pUnit, &tDmg);
    CHECK(Mode(pUnit) == eD2PlayerAnimMode_ns::Block);
    CHECK(Stat(pUnit, UNITSTAT_lastblockframe) == (int32_t)pGame->dwGameFrame);
    const int32_t nBlockFrame = (int32_t)pGame->dwGameFrame;
    d2game_units::Tick(5);
    Dmg::GetHitCalculation(pGame, pSkeleton, pUnit, &tDmg);
    CHECK(Stat(pUnit, UNITSTAT_lastblockframe) == nBlockFrame);
    // 0x4000 with 0x10 never blocks.
    D2DamageStrc tNo;
    memset(&tNo, 0, sizeof(tNo));
    tNo.wResultFlags = 0x4010;
    d2game_units::Tick(20);
    Dmg::GetHitCalculation(pGame, pSkeleton, pUnit, &tNo);
    CHECK(Stat(pUnit, UNITSTAT_lastblockframe) == nBlockFrame);
    tPlayer.Reset();
}

TEST_CASE("skills3: GetHitCalculation puts a player hit hard enough in GetHit") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkGetHit");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    // 0x0057cee0, result flag 4: GetHit (mode 4) unless DamageShouldSkipHitRecovery skips it, which a
    // total under 0x100 always does; a total of the whole life never does.
    D2DamageStrc tDmg;
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.wResultFlags = 4;
    tDmg.dwDmgTotal = 0xff;
    Dmg::GetHitCalculation(pGame, pSkeleton, pUnit, &tDmg);
    CHECK(Mode(pUnit) != eD2PlayerAnimMode_ns::GetHit);
    tDmg.dwDmgTotal = Stat(pUnit, UNITSTAT_maxhp);
    Dmg::GetHitCalculation(pGame, pSkeleton, pUnit, &tDmg);
    CHECK(Mode(pUnit) == eD2PlayerAnimMode_ns::GetHit);
    tPlayer.Reset();
    D2Common::Units::ChangeAnimMode(pUnit, eD2PlayerAnimMode_ns::Neutral);
}

TEST_CASE("skills3: GetHitCalculation puts a dodging player in the dodge skill's mode") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkDodgeHit");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pUnit);
    // Without the dodge state nothing happens (0x0057cee0 returns on a missing STATE_dodge list).
    D2DamageStrc tDmg;
    memset(&tDmg, 0, sizeof(tDmg));
    tDmg.wResultFlags = 0x80;
    const int nModeBefore = Mode(pUnit);
    Dmg::GetHitCalculation(pGame, pSkeleton, pUnit, &tDmg);
    CHECK(Mode(pUnit) == nModeBefore);
    // Dodge (skill 13): its passivestate is the dodge state with modifierlist_skill 13 on it, and the
    // reaction starts the skill in mode 0xd (special 1) with skill flag 4.
    const int kDodge = 13;
    SkSrv::SetSkill(pUnit, (eD2Skills)kDodge, 1, 1);
    REQUIRE(SkillTxt(kDodge)->passivestate == STATE_dodge);
    REQUIRE(HasState(pUnit, STATE_dodge));
    Dmg::GetHitCalculation(pGame, pSkeleton, pUnit, &tDmg);
    CHECK(Mode(pUnit) == 0xd);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)kDodge);
    REQUIRE(pSkill != nullptr);
    CHECK((D2Common::Skills::GetFlags(pSkill) & 4) != 0);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
    D2Common::Units::ChangeAnimMode(pUnit, eD2PlayerAnimMode_ns::Neutral);
}

namespace d2game_skills3_dmg {

D2HirelingTxt * FirstRogue() {
    for (int nId = 0; nId < 64; nId++) {
        D2HirelingTxt * p = D2Common::DATATBLS::MonsterTbls::GetHirelingText(1, nId, 1);
        if (p && p->id == nId) {
            return p;
        }
    }
    return nullptr;
}

}  // namespace d2game_skills3_dmg

TEST_CASE("skills3: DamageSetUnitToLevel gives a mercenary twice the experience gap and its new level") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(0, "SkMercLvl");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pOwner = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    D2HirelingTxt * pRow = FirstRogue();
    REQUIRE(pRow != nullptr);
    D2UnitStrc * pMerc = D2Game::UNIT::SUNITNPC::CreateMerc(pGame, pOwner, (uint16_t)pRow->nNameFirst, 0x1234, (uint16_t)pRow->id, pRow->classId, 0);
    REQUIRE(pMerc != nullptr);
    D2PetDataStrc tPet;
    memset(&tPet, 0, sizeof(tPet));
    tPet.nSeed = 0x1234;
    tPet.nNameId = pRow->nNameFirst;
    tPet.nType = pRow->id;
    D2Game::PLAYER::PlayerPets::PetsUpdatePetData(pOwner, PETTYPE_hireable, (int32_t)pMerc->nUnitGUID, &tPet);
    const int nLevel = pRow->level + 2;
    D2Game::Monster::MonsterAI::MercApplyLevelStats(pGame, pOwner, pMerc, nLevel);
    REQUIRE(Stat(pMerc, UNITSTAT_level) == nLevel);
    const int32_t nOwnerLevel = Stat(pOwner, UNITSTAT_level);
    // The owner has to be above the mercenary (0x0057e860 returns otherwise).
    SetStat(pOwner, UNITSTAT_level, 40);
    D2HirelingTxt * pAt = D2Common::DATATBLS::MonsterTbls::GetHirelingText(1, pRow->id, nLevel);
    REQUIRE(pAt != nullptr);
    const uint32_t nOld = (uint32_t)StatsEx::GetUnitStat(pMerc, UNITSTAT_experience, 0);
    const int nTarget = nLevel + 3;
    // 0x0057eb10 -> 0x0057e860: the gap to the target level's base experience (hireling.txt
    // exp/lvl), doubled, then the level the new total reaches.
    const int32_t nGap = D2Common::Merc::GetBaseExperience(nTarget, pAt->expPerLvl) - (int32_t)nOld;
    REQUIRE(nGap > 0);
    const uint32_t nNew = nOld + (uint32_t)nGap * 2;
    int nExpectLevel = nLevel;
    while (D2Common::Merc::GetBaseExperience(nExpectLevel + 1, pAt->expPerLvl) <= (int32_t)nNew) {
        nExpectLevel++;
    }
    Dmg::DamageSetUnitToLevel(pGame, pMerc, nTarget);
    CHECK((uint32_t)StatsEx::GetUnitStat(pMerc, UNITSTAT_experience, 0) == nNew);
    CHECK(Stat(pMerc, UNITSTAT_level) == nExpectLevel);
    CHECK(nExpectLevel >= nTarget);
    // At or below the current level: nothing.
    Dmg::DamageSetUnitToLevel(pGame, pMerc, nLevel);
    CHECK((uint32_t)StatsEx::GetUnitStat(pMerc, UNITSTAT_experience, 0) == nNew);
    SetStat(pOwner, UNITSTAT_level, nOwnerLevel);
    D2Game::PLAYER::PlayerPets::RemovePetByGuidAndNotify(pGame, pOwner, pMerc->nUnitGUID, 0);
}
