// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item skills (Skills/Skills.cpp, AddOrRemoveItemSkill): an item skill added to an
// empty skill list heads it, its mode follows skills.txt's anim column, and removing the head of
// the list hands the list to the next skill.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

namespace c6skills {

namespace SK = D2Common::Skills;
namespace SE = D2Common::Stats::StatsEx;

const int kSorceress = 1;

// plrmode.txt rows: A1 7, A2 8, SC 10, TH 11, SQ 18.
const int kModeA2 = 8;
const int kModeTH = 11;
const int kModeSQ = 18;

}  // namespace c6skills

// AddOrRemoveItemSkill (Skills.cpp, file line 1534 allocation): the new skill's mode is the
// skills.txt anim mode when it is A1, A2, SC, TH or SQ. skills.txt: Throw (2) anim TH, Jab (10)
// anim SQ, Siege Beast Stomp (301) anim A2. The first skill of an empty list becomes its head.
TEST_CASE("d2common: c6 skills an item skill's mode follows the skills.txt anim column") {
    ENGINE_TEST_REQUIRE_DATA();
    using namespace c6skills;
    D2UnitStrc * pUnit = D2cNewUnit(UNIT_PLAYER, 0, 1, kD2cSkills);
    REQUIRE(pUnit->pSkillsList->pFirstSkill == nullptr);

    SK::AddOrRemoveItemSkill(pUnit, 700, SKILL_Throw, 3, 0, 0);
    D2SkillStrc * pThrow = SK::GetSkillByIdAndOwner(pUnit, SKILL_Throw, 700);
    REQUIRE(pThrow != nullptr);
    CHECK(pUnit->pSkillsList->pFirstSkill == pThrow);
    int nMode = pThrow->nMode;
    CHECK(nMode == kModeTH);
    int nLevel = pThrow->nLevel;
    CHECK(nLevel == 3);
    CHECK(pThrow->nOwnerGUID == 700);

    SK::AddOrRemoveItemSkill(pUnit, 700, SKILL_Jab, 1, 4, 0);
    D2SkillStrc * pJab = SK::GetSkillByIdAndOwner(pUnit, SKILL_Jab, 700);
    REQUIRE(pJab != nullptr);
    nMode = pJab->nMode;
    CHECK(nMode == kModeSQ);
    CHECK(pThrow->pNext == pJab);

    SK::AddOrRemoveItemSkill(pUnit, 701, SKILL_SiegeBeastStomp, 2, 0, 0);
    D2SkillStrc * pStomp = SK::GetSkillByIdAndOwner(pUnit, SKILL_SiegeBeastStomp, 701);
    REQUIRE(pStomp != nullptr);
    nMode = pStomp->nMode;
    CHECK(nMode == kModeA2);

    // Removing needs a left and right skill to compare against: Attack on both hands.
    SK::AddSkill(pUnit, SKILL_Attack, 1, 0, nullptr, 0);
    SK::SelectSkillLeft(pUnit, SKILL_Attack, -1);
    SK::SelectSkillRight(pUnit, SKILL_Attack, -1);
    REQUIRE(pUnit->pSkillsList->pFirstSkill == pThrow);
    SK::AddOrRemoveItemSkill(pUnit, 700, SKILL_Throw, 3, 0, 1);
    CHECK(SK::GetSkillByIdAndOwner(pUnit, SKILL_Throw, 700) == nullptr);
    CHECK(pUnit->pSkillsList->pFirstSkill == pJab);
    D2cFreeUnit(pUnit);
}

// sHasEnoughManaForSkill (CanUseSkill, 1.14d mac 001873c9, code 1 = not enough mana): the cost is
// (lvlmana * (level - 1) + mana) << manashift with the level capped at experience.txt's maximum
// for class 0 (99), so a level-120 skill costs what a level-99 one does. The fields come from
// the loaded skills.txt row of Fire Ball, whose lvlmana is not zero.
TEST_CASE("d2common: c6 skills mana cost stops growing at the maximum level") {
    ENGINE_TEST_REQUIRE_DATA();
    using namespace c6skills;
    D2UnitStrc * pUnit = D2cNewUnit(UNIT_PLAYER, kSorceress, 1, kD2cSkills);
    SK::AddSkill(pUnit, SKILL_FireBall, 120, 0, nullptr, 0);
    D2SkillStrc * pBall = SK::GetSkillByIdAndOwner(pUnit, SKILL_FireBall, -1);
    REQUIRE(pBall != nullptr);
    const D2SkillsTxt * pTxt = pBall->pRecord;
    const int nLvlMana = pTxt->lvlmana;
    const int nMana = pTxt->mana;
    const int nShift = pTxt->manashift;
    REQUIRE(nLvlMana > 0);
    const int32_t nCost99 = (nLvlMana * 98 + nMana) << nShift;
    SE::SetUnitStat(pUnit, UNITSTAT_mana, nCost99 - 1, 0);
    CHECK(SK::CanUseSkill(pUnit, pBall) == 1);
    SE::SetUnitStat(pUnit, UNITSTAT_mana, nCost99, 0);
    CHECK(SK::CanUseSkill(pUnit, pBall) == 0);
    D2cFreeUnit(pUnit);
}
