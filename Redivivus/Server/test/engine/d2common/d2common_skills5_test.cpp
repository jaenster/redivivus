// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common skills, fifth round (Skills/Skills.cpp): elemental damage with synergies and the
// caster's elemental masteries (MinDamage 00185a77, MaxDamage 00185c08), a third prerequisite
// skill (SkillCalcIfWeCanSkillThisSkill), the corpse checks on dead and dying monsters, and the
// attribute check's refusals. Values come from skills.txt (1.13c/1.14d) worked through the
// decompiled code, or from the monstats2.txt flag reader as the oracle for the corpse rules.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

namespace SK = D2Common::Skills;
namespace SE = D2Common::Stats::StatsEx;
namespace MonTbls = D2Common::DATATBLS::MonsterTbls;

namespace {

const int kSorceress = 1;
const int kBarbarian = 4;

const eD2Skills kFireBolt = 36;      // EMin 3, EMax 6, HitShift 8, synergy Fire Ball and Meteor 16%
const eD2Skills kChargedBolt = 38;
const eD2Skills kIceBolt = 39;
const eD2Skills kFireBall = 47;
const eD2Skills kPoisonDagger = 73;
const eD2Skills kBash = 126;
const eD2Skills kLeapAttack = 143;
const eD2Skills kConcentrate = 144;
const eD2Skills kWhirlwind = 151;

// Monster modes: DT death, DD dead.
const int kModeDeath = 0;
const int kModeDead = 12;

D2SkillStrc * Learn(D2UnitStrc * pUnit, eD2Skills eSkill, int nLevel) {
    SK::AddSkill(pUnit, eSkill, nLevel, 0, nullptr, 0);
    return SK::GetSkillByIdAndOwner(pUnit, eSkill, -1);
}

int Pct(int nValue, int nPercent) {
    return nValue * nPercent / 100;
}

}  // namespace

// Fire Bolt at level 1 does 3-6 fire (768-1536 in 1/256ths). Each base level of Fire Ball adds
// 16% (EDmgSymPerCalc), and the caster's fire mastery then adds its percent of that.
TEST_CASE("d2common: Fire Bolt damage grows with Fire Ball and with fire mastery") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sorc = D2cNewUnit(UNIT_PLAYER, kSorceress, 1, kD2cSkills);
    Learn(sorc, kFireBolt, 1);
    CHECK(SK::MinDamage(sorc, kFireBolt, 1, 1) == 768);
    CHECK(SK::MaxDamage(sorc, kFireBolt, 1, 1) == 1536);

    Learn(sorc, kFireBall, 1);
    const int nMin = 768 + Pct(768, 16);    // 890
    const int nMax = 1536 + Pct(1536, 16);  // 1781
    CHECK(SK::MinDamage(sorc, kFireBolt, 1, 0) == nMin);
    CHECK(SK::MaxDamage(sorc, kFireBolt, 1, 0) == nMax);

    SE::SetUnitStat(sorc, UNITSTAT_passive_fire_mastery, 30, 0);
    CHECK(SK::MinDamage(sorc, kFireBolt, 1, 1) == nMin + Pct(nMin, 30));
    CHECK(SK::MaxDamage(sorc, kFireBolt, 1, 1) == nMax + Pct(nMax, 30));
    // Without bApplyMastery, or without a unit, the mastery is not read.
    CHECK(SK::MinDamage(sorc, kFireBolt, 1, 0) == nMin);
    CHECK(SK::MinDamage(nullptr, kFireBolt, 1, 1) == 768);
    D2cFreeUnit(sorc);
}

// sApplyElementalMasteryBonus picks the mastery stat by the skill's EType: fire, lightning,
// cold (and freeze) and poison each read their own.
TEST_CASE("d2common: each element's skill reads only its own mastery") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Case {
        eD2Skills eSkill;
        eD2UnitStat eMastery;
    };
    const Case aCases[3] = {
        {kChargedBolt, UNITSTAT_passive_ltng_mastery},
        {kIceBolt, UNITSTAT_passive_cold_mastery},
        {kPoisonDagger, UNITSTAT_passive_pois_mastery},
    };
    for (int i = 0; i < (int)_countof(aCases); ++i) {
        D2UnitStrc * pUnit = D2cNewUnit(UNIT_PLAYER, kSorceress, 1, kD2cSkills);
        const int nMin = SK::MinDamage(pUnit, aCases[i].eSkill, 1, 1);
        const int nMax = SK::MaxDamage(pUnit, aCases[i].eSkill, 1, 1);
        CAPTURE(i);
        REQUIRE(nMin > 0);
        REQUIRE(nMax >= nMin);
        // The fire mastery does nothing for these.
        SE::SetUnitStat(pUnit, UNITSTAT_passive_fire_mastery, 50, 0);
        CHECK(SK::MinDamage(pUnit, aCases[i].eSkill, 1, 1) == nMin);
        SE::SetUnitStat(pUnit, aCases[i].eMastery, 40, 0);
        CHECK(SK::MinDamage(pUnit, aCases[i].eSkill, 1, 1) == nMin + Pct(nMin, 40));
        CHECK(SK::MaxDamage(pUnit, aCases[i].eSkill, 1, 1) == nMax + Pct(nMax, 40));
        CHECK(SK::MinDamage(pUnit, aCases[i].eSkill, 1, 0) == nMin);
        D2cFreeUnit(pUnit);
    }
}

// No 1.14d skill has a third prerequisite (skills.txt reqskill3 is empty on every row), so the
// case gives Whirlwind (reqskill1 Leap Attack, reqskill2 Concentrate, reqlevel 30) Bash as one for
// its duration and puts the row back.
namespace {

struct ReqSkill3Guard {
    D2SkillsTxt * pTxt;
    short nSaved;
    explicit ReqSkill3Guard(D2SkillsTxt * p) : pTxt(p), nSaved(p->reqskill[2]) {}
    ~ReqSkill3Guard() { pTxt->reqskill[2] = nSaved; }
};

}  // namespace

TEST_CASE("d2common: a skill with a third prerequisite needs it learned") {
    ENGINE_TEST_REQUIRE_DATA();
    D2SkillsTxt * pTxt = SK::GetLine(kWhirlwind);
    REQUIRE(pTxt != nullptr);
    const short nReq3 = pTxt->reqskill[2];
    REQUIRE(nReq3 < 0);
    ReqSkill3Guard tGuard(pTxt);
    pTxt->reqskill[2] = (short)kBash;

    D2UnitStrc * barb = D2cNewUnit(UNIT_PLAYER, kBarbarian, 1, kD2cSkills);
    SE::SetUnitStat(barb, UNITSTAT_level, 30, 0);
    Learn(barb, kLeapAttack, 1);
    Learn(barb, kConcentrate, 1);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    Learn(barb, kBash, 0);   // in the list at level 0
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    Learn(barb, kBash, 1);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 1);
    // A third prerequisite that is no skills.txt row can never be met.
    pTxt->reqskill[2] = 0x7000;
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 0);
    pTxt->reqskill[2] = nReq3;
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(barb, kWhirlwind) == 1);
    D2cFreeUnit(barb);
}

TEST_CASE("d2common: CheckRequiredAttributes refuses a skill id outside skills.txt") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = D2cNewUnit(UNIT_PLAYER, kSorceress, 1, kD2cSkills);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 99, 0);
    CHECK(SK::CheckRequiredAttributes(pUnit, (eD2Skills)-1) == 0);
    CHECK(SK::CheckRequiredAttributes(pUnit, (eD2Skills)D2Common::ITEMS::Items::sgptDataTable->nTxtSkillsCount) == 0);
    D2cFreeUnit(pUnit);
}

// The corpse checks, monster by monster, against monstats2.txt's corpseSel and soft flags and
// monstats.txt's Velocity: a dead (DD) monster is a selectable corpse if corpseSel, revivable if
// also soft, and consumable if also able to move; a dying (DT) one counts only where the check
// asks for it (D2CheckIfCorpseIsConsumable's bCheckDead).
TEST_CASE("d2common: dead monsters are corpses by their monstats2 flags") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nMonStats = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    int nSelectable = 0;
    int nRevivable = 0;
    int nConsumable = 0;
    for (int nClass = 0; nClass < nMonStats; ++nClass) {
        D2UnitStrc * pMon = D2cNewUnit(UNIT_MONSTER, nClass);
        const bool bSel = MonTbls::MonStatsMonStats2GetFlagsByBitOffset(nClass, corpseSel) != 0;
        const bool bSoft = MonTbls::MonStatsMonStats2GetFlagsByBitOffset(nClass, TXTMonStats2Field0x04DWORD_ns::soft) != 0;
        const bool bMoves = MonTbls::MonStatsGetLine(nClass)->Velocity != 0;
        CAPTURE(nClass);
        pMon->eAnimMode.field_1c = kModeDead;
        CHECK(SK::IsSelectableCorpse(pMon) == (bSel ? 1 : 0));
        CHECK(SK::IsSelectableCorpse2(pMon) == (bSel ? 1 : 0));
        CHECK(SK::IsSelectableCorpse3(pMon) == (bSel ? 1 : 0));
        CHECK(SK::CanReviveMonster(pMon) == (bSel && bSoft ? 1u : 0u));
        CHECK(SK::IsCorpseValidForRevive(pMon) == (bSel && bSoft ? 1u : 0u));
        CHECK(SK::D2CheckIfCorpseIsConsumable(pMon, 0) == (bSel && bMoves ? 1u : 0u));
        nSelectable += bSel ? 1 : 0;
        nRevivable += SK::CanReviveMonster(pMon) ? 1 : 0;
        nConsumable += SK::D2CheckIfCorpseIsConsumable(pMon, 0) ? 1 : 0;

        pMon->eAnimMode.field_1c = kModeDeath;
        CHECK(SK::IsSelectableCorpse(pMon) == 0);
        CHECK(SK::CanReviveMonster(pMon) == 0u);
        CHECK(SK::D2CheckIfCorpseIsConsumable(pMon, 0) == 0u);
        CHECK(SK::D2CheckIfCorpseIsConsumable(pMon, 1) == (bSel && bMoves ? 1u : 0u));
        D2cFreeUnit(pMon);
    }
    // Most monsters leave a usable corpse; some (soft 0, or no corpse) do not.
    CHECK(nSelectable > nMonStats / 4);
    CHECK(nRevivable > 0);
    CHECK(nRevivable < nSelectable);
    CHECK(nConsumable > 0);

    // A dead player is no monster corpse.
    D2UnitStrc * pPlayer = D2cNewUnit(UNIT_PLAYER, kSorceress);
    pPlayer->eAnimMode.field_1c = 17;   // DD
    CHECK(SK::IsSelectableCorpse(pPlayer) == 0);
    CHECK(SK::D2CheckIfCorpseIsConsumable(pPlayer, 1) == 0u);
    D2cFreeUnit(pPlayer);
}
