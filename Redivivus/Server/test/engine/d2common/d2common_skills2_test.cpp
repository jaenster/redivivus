// Redivivus' own code, not recovered from any Blizzard binary.
//
// More D2Common skill cases (Skills/Skills.cpp), beside d2common_skills_test.cpp: the skill desc
// calc codes over the Param, calc and missile columns, mastery and passive calcs, CanUseSkill's
// other refusals, sequences, monster anim-mode fallbacks and shapeshift gfx. Expected values are
// vanilla 1.13c/1.14d skills.txt, skilldesc.txt, missiles.txt, monstats(2).txt and states.txt
// columns worked through the decompiled code by hand; the row and columns are named beside each.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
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

// A unit with a root stat list, an empty skill list and a dynamic path of its own.
struct TestUnit {
    D2UnitStrc u;
    D2DynamicPathStrc dyn;
};

D2UnitStrc * NewUnit(eD2UnitType eType, int nClass) {
    TestUnit * t = (TestUnit *)calloc(1, sizeof(TestUnit));
    t->u.eUnitType = eType;
    t->u.nClassId = nClass;
    t->u.nUnitGUID = 1;
    t->u.pPath.pDynamicPath = &t->dyn;
    t->dyn.pOwner = &t->u;
    SE::AllocStatListEx(&t->u, 0, nullptr, nullptr);
    t->u.pSkillsList = SK::CreateSkillsList(nullptr);
    return &t->u;
}

void FreeUnit(D2UnitStrc * pUnit) {
    SK::FreeSkillList(pUnit);
    SE::FreeStatListMemory(pUnit);
    free(pUnit);
}

D2SkillStrc * Learn(D2UnitStrc * pUnit, eD2Skills eSkill, int nLevel) {
    SK::AddSkill(pUnit, eSkill, nLevel, 0, nullptr, 0);
    return SK::GetSkillByIdAndOwner(pUnit, eSkill, -1);
}

// EvalDescCalcValue without a unit.
uint32_t Desc(uint8_t nCode, eD2Skills eSkill, int nLevel) {
    return SK::EvalDescCalcValue(nullptr, nCode, eSkill, nLevel);
}

// CalcDiminishingReturns (00185a39) by hand: lvl * 110 / (lvl + 6) * (max - min) / 100 + min,
// capped at max.
int32_t Dim(int32_t nLevel, int32_t nMin, int32_t nMax) {
    int32_t n = nLevel * 110 / (nLevel + 6) * (nMax - nMin) / 100 + nMin;
    return n > nMax ? nMax : n;
}

constexpr eD2Skills kSwordMastery = 127;
constexpr eD2Skills kScrollOfIdentify = 217;     // skills.txt scroll 1
constexpr eD2Skills kFireMastery = 61;           // passive
constexpr int kMissileFrozenOrb = 260;           // missiles.txt frozenorb
constexpr int kDruid = 5;
constexpr int kSorceress = 1;

}  // namespace

TEST_CASE("d2common: desc calc codes 0x0-0xf read Frozen Armor's Param1-Param8") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt Frozen Armor (40): Param1-Param8 = 30, 5, 3000, 300, 30, 3, 250, 5.
    CHECK(Desc(0x0, SKILL_FrozenArmor, 3) == 30 + 2 * 5);        // GetSkillRange: par1 + (lvl-1) par2
    CHECK(Desc(0x0, SKILL_FrozenArmor, 0) == 0);
    CHECK(Desc(0x2, SKILL_FrozenArmor, 3) == 3000 + 2 * 300);    // par3 + (lvl-1) par4
    CHECK(Desc(0x2, SKILL_FrozenArmor, 0) == 0);
    CHECK(Desc(0x4, SKILL_FrozenArmor, 3) == 30 + 2 * 3);        // par5 + (lvl-1) par6
    CHECK(Desc(0x4, SKILL_FrozenArmor, -1) == 0);
    CHECK(Desc(0x8, SKILL_FrozenArmor, 9) == 30);
    CHECK(Desc(0x9, SKILL_FrozenArmor, 9) == 5);
    CHECK(Desc(0xa, SKILL_FrozenArmor, 9) == 3000);
    CHECK(Desc(0xb, SKILL_FrozenArmor, 9) == 300);
    CHECK(Desc(0xc, SKILL_FrozenArmor, 9) == 30);
    CHECK(Desc(0xd, SKILL_FrozenArmor, 9) == 3);
    // Diminishing pairs whose max is below the min are capped at the max: 1 (par1, par2),
    // 3 (par3, par4), 5 (par5, par6), 7 (par7, par8).
    CHECK(Desc(0x1, SKILL_FrozenArmor, 3) == 5);
    CHECK(Desc(0x3, SKILL_FrozenArmor, 3) == 300);
    CHECK(Desc(0x5, SKILL_FrozenArmor, 3) == 3);
    CHECK(Desc(0x7, SKILL_FrozenArmor, 3) == 5);
    CHECK(Desc(0x1, SKILL_FrozenArmor, 0) == 0);
    CHECK(Desc(0x3, SKILL_FrozenArmor, 0) == 0);
    CHECK(Desc(0x5, SKILL_FrozenArmor, 0) == 0);
    CHECK(SK::GetParam01WithDiminishing(3, 100000) == 0);
    CHECK(SK::GetParam23WithDiminishing(3, -1) == 0);
    CHECK(SK::GetParam45WithDiminishing(3, 100000) == 0);
}

TEST_CASE("d2common: Critical Strike is 16% at level 1 and 68% at level 20") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt Critical Strike (9): Param1 5, Param2 80, passivecalc1 dm12. The known
    // in-game values: 16% at 1, 68% at 20.
    CHECK(Desc(0x1, SKILL_CriticalStrike, 1) == 16);
    CHECK(Desc(0x1, SKILL_CriticalStrike, 20) == 68);
    CHECK(Desc(0x1, SKILL_CriticalStrike, 7) == Dim(7, 5, 80));
    CHECK(Desc(0x42, SKILL_CriticalStrike, 1) == 16);
    CHECK(Desc(0x42, SKILL_CriticalStrike, 20) == 68);
    // Throwing Mastery (135): Param3 28, Param4 5 (code 3); Param5 empty, Param6 35 (code 5).
    CHECK(Desc(0x3, SKILL_ThrowingMastery, 4) == Dim(4, 28, 5));
    CHECK(Desc(0x5, SKILL_ThrowingMastery, 4) == Dim(4, 0, 35));
    CHECK(Desc(0x5, SKILL_ThrowingMastery, 1) == 5);
}

TEST_CASE("d2common: desc calc codes 0x36-0x48 run the skills.txt calc columns") {
    ENGINE_TEST_REQUIRE_DATA();
    // Dopplezon (28): Param1 250, Param2 125, Param3 50, Param4 10; calc1 lvl*par4, calc2 ln12,
    // calc3 par3, no calc4, petmax 1. Volcano (244): Param2 2, calc4 par2.
    CHECK(Desc(0x37, SKILL_Dopplezon, 5) == 50);
    CHECK(Desc(0x38, SKILL_Dopplezon, 5) == 250 + 4 * 125);
    CHECK(Desc(0x39, SKILL_Dopplezon, 5) == 50);
    CHECK(Desc(0x3a, SKILL_Dopplezon, 5) == 0);
    CHECK(Desc(0x3a, (eD2Skills)244, 5) == 2);
    CHECK(Desc(0x47, SKILL_Dopplezon, 5) == 1);
    // Valkyrie (32): Param2 25, Param3 10, Param4 12, Param7 2; aurastatcalc2 lvl*par4,
    // aurastatcalc3 min((lvl + Dopplezon blvl) * par7, 85), passivecalc1 par3*(lvl-1),
    // passivecalc2 toht = ToHitCalc 40*lvl + 40 * Penetrate blvl; no unit, so no synergy.
    CHECK(Desc(0x3c, SKILL_Valkyrie, 5) == 5 * 25);
    CHECK(Desc(0x3d, SKILL_Valkyrie, 5) == 5 * 12);
    CHECK(Desc(0x3e, SKILL_Valkyrie, 5) == 10);
    CHECK(Desc(0x3e, SKILL_Valkyrie, 50) == 85);
    CHECK(Desc(0x42, SKILL_Valkyrie, 5) == 40);
    CHECK(Desc(0x43, SKILL_Valkyrie, 5) == 200);
    CHECK(Desc(0x14, SKILL_Valkyrie, 5) == 200);
    CHECK(Desc(0x14, SKILL_Valkyrie, 0) == 0);
    // passivecalc3 reads a stat of the (absent) unit: 0.
    CHECK(Desc(0x44, SKILL_Valkyrie, 5) == 0);
    // Raise Skeleton (70): petmax (lvl < 4) ? lvl : (2 + lvl/3), calc1 (lvl<4) ? 0 : par2*(lvl-3).
    CHECK(Desc(0x47, SKILL_RaiseSkeleton, 2) == 2);
    CHECK(Desc(0x47, SKILL_RaiseSkeleton, 4) == 3);
    CHECK(Desc(0x47, SKILL_RaiseSkeleton, 10) == 5);
    CHECK(Desc(0x37, SKILL_RaiseSkeleton, 3) == 0);
    CHECK(Desc(0x37, SKILL_RaiseSkeleton, 5) == 100);
    // Inferno (41): Param1 20, Param2 3, aurarangecalc ln12/4-2.
    CHECK(Desc(0x3b, SKILL_Inferno, 1) == 20 / 4 - 2);
    CHECK(Desc(0x3b, SKILL_Inferno, 5) == (20 + 4 * 3) / 4 - 2);
    // Holy Freeze (114): Param3 25, Param4 60, aurastatcalc3 -dm34: slows 30% at level 1.
    CHECK((int32_t)Desc(0x3e, SKILL_HolyFreeze, 1) == -30);
    // Fade (267): Param1 10, Param2 75, Param3 40, Param4 90, Param7 1, Param8 1;
    // aurastatcalc1-4 dm12, aurastatcalc5 dm34, aurastatcalc6 ln78.
    CHECK(Desc(0x3c, SKILL_Fade, 1) == Dim(1, 10, 75));
    CHECK(Desc(0x3f, SKILL_Fade, 1) == Dim(1, 10, 75));
    CHECK(Desc(0x40, SKILL_Fade, 1) == Dim(1, 40, 90));
    CHECK(Desc(0x41, SKILL_Fade, 5) == 5);
    // Natural Resistance (153): Param1 empty, Param2 80, passivecalc4 dm12: 12% at level 1.
    // Shadow Master (279): Param3 5, Param4 90, passivecalc4 dm34.
    CHECK(Desc(0x45, (eD2Skills)153, 1) == 12);
    CHECK(Desc(0x45, (eD2Skills)153, 9) == Dim(9, 0, 80));
    CHECK(Desc(0x45, (eD2Skills)279, 4) == Dim(4, 5, 90));
    // Empty calc columns (passivecalc5 and skpoints are empty in every row) give 0.
    CHECK(Desc(0x46, SKILL_FireBolt, 3) == 0);
    CHECK(Desc(0x48, SKILL_Valkyrie, 3) == 0);
    CHECK(Desc(0x3b, SKILL_FireBolt, 3) == 0);
}

TEST_CASE("d2common: Phoenix Strike's three desc missiles give damage, cold length and range") {
    ENGINE_TEST_REQUIRE_DATA();
    // skilldesc.txt royal strike: descmissile1-3 royalstrikemeteor, royalstrikechainlightning,
    // royalstrikechaosice. missiles.txt (HitShift 8): meteor EMin 20 EMax 40 MinELev1/MaxELev1 10;
    // chain lightning EMin 1 (MinELev 0) EMax 40 MaxELev1 20; chaos ice EMin 16 EMax 32,
    // Min/MaxELev1 4, ELen 100, ELevLen1 10; Range 60, 60 and 40, no LevRange.
    const eD2Skills eRoyal = SKILL_RoyalStrike;
    CHECK(Desc(0x1a, eRoyal, 1) == 20);
    CHECK(Desc(0x1b, eRoyal, 1) == 40);
    CHECK(Desc(0x1d, eRoyal, 1) == 1);
    CHECK(Desc(0x1e, eRoyal, 1) == 40);
    CHECK(Desc(0x20, eRoyal, 1) == 16);
    CHECK(Desc(0x21, eRoyal, 1) == 32);
    CHECK(Desc(0x1a, eRoyal, 3) == 20 + 2 * 10);
    CHECK(Desc(0x1e, eRoyal, 3) == 40 + 2 * 20);
    CHECK(Desc(0x20, eRoyal, 3) == 16 + 2 * 4);
    // Cold length: ELen + (lvl - 1) * ELevLen1.
    CHECK(Desc(0x22, eRoyal, 1) == 100);
    CHECK(Desc(0x22, eRoyal, 3) == 120);
    // Codes 0x2b-0x30 are the damage in 1/256, but the original picks the missile with
    // (code - 0x2b) / 3 and (code - 0x2c) / 3 over pairs (00646460 matches the asm): 0x2b-0x2e
    // read the first missile, 0x2f and 0x30 the second, and none reads the third.
    CHECK(Desc(0x2b, eRoyal, 1) == 20 << 8);
    CHECK(Desc(0x2c, eRoyal, 1) == 40 << 8);
    CHECK(Desc(0x2d, eRoyal, 1) == 20 << 8);
    CHECK(Desc(0x2e, eRoyal, 1) == 40 << 8);
    CHECK(Desc(0x2f, eRoyal, 1) == 1 << 8);
    CHECK(Desc(0x30, eRoyal, 1) == 40 << 8);
    // Missile range: Range + lvl * LevRange, whatever the level.
    CHECK(Desc(0x23, eRoyal, 1) == 60);
    CHECK(Desc(0x24, eRoyal, 7) == 60);
    CHECK(Desc(0x25, eRoyal, 0) == 40);
    // The damage and length codes need a level above 0.
    CHECK(Desc(0x1a, eRoyal, 0) == 0);
    CHECK(Desc(0x1b, eRoyal, 0) == 0);
    CHECK(Desc(0x1c, eRoyal, 0) == 0);
    CHECK(Desc(0x2b, eRoyal, 0) == 0);
    CHECK(Desc(0x2c, eRoyal, 0) == 0);
    // Fire Bolt's skilldesc names one missile only: the second and third slots are empty.
    CHECK(Desc(0x1d, SKILL_FireBolt, 1) == 0);
    CHECK(Desc(0x25, SKILL_FireBolt, 1) == 0);
}

TEST_CASE("d2common: weapon masteries give attack rating, damage and crit by element type") {
    ENGINE_TEST_REQUIRE_DATA();
    // GetPassiveElementCalc (types 0, 1, 2 = passive_mastery_*_th, _dmg, _crit). skills.txt Sword
    // Mastery (127): ln12 = 28 + 8/lvl, ln34 = 28 + 5/lvl, dm56 (0 to 35): +28% AR, +28% damage
    // and 5% crit at level 1, the known values.
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 1, 0) == 28);
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 1, 1) == 28);
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 1, 2) == 5);
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 5, 0) == 28 + 4 * 8);
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 5, 1) == 28 + 4 * 5);
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 5, 2) == (uint32_t)Dim(5, 0, 35));
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 5, 3) == 0);
    CHECK(SK::GetPassiveElementCalc(nullptr, kSwordMastery, 0, 0) == 0);
    // Throwing Mastery's stats are the throw_* ones: 30 + 8/lvl.
    CHECK(Desc(0x17, SKILL_ThrowingMastery, 2) == 38);
    CHECK(Desc(0x18, SKILL_ThrowingMastery, 2) == 33);
    CHECK(Desc(0x19, SKILL_ThrowingMastery, 1) == 5);
    // A skill without a mastery stat, and an unknown skill.
    CHECK(Desc(0x17, SKILL_FireBolt, 2) == 0);
    CHECK(SK::GetPassiveElementCalc(nullptr, (eD2Skills)100000, 2, 0) == 0);
}

TEST_CASE("d2common: elemental length by level tier and with a synergy") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt Ice Bolt (39): ELen 150, ELevLen1-3 35. Levels 2-8 add ELevLen1, 9-16 ELevLen2,
    // 17 and up ELevLen3.
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 8, 0) == 150 + 7 * 35);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 9, 0) == 150 + 8 * 35);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 16, 0) == 150 + 15 * 35);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 17, 0) == 150 + 16 * 35);
    CHECK(SK::GetElementalLength(nullptr, SKILL_IceBolt, 20, 0) == 150 + 19 * 35);
    CHECK(SK::GetElementalLength(nullptr, (eD2Skills)100000, 3, 0) == 0);
    // Ice Blast (45): ELen 75, ELevLen1 5, ELenSymPerCalc Glacial Spike blvl * par7 (10).
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    CHECK(SK::GetElementalLength(pUnit, SKILL_IceBlast, 3, 0) == 85);
    Learn(pUnit, SKILL_GlacialSpike, 2);
    CHECK(SK::GetElementalLength(pUnit, SKILL_IceBlast, 3, 0) == 85 + 85 * 20 / 100);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: required attributes, shifted mana cost, class and flags of a skill") {
    ENGINE_TEST_REQUIRE_DATA();
    // Inferno (41): reqlevel 6, no stat requirements.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 5, 0);
    CHECK(SK::CheckRequiredAttributes(pUnit, SKILL_Inferno) == 0);
    SE::SetUnitStat(pUnit, UNITSTAT_level, 6, 0);
    CHECK(SK::CheckRequiredAttributes(pUnit, SKILL_Inferno) == 1);
    CHECK(SK::CheckRequiredAttributes(pUnit, (eD2Skills)100000) == 0);
    FreeUnit(pUnit);
    // Teleport (54): mana 24, lvlmana -1, manashift 8: 24, 15 at 10, and never below 0.
    CHECK(SK::CalcManaCostShifted(SKILL_Teleport, 1) == 24);
    CHECK(SK::CalcManaCostShifted(SKILL_Teleport, 10) == 15);
    CHECK(SK::CalcManaCostShifted(SKILL_Teleport, 30) == 0);
    int nClass = -1;
    CHECK(SK::GetCharClassFromSkillIdValidated(SKILL_Teleport, &nClass) == 1);
    CHECK(nClass == kSorceress);
    CHECK(SK::GetCharClassFromSkillIdValidated(SKILL_FeralRage, &nClass) == 1);
    CHECK(nClass == kDruid);
    CHECK(SK::GetCharClassFromSkillIdValidated(-1, &nClass) == 0);
    CHECK(nClass == 7);
    // CheckSkillFlagBit1 is the enhanceable flag: set on Fire Bolt, clear on Attack.
    CHECK(SK::CheckSkillFlagBit1(SKILL_FireBolt) != 0);
    CHECK(SK::CheckSkillFlagBit1(SKILL_Attack) == 0);
    CHECK(SK::CheckSkillFlagBit1(100000) == 0);
}

TEST_CASE("d2common: the missile calc op reads missiles.txt params") {
    ENGINE_TEST_REQUIRE_DATA();
    // GetMissileSpecialParam (00186282) is GetSpecialParamValue(missile, op) at the context's
    // level. missiles.txt frozenorb (260): Param1 1, Param2 19, Range 30.
    D2SkillCalcContextStrc tCtx;
    tCtx.pUnit = nullptr;
    tCtx.nSkillId = SKILL_FrozenOrb;
    tCtx.nSkillLevel = 3;
    CHECK(SK::GetMissileSpecialParam(kMissileFrozenOrb, 0, 0, &tCtx) == 1);
    CHECK(SK::GetMissileSpecialParam(kMissileFrozenOrb, 1, 0, &tCtx) == 19);
    CHECK(SK::GetMissileSpecialParam(kMissileFrozenOrb, 0x12, 0, &tCtx) == 3);
    CHECK(SK::GetMissileSpecialParam(kMissileFrozenOrb, 0x1c, 0, &tCtx) == 30);
    CHECK(SK::GetMissileSpecialParam(kMissileFrozenOrb, 0x1d, 0, &tCtx) == 1 + 2 * 19);
    CHECK(SK::GetMissileSpecialParam(-1, 0, 0, &tCtx) == 0);
}

TEST_CASE("d2common: CanUseSkill refuses passives, auras, missing scrolls and weapons") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 100 << 8, 0);
    // skills.txt flags: Fire Mastery passive (5), Holy Freeze aura (6); a skill without its
    // record is not usable (3).
    CHECK(SK::CanUseSkill(pUnit, Learn(pUnit, kFireMastery, 1)) == 5);
    CHECK(SK::CanUseSkill(pUnit, Learn(pUnit, SKILL_HolyFreeze, 1)) == 6);
    D2SkillStrc tNoRecord;
    memset(&tNoRecord, 0, sizeof(tNoRecord));
    CHECK(SK::CanUseSkill(pUnit, &tNoRecord) == 3);
    // Without an inventory: the scroll needs its quantity, Throw (2), Left Hand Throw (4) and
    // Left Hand Swing (5) need a weapon.
    CHECK(SK::CanUseSkill(pUnit, Learn(pUnit, kScrollOfIdentify, 1)) == 2);
    CHECK(SK::CanUseSkill(pUnit, Learn(pUnit, SKILL_Throw, 1)) == 2);
    CHECK(SK::CanUseSkill(pUnit, Learn(pUnit, SKILL_LeftHandThrow, 1)) == 2);
    CHECK(SK::CanUseSkill(pUnit, Learn(pUnit, SKILL_LeftHandSwing, 1)) == 2);
    // Teleport needs nothing else.
    CHECK(SK::CanUseSkill(pUnit, Learn(pUnit, SKILL_Teleport, 1)) == 0);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: Inferno needs its start mana, Fire Bolt can be paid in blood") {
    ENGINE_TEST_REQUIRE_DATA();
    // Inferno (41): mana 36 << manashift 2 = 144 a frame, startmana 6 (1536 in 1/256).
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    D2SkillStrc * pInferno = Learn(pUnit, SKILL_Inferno, 1);
    REQUIRE(pInferno != nullptr);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 143, 0);
    CHECK(SK::CanUseSkill(pUnit, pInferno) == 1);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 1000, 0);
    CHECK(SK::CanUseSkill(pUnit, pInferno) == 1);    // a frame's worth, not the start mana
    IS::SetState(pUnit, STATE_inferno, 1);           // already burning: no start cost
    CHECK(SK::CanUseSkill(pUnit, pInferno) == 0);
    IS::SetState(pUnit, STATE_inferno, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 1536, 0);
    CHECK(SK::CanUseSkill(pUnit, pInferno) == 0);
    // Blood mana (states.txt 114): Fire Bolt's 640 comes out of life instead.
    D2SkillStrc * pBolt = Learn(pUnit, SKILL_FireBolt, 1);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 0, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_hitpoints, 640, 0);
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 1);
    IS::SetState(pUnit, STATE_blood_mana, 1);
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 0);
    SE::SetUnitStat(pUnit, UNITSTAT_hitpoints, 639, 0);
    CHECK(SK::CanUseSkill(pUnit, pBolt) == 1);
    IS::SetState(pUnit, STATE_blood_mana, 0);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: Feral Rage and Hunger need a shape and one of their states") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt restrict 2: Feral Rage (232) State1 wolf; Hunger (242) State1 wolf, State2 bear.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kDruid);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, 100 << 8, 0);
    D2SkillStrc * pRage = Learn(pUnit, SKILL_FeralRage, 1);
    D2SkillStrc * pHunger = Learn(pUnit, SKILL_Hunger, 1);
    CHECK(SK::CanUseSkill(pUnit, pRage) == 4);
    CHECK(SK::CanUseSkill(pUnit, pHunger) == 4);
    IS::SetState(pUnit, STATE_bear, 1);
    CHECK(SK::CanUseSkill(pUnit, pRage) == 4);
    CHECK(SK::CanUseSkill(pUnit, pHunger) == 0);
    IS::SetState(pUnit, STATE_bear, 0);
    IS::SetState(pUnit, STATE_wolf, 1);
    CHECK(SK::CanUseSkill(pUnit, pRage) == 0);
    CHECK(SK::CanUseSkill(pUnit, pHunger) == 0);
    IS::SetState(pUnit, STATE_wolf, 0);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: kick damage without boots is the kick damage stat") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, 6);
    int nMin = 3;
    int nMax = 4;
    int nPct = 5;
    SK::CalcKickDamage(pUnit, &nMin, &nMax, &nPct);
    CHECK(nMin == 3);
    CHECK(nMax == 4);
    SE::SetUnitStat(pUnit, UNITSTAT_item_kickdamage, 20, 0);
    SK::CalcKickDamage(pUnit, &nMin, &nMax, &nPct);
    CHECK(nMin == 23);
    CHECK(nMax == 24);
    CHECK(nPct == 5);   // no inventory: no boots, no damage percent
    SK::CalcKickDamage(nullptr, &nMin, &nMax, &nPct);
    CHECK(nMin == 23);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: a player's sequence comes from skills.txt seqnum, a monster's from monstats") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt seqnum: Inferno 6, Whirlwind 10, Dragon Talon 19, Fire Bolt none.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    CHECK(SK::GetSequenceId(pUnit, Learn(pUnit, SKILL_Inferno, 1)) == 6);
    CHECK(SK::GetSequenceId(pUnit, Learn(pUnit, SKILL_Whirlwind, 1)) == 10);
    CHECK(SK::GetSequenceId(pUnit, Learn(pUnit, SKILL_DragonTalon, 1)) == 19);
    CHECK(SK::GetSequenceId(pUnit, Learn(pUnit, SKILL_FireBolt, 1)) == 0);
    CHECK(SK::GetSequenceId(nullptr, SK::GetSkillByEnum(pUnit, SKILL_FireBolt)) == 0);
    CHECK(SK::GetSequenceId(pUnit, nullptr) == 0);
    FreeUnit(pUnit);
    // monstats.txt Andariel (156): Skill1 AndrialSpray with Sk1mode seq_andarielspray, a sequence.
    // Diablo's Prison is special-cased to none; a skill missing from the row has none.
    D2UnitStrc * pAndy = NewUnit(UNIT_MONSTER, 156);
    CHECK(SK::GetSequenceId(pAndy, Learn(pAndy, SKILL_AndrialSpray, 1)) != 0);
    CHECK(SK::GetSequenceId(pAndy, Learn(pAndy, SKILL_DiabPrison, 1)) == 0);
    CHECK(SK::GetSequenceId(pAndy, Learn(pAndy, SKILL_FireBolt, 1)) == 0);
    FreeUnit(pAndy);
}

TEST_CASE("d2common: InitSkillSequence seeds from the unit and steps by 7") {
    ENGINE_TEST_REQUIRE_DATA();
    // InitSkillSequence: a player's seed is (type << 16) + guid; a repeat call with
    // the same seed adds 7. The unit seed becomes (low = par2, high = 666).
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    pUnit->nUnitGUID = 5;
    D2SkillStrc * pSkill = Learn(pUnit, SKILL_Whirlwind, 1);
    SK::InitSkillSequence(pUnit, 1, SKILL_Whirlwind);
    CHECK(pSkill->nPar1 == 5);
    CHECK(pSkill->nPar2 == 5);
    CHECK(pUnit->sSeed.nSeedLow == 5);
    CHECK(pUnit->sSeed.nSeedHigh == 666);
    SK::InitSkillSequence(pUnit, 1, SKILL_Whirlwind);
    CHECK(pSkill->nPar1 == 5);
    CHECK(pSkill->nPar2 == 12);
    CHECK(pUnit->sSeed.nSeedLow == 12);
    // Otherwise the seed is the path target x + 3y.
    TestUnit * t = (TestUnit *)pUnit;
    t->dyn.tTargetCoord.nX = 10;
    t->dyn.tTargetCoord.nY = 20;
    SK::InitSkillSequence(pUnit, 0, SKILL_Whirlwind);
    CHECK(pSkill->nPar1 == 70);
    CHECK(pSkill->nPar2 == 70);
    FreeUnit(pUnit);
}

TEST_CASE("d2common: a monster falls back to a mode it has") {
    ENGINE_TEST_REQUIRE_DATA();
    // CheckAnimModeForMonster maps a player mode to a monster mode and walks the fallbacks:
    // RN -> WL -> NU, S2-S4 -> S1, A2/SC -> A1, BL -> GH, anything else -> NU.
    // monstats2.txt wolf (430): NU WL GH A1 A2 BL SC S1 S3 S4 KB RN, no DT and no S2.
    CHECK(SK::CheckAnimModeForMonster(3, 430) == 15);   // RN
    CHECK(SK::CheckAnimModeForMonster(8, 430) == 5);    // A2
    CHECK(SK::CheckAnimModeForMonster(13, 430) == 8);   // S1
    CHECK(SK::CheckAnimModeForMonster(14, 430) == 8);   // S2 -> S1
    CHECK(SK::CheckAnimModeForMonster(15, 430) == 10);  // S3
    CHECK(SK::CheckAnimModeForMonster(0, 430) == 1);    // DT -> NU
    // Andariel (156): DT NU WL GH A1 SC DD SQ.
    CHECK(SK::CheckAnimModeForMonster(0, 156) == 0);
    CHECK(SK::CheckAnimModeForMonster(3, 156) == 2);    // RN -> WL
    CHECK(SK::CheckAnimModeForMonster(8, 156) == 4);    // A2 -> A1
    CHECK(SK::CheckAnimModeForMonster(9, 156) == 3);    // BL -> GH
    CHECK(SK::CheckAnimModeForMonster(16, 156) == 1);   // S4 -> S1 -> NU
    // No such monster: everything ends at NU.
    CHECK(SK::CheckAnimModeForMonster(3, -1) == 1);
    CHECK(SK::CheckAnimModeForMonster(8, 100000) == 1);
}

TEST_CASE("d2common: shapeshift states give the unit another type and class for its gfx") {
    ENGINE_TEST_REQUIRE_DATA();
    // states.txt wolf (139): gfxtype 1 (monster), gfxclass 430. shadowwarrior (119): gfxtype 2
    // (player), gfxclass 6.
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kDruid);
    eD2UnitType eType = UNIT_PLAYER;
    int nClass = kDruid;
    int nMode = 3;
    SK::GetStateTransformGfx(pUnit, &eType, &nClass, &nMode, nullptr, 0);
    CHECK(eType == UNIT_PLAYER);   // no transform state: untouched
    CHECK(nClass == kDruid);
    CHECK(nMode == 3);
    IS::SetState(pUnit, STATE_wolf, 1);   // states.txt transform 1: sets eUnitFlagsEx bit 3
    CHECK((pUnit->eUnitFlagsEx & 0x8) != 0);
    SK::GetStateTransformGfx(pUnit, &eType, &nClass, &nMode, nullptr, 0);
    CHECK(eType == UNIT_MONSTER);
    CHECK(nClass == 430);
    CHECK(nMode == 15);            // RN, which the werewolf has
    IS::SetState(pUnit, STATE_wolf, 0);
    FreeUnit(pUnit);

    D2UnitStrc * pMon = NewUnit(UNIT_MONSTER, 0);
    IS::SetState(pMon, STATE_shadowwarrior, 1);
    eType = UNIT_MONSTER;
    nClass = 0;
    nMode = 3;   // monster GH -> player GH (4)
    SK::GetStateTransformGfx(pMon, &eType, &nClass, &nMode, nullptr, 0);
    CHECK(eType == UNIT_PLAYER);
    CHECK(nClass == 6);
    CHECK(nMode == 4);
    nMode = 4;   // monster A1 as class 6 is the assassin's 12 (KK)
    SK::GetStateTransformGfx(pMon, &eType, &nClass, &nMode, nullptr, 0);
    CHECK(nMode == 12);
    IS::SetState(pMon, STATE_shadowwarrior, 0);
    FreeUnit(pMon);
}

TEST_CASE("d2common: a skill's weapon class is its range, or melee and ranged by the weapon") {
    ENGINE_TEST_REQUIRE_DATA();
    // skills.txt range: Kick h2h (1), Inferno rng (2), Teleport none (0), Attack both (3).
    D2UnitStrc * pUnit = NewUnit(UNIT_PLAYER, kSorceress);
    pUnit->eAnimMode.field_1c = 1;
    CHECK(SK::GetSkillWeaponClass(pUnit, Learn(pUnit, SKILL_Kick, 1)) == 1);
    CHECK(SK::GetSkillWeaponClass(pUnit, Learn(pUnit, SKILL_Inferno, 1)) == 2);
    CHECK(SK::GetSkillWeaponClass(pUnit, Learn(pUnit, SKILL_Teleport, 1)) == 0);
    // Bare hands (charstats basewclass hth) are melee.
    CHECK(SK::GetSkillWeaponClass(pUnit, Learn(pUnit, SKILL_Attack, 1)) == 1);
    CHECK(SK::GetSkillWeaponClass(pUnit, nullptr) == 0);
    FreeUnit(pUnit);
    // monstats2.txt BaseW: the Corrupted Archer (cr_archer1, 160) carries a bow, the skeleton
    // (0) a one-handed swing.
    D2UnitStrc * pArcher = NewUnit(UNIT_MONSTER, 160);
    pArcher->eAnimMode.field_1c = 1;
    CHECK(SK::GetSkillWeaponClass(pArcher, Learn(pArcher, SKILL_Attack, 1)) == 2);
    FreeUnit(pArcher);
    D2UnitStrc * pSkel = NewUnit(UNIT_MONSTER, 0);
    pSkel->eAnimMode.field_1c = 1;
    CHECK(SK::GetSkillWeaponClass(pSkel, Learn(pSkel, SKILL_Attack, 1)) == 1);
    FreeUnit(pSkel);
}
