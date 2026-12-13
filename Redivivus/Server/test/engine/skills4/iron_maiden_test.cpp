// Redivivus' own code, not recovered from any Blizzard binary.
//
// Iron Maiden's item event (SkillNec::ItemEventAuraThornsWithLifeSteal, 0x005c5f50): the unit under
// the curse takes back a percentage of the physical damage it dealt, calc1 for a monster, calc3 for a
// player hitting a monster, and a blood golem it hit drains a fifth of that back. Expected values come
// from the decompiled branches and skills.txt (Iron Maiden: ln56 = par5 200 at level 1, calc2 and
// calc3 ln56/4 = 50).
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Skills/SkillNec.h"

#include <string.h>

using namespace d2game_skills;

namespace skills4_maiden {

namespace StatsEx = D2Common::Stats::StatsEx;
namespace Nec = D2Game::SKILLS::SkillNec;

// skills.txt 76 Iron Maiden (auratargetstate ironmaiden); monstats 290 bloodgolem (Drain 100).
constexpr int kIronMaiden = 76;
constexpr int kBloodGolem = 0x122;

// The curse's stat list on pUnit, owned by pCaster (the state owner D2GetSkillCalc runs on).
D2StatListExStrc * Curse(D2UnitStrc * pUnit, D2UnitStrc * pCaster) {
    D2StatListExStrc * p = (D2StatListExStrc *)StatsEx::AllocStatList(Game()->pMemoryPool, 2, 0, UnitGetType(pCaster), (int32_t)pCaster->nUnitGUID);
    if (!p) {
        return nullptr;
    }
    StatsEx::SetState(p, STATE_ironmaiden);
    StatsEx::AttachStatListToUnit(pUnit, p, 1);
    D2Common::DATATBLS::ItemStats::SetState(pUnit, STATE_ironmaiden, 1);
    return p;
}

// Sets the alignment StatsGetAlignment reads: UNITSTAT_alignment of the unit's STATE_alignment list
// (no list reads 0; D2AddStatToStatsListEx stores the value).
void SetAlignment(D2UnitStrc * pUnit, int32_t nAlign) {
    D2StatListExStrc * p = StatsEx::GetStatsByState(pUnit, STATE_alignment);
    if (!p) {
        p = (D2StatListExStrc *)StatsEx::AllocStatList(Game()->pMemoryPool, 2, 0, UnitGetType(pUnit), (int32_t)pUnit->nUnitGUID);
        StatsEx::SetState(p, STATE_alignment);
        StatsEx::AttachStatListToUnit(pUnit, p, 1);
    }
    StatsEx::D2AddStatToStatsListEx(p, UNITSTAT_alignment, nAlign, 0);
}

D2DamageStrc Phys(int32_t n) {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    t.dwPhysDamage = n;
    return t;
}

// Runs the event for pUnit having hit pTarget for nPhys and returns the life pUnit lost.
int32_t Reflect(D2UnitStrc * pUnit, D2UnitStrc * pTarget, int32_t nPhys, BOOL * pResult = nullptr) {
    const int32_t nHp = Stat(pUnit, UNITSTAT_hitpoints);
    D2DamageStrc t = Phys(nPhys);
    const BOOL b = Nec::ItemEventAuraThornsWithLifeSteal(Game(), 0, pUnit, pTarget, &t, (eD2Skills)kIronMaiden, 1);
    if (pResult) {
        *pResult = b;
    }
    return nHp - Stat(pUnit, UNITSTAT_hitpoints);
}

}  // namespace skills4_maiden

using namespace skills4_maiden;

TEST_CASE("skills4: Iron Maiden hands a cursed monster twice its damage back") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "Sk4Maiden");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    SkSrv::SetSkill(pUnit, (eD2Skills)kIronMaiden, 1, 1);
    REQUIRE(SkillTxt(kIronMaiden)->auratargetstate == STATE_ironmaiden);
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    // No curse: 0 and no damage; no damage dealt: 0.
    BOOL bResult = 1;
    CHECK(Reflect(pSkeleton, pUnit, 0x40, &bResult) == 0);
    CHECK(bResult == 0);
    REQUIRE(Curse(pSkeleton, pUnit) != nullptr);
    CHECK(Reflect(pSkeleton, pUnit, 0, &bResult) == 0);
    CHECK(bResult == 0);
    // A monster (no player, no mercenary) uses calc1, 200 percent: 0x40 dealt, 0x80 back.
    D2Common::Stats::StatsEx::SetUnitStat(pSkeleton, UNITSTAT_hitpoints, Stat(pSkeleton, UNITSTAT_maxhp), 0);
    const int32_t nLost = Reflect(pSkeleton, pUnit, 0x40, &bResult);
    CHECK(bResult == 1);
    CHECK(nLost > 0);
    CHECK(nLost <= 0x80);
    CHECK_FALSE(UnitIsDead(pSkeleton));
    tPlayer.Reset();
}

TEST_CASE("skills4: Iron Maiden on a player hitting a monster hands back calc3, a quarter as much") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "Sk4Maiden2");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    SkSrv::SetSkill(pUnit, (eD2Skills)kIronMaiden, 1, 1);
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    REQUIRE(pSkeleton != nullptr);
    REQUIRE(Curse(pUnit, pUnit) != nullptr);
    // calc3 (ln56/4) = 50 percent: 0x400 dealt, at most 0x200 back.
    const int32_t nLost = Reflect(pUnit, pSkeleton, 0x400);
    CHECK(nLost > 0);
    CHECK(nLost <= 0x200);
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}

TEST_CASE("skills4: a cursed player hitting a hostile blood golem drains a fifth of the reflection back") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "Sk4Maiden3");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    SkSrv::SetSkill(pUnit, (eD2Skills)kIronMaiden, 1, 1);
    D2UnitStrc * pSkeleton = SpawnNear(pUnit, 0, 3, 0);
    D2UnitStrc * pGolem = SpawnNear(pUnit, kBloodGolem, -3, 0);
    REQUIRE(pSkeleton != nullptr);
    REQUIRE(pGolem != nullptr);
    REQUIRE(d2game_units::MonStats(kBloodGolem)->aDrain[0] == 100);
    REQUIRE(Curse(pUnit, pUnit) != nullptr);
    // The drain needs the golem (class 0x122) at alignment 0 (StatsGetAlignment), which also lets it
    // hit the player with the reflection.
    SetAlignment(pGolem, 0);
    REQUIRE(StatsEx::StatsGetAlignment(pGolem) == 0);
    REQUIRE(Stat(pUnit, UNITSTAT_maxhp) > 0x1000);
    // calc3 50 percent of 0x1000 comes back either way; off the golem the player regains
    // D2ApplyPercent(reflected, 20, 100) of it (a player has no owner, so all of it goes to itself).
    StatsEx::SetUnitStat(pUnit, UNITSTAT_hitpoints, Stat(pUnit, UNITSTAT_maxhp), 0);
    const int32_t nOffSkeleton = Reflect(pUnit, pSkeleton, 0x1000);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_hitpoints, Stat(pUnit, UNITSTAT_maxhp), 0);
    const int32_t nOffGolem = Reflect(pUnit, pGolem, 0x1000);
    CHECK(nOffSkeleton > 0);
    CHECK(nOffSkeleton - nOffGolem == nOffSkeleton * 20 / 100);
    // A golem of any other alignment drains nothing.
    SetAlignment(pGolem, 1);
    REQUIRE(StatsEx::StatsGetAlignment(pGolem) == 1);
    StatsEx::SetUnitStat(pUnit, UNITSTAT_hitpoints, Stat(pUnit, UNITSTAT_maxhp), 0);
    const int32_t nOffAlly = Reflect(pUnit, pGolem, 0x1000);
    CHECK((nOffAlly == nOffSkeleton || nOffAlly == 0));
    Uncast(pUnit, aBefore);
    tPlayer.Reset();
}
