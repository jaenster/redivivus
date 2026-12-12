// Redivivus' own code, not recovered from any Blizzard binary.
//
// Paladin skills with an effect beyond the cast: Conversion turns a monster for its length, and the
// Redemption aura turns corpses into life and mana.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include <stdlib.h>

using namespace d2game_skills;

namespace {

constexpr int kSkeleton = 0;
constexpr int kQuillRat = 63;
constexpr int kConversion = 116;
constexpr int kRedemption = 124;

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

}  // namespace

TEST_CASE("skills: Conversion turns a monster for 400 frames") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "SkillConvert", Loadout{"hax", nullptr});
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    SetStat(pUnit, UNITSTAT_tohit, 100000);
    D2UnitStrc * pMonster = SpawnNear(pUnit, kSkeleton, 1, 0);
    REQUIRE(pMonster != nullptr);
    D2Game::UNIT::SUnit::RelocateUnit(Game(), pUnit, D2Common::Units::UnitGetRoom(pMonster), X(pMonster) - 1, Y(pMonster), 1, 0);
    const int nState = SkillTxt(kConversion)->auratargetstate;
    REQUIRE(nState > 0);
    // skills.txt Conversion: a melee hit converting at calc1 (dm34: Param3 0 rising to Param4 50 %),
    // for auralencalc ln12 = Param1 400 + (level - 1) * Param2 0 frames.
    bool bConverted = false;
    for (int i = 0; i < 60 && !bConverted; i++) {
        SetStat(pMonster, UNITSTAT_maxhp, 1000000 << 8);
        SetStat(pMonster, UNITSTAT_hitpoints, 1000000 << 8);
        Aim(pUnit, pMonster);
        Cast(pUnit, kConversion, 20);
        bConverted = HasState(pMonster, nState);
    }
    REQUIRE(bConverted);
    d2game_units::Tick(390);
    CHECK(HasState(pMonster, nState));
    d2game_units::Tick(20);
    CHECK_FALSE(HasState(pMonster, nState));
    SetStat(pUnit, UNITSTAT_tohit, 0);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("skills: Redemption turns corpses in reach into life and mana") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(3, "SkillRedeem");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    std::vector<D2UnitStrc *> aCorpses;
    for (int d : {-1, 1}) {
        D2UnitStrc * pCorpse = SpawnCorpse(pUnit, pUnit, kQuillRat, 2, d);
        REQUIRE(pCorpse != nullptr);
        aCorpses.push_back(pCorpse);
    }
    SetStat(pUnit, UNITSTAT_maxhp, 1000 << 8);
    SetStat(pUnit, UNITSTAT_hitpoints, 100 << 8);
    SetStat(pUnit, UNITSTAT_maxmana, 1000 << 8);
    SetStat(pUnit, UNITSTAT_mana, 0);
    Aim(pUnit, nullptr, X(pUnit), Y(pUnit));
    Cast(pUnit, kRedemption, 20);
    REQUIRE(HasState(pUnit, SkillTxt(kRedemption)->aurastate));
    // The aura pulses every perdelay (50) frames; each redeemed corpse (chance calc1, dm34 from 10
    // to 100 %) gives calc2 = calc3 = ln56 = 25 + 19 * 5 = 120 life and mana, and takes STATE_redeemed.
    d2game_units::Tick(400);
    int nRedeemed = 0;
    for (D2UnitStrc * p : aCorpses) {
        nRedeemed += HasState(p, STATE_redeemed) ? 1 : 0;
    }
    CHECK(nRedeemed > 0);
    // Life and mana regenerate on their own too; at least the redeemed amount came in.
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) >= ((100 + 120 * nRedeemed) << 8));
    CHECK(Stat(pUnit, UNITSTAT_mana) >= ((120 * nRedeemed) << 8));
    Uncast(pUnit, aBefore);
    SetStat(pUnit, UNITSTAT_maxhp, 50000 << 8);
    tPlayer.Reset();
}
