// Redivivus' own code, not recovered from any Blizzard binary.
//
// Combat resolution (D2Game Unit/SUnitDmg): resistances and absorbs, damage applied to a unit and its
// status effects, the to-hit roll, the deferred combat queue, kills and the experience they award,
// on monsters in the shared game's Blood Moor and players in the Rogue Encampment.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Unit/Party.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

using namespace d2game_units;

namespace D2Game::UNIT::SUnitDmg {
// Defined in SUnitDmg.cpp (unreferenced in 1.14d), not declared in its header.
uint16_t __fastcall Unknown1(D2UnitStrc * pUnit, D2UnitStrc * pUnit2);
}  // namespace D2Game::UNIT::SUnitDmg

namespace unitgame_combat {

namespace Dmg = D2Game::UNIT::SUnitDmg;
namespace SUnit = D2Game::UNIT::SUnit;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;  // monstats.txt skeleton1
constexpr uint8_t kAlignGood = 2;

void SetStat(D2UnitStrc * p, eD2UnitStat e, int32_t n) {
    D2Common::Stats::StatsEx::SetUnitStat(p, e, n, 0);
}

int32_t Current(D2UnitStrc * p, eD2UnitStat e) {
    return D2Common::Stats::StatsEx::StatsGetCurrentStat(p, e, 0);
}

bool HasState(D2UnitStrc * p, eD2States e) {
    return D2Common::DATATBLS::ItemStats::StatsGetState(p, e) != 0;
}

D2UnitStrc * FindMonster(uint32_t nGuid) {
    return SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

// Two skeletons in the Blood Moor, the victim turned good so the attacker may hit it.
struct Pair {
    UnitScope tScope;
    D2UnitStrc * pAttacker = nullptr;
    D2UnitStrc * pVictim = nullptr;
    explicit Pair(uint32_t nSeed, int nDistance = 2) {
        World * w = GetWorld();
        ResetSeed(nSeed);
        pAttacker = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, 1);
        pVictim = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX + nDistance, w->nY, 1);
        if (pVictim) {
            SUnit::SetAlignment(pVictim, kAlignGood, 0);
        }
    }
    bool Ok() const { return pAttacker && pVictim; }
};

D2DamageStrc NoDamage() {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    return t;
}

}  // namespace unitgame_combat

using namespace unitgame_combat;

TEST_CASE("unitgame: DamageSafeShiftMultiply is (a * b) >> s, guarded against overflow") {
    // Shifts outside 1..31 return the multiplicand (nShiftBits - 1 > 0x1e).
    CHECK(Dmg::DamageSafeShiftMultiply(100, 3, 0) == 100);
    CHECK(Dmg::DamageSafeShiftMultiply(100, 3, 32) == 100);
    CHECK(Dmg::DamageSafeShiftMultiply(100, 3, 2) == 75);
    CHECK(Dmg::DamageSafeShiftMultiply(1024, 1024, 10) == 1024);
    // a above 0x7fffffff >> (s + (b >> s)) shifts first: (0x40000000 >> 4) * 4.
    CHECK(Dmg::DamageSafeShiftMultiply(0x40000000, 4, 4) == 0x10000000);
}

TEST_CASE("unitgame: monster type equivalence follows montype.txt's equiv chains") {
    ENGINE_TEST_REQUIRE_DATA();
    // montype.txt rows: 1 undead, 2 demon, 6 lowundead (equiv1 undead), 8 skeleton (equiv1 lowundead),
    // 12 fallen (equiv1 demon). The call asks whether type B (second) is a kind of type A (first).
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(1, 8) != 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(6, 8) != 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(8, 8) != 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(2, 12) != 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(8, 1) == 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(2, 8) == 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(1, 12) == 0);
    // Type 0 and out of range rows are nothing.
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(0, 8) == 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(1, 0) == 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(1, 100000) == 0);
    CHECK(Dmg::DamageCheckMonsterTypeVsMonsterType(100000, 8) == 0);
}

TEST_CASE("unitgame: a monster's resistances scale each element and 100 makes it immune") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc001);
    REQUIRE(t.Ok());
    SetStat(t.pVictim, UNITSTAT_damageresist, 10);
    SetStat(t.pVictim, UNITSTAT_fireresist, 25);
    SetStat(t.pVictim, UNITSTAT_coldresist, 100);
    SetStat(t.pVictim, UNITSTAT_lightresist, -50);
    SetStat(t.pVictim, UNITSTAT_magicresist, 150);
    SetStat(t.pVictim, UNITSTAT_poisonresist, -250);
    D2DamageStrc d = NoDamage();
    d.dwPhysDamage = 1000;
    d.dwFireDmg = 1000;
    d.dwColdDmg = 1000;
    d.dwLtngDamage = 1000;
    d.dwMagDamage = 1000;
    d.dwPoisDamage = 1000;
    d.dwLifeLeech = 64;
    Dmg::DamageApplyDefensiveReduction(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
    // damage * (100 - resist) / 100; a monster defender has no 75 cap, resists clamp to [-100, 100].
    CHECK(d.dwPhysDamage == 900);
    CHECK(d.dwFireDmg == 750);
    CHECK(d.dwColdDmg == 0);
    CHECK(d.dwLtngDamage == 1500);
    CHECK(d.dwMagDamage == 0);
    CHECK(d.dwPoisDamage == 2000);
    // The total adds the six elements, plus the life leech for a (non-merc) monster attacker; the
    // leech rows are scaled by nothing here.
    CHECK(d.dwLifeLeech == 64);
    CHECK(d.dwDmgTotal == 900 + 750 + 0 + 1500 + 0 + 2000 + 64);
}

TEST_CASE("unitgame: damage reduction comes off before resistance, absorb after it") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc002);
    REQUIRE(t.Ok());
    SetStat(t.pVictim, UNITSTAT_normal_damage_reduction, 1);
    SetStat(t.pVictim, UNITSTAT_magic_damage_reduction, 2);
    SetStat(t.pVictim, UNITSTAT_fireresist, 50);
    SetStat(t.pVictim, UNITSTAT_item_absorbfire_percent, 30);
    SetStat(t.pVictim, UNITSTAT_lightresist, 0);
    SetStat(t.pVictim, UNITSTAT_item_absorblight_percent, 90);
    SetStat(t.pVictim, UNITSTAT_coldresist, 0);
    SetStat(t.pVictim, UNITSTAT_item_absorbcold, 3);
    D2DamageStrc d = NoDamage();
    d.dwPhysDamage = 1000;
    d.dwFireDmg = 2048;
    d.dwLtngDamage = 1000;
    d.dwColdDmg = 1000;
    Dmg::DamageApplyDefensiveReduction(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
    // Physical: 1000 - (1 << 8).
    CHECK(d.dwPhysDamage == 1000 - 256);
    // Fire: (2048 - (2 << 8)) * 50% = 768, then 30% absorbed (230) into life.
    CHECK(d.dwFireDmg == 768 - 230);
    // Lightning: 1000 - 512 = 488, absorb capped at 40%: 195 absorbed.
    CHECK(d.dwLtngDamage == 488 - 195);
    // Cold: 1000 - 512 = 488, all of it under the flat 3 << 8 absorbed.
    CHECK(d.dwColdDmg == 0);
    CHECK(d.dwAbsLife == 230 + 195 + 488);
}

TEST_CASE("unitgame: a bypass hit ignores positive resistance and the damage reduction") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc003);
    REQUIRE(t.Ok());
    SetStat(t.pVictim, UNITSTAT_fireresist, 60);
    SetStat(t.pVictim, UNITSTAT_lightresist, -20);
    SetStat(t.pVictim, UNITSTAT_magic_damage_reduction, 2);
    // Skeletons are undead: hit flag 0x100 bypasses for undead, 0x400 only for neither undead nor demon.
    for (int nFlags : {0x100, 0x400}) {
        CAPTURE(nFlags);
        D2DamageStrc d = NoDamage();
        d.dwHitFlags = nFlags;
        d.dwFireDmg = 1000;
        d.dwLtngDamage = 1000;
        Dmg::DamageApplyDefensiveReduction(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
        if (nFlags == 0x100) {
            CHECK(d.dwFireDmg == 1000);
            CHECK(d.dwLtngDamage == 1200);
        } else {
            CHECK(d.dwFireDmg == (1000 - 512) * 40 / 100);
            CHECK(d.dwLtngDamage == (1000 - 512) * 120 / 100);
        }
    }
}

TEST_CASE("unitgame: a player's resistances are capped at 75 plus max resist, never above 95") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "ResistAma");
    REQUIRE(tP.Ok());
    D2UnitStrc * p = tP.pUnit;
    SetStat(p, UNITSTAT_fireresist, 90);
    SetStat(p, UNITSTAT_maxfireresist, 0);
    SetStat(p, UNITSTAT_coldresist, 90);
    SetStat(p, UNITSTAT_maxcoldresist, 10);
    SetStat(p, UNITSTAT_lightresist, 120);
    SetStat(p, UNITSTAT_maxlightresist, 40);
    SetStat(p, UNITSTAT_damageresist, 80);
    D2DamageStrc d = NoDamage();
    d.dwPhysDamage = 1000;
    d.dwFireDmg = 1000;
    d.dwColdDmg = 1000;
    d.dwLtngDamage = 1000;
    Dmg::DamageApplyDefensiveReduction(tP.pGame, nullptr, p, &d);
    // Normal difficulty's resist penalty (difficultylevels.txt ResistPenalty) is 0; the caps: fire
    // 75, cold 85, lightning 95, physical (damageresist, no max stat) 50.
    CHECK(d.dwFireDmg == 250);
    CHECK(d.dwColdDmg == 150);
    CHECK(d.dwLtngDamage == 50);
    CHECK(d.dwPhysDamage == 500);
    CHECK(d.dwDmgTotal == 250 + 150 + 50 + 500);
}

TEST_CASE("unitgame: applied damage takes the total off life and a lethal hit sets the death bit") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc004);
    REQUIRE(t.Ok());
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    SetStat(t.pVictim, UNITSTAT_hitpoints, 40 << 8);
    D2DamageStrc d = NoDamage();
    d.wResultFlags = 1;
    d.dwPhysDamage = 10 << 8;
    d.dwDmgTotal = 10 << 8;
    Dmg::DamageApplyDamageToUnit(pGame, t.pAttacker, t.pVictim, 0, &d);
    CHECK(Stat(t.pVictim, UNITSTAT_hitpoints) == 30 << 8);
    CHECK((d.wResultFlags & 2) == 0);
    // Less than one point (256) left is zero, and the hit is lethal.
    D2DamageStrc k = NoDamage();
    k.wResultFlags = 1;
    k.dwDmgTotal = (30 << 8) - 100;
    Dmg::DamageApplyDamageToUnit(pGame, t.pAttacker, t.pVictim, 0, &k);
    CHECK(Stat(t.pVictim, UNITSTAT_hitpoints) == 0);
    CHECK((k.wResultFlags & 2) != 0);
}

TEST_CASE("unitgame: damage on a unit of the attacker's own side is refused") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc005);
    REQUIRE(t.Ok());
    SUnit::SetAlignment(t.pVictim, 0, 0);
    const int32_t nHp = Stat(t.pVictim, UNITSTAT_hitpoints);
    D2DamageStrc d = NoDamage();
    d.wResultFlags = 3;
    d.dwDmgTotal = 5 << 8;
    Dmg::DamageApplyDamageToUnit(GetWorld()->pGame, t.pAttacker, t.pVictim, 0, &d);
    // CheckIfCanAttackTarget fails: result bits 1 and 2 cleared, life untouched.
    CHECK(Stat(t.pVictim, UNITSTAT_hitpoints) == nHp);
    CHECK((d.wResultFlags & 3) == 0);
}

TEST_CASE("unitgame: poison, burning, stun and cold hits put their states on the victim") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc006);
    REQUIRE(t.Ok());
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    SetStat(t.pVictim, UNITSTAT_hitpoints, 500 << 8);
    SetStat(t.pVictim, UNITSTAT_maxhp, 500 << 8);
    const int32_t nRegen = Current(t.pVictim, UNITSTAT_hpregen);
    D2DamageStrc d = NoDamage();
    d.wResultFlags = 1;
    d.dwPoisDamage = 20;
    d.dwPoisLength = 50;
    d.dwBurnDmg = 30;
    d.dwBurnLen = 50;
    d.dwStunLen = 10;
    d.dwColdLength = 100;
    Dmg::DamageApplyDamageToUnit(pGame, t.pAttacker, t.pVictim, 0, &d);
    CHECK(HasState(t.pVictim, STATE_poison));
    CHECK(HasState(t.pVictim, STATE_burning));
    CHECK(HasState(t.pVictim, STATE_cold));
    // skeleton1 has a velocity (monstats.txt Velocity 3) and is no boss, so the stun lands.
    CHECK(HasState(t.pVictim, STATE_stunned));
    // The poison and burn stat lists drain life: hpregen -20 and -30 on top of the monster's own.
    CHECK(Current(t.pVictim, UNITSTAT_hpregen) == nRegen - 50);
    // A stronger poison hit extends the list and replaces its drain with -40 (poison does not stack).
    D2DamageStrc e = NoDamage();
    e.wResultFlags = 1;
    e.dwPoisDamage = 40;
    e.dwPoisLength = 80;
    Dmg::DamageApplyDamageToUnit(pGame, t.pAttacker, t.pVictim, 0, &e);
    CHECK(Current(t.pVictim, UNITSTAT_hpregen) == nRegen - 70);
    // A weaker one changes nothing.
    D2DamageStrc w = NoDamage();
    w.wResultFlags = 1;
    w.dwPoisDamage = 5;
    w.dwPoisLength = 10;
    Dmg::DamageApplyDamageToUnit(pGame, t.pAttacker, t.pVictim, 0, &w);
    CHECK(Current(t.pVictim, UNITSTAT_hpregen) == nRegen - 70);
    // Once the lengths run out the states expire through the timers.
    Tick(120);
    D2UnitStrc * pVictim = FindMonster(t.pVictim->nUnitGUID);
    REQUIRE(pVictim != nullptr);
    CHECK_FALSE(HasState(pVictim, STATE_poison));
    CHECK_FALSE(HasState(pVictim, STATE_cold));
}

TEST_CASE("unitgame: a freeze hit freezes a monster that cold slows") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc007);
    REQUIRE(t.Ok());
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    // monstats.txt ColdEffect for skeleton1 is negative (it can be chilled), so it can freeze.
    REQUIRE(Dmg::DamageGetMonsterColdEffect(pGame, t.pVictim) < 0);
    CHECK(Dmg::DamageGetMonsterColdEffect(pGame, nullptr) == -50);
    D2DamageStrc d = NoDamage();
    d.wResultFlags = 1;
    d.dwFrzLength = 60;
    Dmg::DamageApplyDamageToUnit(pGame, t.pAttacker, t.pVictim, 0, &d);
    CHECK(HasState(t.pVictim, STATE_freeze));
    Tick(80);
    D2UnitStrc * pVictim = FindMonster(t.pVictim->nUnitGUID);
    REQUIRE(pVictim != nullptr);
    CHECK_FALSE(HasState(pVictim, STATE_freeze));
}

TEST_CASE("unitgame: the to-hit roll stays within its 5 and 95 percent bounds") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc008);
    REQUIRE(t.Ok());
    // Monster attacker: rating = tohit + 5 * dex. A huge rating against no defense is capped at 95%,
    // no rating against a huge defense floors at 5% (DamageRollAttackHit's clamp).
    SetStat(t.pAttacker, UNITSTAT_level, 10);
    SetStat(t.pVictim, UNITSTAT_level, 10);
    SetStat(t.pAttacker, UNITSTAT_dexterity, 0);
    SetStat(t.pAttacker, UNITSTAT_tohit, 100000);
    SetStat(t.pVictim, UNITSTAT_armorclass, 0);
    int nHits = 0;
    for (int i = 0; i < 2000; i++) {
        nHits += Dmg::DamageRollAttackHit(t.pAttacker, t.pVictim, 0, 0) ? 1 : 0;
    }
    CHECK(nHits > 1800);
    CHECK(nHits < 1980);
    SetStat(t.pAttacker, UNITSTAT_tohit, 0);
    SetStat(t.pVictim, UNITSTAT_armorclass, 100000);
    nHits = 0;
    for (int i = 0; i < 2000; i++) {
        nHits += Dmg::DamageRollAttackHit(t.pAttacker, t.pVictim, 0, 1) ? 1 : 0;
    }
    CHECK(nHits > 40);
    CHECK(nHits < 200);
    CHECK_FALSE(Dmg::DamageRollAttackHit(nullptr, t.pVictim, 0, 0));
    CHECK_FALSE(Dmg::DamageRollAttackHit(t.pAttacker, nullptr, 0, 0));
}

TEST_CASE("unitgame: rolled damage ranges stay inside their bounds and scale by byScale / 128") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc009);
    REQUIRE(t.Ok());
    SetStat(t.pAttacker, UNITSTAT_damagepercent, 0);
    SetStat(t.pAttacker, UNITSTAT_item_mindamage_percent, 0);
    SetStat(t.pAttacker, UNITSTAT_item_maxdamage_percent, 0);
    SetStat(t.pAttacker, UNITSTAT_item_normaldamage, 0);
    for (int i = 0; i < 200; i++) {
        const uint32_t n = Dmg::DamageCalcPhysicalDamage(t.pAttacker, 0, nullptr, 10 << 8, 20 << 8, 0, 0, 0x80);
        CHECK(n >= (10u << 8));
        CHECK(n < (20u << 8));
        const uint32_t h = Dmg::DamageCalcPhysicalDamage(t.pAttacker, 0, nullptr, 10 << 8, 20 << 8, 0, 0, 0x40);
        CHECK(h >= (5u << 8));
        CHECK(h < (10u << 8));
        // +100% doubles both ends; a flat bonus adds to the result.
        const uint32_t b = Dmg::DamageCalcPhysicalDamage(t.pAttacker, 0, nullptr, 10 << 8, 20 << 8, 100, 7, 0x80);
        CHECK(b >= (20u << 8) + 7);
        CHECK(b < (40u << 8) + 7);
        uint32_t nMin = 50;
        uint32_t nMax = 60;
        const uint32_t r = Dmg::DamageRollMinMaxDamageRange(t.pAttacker, &nMin, &nMax);
        CHECK(nMin < 50);
        CHECK(nMax < 60);
        CHECK(r == ((int)nMin >= (int)nMax ? 1u : 0u));
    }
    // A minimum below one point is raised to 1 << 8 and the maximum kept above it.
    const uint32_t z = Dmg::DamageCalcPhysicalDamage(t.pAttacker, 0, nullptr, 0, 0, 0, 0, 0x80);
    CHECK(z >= 256u);
    CHECK(z < 512u);
}

TEST_CASE("unitgame: a queued melee hit is resolved from the combat list and then removed") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc00a, 1);
    REQUIRE(t.Ok());
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    SetStat(t.pVictim, UNITSTAT_hitpoints, 50 << 8);
    SetStat(t.pVictim, UNITSTAT_damageresist, 0);
    D2DamageStrc d = NoDamage();
    // Result bit 1 (hit), hit flag 2 (damage already rolled: no offensive calculation).
    d.wResultFlags = 1;
    d.dwHitFlags = 2;
    d.dwPhysDamage = 12 << 8;
    Dmg::DamageCalcAndApplyDamage(pGame, t.pAttacker, t.pVictim, &d, 0x80);
    // The defensive pass ran: the total is the physical damage, not lethal.
    CHECK(d.dwDmgTotal == 12 << 8);
    CHECK((d.wResultFlags & 2) == 0);
    D2DamageStrc * pEntry = Dmg::DamageFindCombatEntry(t.pAttacker, t.pVictim);
    REQUIRE(pEntry != nullptr);
    CHECK(pEntry->dwDmgTotal == 12 << 8);
    CHECK(Dmg::Unknown1(t.pAttacker, t.pVictim) == 1);
    CHECK(Dmg::DamageFindCombatEntry(t.pVictim, t.pAttacker) == nullptr);
    CHECK(Stat(t.pVictim, UNITSTAT_hitpoints) == 50 << 8);

    Dmg::DamageProcessCombatQueueEntry(pGame, t.pAttacker, t.pVictim, 0);
    CHECK(Dmg::DamageFindCombatEntry(t.pAttacker, t.pVictim) == nullptr);
    CHECK(Stat(t.pVictim, UNITSTAT_hitpoints) == 38 << 8);
}

TEST_CASE("unitgame: a lethal queued hit kills the victim and FreeCombat drops the attacker's entries") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xc00b, 1);
    REQUIRE(t.Ok());
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    SetStat(t.pVictim, UNITSTAT_hitpoints, 5 << 8);
    SetStat(t.pVictim, UNITSTAT_damageresist, 0);
    D2DamageStrc d = NoDamage();
    d.wResultFlags = 1;
    d.dwHitFlags = 2;
    d.dwPhysDamage = 9 << 8;
    Dmg::DamageCalcAndApplyDamage(pGame, t.pAttacker, t.pVictim, &d, 0x80);
    // More damage than life (both rounded down to whole points) marks the queued hit lethal.
    CHECK((d.wResultFlags & 2) != 0);
    Dmg::DamageProcessCombatQueueEntry(pGame, t.pAttacker, t.pVictim, 0);
    CHECK(Stat(t.pVictim, UNITSTAT_hitpoints) == 0);
    // GetHitCalculation kills a monster on the lethal flag.
    CHECK(t.pVictim->eAnimMode.eMonsterMode == eD2MonsterAnimMode_ns::Death);

    // Two entries against two victims; FreeCombat removes every entry of the attacker.
    Pair u(0xc00c, 1);
    REQUIRE(u.Ok());
    D2DamageStrc e = NoDamage();
    e.wResultFlags = 1;
    e.dwHitFlags = 2;
    e.dwPhysDamage = 1 << 8;
    Dmg::DamageCalcAndApplyDamage(pGame, u.pAttacker, u.pVictim, &e, 0x80);
    Dmg::DamageCalcAndApplyDamage(pGame, u.pAttacker, t.pAttacker, &e, 0x80);
    CHECK(Dmg::DamageFindCombatEntry(u.pAttacker, u.pVictim) != nullptr);
    Dmg::DamageRemoveDamageListEntry(pGame, u.pAttacker, u.pVictim);
    CHECK(Dmg::DamageFindCombatEntry(u.pAttacker, u.pVictim) == nullptr);
    CHECK(Dmg::DamageFindCombatEntry(u.pAttacker, t.pAttacker) != nullptr);
    Dmg::FreeCombat(pGame, u.pAttacker);
    CHECK(Dmg::DamageFindCombatEntry(u.pAttacker, t.pAttacker) == nullptr);
}

TEST_CASE("unitgame: the melee hit check needs a hostile target in melee range") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair tNear(0xc00d, 1);
    REQUIRE(tNear.Ok());
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    SetStat(tNear.pAttacker, UNITSTAT_tohit, 100000);
    SetStat(tNear.pVictim, UNITSTAT_armorclass, 0);
    int nHits = 0;
    for (int i = 0; i < 50; i++) {
        const uint16_t w = Dmg::DamageCalcHitCheck(pGame, tNear.pAttacker, tNear.pVictim, 0, 0);
        // A hit (bit 1) on a target that is not uninterruptable also carries the get-hit bit 4.
        if (w & 1) {
            CHECK((w & 4) != 0);
            nHits++;
        }
    }
    CHECK(nHits > 30);
    // Same side: no check at all.
    SUnit::SetAlignment(tNear.pVictim, 0, 0);
    CHECK(Dmg::DamageCalcHitCheck(pGame, tNear.pAttacker, tNear.pVictim, 0, 0) == 0);
    // Twenty subtiles away is out of melee range.
    Pair tFar(0xc00e, 20);
    REQUIRE(tFar.Ok());
    CHECK(Dmg::DamageCalcHitCheck(pGame, tFar.pAttacker, tFar.pVictim, 0, 0) == 0);
    CHECK(Dmg::DamageCalcHitCheck(pGame, nullptr, tFar.pVictim, 0, 0) == 0);
}

TEST_CASE("unitgame: DamageSetUnitToLevel grants the experience.txt row of the target level") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "LevelAma");
    REQUIRE(tP.Ok());
    D2UnitStrc * p = tP.pUnit;
    REQUIRE(Stat(p, UNITSTAT_level) == 1);
    const int32_t nStatPts = Stat(p, UNITSTAT_statpts);
    const int32_t nSkills = Stat(p, UNITSTAT_newskills);
    Dmg::DamageSetUnitToLevel(tP.pGame, p, 10);
    // 0057eb10 passes the target level to ExperienceGetLineLevel, which reads experience.txt row
    // "10" (72144); 72144 is the threshold of level 11 (row "10"), so the player is level 11.
    CHECK((uint32_t)Stat(p, UNITSTAT_experience) == 72144u);
    CHECK(Stat(p, UNITSTAT_level) == 11);
    // PlayerStatsLevelUp: charstats.txt Amazon StatPerLevel 5 per level gained, one skill point each.
    CHECK(Stat(p, UNITSTAT_statpts) == nStatPts + 5 * 10);
    CHECK(Stat(p, UNITSTAT_newskills) == nSkills + 10);
    // nextexp is row "11" (90180); lastexp the gain.
    CHECK((uint32_t)Stat(p, UNITSTAT_nextexp) == 90180u);
    CHECK((uint32_t)Stat(p, UNITSTAT_lastexp) == 72144u);
    // A lower target does nothing.
    Dmg::DamageSetUnitToLevel(tP.pGame, p, 5);
    CHECK(Stat(p, UNITSTAT_level) == 11);
}

TEST_CASE("unitgame: awarded experience stops at the level 99 threshold") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(1, "CapSorc");
    REQUIRE(tP.Ok());
    D2UnitStrc * p = tP.pUnit;
    Dmg::DamageAwardKillExperience(tP.pGame, p, 400);
    CHECK(Stat(p, UNITSTAT_experience) == 400);
    CHECK(Stat(p, UNITSTAT_level) == 1);
    Dmg::DamageAwardKillExperience(tP.pGame, p, 100);
    // experience.txt row "1": 500 reaches level 2.
    CHECK(Stat(p, UNITSTAT_level) == 2);
    // experience.txt row "98", 3520485254, is the most a character holds.
    SetStat(p, UNITSTAT_experience, (int32_t)(3520485254u - 10));
    Dmg::DamageAwardKillExperience(tP.pGame, p, 1000);
    CHECK((uint32_t)Stat(p, UNITSTAT_experience) == 3520485254u);
    CHECK(Stat(p, UNITSTAT_lastexp) == 10);
}

TEST_CASE("unitgame: a solo kill gives the victim's experience at an equal level") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(2, "SoloNecro");
    REQUIRE(tP.Ok());
    UnitScope tScope;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tP.pUnit);
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(tP.pUnit);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(tP.pUnit);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(tP.pGame, pRoom, kSkeleton, nX + 3, nY, 1);
    REQUIRE(pMon != nullptr);
    SetStat(pMon, UNITSTAT_level, 1);
    SetStat(pMon, UNITSTAT_experience, 300);
    REQUIRE(D2Game::UNIT::SUnit::GetPartyId(tP.pUnit) == 0xffff);
    Dmg::KillExperience(tP.pGame, tP.pUnit, pMon);
    // Equal levels: no level penalty (0x100 of 0x100), experience.txt ExpRatio 1024 of 1024 at
    // level 1, no +experience stat: the victim's 300.
    CHECK(Stat(tP.pUnit, UNITSTAT_experience) == 300);
    // No experience stat, nothing; a victim's experience is never given to a monster killer.
    SetStat(pMon, UNITSTAT_experience, 0);
    Dmg::KillExperience(tP.pGame, tP.pUnit, pMon);
    CHECK(Stat(tP.pUnit, UNITSTAT_experience) == 300);
    tScope.FreeAdded();
}

TEST_CASE("unitgame: a party kill shares 1 + 89/256 per extra member by level") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(3, "PartyPal");
    REQUIRE(tA.Ok());
    TestPlayer tB(4, "PartyBarb", tA);
    REQUIRE(tB.Ok());
    ::SGAMEDATA * pGame = tA.pGame;
    namespace Party = D2Game::UNIT::Party;
    const int16_t nParty = Party::CreateParty(pGame);
    CHECK(Party::AddUnitToParty(pGame, nParty, tA.pUnit) == 1);
    CHECK(Party::AddUnitToParty(pGame, nParty, tB.pUnit) == 1);
    // Adding a member twice is accepted and changes nothing.
    CHECK(Party::AddUnitToParty(pGame, nParty, tB.pUnit) == 1);
    REQUIRE(Party::GetPartyIdFromUnit(pGame, tA.pUnit) == nParty);
    CHECK(Party::GetPartyIdFromUnit(pGame, tB.pUnit) == nParty);
    CHECK(Party::CountPartyControlSubSize(pGame, nParty) == 2);
    CHECK(Party::GetPartiedUnitsLevelSum(pGame, tA.pUnit) == 2);
    CHECK(Party::GetLivingPartyMemberCountInSameLevel(pGame, tA.pUnit) == 2);
    {
        UnitScope tScope;
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tA.pUnit);
        const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(tA.pUnit);
        const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(tA.pUnit);
        D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(pGame, pRoom, kSkeleton, nX + 2, nY, 1);
        REQUIRE(pMon != nullptr);
        SetStat(pMon, UNITSTAT_level, 1);
        SetStat(pMon, UNITSTAT_experience, 1000);
        Dmg::KillExperience(pGame, tA.pUnit, pMon);
        // sPartyShareExperience: 1000 + 89 * 1000 * 1 / 256 = 1347, each level-1 member gets
        // 1 * 1347 / 2 = 673 (the float share truncated).
        CHECK(Stat(tA.pUnit, UNITSTAT_experience) == 673);
        CHECK(Stat(tB.pUnit, UNITSTAT_experience) == 673);
    }
    Party::RemoveUnitFromParty(pGame, tB.pUnit);
    CHECK(Party::GetPartyIdFromUnit(pGame, tB.pUnit) == -1);
    Party::RemoveUnitFromParty(pGame, tA.pUnit);
    CHECK(Party::GetPartyIdFromUnit(pGame, tA.pUnit) == -1);
}

TEST_CASE("unitgame: a player's kill awards experience and starts the monster's death") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(5, "KillDruid");
    REQUIRE(tP.Ok());
    UnitScope tScope;
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tP.pUnit);
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(tP.pUnit);
    const int nY = D2Common::Units::GetYPosFromDynamicPathUnit(tP.pUnit);
    D2UnitStrc * pMon = D2Game::Monsters::Spawn::SpawnMonster(tP.pGame, pRoom, kSkeleton, nX + 2, nY + 1, 1);
    REQUIRE(pMon != nullptr);
    SetStat(pMon, UNITSTAT_level, 1);
    SetStat(pMon, UNITSTAT_experience, 77);
    Dmg::KillMonster(tP.pGame, pMon, tP.pUnit, 1);
    CHECK(pMon->eAnimMode.eMonsterMode == eD2MonsterAnimMode_ns::Death);
    CHECK(Stat(tP.pUnit, UNITSTAT_experience) == 77);
    tScope.FreeAdded();
}
