// Redivivus' own code, not recovered from any Blizzard binary.
//
// SkillsServer helpers no skill handler of the sweeps reaches: the spare weapon for an empty hand, the
// equipped-skill test, the skill alloc and free, the periodic stat and skill timers, the skill delay, the
// timed curse and aura stat lists and the nearest-unit search. Expected values come from the decompiled
// branches (addresses on each case) and skills.txt.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"

using namespace d2game_skills;

namespace d2game_skills3_state {

namespace StatsEx = D2Common::Stats::StatsEx;

// A dword item code as items.txt holds it: the four characters, space padded, low byte first.
uint32_t Code(const char * sz) {
    uint32_t n = 0;
    for (int i = 0; i < 4; i++) {
        const uint32_t c = sz[i] ? (uint8_t)sz[i] : (uint8_t)' ';
        n |= c << (8 * i);
        if (!sz[i]) {
            for (int k = i + 1; k < 4; k++) {
                n |= (uint32_t)' ' << (8 * k);
            }
            break;
        }
    }
    return n;
}

// Takes whatever the body location holds off the player and frees it.
void EmptyHand(D2UnitStrc * pUnit, eD2BodyLoc eLoc) {
    uint32_t bBad = 0;
    if (D2Game::ITEMS::ItemMode::TakeItemFromBodyLoc(Game(), pUnit, eLoc, 1, &bBad)) {
        D2UnitStrc * pOld = D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(pUnit->pInventory);
        if (pOld) {
            D2Common::INVENTORY::Inventory::SetCursorItem(pUnit->pInventory, nullptr);
            d2game_items::FreeItem(pOld);
        }
    }
}

D2UnitStrc * Hand(D2UnitStrc * pUnit, eD2BodyLoc eLoc) {
    return D2Common::INVENTORY::Inventory::GetItemByGridOffset(pUnit->pInventory, eLoc);
}

int Calc(D2UnitStrc * pUnit, int32_t nCalc, int nSkill, int nLevel) {
    return D2Common::Skills::D2GetSkillCalc(pUnit, nCalc, (eD2Skills)nSkill, nLevel);
}

// The frame a periodic timer is set for (0x0056ce70): the next multiple of perdelay (at least 5) after
// the current frame, plus one.
int PeriodicFrame(int nFrame, int nPerDelay) {
    if (nPerDelay <= 5) {
        nPerDelay = 5;
    }
    return (nFrame + nPerDelay - 1) / nPerDelay * nPerDelay + 1;
}

}  // namespace d2game_skills3_state

using namespace d2game_skills3_state;

TEST_CASE("skills3: SpawnWeaponForHand fills an empty hand and leaves a weapon hand alone") {
    SKILLS_TEST_REQUIRE_WORLD();
    // 0x0056d5f0: both hands empty -> the item goes to the right arm; the right arm holding a one-handed
    // non-weapon with the left empty -> the left arm; a weapon in hand -> nothing; not a player -> 0.
    FieldPlayer tShield(0, "SkWeapA", Loadout{"buc", nullptr});
    REQUIRE(tShield.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tShield.Unit();
    REQUIRE(Hand(pUnit, BODYLOC_R_ARM) != nullptr);
    REQUIRE(Hand(pUnit, BODYLOC_L_ARM) == nullptr);
    CHECK(SkSrv::SpawnWeaponForHand(Game(), pUnit, Code("ssd")) == 1);
    D2UnitStrc * pLeft = Hand(pUnit, BODYLOC_L_ARM);
    REQUIRE(pLeft != nullptr);
    CHECK((int)pLeft->nClassId == d2game_items::ClassIdOf("ssd"));
    CHECK(D2Common::ITEMS::Items::GetItemQuality(pLeft) == QUALITY_NORMAL);
    // Both hands full now: nothing more.
    CHECK(SkSrv::SpawnWeaponForHand(Game(), pUnit, Code("ssd")) == 0);

    EmptyHand(pUnit, BODYLOC_L_ARM);
    EmptyHand(pUnit, BODYLOC_R_ARM);
    REQUIRE(Hand(pUnit, BODYLOC_R_ARM) == nullptr);
    CHECK(SkSrv::SpawnWeaponForHand(Game(), pUnit, Code("hax")) == 1);
    D2UnitStrc * pRight = Hand(pUnit, BODYLOC_R_ARM);
    REQUIRE(pRight != nullptr);
    CHECK((int)pRight->nClassId == d2game_items::ClassIdOf("hax"));
    CHECK(Hand(pUnit, BODYLOC_L_ARM) == nullptr);
    // A one-handed weapon in the right hand: the left stays empty.
    CHECK(SkSrv::SpawnWeaponForHand(Game(), pUnit, Code("hax")) == 0);
    CHECK(Hand(pUnit, BODYLOC_L_ARM) == nullptr);

    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    CHECK(SkSrv::SpawnWeaponForHand(Game(), pSkeleton, Code("hax")) == 0);
    CHECK(SkSrv::SpawnWeaponForHand(Game(), nullptr, Code("hax")) == 0);
    tShield.Reset();
}

TEST_CASE("skills3: IsSkillEquipped finds the skill on either hand and nowhere else") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkEquip");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const int kFireBolt = 36;
    const int kChargedBolt = 38;
    SkSrv::SetSkill(pUnit, (eD2Skills)kFireBolt, 1, 1);
    SkSrv::SetSkill(pUnit, (eD2Skills)kChargedBolt, 1, 1);
    // 0x0056df50: the right skill's id, then the left's.
    SkSrv::SelectSkill(pUnit, 0, (eD2Skills)kFireBolt, (uint32_t)-1);
    CHECK(SkSrv::IsSkillEquipped(pUnit, (eD2Skills)kFireBolt));
    CHECK_FALSE(SkSrv::IsSkillEquipped(pUnit, (eD2Skills)kChargedBolt));
    SkSrv::SelectSkill(pUnit, 1, (eD2Skills)kChargedBolt, (uint32_t)-1);
    CHECK(SkSrv::IsSkillEquipped(pUnit, (eD2Skills)kChargedBolt));
    CHECK(SkSrv::IsSkillEquipped(pUnit, (eD2Skills)kFireBolt));
    SkSrv::SelectSkill(pUnit, 0, SKILL_Attack, (uint32_t)-1);
    SkSrv::SelectSkill(pUnit, 1, SKILL_Attack, (uint32_t)-1);
    CHECK_FALSE(SkSrv::IsSkillEquipped(pUnit, (eD2Skills)kFireBolt));
    CHECK_FALSE(SkSrv::IsSkillEquipped(pUnit, (eD2Skills)kChargedBolt));
}

TEST_CASE("skills3: AllocSkillAndUpdatePassives adds a skill and FreeSkillAndUpdatePassives takes it") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "SkAlloc");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const int kTeeth = 67;
    REQUIRE(D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)kTeeth) == nullptr);
    D2SkillStrc * pSkill = SkSrv::AllocSkillAndUpdatePassives(pUnit, (eD2Skills)kTeeth);
    REQUIRE(pSkill != nullptr);
    CHECK(D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)kTeeth) == pSkill);
    CHECK(D2Common::Skills::GetSkillId(pSkill, __FILE__, __LINE__) == kTeeth);
    SkSrv::FreeSkillAndUpdatePassives(pUnit, (eD2Skills)kTeeth);
    CHECK(D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)kTeeth) == nullptr);
}

TEST_CASE("skills3: SetPeriodicStatOrSkillTimer sets the next perdelay frame for aura skills only") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "SkPeriod");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    SkSrv::SetSkill(pUnit, SKILL_Might, 3, 1);
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSKILLS, -1);
    const int nPerDelay = Calc(pUnit, SkillTxt(SKILL_Might)->perdelay, SKILL_Might, 3);
    const int nExpect = PeriodicFrame((int)pGame->dwGameFrame, nPerDelay);
    // Might carries the aura flag (skills.txt aura=1), so 0x0056ce70 sets the timer.
    CHECK(SkSrv::SetPeriodicStatOrSkillTimer(pGame, pUnit, 7, SKILL_Might, 3, 0) == 1);
    CHECK((int)D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == nExpect);
    CHECK(SkSrv::SetPeriodicStatOrSkillTimer(pGame, pUnit, 7, SKILL_Might, 3, 1) == 1);
    CHECK((int)D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSKILLS) == nExpect);
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS, 7);
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSKILLS, -1);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == 0);
    // Smite (97) is neither aura nor periodic: no timer, 0; a row past the table: 0.
    CHECK(SkSrv::SetPeriodicStatOrSkillTimer(pGame, pUnit, 7, (eD2Skills)97, 1, 0) == 0);
    CHECK(SkSrv::SetPeriodicStatOrSkillTimer(pGame, pUnit, 7, (eD2Skills)SkillCount(), 1, 0) == 0);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == 0);
}

TEST_CASE("skills3: PeriodicStatsCallback drops its timer once the item aura is gone") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "SkPerCb");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    // 0x0056fe40: with no item_aura stat of the skill the timer keyed by the owner GUID goes.
    D2Game::GAME::Event::SetEvent(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS, (int)pGame->dwGameFrame + 50, 11, SKILL_Might);
    REQUIRE(D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS) != 0);
    SkSrv::PeriodicStatsCallback(pGame, pUnit, 11, SKILL_Might);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == 0);
    // Smite has no aurastate (-1 in skills.txt): the same.
    REQUIRE(SkillTxt(97)->aurastate < 0);
    D2Game::GAME::Event::SetEvent(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS, (int)pGame->dwGameFrame + 50, 12, 97);
    SkSrv::PeriodicStatsCallback(pGame, pUnit, 12, 97);
    CHECK(D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == 0);
    // With item_aura of Might at level 2 it fires the aura and sets the next periodic frame.
    const std::vector<bool> aBefore = States(pUnit);
    d2game_units::UnitScope tScope;
    StatsEx::SetUnitStat(pUnit, UNITSTAT_item_aura, 2, SKILL_Might);
    REQUIRE(StatsEx::StatsGetCurrentStat(pUnit, UNITSTAT_item_aura, SKILL_Might) == 2);
    const int nExpect = PeriodicFrame((int)pGame->dwGameFrame, Calc(pUnit, SkillTxt(SKILL_Might)->perdelay, SKILL_Might, 2));
    SkSrv::PeriodicStatsCallback(pGame, pUnit, 13, SKILL_Might);
    CHECK((int)D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS) == nExpect);
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pUnit, UNITEVENTCALLBACK_PERIODICSTATS, 13);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_item_aura, 0, SKILL_Might);
    RestoreStates(pUnit, aBefore);
}

TEST_CASE("skills3: ApplySkillDelay puts the skill delay state on a player for the delay calc") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "SkDelay");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    const std::vector<bool> aBefore = States(pUnit);
    const int nDelay = Calc(pUnit, SkillTxt(SKILL_FrozenOrb)->delay, SKILL_FrozenOrb, 1);
    // skills.txt gives Frozen Orb a delay (25 frames in 1.14d).
    REQUIRE(nDelay > 0);
    REQUIRE_FALSE(HasState(pUnit, STATE_skilldelay));
    // 0x0056f020 -> 0x0056ef90: a STATE_skilldelay stat list that expires delay frames from now.
    SkSrv::ApplySkillDelay(pGame, pUnit, SKILL_FrozenOrb, 1);
    CHECK(HasState(pUnit, STATE_skilldelay));
    D2StatListExStrc * pList = StatsEx::GetStatsByState(pUnit, STATE_skilldelay);
    REQUIRE(pList != nullptr);
    CHECK(StatsEx::GetExpireFrame(pList) == (int)pGame->dwGameFrame + nDelay);
    // A skill without a delay (Fire Bolt) changes nothing; a monster never gets the state.
    SkSrv::ApplySkillDelay(pGame, pUnit, (eD2Skills)36, 1);
    CHECK(StatsEx::GetExpireFrame(pList) == (int)pGame->dwGameFrame + nDelay);
    d2game_units::UnitScope tScope;
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    SkSrv::ApplySkillDelay(pGame, pSkeleton, SKILL_FrozenOrb, 1);
    CHECK_FALSE(HasState(pSkeleton, STATE_skilldelay));
    d2game_units::Tick(nDelay + 1);
    CHECK_FALSE(HasState(pUnit, STATE_skilldelay));
    RestoreStates(pUnit, aBefore);
}

TEST_CASE("skills3: SetStateWithCurse lasts Param2 per level and adds Param1 plus Param3 per level") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "SkCurse");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    const D2SkillsTxt * pTxt = SkillTxt(SKILL_FetishAura);
    const int nLevel = 4;
    // 0x0056ebe0: duration Param2 * level, value (level - 1) * Param3 + Param1, under the state.
    const int nDuration = pTxt->Param[1] * nLevel;
    const int nValue = (nLevel - 1) * pTxt->Param[2] + pTxt->Param[0];
    REQUIRE(nDuration > 0);
    const int32_t nRateBefore = Stat(pSkeleton, UNITSTAT_attackrate);
    SkSrv::SetStateWithCurse(pUnit, pSkeleton, SKILL_FetishAura, nLevel, UNITSTAT_attackrate, STATE_fetishaura, nullptr);
    REQUIRE(HasState(pSkeleton, STATE_fetishaura));
    D2StatListExStrc * pList = StatsEx::GetStatsByState(pSkeleton, STATE_fetishaura);
    REQUIRE(pList != nullptr);
    CHECK(StatsEx::GetExpireFrame(pList) == (int)pGame->dwGameFrame + nDuration);
    CHECK(StatsEx::GetOwnerGUID(pList) == (int32_t)pUnit->nUnitGUID);
    CHECK(StatsEx::GetOwnerType(pList) == UNIT_PLAYER);
    CHECK(Stat(pSkeleton, UNITSTAT_attackrate) == nRateBefore + nValue);
    // The same skill and level again only moves the expiry; a lower level is refused.
    d2game_units::Tick(3);
    SkSrv::SetStateWithCurse(pUnit, pSkeleton, SKILL_FetishAura, nLevel, UNITSTAT_attackrate, STATE_fetishaura, nullptr);
    CHECK(StatsEx::GetStatsByState(pSkeleton, STATE_fetishaura) == pList);
    CHECK(StatsEx::GetExpireFrame(pList) == (int)pGame->dwGameFrame + nDuration);
    SkSrv::SetStateWithCurse(pUnit, pSkeleton, SKILL_FetishAura, nLevel - 1, UNITSTAT_attackrate, STATE_fetishaura, nullptr);
    CHECK(StatsEx::GetStatsByState(pSkeleton, STATE_fetishaura) == pList);
    CHECK(Stat(pSkeleton, UNITSTAT_attackrate) == nRateBefore + nValue);
    // A higher level replaces the list.
    SkSrv::SetStateWithCurse(pUnit, pSkeleton, SKILL_FetishAura, nLevel + 1, UNITSTAT_attackrate, STATE_fetishaura, nullptr);
    CHECK(Stat(pSkeleton, UNITSTAT_attackrate) == nRateBefore + nLevel * pTxt->Param[2] + pTxt->Param[0]);
    d2game_units::Tick(pTxt->Param[1] * (nLevel + 1) + 1);
    CHECK_FALSE(HasState(pSkeleton, STATE_fetishaura));
    CHECK(Stat(pSkeleton, UNITSTAT_attackrate) == nRateBefore);
}

TEST_CASE("skills3: a curse state set through SetStateWithCurse is cut by curse resistance") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "SkCurseR");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    const D2SkillsTxt * pTxt = SkillTxt(SKILL_FetishAura);
    // Weaken (states.txt curse=1) through the curse branch: curse_resistance 50 halves the duration
    // (D2ApplyPercent(d, 50, 100) taken off), 100 or more refuses the state.
    const int nDuration = pTxt->Param[1] * 2;
    StatsEx::SetUnitStat(pSkeleton, UNITSTAT_curse_resistance, 50, 0);
    SkSrv::SetStateWithCurse(pUnit, pSkeleton, SKILL_FetishAura, 2, (eD2UnitStat)~UNITSTAT_strength, STATE_weaken, nullptr);
    REQUIRE(HasState(pSkeleton, STATE_weaken));
    D2StatListExStrc * pList = StatsEx::GetStatsByState(pSkeleton, STATE_weaken);
    REQUIRE(pList != nullptr);
    CHECK(StatsEx::GetExpireFrame(pList) == (int)pGame->dwGameFrame + (nDuration - nDuration * 50 / 100));
    StatsEx::RemoveAndRecalc(pSkeleton, pList);
    StatsEx::FreeStatList(&pList->sStatList);
    D2Common::DATATBLS::ItemStats::SetState(pSkeleton, STATE_weaken, 0);
    StatsEx::SetUnitStat(pSkeleton, UNITSTAT_curse_resistance, 100, 0);
    SkSrv::SetStateWithCurse(pUnit, pSkeleton, SKILL_FetishAura, 2, (eD2UnitStat)~UNITSTAT_strength, STATE_weaken, nullptr);
    CHECK_FALSE(HasState(pSkeleton, STATE_weaken));
}

TEST_CASE("skills3: CreateTimedAuraStatList puts the state on the target for the aura length") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "SkTimedA");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    ::SGAMEDATA * pGame = Game();
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    // 0x00570590: expiry frame + auralencalc, owned by the caster, STATE on the target.
    const int nLength = Calc(pUnit, SkillTxt(SKILL_Might)->auralencalc, SKILL_Might, 2);
    D2StatListStrc * pList = SkSrv::CreateTimedAuraStatList(pGame, pUnit, pSkeleton, STATE_might, SKILL_Might, 2);
    REQUIRE(pList != nullptr);
    CHECK(HasState(pSkeleton, STATE_might));
    D2StatListExStrc * pEx = StatsEx::GetStatsByState(pSkeleton, STATE_might);
    REQUIRE(pEx != nullptr);
    CHECK(StatsEx::GetExpireFrame(pEx) == (int)pGame->dwGameFrame + nLength);
    CHECK(StatsEx::GetOwnerGUID(pEx) == (int32_t)pUnit->nUnitGUID);
    CHECK(SkSrv::CreateTimedAuraStatList(pGame, pUnit, pSkeleton, STATE_might, (eD2Skills)SkillCount(), 1) == nullptr);
    d2game_units::Tick(nLength + 2);
    CHECK_FALSE(HasState(pSkeleton, STATE_might));
}

namespace d2game_skills3_state {
BOOL __fastcall OnlyMonsters(::SGAMEDATA *, D2UnitStrc * pUnit) {
    return pUnit && pUnit->eUnitType == UNIT_MONSTER;
}
}  // namespace d2game_skills3_state

TEST_CASE("skills3: ApplyAreaHitAtUnit returns the nearest unit the filter accepts") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(4, "SkNearest");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pFar = SpawnNear(pUnit, 0, 6, 0);
    D2UnitStrc * pNear = SpawnNear(pUnit, 0, 0, 3);
    REQUIRE(pFar != nullptr);
    REQUIRE(pNear != nullptr);
    // 0x0056bbc0 / 0x0056bb20: the smallest squared distance from the unit wins.
    const int dxN = X(pNear) - X(pUnit), dyN = Y(pNear) - Y(pUnit);
    const int dxF = X(pFar) - X(pUnit), dyF = Y(pFar) - Y(pUnit);
    REQUIRE(dxN * dxN + dyN * dyN < dxF * dxF + dyF * dyF);
    CHECK(SkSrv::ApplyAreaHitAtUnit(Game(), pUnit, 12, OnlyMonsters) == pNear);
    // Out of reach of a 1-tile search: none.
    CHECK(SkSrv::ApplyAreaHitAtUnit(Game(), pUnit, 1, OnlyMonsters) == nullptr);
}
