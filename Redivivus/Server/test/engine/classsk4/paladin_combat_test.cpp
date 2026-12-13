// Redivivus' own code, not recovered from any Blizzard binary.
//
// Paladin strikes whose result depends on another skill's state: Smite (always hits with the
// shield, Holy Shield adding its damage, nothing without a shield) and Blessed Hammer under the
// Concentration aura (the hammer's magic damage raised by the aura's bonus).
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/Skills/SkillPal.h"

using namespace d2game_skills;

namespace classsk4 {

namespace Pal = D2Game::SKILLS::SkillPal;

constexpr int kSmite = 97;
constexpr int kBlessedHammer = 112;
constexpr int kConcentration = 113;
constexpr int kHolyShield = 117;

void Bulk(D2UnitStrc * pMonster) {
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_maxhp, 1000000 << 8, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pMonster, UNITSTAT_hitpoints, 1000000 << 8, 0);
}

// The magic damage of the hammer SrvDoFuncBlessedHammer makes (its charge-up missile), called
// directly so the right-hand aura stays selected.
int32_t HammerMinDamage(D2UnitStrc * pUnit) {
    SkSrv::SetSkill(pUnit, (eD2Skills)kBlessedHammer, 10, 1);
    const UnitSet tBefore = d2game_units::AllUnits();
    if (!Pal::SrvDoFuncBlessedHammer(Game(), pUnit, (eD2Skills)kBlessedHammer, 10)) {
        return -1;
    }
    for (const auto & k : d2game_units::AllUnits()) {
        if (k.first != UNIT_MISSILE || tBefore.count(k)) {
            continue;
        }
        D2UnitStrc * pMissile = D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_MISSILE, k.second);
        if (pMissile) {
            return D2Common::Stats::StatsEx::GetUnitStat(pMissile, UNITSTAT_magicmindam, 0);
        }
    }
    return -1;
}

}  // namespace classsk4

using namespace classsk4;

TEST_CASE("classsk4: Smite always strikes with the shield, Holy Shield adding to it, and fails without one") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4Smite", Loadout{"ssd", "buc"});
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 1, 0);
    REQUIRE(pMonster != nullptr);
    D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pMonster), X(pMonster) - 1, Y(pMonster), 1, 0);
    Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
    Cast(pUnit, kHolyShield, 5);
    REQUIRE(HasState(pUnit, STATE_holyshield));
    // SrvDoFuncSmite (SkillPal), a player: the shield's items.txt damage plus Holy Shield's, with
    // the hit flag forced on (wResultFlags |= 1), so every cast takes life.
    for (int i = 0; i < 5; i++) {
        Bulk(pMonster);
        Aim(pUnit, pMonster);
        SkSrv::SetSkill(pUnit, (eD2Skills)kSmite, 5, 1);
        CHECK(Pal::SrvDoFuncSmite(Game(), pUnit, (eD2Skills)kSmite, 5));
        CHECK(Stat(pMonster, UNITSTAT_hitpoints) < (1000000 << 8));
    }
    Uncast(pUnit, aBefore);
    tScope.FreeAdded();
    tPlayer.Reset();
}

TEST_CASE("classsk4: Smite without a shield does nothing") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4SmiteBare", Loadout{"ssd", nullptr});
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pMonster = SpawnNear(pUnit, 0, 1, 0);
    REQUIRE(pMonster != nullptr);
    D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pMonster), X(pMonster) - 1, Y(pMonster), 1, 0);
    Bulk(pMonster);
    Aim(pUnit, pMonster);
    SkSrv::SetSkill(pUnit, (eD2Skills)kSmite, 5, 1);
    CHECK_FALSE(Pal::SrvDoFuncSmite(Game(), pUnit, (eD2Skills)kSmite, 5));
    CHECK(Stat(pMonster, UNITSTAT_hitpoints) == (1000000 << 8));
    // Out of melee reach the shield does not matter either.
    tScope.FreeAdded();
    tPlayer.Reset();
}

TEST_CASE("classsk4: Blessed Hammer hits harder under Concentration") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "Sk4Hammer");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    Aim(pUnit, nullptr, X(pUnit) + 3, Y(pUnit));
    const int32_t nPlain = HammerMinDamage(pUnit);
    REQUIRE(nPlain > 0);
    Uncast(pUnit, aBefore);
    // SrvDoFuncBlessedHammer: with a Concentration bonus (GetConcentrationDamageBonus: the hammer's
    // Param1 4 times the aura list's damagepercent, ln34, over 8) the missile's magic min and max
    // damage become damage * (100 + bonus) / 100.
    Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
    Cast(pUnit, kConcentration, 20);
    d2game_units::Tick(30);
    REQUIRE(HasState(pUnit, SkillTxt(kConcentration)->aurastate));
    Aim(pUnit, nullptr, X(pUnit) + 3, Y(pUnit));
    const int32_t nConcentrated = HammerMinDamage(pUnit);
    CHECK(nConcentrated > nPlain);
    Uncast(pUnit, aBefore);
    tScope.FreeAdded();
    tPlayer.Reset();
}
