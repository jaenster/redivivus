// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Druid's shape skills (skills.txt restrict 2, State1 wolf or bear), which no sweep reaches because
// the Druid is in human form there: each cast from its shape at a skeleton beside the Druid.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

using namespace d2game_skills;

namespace {

constexpr int kSkeleton = 0;
constexpr int kWerewolf = 223;
constexpr int kWerebear = 228;

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

void Toughen(D2UnitStrc * pMonster) {
    SetStat(pMonster, UNITSTAT_maxhp, 1000000 << 8);
    SetStat(pMonster, UNITSTAT_hitpoints, 1000000 << 8);
    // The monster's own regeneration (hpregen, from maxhp at spawn) would hide a hit.
    SetStat(pMonster, UNITSTAT_hpregen, 0);
}

}  // namespace

TEST_CASE("skills: every Druid shape skill strikes from its shape") {
    SKILLS_TEST_REQUIRE_WORLD();
    // (shape, skill): Feral Rage 232, Rabies 238, Fire Claws 239, Hunger 242, Fury 248 as a wolf;
    // Maul 233 and Shock Wave 243 as a bear.
    const int aRows[][2] = {{kWerewolf, 232}, {kWerewolf, 238}, {kWerewolf, 239}, {kWerewolf, 242},
                            {kWerewolf, 248}, {kWerebear, 233}, {kWerebear, 243}};
    for (const auto & tRow : aRows) {
        const int nSkill = tRow[1];
        CAPTURE(nSkill);
        FieldPlayer tPlayer(5, "SkillShape", Loadout{"hax", nullptr});
        REQUIRE(tPlayer.Ok());
        d2game_units::UnitScope tScope;
        D2UnitStrc * pUnit = tPlayer.Unit();
        const std::vector<bool> aBefore = States(pUnit);
        SetStat(pUnit, UNITSTAT_tohit, 100000);
        SetStat(pUnit, UNITSTAT_maxmana, 5000 << 8);
        SetStat(pUnit, UNITSTAT_mana, 5000 << 8);
        Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
        Cast(pUnit, tRow[0], 10);
        REQUIRE(HasState(pUnit, SkillTxt(tRow[0])->aurastate));
        D2UnitStrc * pMonster = SpawnNear(pUnit, kSkeleton, 1, 0);
        REQUIRE(pMonster != nullptr);
        D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pMonster), X(pMonster) - 1, Y(pMonster), 1, 0);
        bool bHit = false;
        for (int i = 0; i < 20 && !bHit; i++) {
            Toughen(pMonster);
            Aim(pUnit, pMonster);
            Cast(pUnit, nSkill, 10);
            // Shock Wave hits through its missile, which flies on the game's timers.
            d2game_units::Tick(8);
            bHit = Stat(pMonster, UNITSTAT_hitpoints) < (1000000 << 8);
        }
        CHECK(bHit);
        const D2SkillsTxt * pTxt = SkillTxt(nSkill);
        // Rabies poisons its victim under its auratargetstate; Feral Rage and Maul build their
        // aurastate on the Druid.
        if (pTxt->auratargetstate > 0) {
            CHECK(HasState(pMonster, pTxt->auratargetstate));
        }
        if (pTxt->aurastate > 0) {
            CHECK(HasState(pUnit, pTxt->aurastate));
        }
        // What the hit left (the poison, the burning) plays out.
        d2game_units::Tick(50);
        SetStat(pUnit, UNITSTAT_tohit, 0);
        Uncast(pUnit, aBefore);
        tPlayer.Reset();
    }
}
