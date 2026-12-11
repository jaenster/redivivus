// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common skill calculations (Skills/Skills.cpp), cases of redivivus_engine_test: damage, mana
// cost, cold length and to-hit from skills.txt by level, the level breakpoints, the skill calc
// expressions (skills.txt calc columns run through the evaluator), and a unit's skill list on
// units the cases allocate themselves. Expected values are skills.txt 1.13c/1.14d columns worked
// through the decompiled formula by hand; the row and columns are named beside each.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2StatListExStrc.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace SK = D2Common::Skills;
namespace SE = D2Common::Stats::StatsEx;
namespace IS = D2Common::DATATBLS::ItemStats;

namespace {

// A unit with a root stat list and an empty skill list, freed by FreeUnit.
D2UnitStrc * NewUnit(eD2UnitType eType, int nClass) {
    D2UnitStrc * pUnit = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    pUnit->eUnitType = eType;
    pUnit->nClassId = nClass;
    pUnit->nUnitGUID = 1;
    SE::AllocStatListEx(pUnit, 0, nullptr, nullptr);
    pUnit->pSkillsList = SK::CreateSkillsList(nullptr);
    return pUnit;
}

void FreeUnit(D2UnitStrc * pUnit) {
    SK::FreeSkillList(pUnit);
    SE::FreeStatListMemory(pUnit);
    free(pUnit);
}

constexpr int kSorceress = 1;

}  // namespace

// ---------------------------------------------------------------------------------------
// Pure formulas: no tables.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: level breakpoints sum the per-level columns by tier") {
    // GetValueByLevelBreakpoints (00188535): levels 2-8 use [0], 9-16 [1], 17-22 [2],
    // 23-28 [3], 29+ [4].
    int a[5] = {1, 2, 3, 4, 5};
    CHECK(SK::GetValueByLevelBreakpoints(1, a) == 0);
    CHECK(SK::GetValueByLevelBreakpoints(0, a) == 0);
    CHECK(SK::GetValueByLevelBreakpoints(5, nullptr) == 0);
    CHECK(SK::GetValueByLevelBreakpoints(2, a) == 1);
    CHECK(SK::GetValueByLevelBreakpoints(8, a) == 7);
    CHECK(SK::GetValueByLevelBreakpoints(9, a) == 7 + 2);
    CHECK(SK::GetValueByLevelBreakpoints(16, a) == 7 + 16);
    CHECK(SK::GetValueByLevelBreakpoints(17, a) == 23 + 3);
    CHECK(SK::GetValueByLevelBreakpoints(22, a) == 23 + 18);
    CHECK(SK::GetValueByLevelBreakpoints(23, a) == 41 + 4);
    CHECK(SK::GetValueByLevelBreakpoints(28, a) == 41 + 24);
    CHECK(SK::GetValueByLevelBreakpoints(29, a) == 65 + 5);
    CHECK(SK::GetValueByLevelBreakpoints(40, a) == 65 + 60);
}

TEST_CASE("d2common: diminishing returns and damage reduction formulas") {
    // CalcDiminishingReturns (00185a39): L * 110 / (L + 6) * (max - min) / 100 + min, capped at max.
    CHECK(SK::CalcDiminishingReturns(1, 0, 100) == 15);    // 110 / 7 = 15
    CHECK(SK::CalcDiminishingReturns(20, 0, 100) == 84);   // 2200 / 26 = 84
    CHECK(SK::CalcDiminishingReturns(20, 10, 60) == 52);   // 84 * 50 / 100 + 10
    CHECK(SK::CalcDiminishingReturns(1000, 0, 100) == 100);  // 109 capped
    CHECK(SK::CalcDiminishingReturns(0, 5, 100) == 5);
    // The recursive variant returns the same while each level gains more than one point.
    CHECK(SK::CalcSynergyValueRecursive(1, 0, 100) == 15);
    CHECK(SK::CalcSynergyValueRecursive(2, 0, 100) == 27);  // 220 / 8
    CHECK(SK::CalcSynergyValueRecursive(3, 0, 100) == 36);  // 330 / 9
    // CalcDamageReduction: (n + 1) * 100 / (n + 8).
    CHECK(SK::CalcDamageReduction(0) == 12);
    CHECK(SK::CalcDamageReduction(2) == 30);
    CHECK(SK::CalcDamageReduction(92) == 93);
}

TEST_CASE("d2common: skill calc min, max and random range operators") {
    CHECK(SK::Min(4, 9, 0, nullptr) == 4);
    CHECK(SK::Min(9, 4, 0, nullptr) == 4);
    CHECK(SK::Max(4, 9, 0, nullptr) == 9);
    CHECK(SK::Max(-1, -7, 0, nullptr) == -1);
    CHECK(SK::RandomRange(1, 5, 0, nullptr) == 0);
    CHECK(SK::GetMissileSpecialParam(0, 0, 0, nullptr) == 0);
    CHECK(SK::GetUnitStatValue(UNITSTAT_strength, 0, 0, nullptr) == 0);
    CHECK(SK::EvalSkillDescCalcCurrentLevel(SKILL_FireBolt, 0x10, 0, nullptr) == 0);
    CHECK(SK::EvalSkillDescCalcChained(SKILL_FireBolt, 0x10, 0x10, nullptr) == 0);
    CHECK(SK::DescCalcCallbackEval(0x10, nullptr) == 0);
    D2UnitStrc tUnit;
    memset(&tUnit, 0, sizeof(tUnit));
    tUnit.sSeed.nSeedLow = 0x1234;
    tUnit.sSeed.nSeedHigh = 666;
    D2SkillCalcContextStrc tCtx;
    tCtx.pUnit = &tUnit;
    tCtx.nSkillId = 0;
    tCtx.nSkillLevel = 1;
    CHECK(SK::RandomRange(6, 6, 0, &tCtx) == 6);
    CHECK(SK::RandomRange(8, 3, 0, &tCtx) == 8);
    bool bLow = false;
    bool bHigh = false;
    for (int i = 0; i < 200; ++i) {
        const int n = SK::RandomRange(2, 4, 0, &tCtx);
        CHECK(n >= 2);
        CHECK(n <= 4);
        bLow |= n == 2;
        bHigh |= n == 4;
    }
    CHECK(bLow);
    CHECK(bHigh);
}

TEST_CASE("d2common: skill struct accessors") {
    D2SkillStrc tSkill;
    memset(&tSkill, 0, sizeof(tSkill));
    D2SkillsTxt tTxt;
    memset(&tTxt, 0, sizeof(tTxt));
    tTxt.skill = 54;
    tTxt.range = 3;
    tSkill.pRecord = &tTxt;
    tSkill.nOwnerGUID = -1;
    SK::SetParam1(&tSkill, 11);
    SK::SetParam2(&tSkill, 22);
    SK::SetParam3(&tSkill, 33);
    SK::SetParam4(&tSkill, 44);
    CHECK(SK::GetParam1(&tSkill) == 11);
    CHECK(SK::GetParam2(&tSkill) == 22);
    CHECK(SK::GetParam3(&tSkill) == 33);
    CHECK(SK::GetParam4(&tSkill) == 44);
    SK::SetFlags(&tSkill, 8);
    CHECK(SK::GetFlags(&tSkill) == 8);
    CHECK(SK::GetFlags(nullptr) == 0);
    SK::SetUnknown1(&tSkill, 100);
    SK::SetUnknown2(&tSkill, 2);
    CHECK(SK::GetUnknown1(&tSkill) == 100);
    CHECK(SK::GetUnknown2(&tSkill) == 2);
    SK::ClearUnknown1(&tSkill);
    CHECK(SK::GetUnknown1(&tSkill) == 0);
    CHECK(SK::GetUnknown2(&tSkill) == 0);
    // Modes above 0x20 are refused.
    SK::SetSkillMode(&tSkill, 0x20);
    CHECK(SK::GetMode(&tSkill) == 0x20);
    SK::SetSkillMode(&tSkill, 0x21);
    CHECK(SK::GetMode(&tSkill) == 0x20);
    CHECK(SK::GetMode(nullptr) == 0);
    CHECK(SK::GetSkillMode(nullptr, &tSkill) == 0);
    SK::SetQuantity(&tSkill, 5);
    CHECK(SK::GetQuantity(&tSkill) == 5);
    CHECK(SK::GetSkillsTxt(&tSkill) == &tTxt);
    CHECK(SK::GetSkillsTxt(nullptr) == nullptr);
    CHECK(SK::GetRangeType(&tSkill) == 3);
    CHECK(SK::GetRangeType(nullptr) == 0);
    CHECK(SK::GetSkillId(&tSkill, nullptr, 0) == 54);
    CHECK(SK::GetSkillId(nullptr, nullptr, 0) == SKILL_Attack);
    CHECK(SK::GetNext(nullptr) == nullptr);
    // An innate skill (owner -1) has no item data and takes no charges.
    CHECK(SK::GetOwnerGUID(&tSkill) == -1);
    CHECK(SK::GetSkillData(&tSkill, nullptr, nullptr, nullptr, nullptr) == 0);
    CHECK(SK::SetCharges(&tSkill, 3) == 0);
    CHECK(tSkill.bItemSkill == 0);
    tSkill.nOwnerGUID = 42;
    tSkill.nLevel = 7;
    CHECK(SK::SetCharges(&tSkill, 3) == 1);
    CHECK(tSkill.bItemSkill == 1);
    int32_t nOwner = 0;
    eD2Skills eSkill = 0;
    int32_t nLevel = 0;
    int32_t nCharges = 0;
    CHECK(SK::GetSkillData(&tSkill, &nOwner, &eSkill, &nLevel, &nCharges) == 1);
    CHECK(nOwner == 42);
    CHECK(eSkill == 54);
    CHECK(nLevel == 7);
    CHECK(nCharges == 3);
}

TEST_CASE("d2common: skill list slots and light map") {
    D2SkillListStrc * pList = SK::CreateSkillsList(nullptr);
    REQUIRE(pList != nullptr);
    CHECK(SK::GetFirstSkill(pList) == nullptr);
    CHECK(SK::GetFirstSkill(nullptr) == nullptr);
    CHECK(SK::GetLeftSkill(pList) == nullptr);
    CHECK(SK::GetRightSkill(pList) == nullptr);
    D2SkillStrc tSkill;
    memset(&tSkill, 0, sizeof(tSkill));
    SK::SetCurrentSkill(pList, &tSkill);
    CHECK(SK::GetCurrentSkill(pList) == &tSkill);
    CHECK(SK::GetCurrentSkill(nullptr) == nullptr);
    SK::SetCurrentSkill(nullptr, &tSkill);
    D2UnitStrc tUnit;
    memset(&tUnit, 0, sizeof(tUnit));
    CHECK(SK::GetLightMap(&tUnit) == nullptr);
    CHECK(SK::SwapLightMap(&tUnit, nullptr) == nullptr);
    tUnit.pSkillsList = pList;
    D2LightMapStrc * pLight = (D2LightMapStrc *)&tSkill;
    CHECK(SK::SwapLightMap(&tUnit, pLight) == nullptr);
    CHECK(SK::GetLightMap(&tUnit) == pLight);
    CHECK(SK::SwapLightMap(&tUnit, nullptr) == pLight);
    CHECK(SK::GetLightMap(nullptr) == nullptr);
    pList->pCurrentSkill = nullptr;
    SK::FreeSkillList(&tUnit);
    CHECK(tUnit.pSkillsList == nullptr);
    SK::FreeSkillList(&tUnit);
}

// ---------------------------------------------------------------------------------------
// skills.txt values through the formulas.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: Fire Bolt does 3-6 fire damage at level 1 and 45.5-60.5 at 20") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt Fire Bolt (36): EMin 6, EMax 12, HitShift 7, EMinLev 3/4/8/18/54,
    // EMaxLev 3/6/10/20/56. Results are in 1/256 of a point.
    // Level 1: 6 << 7 = 768 (3.0), 12 << 7 = 1536 (6.0): the 3-6 the skill tree shows.
    CHECK(SK::MinDamage(nullptr, SKILL_FireBolt, 1, 0) == 768);
    CHECK(SK::MaxDamage(nullptr, SKILL_FireBolt, 1, 0) == 1536);
    // Level 20: min (4*8 + 8*4 + 7*3 + 6) << 7 = 91 << 7; max (4*10 + 8*6 + 7*3 + 12) << 7.
    CHECK(SK::MinDamage(nullptr, SKILL_FireBolt, 20, 0) == 91 << 7);
    CHECK(SK::MaxDamage(nullptr, SKILL_FireBolt, 20, 0) == 121 << 7);
    // Level 5: (4*3 + 6) << 7 and (4*3 + 12) << 7.
    CHECK(SK::MinDamage(nullptr, SKILL_FireBolt, 5, 0) == 18 << 7);
    CHECK(SK::MaxDamage(nullptr, SKILL_FireBolt, 5, 0) == 24 << 7);
    CHECK(SK::MinDamage(nullptr, SKILL_FireBolt, 0, 0) == 0);
    CHECK(SK::MaxDamage(nullptr, SKILL_FireBolt, -1, 0) == 0);
    CHECK(SK::MinDamage(nullptr, 100000, 1, 0) == 0);
    CHECK(SK::MaxDamage(nullptr, -1, 1, 0) == 0);
    // Fire Ball (47): EMin 12, EMax 28, HitShift 7: 6-14 at level 1.
    CHECK(SK::MinDamage(nullptr, SKILL_FireBall, 1, 0) == 12 << 7);
    CHECK(SK::MaxDamage(nullptr, SKILL_FireBall, 1, 0) == 28 << 7);
    // Charged Bolt (38): EMin 4, EMax 8, HitShift 7: 2-4 lightning at level 1.
    CHECK(SK::MinDamage(nullptr, SKILL_ChargedBolt, 1, 0) == 4 << 7);
    CHECK(SK::MaxDamage(nullptr, SKILL_ChargedBolt, 1, 0) == 8 << 7);
    // Ice Bolt (39): EMin 6, EMax 10, EMinLev 2/4, EMaxLev 3/5, HitShift 7: 3-5 at level 1,
    // level 10 min (6 + 7*2 + 2*4) << 7.
    CHECK(SK::MinDamage(nullptr, SKILL_IceBolt, 1, 0) == 6 << 7);
    CHECK(SK::MaxDamage(nullptr, SKILL_IceBolt, 1, 0) == 10 << 7);
    CHECK(SK::MinDamage(nullptr, SKILL_IceBolt, 10, 0) == 28 << 7);
    CHECK(SK::MaxDamage(nullptr, SKILL_IceBolt, 10, 0) == (10 + 7 * 3 + 2 * 5) << 7);
}

TEST_CASE("d2common: Ice Bolt's cold length is 6 seconds plus 1.4 per level") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt Ice Bolt (39): ELen 150 frames (6 s at 25 frames/s), ELevLen 35/35/35.
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 1, 0) == 150);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 5, 0) == 150 + 4 * 35);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 10, 0) == 150 + 7 * 35 + 2 * 35);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 20, 0) == 150 + 7 * 35 + 8 * 35 + 4 * 35);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 0, 0) == 0);
    CHECK(SK::GetElementalLength(nullptr, SKILL_FireBolt, 3, 0) == 0);  // ELen 0
    CHECK(SK::GetElementalLength(nullptr, 100000, 3, 0) == 0);
}

TEST_CASE("d2common: mana cost is (mana + lvlmana * (level - 1)) << manashift") {
    ENGINE_TEST_REQUIRE_DATA();
    // Results are in 1/256 of a mana point.
    // Fire Bolt (36): mana 5, lvlmana 0, manashift 7: 2.5 mana at every level.
    CHECK(SK::CalcManaCost(SKILL_FireBolt, 1) == 640);
    CHECK(SK::CalcManaCost(SKILL_FireBolt, 20) == 640);
    CHECK(SK::CalcManaCostShifted(SKILL_FireBolt, 1) == 2);
    // Charged Bolt (38): mana 24, lvlmana 4, manashift 5: 3 mana, +0.5 a level.
    CHECK(SK::CalcManaCost(SKILL_ChargedBolt, 1) == 3 * 256);
    CHECK(SK::CalcManaCost(SKILL_ChargedBolt, 2) == 3 * 256 + 128);
    CHECK(SK::CalcManaCost(SKILL_ChargedBolt, 20) == 3 * 256 + 19 * 128);
    // Fire Ball (47): mana 10, lvlmana 1, manashift 7: 5 mana, 14.5 at level 20.
    CHECK(SK::CalcManaCost(SKILL_FireBall, 1) == 5 * 256);
    CHECK(SK::CalcManaCost(SKILL_FireBall, 20) == 14 * 256 + 128);
    CHECK(SK::CalcManaCostShifted(SKILL_FireBall, 20) == 14);
    // Teleport (54): mana 24, lvlmana -1, manashift 8: 24 mana, one less a level.
    CHECK(SK::CalcManaCost(SKILL_Teleport, 1) == 24 * 256);
    CHECK(SK::CalcManaCost(SKILL_Teleport, 10) == 15 * 256);
    // The shifted cost is floored at 0 (Teleport at level 30 would be -5).
    CHECK(SK::CalcManaCostShifted(SKILL_Teleport, 30) == 0);
    // Frozen Armor (40): mana 7, manashift 8.
    CHECK(SK::CalcManaCost(SKILL_FrozenArmor, 7) == 7 * 256);
    CHECK(SK::CalcManaCost((eD2Skills)100000, 1) == 0);
}

TEST_CASE("d2common: Frozen Armor lasts 120 seconds plus 12 a level") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt Frozen Armor (40): auralencalc uses Param3 3000 and Param4 300 (frames), and
    // the synergies (none for a calc with no unit): 120 s at level 1, +12 s a level.
    const D2SkillsTxt * pTxt = SK::GetLine(SKILL_FrozenArmor);
    REQUIRE(pTxt != nullptr);
    CHECK(SK::D2GetSkillCalc(nullptr, pTxt->auralencalc, SKILL_FrozenArmor, 1) == 3000);
    CHECK(SK::D2GetSkillCalc(nullptr, pTxt->auralencalc, SKILL_FrozenArmor, 5) == 3000 + 4 * 300);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x36, SKILL_FrozenArmor, 1) == 3000);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x36, SKILL_FrozenArmor, 10) == 3000 + 9 * 300);
    // A calc offset past the code blob evaluates to 0.
    CHECK(SK::D2GetSkillCalc(nullptr, 0x7fffffff, SKILL_FrozenArmor, 1) == 0);
    CHECK(SK::D2GetSkillCalc(nullptr, -1, SKILL_FrozenArmor, 1) == 0);
}

TEST_CASE("d2common: skill desc calc codes read the skills.txt columns") {
    ENGINE_TEST_REQUIRE_DATA();
    // EvalDescCalcValue (00184f13) for a unit-less skill tree tooltip.
    CHECK(SK::EvalDescCalcValue(nullptr, 0x10, SKILL_FireBolt, 7) == 7);       // level
    CHECK(SK::EvalDescCalcValue(nullptr, 0x11, SKILL_FireBolt, 1) == 3);       // min >> 8
    CHECK(SK::EvalDescCalcValue(nullptr, 0x12, SKILL_FireBolt, 1) == 6);       // max >> 8
    CHECK(SK::EvalDescCalcValue(nullptr, 0x26, SKILL_FireBolt, 1) == 768);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x27, SKILL_FireBolt, 1) == 1536);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x31, SKILL_FireBolt, 20) == (91 << 7) >> 8);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x32, SKILL_FireBolt, 20) == (121 << 7) >> 8);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x34, SKILL_FireBolt, 1) == 768);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x35, SKILL_FireBolt, 1) == 1536);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x13, SKILL_IceBolt, 1) == 150);    // cold length
    CHECK(SK::EvalDescCalcValue(nullptr, 0x33, SKILL_IceBolt, 2) == 185);
    // Mana: 0x15 whole points, 0x2a in 1/256, 0x16 the 12.5x scaled value (Fire Ball 10 << 7).
    CHECK(SK::EvalDescCalcValue(nullptr, 0x15, SKILL_FireBall, 1) == 5);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x15, SKILL_FireBall, 0) == 0);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x2a, SKILL_FireBall, 1) == 1280);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x2a, SKILL_FireBall, 0) == 0);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x16, SKILL_FireBall, 1) == ((25 * 10 / 2) << 7) >> 8);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x16, SKILL_FireBall, 0) == 0);
    // Param7 and Param8 of Frozen Armor are 250 and 5: 0x6 is Param7 + (level - 1) * Param8.
    CHECK(SK::EvalDescCalcValue(nullptr, 0xe, SKILL_FrozenArmor, 1) == 250);
    CHECK(SK::EvalDescCalcValue(nullptr, 0xf, SKILL_FrozenArmor, 1) == 5);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x6, SKILL_FrozenArmor, 3) == 260);
    CHECK(SK::CalcSkillParam(SKILL_FrozenArmor, 3) == 260);
    CHECK(SK::CalcSkillParam(SKILL_FrozenArmor, 0) == 0);
    // Jab (10): ToHit 10, LevToHit 9.
    CHECK(SK::EvalDescCalcValue(nullptr, 0x14, SKILL_Jab, 5) == 10 + 4 * 9);
    // No unit: unit level and own skill level are 0.
    CHECK(SK::EvalDescCalcValue(nullptr, 0x28, SKILL_FireBolt, 5) == 0);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x29, SKILL_FireBolt, 5) == 0);
    // Unknown codes and skills give 0.
    CHECK(SK::EvalDescCalcValue(nullptr, 0xff, SKILL_FireBolt, 5) == 0);
    CHECK(SK::EvalDescCalcValue(nullptr, 0x10, (eD2Skills)100000, 5) == 0);
    // The chained form evaluates the inner code at the context's level, then the outer one.
    D2SkillCalcContextStrc tCtx;
    tCtx.pUnit = nullptr;
    tCtx.nSkillId = SKILL_FireBolt;
    tCtx.nSkillLevel = 4;
    CHECK(SK::EvalSkillDescCalcChained(SKILL_FireBall, 0x10, 0x15, &tCtx) == (13 << 7) >> 8);
    CHECK(SK::DescCalcCallbackEval(0x10, &tCtx) == 4);
    D2UnitStrc * pNoUnit = nullptr;
    CHECK(SK::EvalSkillDescCalcCurrentLevel(SKILL_FireBolt, 0x10, 0, &pNoUnit) == 0);
    CHECK(SK::EvalDescCalcBytecode(nullptr, 0x7fffffff, SKILL_FireBolt, 1) == 0);
}

TEST_CASE("d2common: Magic Arrow and Attack physical damage from skills.txt") {
    ENGINE_TEST_REQUIRE_DATA();
    // Magic Arrow (6): MinDam 1, MaxDam 1, MinLevDam/MaxLevDam 1 each, HitShift 8.
    CHECK(SK::CalcMinDamage(nullptr, SKILL_MagicArrow, 1, 0) == 1 << 8);
    CHECK(SK::CalcMaxDamage(nullptr, SKILL_MagicArrow, 10, 0) == (1 + 7 + 2) << 8);
    // Attack (0): SrcDam 128 (all of the weapon damage), no own damage. Without an inventory the
    // unit's mindamage/maxdamage stats are the weapon damage.
    D2UnitStrc * pUnit = NewUnit(UNIT_MONSTER, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_mindamage, 10, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_maxdamage, 20, 0);
    CHECK(SK::CalcMinDamage(pUnit, SKILL_Attack, 1, 1) == 10 << 8);
    CHECK(SK::CalcMaxDamage(pUnit, SKILL_Attack, 1, 1) == 20 << 8);
    CHECK(SK::CalcMinDamage(pUnit, SKILL_Attack, 1, 0) == 0);
    // Kick (1) has the kick flag: monster level * 3, / 4 for min and / 3 for max.
    SE::SetUnitStat(pUnit, UNITSTAT_level, 20, 0);
    CHECK(SK::CalcMinDamage(pUnit, SKILL_Kick, 1, 0) == (60 / 4) << 8);
    CHECK(SK::CalcMaxDamage(pUnit, SKILL_Kick, 1, 0) == (60 / 3) << 8);
    // A player kicks with strength + dexterity - 20.
    D2UnitStrc * pPlayer = NewUnit(UNIT_PLAYER, 0);
    SE::SetUnitStat(pPlayer, UNITSTAT_strength, 30, 0);
    SE::SetUnitStat(pPlayer, (eD2UnitStat)2, 25, 0);  // dexterity
    CHECK(SK::CalcMinDamage(pPlayer, SKILL_Kick, 1, 0) == (35 / 4) << 8);
    CHECK(SK::CalcMaxDamage(pPlayer, SKILL_Kick, 1, 0) == (35 / 3) << 8);
    // No unit floors the base at 1: 1 / 4 and 1 / 3 are 0.
    CHECK(SK::CalcMinDamage(nullptr, SKILL_Kick, 1, 0) == 0);
    CHECK(SK::CalcMaxDamage(nullptr, SKILL_Kick, 1, 0) == 0);
    // Out-of-range skills give the defaults 1 and 2.
    CHECK(SK::CalcMinDamage(nullptr, 100000, 1, 0) == 1);
    CHECK(SK::CalcMaxDamage(nullptr, 100000, 1, 0) == 2);
    FreeUnit(pPlayer);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: to-hit, required level and class of a skill") {
    ENGINE_TEST_REQUIRE_DATA();
    // Jab (10): ToHit 10, LevToHit 9, no ToHitCalc.
    CHECK(SK::CalcToHit(nullptr, SKILL_Jab, 1) == 10);
    CHECK(SK::CalcToHit(nullptr, SKILL_Jab, 20) == 10 + 19 * 9);
    CHECK(SK::CalcToHit(nullptr, SKILL_Jab, 0) == 0);
    CHECK(SK::CalcToHit(nullptr, (eD2Skills)100000, 1) == 0);
    // reqlevel: Fire Ball 12, Teleport 18, Fire Mastery 30.
    CHECK(SK::GetReqLevel(SKILL_FireBall) == 12);
    CHECK(SK::GetReqLevel(SKILL_Teleport) == 18);
    CHECK(SK::GetReqLevel(SKILL_FireMastery) == 30);
    CHECK(SK::GetReqLevel((eD2Skills)100000) == 0x7fffffff);
    // charclass: sorceress skills are class 1; Attack has none, which reads as 7.
    CHECK(SK::GetCharClassFromSkillId(SKILL_FireBolt) == kSorceress);
    CHECK(SK::GetCharClassFromSkillId(SKILL_Jab) == 0);
    CHECK(SK::GetCharClassFromSkillId(SKILL_Attack) == 7);
    CHECK(SK::GetCharClassFromSkillId(-5) == 7);
    int nClass = -1;
    CHECK(SK::GetCharClassFromSkillIdValidated(SKILL_Teleport, &nClass) == 1);
    CHECK(nClass == kSorceress);
    CHECK(SK::GetCharClassFromSkillIdValidated(SKILL_Attack, &nClass) == 0);
    CHECK(nClass == 7);
    // passivestate: Fire Mastery sets state 71 (firemastery); Fire Bolt has none.
    CHECK(SK::GetPassiveState(SKILL_FireMastery) == 71);
    CHECK(SK::GetPassiveState(SKILL_FireBolt) == 0);
    CHECK(SK::GetPassiveState(-1) == 0);
    // Every class has skills, and index 0 of a class is one of its own skills.
    for (uint32_t nCls = 0; nCls < 7; ++nCls) {
        CHECK(SK::AmountOfSkillsByClassId(nCls) > 0);
        const eD2Skills eFirst = SK::GetClassSkillByIndex(nCls, 0);
        CHECK(SK::GetCharClassFromSkillId(eFirst) == (int)nCls);
    }
    CHECK(SK::AmountOfSkillsByClassId(7) == 0);
    CHECK(SK::GetClassSkillByIndex(7, 0) == ~SKILL_Attack);
    CHECK(SK::GetClassSkillByIndex(1, -1) == ~SKILL_Attack);
    CHECK(SK::GetClassSkillByIndex(1, 1000) == ~SKILL_Attack);
    CHECK(SK::GetParam01WithDiminishing(0, SKILL_FrozenArmor) == 0);
    CHECK(SK::GetParam23WithDiminishing(1, 100000) == 0);
    CHECK(SK::GetParam45WithDiminishing(-1, SKILL_FrozenArmor) == 0);
}

// ---------------------------------------------------------------------------------------
// A unit's skill list.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: AllocSkill adds a skill at level 1 and raises it to the max level") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    D2SkillStrc * pBolt = SK::AllocSkill(pUnit, SKILL_FireBolt);
    REQUIRE(pBolt != nullptr);
    CHECK(pBolt->nLevel == 1);
    CHECK(pBolt->nOwnerGUID == -1);
    CHECK(SK::GetFirstSkill(pUnit->pSkillsList) == pBolt);
    CHECK(SK::AllocSkill(pUnit, SKILL_FireBolt) == pBolt);
    CHECK(pBolt->nLevel == 2);
    // skills.txt maxlvl 20 stops a player's level there.
    pBolt->nLevel = 20;
    SK::AllocSkill(pUnit, SKILL_FireBolt);
    CHECK(pBolt->nLevel == 20);
    D2SkillStrc * pBall = SK::AllocSkill(pUnit, SKILL_FireBall);
    CHECK(SK::GetNext(pBolt) == pBall);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBall, -1) == pBall);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBall, 5) == nullptr);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Teleport, -1) == nullptr);
    CHECK(SK::GetSkillByEnum(pUnit, SKILL_FireBall) == pBall);
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_FireBolt) == 20);
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_Teleport) == 0);
    CHECK(SK::GetSkillLevelById(nullptr, SKILL_FireBolt) == 0);
    CHECK(SK::GetSkillMode(pUnit, pBall) == pBall->nMode);
    CHECK(SK::AllocSkill(nullptr, SKILL_FireBolt) == nullptr);
    CHECK(SK::AllocSkill(pUnit, (eD2Skills)100000) == nullptr);
    // Required level adds the points already spent: Fire Ball 12 + 1.
    CHECK(SK::GetRequiredLevel(pUnit, SKILL_FireBall) == 13);
    CHECK(SK::GetRequiredLevel(pUnit, SKILL_Teleport) == 18);
    // A monster is not capped.
    D2UnitStrc * pMon = NewUnit(UNIT_MONSTER, 0);
    D2SkillStrc * pMonBolt = SK::AllocSkill(pMon, SKILL_FireBolt);
    pMonBolt->nLevel = 20;
    SK::AllocSkill(pMon, SKILL_FireBolt);
    CHECK(pMonBolt->nLevel == 21);
    FreeUnit(pMon);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: AddSkill sets a level and removal frees the skill") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SK::AddSkill(pUnit, SKILL_FireBolt, 5, 0, nullptr, 0);
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_FireBolt) == 5);
    SK::AddSkill(pUnit, SKILL_FireBolt, 8, 0, nullptr, 0);
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_FireBolt) == 8);
    // Level 0 without remove keeps the node at level 0.
    SK::AddSkill(pUnit, SKILL_Teleport, 0, 0, nullptr, 0);
    REQUIRE(SK::GetSkillByIdAndOwner(pUnit, SKILL_Teleport, -1) != nullptr);
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_Teleport) == 0);
    // Level 0 with remove frees it.
    SK::AddSkill(pUnit, SKILL_Teleport, 0, 1, nullptr, 0);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Teleport, -1) == nullptr);
    // RemoveSkillCallback takes one level off, and frees the skill at 0.
    SK::AddSkill(pUnit, SKILL_FireBall, 2, 0, nullptr, 0);
    SK::RemoveSkillCallback(pUnit, SKILL_FireBall, nullptr, 0);
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_FireBall) == 1);
    SK::RemoveSkillCallback(pUnit, SKILL_FireBall, nullptr, 0);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBall, -1) == nullptr);
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_FireBolt) == 8);
    SK::RemoveSkillCallback(pUnit, SKILL_Teleport, nullptr, 0);  // absent: no change
    CHECK(SK::GetSkillLevelById(pUnit, SKILL_FireBolt) == 8);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: left and right skill selection follows the owner") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    D2SkillStrc * pAttack = SK::AllocSkill(pUnit, SKILL_Attack);
    D2SkillStrc * pBolt = SK::AllocSkill(pUnit, SKILL_FireBolt);
    SK::SelectSkillLeft(pUnit, SKILL_FireBolt, -1);
    SK::SelectSkillRight(pUnit, SKILL_FireBolt, -1);
    CHECK(pUnit->pSkillsList->pLeftSkill == pBolt);
    CHECK(pUnit->pSkillsList->pRightSkill == pBolt);
    SK::SelectSkillLeft(pUnit, SKILL_FireBolt, 99);  // no such owner: unchanged
    CHECK(pUnit->pSkillsList->pLeftSkill == pBolt);
    SK::SetCurrentSkill(pUnit->pSkillsList, pBolt);
    // Removing the selected skill puts Attack back in both hands and clears the current skill.
    SK::AddSkill(pUnit, SKILL_FireBolt, 0, 1, nullptr, 0);
    CHECK(pUnit->pSkillsList->pLeftSkill == pAttack);
    CHECK(pUnit->pSkillsList->pRightSkill == pAttack);
    CHECK(pUnit->pSkillsList->pCurrentSkill == nullptr);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: item skills are kept apart from the innate ones") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SK::AllocSkill(pUnit, SKILL_Attack);
    SK::SelectSkillLeft(pUnit, SKILL_Attack, -1);
    SK::SelectSkillRight(pUnit, SKILL_Attack, -1);
    SK::AddSkill(pUnit, SKILL_FireBolt, 2, 0, nullptr, 0);
    SK::AddOrRemoveItemSkill(pUnit, 500, SKILL_FireBolt, 7, 30, 0);
    D2SkillStrc * pItemSkill = SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBolt, 500);
    REQUIRE(pItemSkill != nullptr);
    CHECK(pItemSkill->nLevel == 7);
    CHECK(pItemSkill->nCharges == 30);
    CHECK(pItemSkill->bItemSkill == 1);
    // The innate skill is the one the level lookups see.
    CHECK(SK::GetSkillByEnum(pUnit, SKILL_FireBolt)->nOwnerGUID == -1);
    CHECK(SK::GetTotalSkillLevel(pUnit, SKILL_FireBolt) == 2);
    // A second add updates level and charges in place.
    SK::AddOrRemoveItemSkillThunk(pUnit, 500, SKILL_FireBolt, 9, 12, 0);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBolt, 500) == pItemSkill);
    CHECK(pItemSkill->nLevel == 9);
    CHECK(pItemSkill->nCharges == 12);
    CHECK(SK::GetSkillLevel(pUnit, pItemSkill, 1) == 9);
    // Level 0 and non-players are ignored.
    SK::AddOrRemoveItemSkill(pUnit, 501, SKILL_FireBall, 0, 1, 0);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBall, 501) == nullptr);
    D2UnitStrc * pMon = NewUnit(UNIT_MONSTER, 0);
    SK::AddOrRemoveItemSkill(pMon, 501, SKILL_FireBall, 3, 1, 0);
    CHECK(SK::GetSkillByIdAndOwner(pMon, SKILL_FireBall, 501) == nullptr);
    FreeUnit(pMon);
    SK::AddOrRemoveItemSkill(pUnit, 500, SKILL_FireBolt, 9, 0, 1);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBolt, 500) == nullptr);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBolt, -1) != nullptr);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: skill level bonuses from items, shrines and the skill itself") {
    ENGINE_TEST_REQUIRE_DATA();
    // sGetLevelBonus: nLevelBonus + shrine 2 + allskills + class skills (own class) + tab
    // (class * 8 + skilldesc skillpage - 1; Fire Ball's skillpage is 1, so tab 8) + the
    // own-class non-class bonus capped at 3 + elemental (EType 1, fire) + single skill.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SK::AddSkill(pUnit, SKILL_FireBall, 4, 0, nullptr, 0);
    D2SkillStrc * pBall = SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBall, -1);
    REQUIRE(pBall != nullptr);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 0);
    SE::SetUnitStat(pUnit, UNITSTAT_item_allskills, 1, 0);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 1);
    SE::SetUnitStat(pUnit, UNITSTAT_item_addclassskills, 2, kSorceress);
    SE::SetUnitStat(pUnit, UNITSTAT_item_addclassskills, 5, 0);  // amazon skills: not counted
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 3);
    SE::SetUnitStat(pUnit, UNITSTAT_item_addskill_tab, 1, kSorceress * 8 + 1 - 1);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 4);
    SE::SetUnitStat(pUnit, UNITSTAT_item_nonclassskill, 9, SKILL_FireBall);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 7);
    SE::SetUnitStat(pUnit, UNITSTAT_item_elemskill, 1, 1);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 8);
    SE::SetUnitStat(pUnit, UNITSTAT_item_singleskill, 2, SKILL_FireBall);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 10);
    IS::SetState(pUnit, STATE_shrine_skill, 1);
    CHECK(SK::GetShrineBonus(pUnit) == 2);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 12);
    SK::AdjustSkillLevelBonus(pUnit, SKILL_FireBall, 3);
    CHECK(pBall->nLevelBonus == 3);
    CHECK(SK::GetSkillBonus(pUnit, SKILL_FireBall) == 15);
    SK::AdjustSkillLevelBonus(pUnit, SKILL_FireBall, -10);
    CHECK(pBall->nLevelBonus == 0);
    SK::SetSkillLevelBonus(pUnit, SKILL_FireBall, 1);
    CHECK(pBall->nLevelBonus == 1);
    // Hard points 4 + bonus 13.
    CHECK(SK::GetSkillLevel(pUnit, pBall, 0) == 4);
    CHECK(SK::GetSkillLevel(pUnit, pBall, 1) == 17);
    CHECK(SK::GetTotalSkillLevel(pUnit, SKILL_FireBall) == 17);
    // Levels are clamped to experience.txt's MaxLvl, 99.
    pBall->nLevel = 95;
    CHECK(SK::GetSkillLevel(pUnit, pBall, 1) == 99);
    CHECK(SK::GetTotalSkillLevel(pUnit, SKILL_FireBall) == 99);
    pBall->nLevel = -30;
    CHECK(SK::GetSkillLevel(pUnit, pBall, 1) == 0);
    CHECK(SK::GetSkillLevel(nullptr, pBall, 1) == 0);
    CHECK(SK::GetSkillLevel(pUnit, nullptr, 1) == 0);
    CHECK(SK::GetTotalSkillLevel(pUnit, SKILL_Teleport) == 0);
    CHECK(SK::GetTotalSkillLevel(nullptr, SKILL_FireBall) == 0);
    CHECK(SK::GetSkillBonus(nullptr, SKILL_FireBall) == 0);
    // Bonus to a skill the unit does not have yet allocates it at level 0.
    SK::SetSkillLevelBonus(pUnit, SKILL_Teleport, 2);
    D2SkillStrc * pTele = SK::GetSkillByIdAndOwner(pUnit, SKILL_Teleport, -1);
    REQUIRE(pTele != nullptr);
    CHECK(pTele->nLevel == 0);
    CHECK(pTele->nLevelBonus == 2);
    SK::SetSkillLevelBonus(pUnit, SKILL_Nova, 0);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Nova, -1) == nullptr);
    SK::AdjustSkillLevelBonus(pUnit, SKILL_Nova, 1);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Nova, -1) != nullptr);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: non-class skill bonuses for other classes and monsters") {
    ENGINE_TEST_REQUIRE_DATA();
    // A barbarian (4) with a sorceress skill gets the full item_nonclassskill value.
    D2UnitStrc * pBarb = NewUnit(UNIT_PLAYER, 4);
    SK::AddSkill(pBarb, SKILL_FireBolt, 1, 0, nullptr, 0);
    SE::SetUnitStat(pBarb, UNITSTAT_item_nonclassskill, 5, SKILL_FireBolt);
    SE::SetUnitStat(pBarb, UNITSTAT_item_addclassskills, 2, kSorceress);
    CHECK(SK::GetSkillBonus(pBarb, SKILL_FireBolt) == 5);
    FreeUnit(pBarb);
    // A monster with the skill caps it at 3; at level 0 it takes it whole.
    D2UnitStrc * pMon = NewUnit(UNIT_MONSTER, 0);
    SK::AddSkill(pMon, SKILL_FireBolt, 2, 0, nullptr, 0);
    SE::SetUnitStat(pMon, UNITSTAT_item_nonclassskill, 5, SKILL_FireBolt);
    CHECK(SK::GetSkillBonus(pMon, SKILL_FireBolt) == 3);
    SK::GetSkillByIdAndOwner(pMon, SKILL_FireBolt, -1)->nLevel = 0;
    CHECK(SK::GetSkillBonus(pMon, SKILL_FireBolt) == 5);
    FreeUnit(pMon);
}

TEST_CASE("d2common: Fire Ball can be learned at level 12 with Fire Bolt") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt Fire Ball (47): reqlevel 12, reqskill1 Fire Bolt.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SK::AllocSkill(pUnit, SKILL_Attack);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 12, 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(pUnit, SKILL_FireBall) == 0);  // no Fire Bolt
    SK::AddSkill(pUnit, SKILL_FireBolt, 1, 0, nullptr, 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(pUnit, SKILL_FireBall) == 1);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(pUnit, SKILL_FireBolt) == 1);  // no prerequisite
    SE::SetUnitStat(pUnit, UNITSTAT_level, 11, 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(pUnit, SKILL_FireBall) == 0);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 12, 0);
    SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBolt, -1)->nLevel = 0;  // known but no points
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(pUnit, SKILL_FireBall) == 0);
    CHECK(SK::SkillCalcIfWeCanSkillThisSkill(pUnit, (eD2Skills)100000) == 0);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: Fire Mastery's passive raises Fire Bolt by 30% at level 1") {
    ENGINE_TEST_REQUIRE_DATA();
    // Fire Mastery (61): passivestate 71, passivestat passive_fire_mastery from Param1 30 and
    // Param2 7: +30% fire damage at level 1, +7% a level. MinDamage with bApplyMastery adds
    // D2ApplyPercent(damage, mastery, 100).
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SK::AllocSkill(pUnit, SKILL_FireMastery);
    CHECK(IS::StatsGetState(pUnit, 71) != 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_passive_fire_mastery, 0) == 30);
    CHECK(SK::MinDamage(pUnit, SKILL_FireBolt, 1, 0) == 768);
    CHECK(SK::MinDamage(pUnit, SKILL_FireBolt, 1, 1) == 768 + 768 * 30 / 100);
    CHECK(SK::MaxDamage(pUnit, SKILL_FireBolt, 1, 1) == 1536 + 1536 * 30 / 100);
    CHECK(SK::EvalDescCalcValue(pUnit, 0x31, SKILL_FireBolt, 1) == (768 + 230) >> 8);
    // Cold skills are not touched by a fire mastery.
    CHECK(SK::MinDamage(pUnit, SKILL_IceBolt, 1, 1) == 6 << 7);
    // Level 2 is 37%.
    SK::AllocSkill(pUnit, SKILL_FireMastery);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_passive_fire_mastery, 0) == 37);
    CHECK(SK::GetPassiveSkillsCount() > 0);
    bool bFound = false;
    for (int i = 0; i < SK::GetPassiveSkillsCount(); ++i) {
        bFound |= SK::GetPassiveSkillId(i) == SKILL_FireMastery;
    }
    CHECK(bFound);
    CHECK(SK::GetPassiveSkillId(-1) == -1);
    SK::UpdateAllPassiveSkills(pUnit);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_passive_fire_mastery, 0) == 37);
    // Removing the skill clears the passive state and its stats.
    SK::AddSkill(pUnit, SKILL_FireMastery, 0, 1, nullptr, 0);
    CHECK(IS::StatsGetState(pUnit, 71) == 0);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_passive_fire_mastery, 0) == 0);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: the skill calc reads a unit's stats through GetUnitStatValue") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_MONSTER, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 33, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 9, 0);
    D2UnitStrc * pp = pUnit;
    CHECK(SK::GetUnitStatValue(UNITSTAT_strength, 1, 0, &pp) == 33);
    CHECK(SK::GetUnitStatValue(UNITSTAT_strength, 2, 0, &pp) == 33);
    CHECK(SK::GetUnitStatValue(UNITSTAT_strength, 0, 0, &pp) == 33);
    CHECK(SK::GetUnitStatValue((eD2UnitStat)100000, 0, 0, &pp) == 0);
    CHECK(SK::EvalDescCalcValue(pUnit, 0x28, SKILL_FireBolt, 1) == 9);
    // 0x29 is the unit's own (hard point) level of the skill.
    SK::AddSkill(pUnit, SKILL_FireBolt, 6, 0, nullptr, 0);
    CHECK(SK::EvalDescCalcValue(pUnit, 0x29, SKILL_FireBolt, 1) == 6);
    CHECK(SK::EvalSkillDescCalcCurrentLevel(SKILL_FireBolt, 0x10, 0, &pp) == 6);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: CanUseSkill checks level, mana and the werewolf restriction") {
    ENGINE_TEST_REQUIRE_DATA();
    // Fire Bolt costs 640 (2.5 mana << 8, skills.txt mana 5 manashift 7) and has restrict 0:
    // it cannot be cast in a state with the restrict flag, such as wolf (states.txt 139).
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SK::AddSkill(pUnit, SKILL_FireBolt, 1, 0, nullptr, 0);
    D2SkillStrc * pBolt = SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBolt, -1);
    REQUIRE(pBolt != nullptr);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 639, 0);
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 1);  // not enough mana
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 640, 0);
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 0);
    IS::SetState(pUnit, STATE_wolf, 1);
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 4);
    IS::SetState(pUnit, STATE_wolf, 0);
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 0);
    pBolt->nLevel = 0;
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 7);  // no points
    // An item skill needs charges instead of mana.
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 0, 0);
    SK::AddOrRemoveItemSkill(pUnit, 900, SKILL_FireBolt, 3, 5, 0);
    D2SkillStrc * pCharged = SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBolt, 900);
    REQUIRE(pCharged != nullptr);
    CHECK(SK::CanUseSkill(pUnit, pCharged) == 0);
    pCharged->nCharges = 0;
    CHECK(SK::CanUseSkill(pUnit, pCharged) == 1);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: StatesRemoveDisguiseStates ends a werewolf form") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, 5);
    CHECK(SK::StatesRemoveDisguiseStates(pUnit) == 0);  // not shapeshifted
    D2StatListExStrc * pWolf = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_PLAYER, 1);
    SE::SetState(pWolf, STATE_wolf);
    SE::SetStatValue(pWolf, UNITSTAT_strength, 10, 0);
    SE::AttachStatListToUnit(pUnit, pWolf, 1);
    IS::SetState(pUnit, STATE_wolf, 1);
    CHECK(IS::UnitsIsShapeshifted(pUnit) == 1);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 10);
    CHECK(SK::StatesRemoveDisguiseStates(pUnit) == 1);
    CHECK(IS::UnitsIsShapeshifted(pUnit) == 0);
    CHECK(IS::StatsGetState(pUnit, STATE_wolf) == 0);
    CHECK(SE::GetStatsByState(pUnit, STATE_wolf) == nullptr);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 0);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: concentration bonus, attack frames and arrow modifiers") {
    ENGINE_TEST_REQUIRE_DATA();
    // GetConcentrationDamageBonus (00189afe): skill Param1 * damagepercent of the concentration
    // list / 8. Frozen Armor's Param1 is 30: 30 * 40 / 8 = 150.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, 5);
    CHECK(SK::GetConcentrationDamageBonus(pUnit, SKILL_FrozenArmor) == 0);
    D2StatListExStrc * pConc = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_PLAYER, 1);
    SE::SetState(pConc, STATE_concentration);
    SE::SetStatValue(pConc, UNITSTAT_damagepercent, 40, 0);
    SE::AttachStatListToUnit(pUnit, pConc, 1);
    IS::SetState(pUnit, STATE_concentration, 1);
    CHECK(SK::GetConcentrationDamageBonus(pUnit, SKILL_FrozenArmor) == 150);
    CHECK(SK::GetConcentrationDamageBonus(pUnit, (eD2Skills)100000) == 0);
    // CalcAttackFrames (00189a9b): a shapeshifted player with no weapon uses speed 19:
    // (frame count & ~0xff) / 19.
    pUnit->nFrameCount = 19 * 256 * 2 + 0x7f;
    CHECK(SK::CalcAttackFrames(pUnit) == 0);  // not shapeshifted
    IS::SetState(pUnit, STATE_wolf, 1);
    CHECK(SK::CalcAttackFrames(pUnit) == 512);
    CHECK(SK::CalcAttackFrames(nullptr) == 0);
    FreeUnit(pUnit);
    // GetArrowModifierSkill (0018984c) for a monster: magic arrow, then explosive arrow.
    D2UnitStrc * pMon = NewUnit(UNIT_MONSTER, 0);
    int nLevel = -1;
    CHECK(SK::GetArrowModifierSkill(pMon, &nLevel) == 0);
    SE::SetUnitStat(pMon, UNITSTAT_item_explosivearrow, 4, 0);
    CHECK(SK::GetArrowModifierSkill(pMon, &nLevel) == MISSILE_Explodingarrow);
    CHECK(nLevel == 4);
    SE::SetUnitStat(pMon, UNITSTAT_item_magicarrow, 2, 0);
    CHECK(SK::GetArrowModifierSkill(pMon, &nLevel) == MISSILE_Magicarrow);
    CHECK(nLevel == 2);
    CHECK(SK::GetArrowModifierSkill(nullptr, &nLevel) == 0);
    // Corpse checks refuse a unit that is not a dead monster.
    CHECK(SK::IsSelectableCorpse(pMon) == 0);
    CHECK(SK::IsSelectableCorpse2(nullptr) == 0);
    CHECK(SK::IsSelectableCorpse3(pMon) == 0);
    CHECK(SK::CanReviveMonster(pMon) == 0);
    CHECK(SK::IsCorpseValidForRevive(nullptr) == 0);
    CHECK(SK::D2CheckIfCorpseIsConsumable(pMon, 0) == 0);
    FreeUnit(pMon);
}

TEST_CASE("d2common: FillSkillsList gives a class its default skills and selects Attack") {
    ENGINE_TEST_REQUIRE_DATA();
    // charstats.txt Skill1-Skill6 for every class: Attack, Kick, Throw, Unsummon, Left Hand
    // Throw, Left Hand Swing.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SK::FillSkillsList(pUnit);
    D2SkillStrc * pAttack = SK::GetSkillByIdAndOwner(pUnit, SKILL_Attack, -1);
    REQUIRE(pAttack != nullptr);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Kick, -1) != nullptr);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Throw, -1) != nullptr);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Unsummon, -1) != nullptr);
    CHECK(pUnit->pSkillsList->pLeftSkill == pAttack);
    CHECK(pUnit->pSkillsList->pRightSkill == pAttack);
    // A second fill adds nothing.
    int nCount = 0;
    for (D2SkillStrc * p = SK::GetFirstSkill(pUnit->pSkillsList); p; p = p->pNext) {
        ++nCount;
    }
    SK::FillSkillsList(pUnit);
    int nCount2 = 0;
    for (D2SkillStrc * p = SK::GetFirstSkill(pUnit->pSkillsList); p; p = p->pNext) {
        ++nCount2;
    }
    CHECK(nCount2 == nCount);
    FreeUnit(pUnit);
}
