// Redivivus' own code, not recovered from any Blizzard binary.
//
// The absorb shields: Bone Armor and Cyclone Armor soak damage into the pool their cast put on the
// aurastate's stat list, Energy Shield pays for damage with mana. Each is cast on a player in the
// Blood Moor, then its damage event is called as the get-hit dispatch calls it.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Skills/SkillDruid.h"
#include "Source/D2Game/Skills/SkillNec.h"
#include "Source/D2Game/Skills/SkillSor.h"

#include <string.h>

using namespace d2game_skills;

namespace {

constexpr int kBoneArmor = 68;
constexpr int kCycloneArmor = 235;
constexpr int kEnergyShield = 58;
constexpr int kLevel = 5;

D2DamageStrc NoDamage() {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    return t;
}

int32_t PoolStat(D2UnitStrc * pUnit, int nSkill, int nIndex) {
    const D2SkillsTxt * pTxt = SkillTxt(nSkill);
    D2StatListExStrc * pList = D2Common::Stats::StatsEx::GetStatsByState(pUnit, (eD2States)pTxt->aurastate);
    return pList ? D2Common::Stats::StatsEx::GetBaseStatValue(pList, (eD2UnitStat)pTxt->aurastat[nIndex], 0) : -1;
}

struct Shielded {
    FieldPlayer tPlayer;
    std::vector<bool> aBefore;
    CastReport r;
    Shielded(uint8_t nClass, int nSkill) : tPlayer(nClass, "SkillShield") {
        if (tPlayer.Ok()) {
            aBefore = States(tPlayer.Unit());
            Aim(tPlayer.Unit(), nullptr);
            r = Cast(tPlayer.Unit(), nSkill, kLevel);
        }
    }
    ~Shielded() {
        if (tPlayer.Ok()) {
            Uncast(tPlayer.Unit(), aBefore);
            tPlayer.Reset();
        }
    }
    D2UnitStrc * Unit() const { return tPlayer.Unit(); }
};

}  // namespace

TEST_CASE("skills: Bone Armor soaks physical damage from its pool and breaks when it is spent") {
    SKILLS_TEST_REQUIRE_WORLD();
    Shielded t(2, kBoneArmor);
    REQUIRE(t.tPlayer.Ok());
    REQUIRE(HasState(t.Unit(), SkillTxt(kBoneArmor)->aurastate));
    // skills.txt Bone Armor: pool and its maximum (aurastat1 bonearmor, aurastat2 bonearmormax) are
    // (ln12 + (Bone Wall + Bone Prison levels) * par8) * 256; ln12 at level 5 = par1 + 4 * par2 =
    // 20 + 40 = 60, with neither bone skill.
    CHECK(PoolStat(t.Unit(), kBoneArmor, 0) == 60 << 8);
    CHECK(PoolStat(t.Unit(), kBoneArmor, 1) == 60 << 8);
    // ItemEventBoneArmorAbsorb (mac 002670d0): a hit below the pool is soaked whole.
    D2DamageStrc tHit = NoDamage();
    tHit.dwPhysDamage = 10 << 8;
    tHit.dwFireDmg = 7 << 8;
    CHECK(D2Game::SKILLS::SkillNec::ItemEventBoneArmorAbsorb(Game(), 0, t.Unit(), nullptr, &tHit, (eD2Skills)kBoneArmor, kLevel));
    CHECK(tHit.dwPhysDamage == 0);
    CHECK(tHit.dwFireDmg == 7 << 8);  // physical only
    CHECK(PoolStat(t.Unit(), kBoneArmor, 0) == 50 << 8);
    // A bigger hit takes the rest of the pool off its damage and ends the armor.
    tHit.dwPhysDamage = 80 << 8;
    CHECK(D2Game::SKILLS::SkillNec::ItemEventBoneArmorAbsorb(Game(), 0, t.Unit(), nullptr, &tHit, (eD2Skills)kBoneArmor, kLevel));
    CHECK(tHit.dwPhysDamage == 30 << 8);
    CHECK_FALSE(HasState(t.Unit(), SkillTxt(kBoneArmor)->aurastate));
    // No armor left: the event does nothing.
    tHit.dwPhysDamage = 5 << 8;
    CHECK_FALSE(D2Game::SKILLS::SkillNec::ItemEventBoneArmorAbsorb(Game(), 0, t.Unit(), nullptr, &tHit, (eD2Skills)kBoneArmor, kLevel));
    CHECK(tHit.dwPhysDamage == 5 << 8);
}

TEST_CASE("skills: Cyclone Armor soaks fire, cold and lightning in that order and no physical damage") {
    SKILLS_TEST_REQUIRE_WORLD();
    Shielded t(5, kCycloneArmor);
    REQUIRE(t.tPlayer.Ok());
    REQUIRE(HasState(t.Unit(), SkillTxt(kCycloneArmor)->aurastate));
    // skills.txt Cyclone Armor: pool (ln12 * (100 + wind skill levels * par8) / 100) * 256, ln12 at
    // level 5 = 40 + 4 * 12 = 88, no wind skills.
    CHECK(PoolStat(t.Unit(), kCycloneArmor, 0) == 88 << 8);
    // ItemEventCycloneArmorAbsorb (mac 00255a80): fire (0x10), then cold (0x24), then lightning (0x1c)
    // each lose what the pool still holds.
    D2DamageStrc tHit = NoDamage();
    tHit.dwPhysDamage = 40 << 8;
    tHit.dwFireDmg = 20 << 8;
    tHit.dwColdDmg = 30 << 8;
    tHit.dwLtngDamage = 50 << 8;
    CHECK(D2Game::SKILLS::SkillDruid::ItemEventCycloneArmorAbsorb(Game(), 0, t.Unit(), nullptr, &tHit, (eD2Skills)kCycloneArmor, kLevel));
    CHECK(tHit.dwPhysDamage == 40 << 8);
    CHECK(tHit.dwFireDmg == 0);
    CHECK(tHit.dwColdDmg == 0);
    CHECK(tHit.dwLtngDamage == 12 << 8);
    // The pool ran dry: the state is gone.
    CHECK_FALSE(HasState(t.Unit(), SkillTxt(kCycloneArmor)->aurastate));
}

TEST_CASE("skills: Cyclone Armor keeps its state while the pool lasts") {
    SKILLS_TEST_REQUIRE_WORLD();
    Shielded t(5, kCycloneArmor);
    REQUIRE(t.tPlayer.Ok());
    D2DamageStrc tHit = NoDamage();
    tHit.dwColdDmg = 8 << 8;
    CHECK(D2Game::SKILLS::SkillDruid::ItemEventCycloneArmorAbsorb(Game(), 0, t.Unit(), nullptr, &tHit, (eD2Skills)kCycloneArmor, kLevel));
    CHECK(tHit.dwColdDmg == 0);
    CHECK(PoolStat(t.Unit(), kCycloneArmor, 0) == 80 << 8);
    CHECK(HasState(t.Unit(), SkillTxt(kCycloneArmor)->aurastate));
    CHECK_FALSE(D2Game::SKILLS::SkillDruid::ItemEventCycloneArmorAbsorb(Game(), 0, t.Unit(), nullptr, nullptr, (eD2Skills)kCycloneArmor, kLevel));
}

TEST_CASE("skills: Energy Shield pays for the damage it takes with mana at its skills.txt rate") {
    SKILLS_TEST_REQUIRE_WORLD();
    Shielded t(1, kEnergyShield);
    REQUIRE(t.tPlayer.Ok());
    D2UnitStrc * pUnit = t.Unit();
    REQUIRE(HasState(pUnit, SkillTxt(kEnergyShield)->aurastate));
    // skills.txt Energy Shield calc2 = par5 - Telekinesis level: the mana (in 1/16) a point of damage
    // costs; the Sorceress has no Telekinesis.
    const int32_t nRate = SkillTxt(kEnergyShield)->Param[4];
    REQUIRE(nRate > 0);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_maxmana, 100000 << 8, 0);
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_mana, 100000 << 8, 0);
    D2DamageStrc tHit = NoDamage();
    tHit.dwPhysDamage = 160 << 8;
    // ItemEventSorAuraManaAbsorb (mac 00271600): a share of the hit comes off and mana pays
    // absorbed * rate / 16 for it.
    CHECK(D2Game::SKILLS::SkillSor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, nullptr, &tHit, (eD2Skills)kEnergyShield, kLevel));
    const int32_t nAbsorbed = (160 << 8) - (int32_t)tHit.dwPhysDamage;
    CHECK(nAbsorbed > 0);
    CHECK(nAbsorbed < (160 << 8));
    CHECK(Stat(pUnit, UNITSTAT_mana) == (100000 << 8) - (int32_t)((int64_t)nAbsorbed * nRate / 16));
    // Without mana nothing is absorbed and the shield drops.
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, UNITSTAT_mana, 0, 0);
    tHit = NoDamage();
    tHit.dwPhysDamage = 50 << 8;
    CHECK(D2Game::SKILLS::SkillSor::ItemEventSorAuraManaAbsorb(Game(), 0, pUnit, nullptr, &tHit, (eD2Skills)kEnergyShield, kLevel));
    CHECK(tHit.dwPhysDamage == 50 << 8);
    CHECK_FALSE(HasState(pUnit, SkillTxt(kEnergyShield)->aurastate));
}
