// Redivivus' own code, not recovered from any Blizzard binary.
//
// The class skill helpers the skill tables and event lists call outside a cast: Cleansing's cut of
// poison and curse lengths, Holy Freeze's expiry, Energy Shield's and Cyclone Armor's absorb events
// on the inputs they refuse, Telekinesis' aura-range start test, and the Druid table getters.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/Skills/SkillDruid.h"
#include "Source/D2Game/Skills/SkillPal.h"
#include "Source/D2Game/Skills/SkillSor.h"

using namespace d2game_skills;

namespace classsk4 {

namespace Sor = D2Game::SKILLS::SkillSor;
namespace Pal = D2Game::SKILLS::SkillPal;
namespace Dru = D2Game::SKILLS::SkillDruid;
namespace StatsEx = D2Common::Stats::StatsEx;

constexpr int kTelekinesis = 43;
constexpr int kEnergyShield = 58;
constexpr int kCycloneArmor = 235;

// A timed stat list carrying eState, as the engine attaches one (AllocStatList, SetState, attach).
D2StatListExStrc * TimedState(D2UnitStrc * pUnit, eD2States eState, int nFrames) {
    D2StatListExStrc * pList = (D2StatListExStrc *)StatsEx::AllocStatList(Game()->pMemoryPool, 2, Game()->dwGameFrame + nFrames, D2Common::Units::GetType(pUnit), D2Common::Units::GetGUID(pUnit));
    StatsEx::SetState(pList, eState);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, eState, 1);
    StatsEx::AttachStatListToUnit(pUnit, pList, 1);
    return pList;
}

int32_t Remaining(D2UnitStrc * pUnit, eD2States eState) {
    D2StatListExStrc * pList = StatsEx::GetStatsByState(pUnit, eState);
    return pList ? (int32_t)StatsEx::GetFullListPtr(pList) - (int32_t)Game()->dwGameFrame : -1;
}

}  // namespace classsk4

using namespace classsk4;

TEST_CASE("classsk4: Cleansing cuts poison and curable curses to their percentage and leaves other curses") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4Cleanse");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    // Nothing to cleanse: FALSE.
    CHECK_FALSE(Pal::ReducePoisonAndCurseDuration(Game(), pUnit, 50));
    // states.txt: poison (2) neither curse nor curable, amplifydamage (9) curse and curable,
    // battlecry (89) curse but not curable. ReducePoisonAndCurseDuration (SkillPal) sets the poison
    // list's end to now + remaining * pct / 100, does the same for each curse list whose state is
    // curable (the states list with mask 12), and counts every curse it finds as cleansed.
    TimedState(pUnit, STATE_poison, 200);
    TimedState(pUnit, STATE_amplifydamage, 100);
    TimedState(pUnit, STATE_battlecry, 300);
    CHECK(Pal::ReducePoisonAndCurseDuration(Game(), pUnit, 50));
    CHECK(Remaining(pUnit, STATE_poison) == 100);
    CHECK(Remaining(pUnit, STATE_amplifydamage) == 50);
    CHECK(Remaining(pUnit, STATE_battlecry) == 300);
    // A curse that cannot be cured still makes the call TRUE.
    RestoreStates(pUnit, aBefore);
    TimedState(pUnit, STATE_battlecry, 300);
    CHECK(Pal::ReducePoisonAndCurseDuration(Game(), pUnit, 25));
    CHECK(Remaining(pUnit, STATE_battlecry) == 300);
    RestoreStates(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("classsk4: Holy Freeze's expiry takes the freeze and the shatter mark off a living unit") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4Thaw");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pMonster = SpawnNear(tPlayer.Unit(), 0, 3, 0);
    REQUIRE(pMonster != nullptr);
    D2Common::DATATBLS::ItemStats::SetState(pMonster, STATE_freeze, 1);
    D2Common::DATATBLS::ItemStats::SetState(pMonster, STATE_shatter, 1);
    // OnFreezeExpire (SkillPal): a living unit loses the expiring state and STATE_shatter.
    Pal::OnFreezeExpire(pMonster, STATE_freeze, 0);
    CHECK_FALSE(HasState(pMonster, STATE_freeze));
    CHECK_FALSE(HasState(pMonster, STATE_shatter));
    tPlayer.Reset();
}

TEST_CASE("classsk4: Energy Shield's absorb refuses what it cannot pay for and spares a player's leech") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4Shield");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    D2DamageStrc tDamage;
    memset(&tDamage, 0, sizeof(tDamage));
    // ItemEventSorAuraManaAbsorb (mac SkillSor): no unit, no damage, no row, no aurastate list: 0.
    CHECK_FALSE(Sor::ItemEventSorAuraManaAbsorb(Game(), 0, nullptr, nullptr, &tDamage, (eD2Skills)kEnergyShield, 5));
    CHECK_FALSE(Sor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, nullptr, nullptr, (eD2Skills)kEnergyShield, 5));
    CHECK_FALSE(Sor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, nullptr, &tDamage, (eD2Skills)-1, 5));
    CHECK_FALSE(Sor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, nullptr, &tDamage, (eD2Skills)kEnergyShield, 5));
    Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
    Cast(pUnit, kEnergyShield, 5);
    REQUIRE(HasState(pUnit, SkillTxt(kEnergyShield)->aurastate));
    // Mana enough for every absorb below (the cap is mana * 16 / calc2 per field).
    const int32_t nMaxMana = Stat(pUnit, UNITSTAT_maxmana);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_maxmana, 5000 << 8, 0);
    Refill(pUnit);
    // The three leech fields (0x38..0x40) are absorbed only when the striker is a plain monster: a
    // player striker leaves them whole while the elemental fields are still absorbed.
    tDamage.dwFireDmg = 40 << 8;
    tDamage.dwLifeLeech = 30 << 8;
    tDamage.dwManaLeech = 30 << 8;
    CHECK(Sor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, pUnit, &tDamage, (eD2Skills)kEnergyShield, 5));
    CHECK(tDamage.dwLifeLeech == (30 << 8));
    CHECK(tDamage.dwManaLeech == (30 << 8));
    CHECK(tDamage.dwFireDmg < (40 << 8));
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pMonster != nullptr);
    Refill(pUnit);
    CHECK(Sor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, pMonster, &tDamage, (eD2Skills)kEnergyShield, 5));
    CHECK(tDamage.dwLifeLeech < (30 << 8));
    CHECK(tDamage.dwManaLeech < (30 << 8));
    // With no mana left the shield pays nothing more and drops its state (the stat list goes).
    StatsEx::SetUnitStat(pUnit, UNITSTAT_mana, 0, 0);
    tDamage.dwFireDmg = 40 << 8;
    CHECK(Sor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, pMonster, &tDamage, (eD2Skills)kEnergyShield, 5));
    CHECK(tDamage.dwFireDmg == (40 << 8));
    CHECK_FALSE(HasState(pUnit, SkillTxt(kEnergyShield)->aurastate));
    StatsEx::SetUnitStat(pUnit, UNITSTAT_maxmana, nMaxMana, 0);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("classsk4: Cyclone Armor's absorb refuses a missing unit, damage, row or armour") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(5, "Sk4Cyclone");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2DamageStrc tDamage;
    memset(&tDamage, 0, sizeof(tDamage));
    tDamage.dwFireDmg = 10 << 8;
    // ItemEventCycloneArmorAbsorb (SkillDruid): each refusal leaves the damage as it came.
    CHECK_FALSE(Dru::ItemEventCycloneArmorAbsorb(Game(), 0, nullptr, nullptr, &tDamage, (eD2Skills)kCycloneArmor, 5));
    CHECK_FALSE(Dru::ItemEventCycloneArmorAbsorb(Game(), 0, pUnit, nullptr, nullptr, (eD2Skills)kCycloneArmor, 5));
    CHECK_FALSE(Dru::ItemEventCycloneArmorAbsorb(Game(), 0, pUnit, nullptr, &tDamage, (eD2Skills)-1, 5));
    CHECK_FALSE(Dru::ItemEventCycloneArmorAbsorb(Game(), 0, pUnit, nullptr, &tDamage, (eD2Skills)kCycloneArmor, 5));
    CHECK(tDamage.dwFireDmg == (10 << 8));
}

TEST_CASE("classsk4: Telekinesis starts only on a target within its aura range") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(1, "Sk4TkRange");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    SkSrv::SetSkill(pUnit, (eD2Skills)kTelekinesis, 1, 1);
    // SrvStFuncTargetInAuraRange (mac 0026f39f): skills.txt Telekinesis aurarangecalc par1 = 25,
    // compared squared against the squared distance; a monster target must also be attackable.
    D2UnitStrc * pNear = SpawnNear(pUnit, 0, 4, 0);
    REQUIRE(pNear != nullptr);
    Aim(pUnit, pNear);
    CHECK(Sor::SrvStFuncTargetInAuraRange(Game(), pUnit, (eD2Skills)kTelekinesis, 1));
    // An item (static path) within range needs no attack check.
    D2UnitStrc * pItem = DropNear(pUnit, "hp1", 2, 1);
    REQUIRE(pItem != nullptr);
    Aim(pUnit, pItem);
    CHECK(Sor::SrvStFuncTargetInAuraRange(Game(), pUnit, (eD2Skills)kTelekinesis, 1));
    // A row out of range: FALSE after the target was found.
    CHECK_FALSE(Sor::SrvStFuncTargetInAuraRange(Game(), pUnit, (eD2Skills)-1, 1));
    // Out of reach: 25 subtiles away is the edge, 26 is beyond it (Attack's aurarangecalc is empty,
    // range 0, so any distance but 0 fails too).
    CHECK_FALSE(Sor::SrvStFuncTargetInAuraRange(Game(), pUnit, SKILL_Attack, 1));
    D2UnitStrc * pFar = SpawnNear(pUnit, 0, 26, 0);
    if (pFar && X(pFar) - X(pUnit) >= 26) {
        Aim(pUnit, pFar);
        CHECK_FALSE(Sor::SrvStFuncTargetInAuraRange(Game(), pUnit, (eD2Skills)kTelekinesis, 1));
    }
    Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
    tScope.FreeAdded();
    tPlayer.Reset();
}

TEST_CASE("classsk4: the Druid table getters read their skills.txt columns") {
    SKILLS_TEST_REQUIRE_WORLD();
    // GetTxtTableParam6: Param7 of the row (skills.txt Frozen Armor 250, Valkyrie 2), 0 off the table.
    CHECK(Dru::GetTxtTableParam6(40) == 250);
    CHECK(Dru::GetTxtTableParam6(32) == 2);
    CHECK(Dru::GetTxtTableParam6(-1) == 0);
    CHECK(Dru::GetTxtTableParam6(SkillCount()) == 0);
    FieldPlayer tPlayer(5, "Sk4DruGfx");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    // GetTransformGfx: a player keeps the default; a monster without a transform state too.
    CHECK(Dru::GetTransformGfx(tPlayer.Unit(), 10) == 10);
    D2UnitStrc * pMonster = SpawnNear(tPlayer.Unit(), 0, 3, 0);
    REQUIRE(pMonster != nullptr);
    CHECK(Dru::GetTransformGfx(pMonster, 7) == 7);
    // ApplyAccumulatedStateDamage strikes the path target: none, FALSE.
    Aim(tPlayer.Unit(), nullptr, X(tPlayer.Unit()), Y(tPlayer.Unit()));
    CHECK_FALSE(Dru::ApplyAccumulatedStateDamage(Game(), tPlayer.Unit(), 1));
    tPlayer.Reset();
}
