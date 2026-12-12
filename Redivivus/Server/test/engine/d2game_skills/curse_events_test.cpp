// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Necromancer curses that act through damage events (skills.txt auraeventfunc): Iron Maiden turns
// a cursed monster's melee damage back on it, Life Tap heals whoever hits the cursed monster. Each is
// cast on a skeleton, then its event is called as the damage dispatch calls it.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Skills/SkillNec.h"

#include <string.h>

using namespace d2game_skills;
namespace SkNec = D2Game::SKILLS::SkillNec;

namespace {

constexpr int kSkeleton = 0;
constexpr int kFallen = 19;  // monstats fallen1
constexpr int kIronMaiden = 76;
constexpr int kLifeTap = 82;
constexpr int kLevel = 5;

D2DamageStrc PhysHit(int32_t nDamage) {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    t.dwPhysDamage = nDamage;
    return t;
}

void SetLife(D2UnitStrc * pUnit, int32_t nMax, int32_t nNow) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_maxhp, nMax, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_hitpoints, nNow, 0);
}

struct Cursed {
    FieldPlayer tPlayer;
    d2game_units::UnitScope tScope;
    std::vector<bool> aBefore;
    D2UnitStrc * pMonster = nullptr;
    Cursed(int nCurse) : tPlayer(2, "SkillCurse") {
        if (!tPlayer.Ok()) {
            return;
        }
        aBefore = States(tPlayer.Unit());
        pMonster = SpawnNear(tPlayer.Unit(), kSkeleton, 3, 0);
        if (pMonster) {
            SetLife(pMonster, 10000 << 8, 10000 << 8);
            Aim(tPlayer.Unit(), pMonster);
            Cast(tPlayer.Unit(), nCurse, kLevel);
        }
    }
    ~Cursed() {
        if (tPlayer.Ok()) {
            Uncast(tPlayer.Unit(), aBefore);
            tPlayer.Reset();
        }
    }
    bool Ok() const { return tPlayer.Ok() && pMonster != nullptr; }
    D2UnitStrc * Unit() const { return tPlayer.Unit(); }
};

}  // namespace

TEST_CASE("skills: Iron Maiden returns a cursed monster's melee damage to it at its skills.txt rate") {
    SKILLS_TEST_REQUIRE_WORLD();
    Cursed t(kIronMaiden);
    REQUIRE(t.Ok());
    REQUIRE(HasState(t.pMonster, SkillTxt(kIronMaiden)->auratargetstate));
    // skills.txt Iron Maiden calc1 = ln56 = par5 + (level - 1) * par6 = 200 + 4 * 25 = 300 (%), the
    // rate for a monster dealing the damage (ItemEventAuraThornsWithLifeSteal, mac 00266886).
    const int32_t nHp = Stat(t.pMonster, UNITSTAT_hitpoints);
    D2DamageStrc tHit = PhysHit(10 << 8);
    CHECK(SkNec::ItemEventAuraThornsWithLifeSteal(Game(), 0, t.pMonster, t.Unit(), &tHit, (eD2Skills)kIronMaiden, kLevel));
    CHECK(Stat(t.pMonster, UNITSTAT_hitpoints) == nHp - (30 << 8));
    // No damage dealt, nothing returned; an uncursed monster returns nothing either.
    D2DamageStrc tNone = PhysHit(0);
    CHECK_FALSE(SkNec::ItemEventAuraThornsWithLifeSteal(Game(), 0, t.pMonster, t.Unit(), &tNone, (eD2Skills)kIronMaiden, kLevel));
    D2UnitStrc * pOther = SpawnNear(t.Unit(), kSkeleton, 0, 3);
    REQUIRE(pOther != nullptr);
    CHECK_FALSE(SkNec::ItemEventAuraThornsWithLifeSteal(Game(), 0, pOther, t.Unit(), &tHit, (eD2Skills)kIronMaiden, kLevel));
}

TEST_CASE("skills: Life Tap heals the attacker of a cursed monster by half the damage") {
    SKILLS_TEST_REQUIRE_WORLD();
    Cursed t(kLifeTap);
    REQUIRE(t.Ok());
    REQUIRE(HasState(t.pMonster, SkillTxt(kLifeTap)->auratargetstate));
    // skills.txt Life Tap calc1 = ln56 = 50 + (level - 1) * 0 = 50 (%) of the physical damage
    // (ItemEventAuraHealTarget, mac 00266e2b), capped at the healed unit's maximum.
    D2UnitStrc * pUnit = t.Unit();
    SetLife(pUnit, 1000 << 8, 100 << 8);
    D2DamageStrc tHit = PhysHit(40 << 8);
    CHECK(SkNec::ItemEventAuraHealTarget(Game(), 0, t.pMonster, pUnit, &tHit, (eD2Skills)kLifeTap, kLevel));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 120 << 8);
    tHit = PhysHit(5000 << 8);
    CHECK(SkNec::ItemEventAuraHealTarget(Game(), 0, t.pMonster, pUnit, &tHit, (eD2Skills)kLifeTap, kLevel));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == Stat(pUnit, UNITSTAT_maxhp));
    D2DamageStrc tNone = PhysHit(0);
    CHECK_FALSE(SkNec::ItemEventAuraHealTarget(Game(), 0, t.pMonster, pUnit, &tNone, (eD2Skills)kLifeTap, kLevel));
    SetLife(pUnit, 50000 << 8, 50000 << 8);
}

TEST_CASE("skills: the Clay Golem slow caps at 50 for players and 90 for plain monsters") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "SkillClay");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    D2UnitStrc * pMonster = SpawnNear(pUnit, kSkeleton, 3, 0);
    REQUIRE(pMonster != nullptr);
    FieldPlayer tVictim(4, "SkillClayVictim");
    REQUIRE(tVictim.Ok());
    // ItemEventItemSlowTarget (Clay Golem's auraeventfunc 27): the striker's item_slow, at most 50 on
    // a player or a champion/unique and 90 on a plain monster, on STATE_slowed's three speed stats.
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_item_slow, 100, 0);
    for (D2UnitStrc * pTarget : {pMonster, tVictim.Unit()}) {
        const int nCap = pTarget == pMonster ? 90 : 50;
        CAPTURE(nCap);
        CHECK(SkNec::ItemEventItemSlowTarget(Game(), 0, pUnit, pTarget, nullptr, (eD2Skills)75, kLevel));
        D2StatListExStrc * pList = D2Common::Stats::StatsEx::GetStatsByState(pTarget, STATE_slowed);
        REQUIRE(pList != nullptr);
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_velocitypercent) == -nCap);
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_attackrate) == -nCap);
        CHECK(D2Common::Stats::StatsEx::GetStatByState(pList, UNITSTAT_other_animrate) == -nCap);
    }
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_item_slow, 0, 0);
    CHECK_FALSE(SkNec::ItemEventItemSlowTarget(Game(), 0, pUnit, pMonster, nullptr, (eD2Skills)75, kLevel));
}

TEST_CASE("skills: the Blood Golem leech heals the striker from what the hit drew, within the monster's drain") {
    SKILLS_TEST_REQUIRE_WORLD();
    FieldPlayer tPlayer(2, "SkillBlood");
    REQUIRE(tPlayer.Ok());
    d2game_units::UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.Unit();
    // The skeleton cannot be drained (monstats Drain 0); the Fallen can.
    D2UnitStrc * pMonster = SpawnNear(pUnit, kFallen, 3, 0);
    REQUIRE(pMonster != nullptr);
    SetLife(pMonster, 10000 << 8, 10000 << 8);
    SetLife(pUnit, 1000 << 8, 100 << 8);
    // ItemEventBloodGolemLifeSteal (BloodGolem's auraeventfunc 23): the physical damage times the
    // target's monstats Drain for the difficulty, times the leech percent (diminishing returns from
    // skills.txt par1 = min % life stolen to par2 = max), onto the striker (an owner, when there is
    // one, takes its par3 share first).
    const int nDrain = D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats[kFallen].aDrain[0];
    REQUIRE(nDrain > 0);
    D2DamageStrc tHit = PhysHit(100 << 8);
    CHECK(SkNec::ItemEventBloodGolemLifeSteal(Game(), 0, pUnit, pMonster, &tHit, (eD2Skills)85, kLevel));
    const int32_t nGain = Stat(pUnit, UNITSTAT_hitpoints) - (100 << 8);
    const int32_t nDrawn = (100 << 8) * nDrain / 100;
    CHECK(nGain >= nDrawn * SkillTxt(85)->Param[0] / 100);
    CHECK(nGain <= nDrawn * SkillTxt(85)->Param[1] / 100);
    // The striker at full life gains nothing past its maximum.
    SetLife(pUnit, 1000 << 8, 1000 << 8);
    CHECK(SkNec::ItemEventBloodGolemLifeSteal(Game(), 0, pUnit, pMonster, &tHit, (eD2Skills)85, kLevel));
    CHECK(Stat(pUnit, UNITSTAT_hitpoints) == 1000 << 8);
    CHECK_FALSE(SkNec::ItemEventBloodGolemLifeSteal(Game(), 0, pUnit, pMonster, nullptr, (eD2Skills)85, kLevel));
    SetLife(pUnit, 50000 << 8, 50000 << 8);
}
