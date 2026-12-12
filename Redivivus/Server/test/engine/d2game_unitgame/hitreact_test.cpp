// Redivivus' own code, not recovered from any Blizzard binary.
//
// What a monster does once a hit is resolved (D2Game Unit/SUnitDmg GetHitCalculation), the passive
// block, dodge, avoid and evade rolls, a monster's life leech, and the attack-rating modifiers that
// ignore or cut the target's defense.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

using namespace d2game_units;

namespace unitgame_hitreact {

namespace Dmg = D2Game::UNIT::SUnitDmg;
namespace SUnit = D2Game::UNIT::SUnit;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;

void SetStat(D2UnitStrc * p, eD2UnitStat e, int32_t n) {
    D2Common::Stats::StatsEx::SetUnitStat(p, e, n, 0);
}

int Mode(D2UnitStrc * p) {
    return (int)p->eAnimMode.eMonsterMode;
}

// monstats2.txt flag bits GetSomeMonsterStatFlag reads (MonsterTbls.h): 3 = mGH (has a get-hit mode),
// 6 = mBL (block mode), 13 = mKB (knockback mode).
bool HasFlag(int nClass, uint32_t nBit) {
    return D2Common::DATATBLS::MonsterTbls::GetSomeMonsterStatFlag(nClass, nBit) != 0;
}

struct Pair {
    UnitScope tScope;
    D2UnitStrc * pAttacker = nullptr;
    D2UnitStrc * pVictim = nullptr;
    explicit Pair(uint32_t nSeed) {
        World * w = GetWorld();
        ResetSeed(nSeed);
        pAttacker = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, 1);
        pVictim = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX + 2, w->nY, 1);
        if (pVictim) {
            SUnit::SetAlignment(pVictim, 2, 0);
        }
    }
    bool Ok() const { return pAttacker && pVictim; }
};

D2DamageStrc Hit(uint16_t wFlags, int32_t nTotal) {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    t.wResultFlags = wFlags;
    t.dwDmgTotal = nTotal;
    t.dwPhysDamage = nTotal;
    t.dwHitClass = 1;
    return t;
}

}  // namespace unitgame_hitreact

using namespace unitgame_hitreact;

TEST_CASE("unitgame: a heavy hit puts a monster with a get-hit mode into GetHit") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xd001);
    REQUIRE(t.Ok());
    REQUIRE(Mode(t.pVictim) != eD2MonsterAnimMode_ns::GetHit);
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(t.pVictim);
    // Hit class 1 (physical) divides max life by 16; a hit of a whole max life is past every roll in
    // DamageShouldSkipHitRecovery, so only the monstats2 get-hit flag decides.
    D2DamageStrc d = Hit(1 | 4, nMax);
    Dmg::GetHitCalculation(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
    if (HasFlag(kSkeleton, 3)) {
        CHECK(Mode(t.pVictim) == eD2MonsterAnimMode_ns::GetHit);
    } else {
        CHECK(Mode(t.pVictim) != eD2MonsterAnimMode_ns::GetHit);
    }
}

TEST_CASE("unitgame: a light hit flags the life bar without a get-hit") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xd002);
    REQUIRE(t.Ok());
    const int nMode = Mode(t.pVictim);
    // Under one point (0x100) of damage never interrupts (DamageShouldSkipHitRecovery).
    D2DamageStrc d = Hit(1 | 4, 0x80);
    t.pVictim->eUnitFlags &= ~UNITFLAG_UPGRLIFENHITCLASS;
    Dmg::GetHitCalculation(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
    CHECK(Mode(t.pVictim) == nMode);
    CHECK((t.pVictim->eUnitFlags & UNITFLAG_UPGRLIFENHITCLASS) != 0);
}

TEST_CASE("unitgame: knockback and block results follow the monster's monstats2 modes") {
    UNITS_TEST_REQUIRE_WORLD();
    {
        Pair t(0xd003);
        REQUIRE(t.Ok());
        const int32_t nMax = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(t.pVictim);
        D2DamageStrc d = Hit(1 | 8, nMax);
        Dmg::GetHitCalculation(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
        if (HasFlag(kSkeleton, 13)) {
            CHECK(Mode(t.pVictim) == eD2MonsterAnimMode_ns::Knockback);
        } else {
            // Without a knockback mode the result becomes a plain hit (flag 8 cleared, 4 set).
            CHECK((d.wResultFlags & 8) == 0);
            CHECK((d.wResultFlags & 4) != 0);
        }
    }
    {
        Pair t(0xd004);
        REQUIRE(t.Ok());
        D2DamageStrc d = Hit(0x10, 0);
        Dmg::GetHitCalculation(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
        if (HasFlag(kSkeleton, 6)) {
            CHECK(Mode(t.pVictim) == eD2MonsterAnimMode_ns::Block);
        } else {
            CHECK(Mode(t.pVictim) != eD2MonsterAnimMode_ns::Block);
        }
    }
}

TEST_CASE("unitgame: a lethal result kills the monster and an uninterruptable one only delays it") {
    UNITS_TEST_REQUIRE_WORLD();
    {
        Pair t(0xd005);
        REQUIRE(t.Ok());
        D2DamageStrc d = Hit(1 | 2, 0x100);
        Dmg::GetHitCalculation(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
        CHECK(Mode(t.pVictim) == eD2MonsterAnimMode_ns::Death);
    }
    {
        Pair t(0xd006);
        REQUIRE(t.Ok());
        D2Common::DATATBLS::ItemStats::SetState(t.pVictim, STATE_uninterruptable, 1);
        D2DamageStrc d = Hit(1 | 2, 0x100);
        Dmg::GetHitCalculation(GetWorld()->pGame, t.pAttacker, t.pVictim, &d);
        CHECK(Mode(t.pVictim) != eD2MonsterAnimMode_ns::Death);
        CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(t.pVictim, STATE_death_delay) != 0);
        D2Common::DATATBLS::ItemStats::SetState(t.pVictim, STATE_uninterruptable, 0);
        D2Common::DATATBLS::ItemStats::SetState(t.pVictim, STATE_death_delay, 0);
    }
}

TEST_CASE("unitgame: a monster's passive dodge, avoid and evade answer with their result codes") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xd007);
    REQUIRE(t.Ok());
    ::SGAMEDATA * pGame = GetWorld()->pGame;
    // No passive stats: nothing avoided (bRollBlock 0 skips the block roll).
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, t.pAttacker, t.pVictim, 0, 0) == 0u);
    // sDamageCheckDefenseEvasion: a standing monster dodges melee (4) and avoids missiles (2) on a
    // 100% roll; moving (walk/run) it evades (8) instead.
    SetStat(t.pVictim, UNITSTAT_passive_dodge, 100);
    SetStat(t.pVictim, UNITSTAT_passive_avoid, 100);
    SetStat(t.pVictim, UNITSTAT_passive_evade, 100);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, t.pAttacker, t.pVictim, 0, 0) == 4u);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, t.pAttacker, t.pVictim, 1, 0) == 2u);
    D2Common::Units::ChangeAnimMode(t.pVictim, eD2MonsterAnimMode_ns::Walk);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, t.pAttacker, t.pVictim, 0, 0) == 8u);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, t.pAttacker, t.pVictim, 1, 0) == 8u);
    SetStat(t.pVictim, UNITSTAT_passive_evade, 0);
    CHECK(Dmg::DamageCheckBlockAndEvasion(pGame, t.pAttacker, t.pVictim, 0, 0) == 0u);

    // With the block roll: blocks (1) at about the unit's block rate.
    D2Common::Units::ChangeAnimMode(t.pVictim, eD2MonsterAnimMode_ns::Neutral);
    SetStat(t.pVictim, UNITSTAT_passive_dodge, 0);
    SetStat(t.pVictim, UNITSTAT_passive_avoid, 0);
    const int nRate = D2Common::Units::GetBlockRate(t.pVictim, pGame->bExpansion);
    int nBlocks = 0;
    for (int i = 0; i < 1000; i++) {
        nBlocks += Dmg::DamageCheckBlockAndEvasion(pGame, t.pAttacker, t.pVictim, 0, 1) == 1u ? 1 : 0;
    }
    if (nRate <= 0) {
        CHECK(nBlocks == 0);
    } else {
        CHECK(nBlocks > nRate * 10 - 80);
        CHECK(nBlocks < nRate * 10 + 80);
    }
}

TEST_CASE("unitgame: a monster's life leech heals it by the leech, scaled by the victim's drain") {
    UNITS_TEST_REQUIRE_WORLD();
    Pair t(0xd008);
    REQUIRE(t.Ok());
    D2MonStatsTxt * pTxt = MonStats(kSkeleton);
    REQUIRE(pTxt != nullptr);
    const int nDrain = pTxt->aDrain[0];
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxLifeFromUnit(t.pAttacker);
    REQUIRE(nMax > 0x400);
    SetStat(t.pAttacker, UNITSTAT_hitpoints, 0x100);
    SetStat(t.pVictim, UNITSTAT_hitpoints, 50 << 8);
    D2DamageStrc d;
    memset(&d, 0, sizeof(d));
    d.wResultFlags = 1;
    d.dwPhysDamage = 0x300;
    d.dwDmgTotal = 0x300;
    d.dwLifeLeech = 0x200;
    Dmg::DamageApplyDamageToUnit(GetWorld()->pGame, t.pAttacker, t.pVictim, 0, &d);
    // sDamageApplyLifeAndManaLeech, non-player non-merc attacker: min(leech, physical) = 0x200, times
    // monstats Drain (normal) percent unless it is 100, capped by the missing life.
    int nExpected = 0;
    if (nDrain > 0) {
        nExpected = nDrain == 100 ? 0x200 : 0x200 * nDrain / 100;
        if (nExpected > nMax - 0x100) {
            nExpected = nMax - 0x100;
        }
    }
    CHECK(Stat(t.pAttacker, UNITSTAT_hitpoints) == 0x100 + nExpected);
    CHECK(Stat(t.pVictim, UNITSTAT_hitpoints) == (50 << 8) - 0x300);
}

TEST_CASE("unitgame: ignore-target-defense makes a player's hit near certain against a monster") {
    UNITS_TEST_REQUIRE_WORLD();
    TestPlayer tP(4, "PierceBarb");
    REQUIRE(tP.Ok());
    Pair t(0xd009);
    REQUIRE(t.Ok());
    D2UnitStrc * p = tP.pUnit;
    SetStat(t.pVictim, UNITSTAT_level, 1);
    SetStat(t.pVictim, UNITSTAT_armorclass, 50000);
    auto Rate = [&]() {
        int n = 0;
        for (int i = 0; i < 1000; i++) {
            n += Dmg::DamageRollAttackHit(p, t.pVictim, 0, 1) ? 1 : 0;
        }
        return n;
    };
    // A level-1 character's rating against 50000 defense floors at 5%.
    CHECK(Rate() < 100);
    // item_ignoretargetac zeroes the defense of a normal (not boss, unique or merc) monster:
    // 100 * AR / (AR + 0) = 100%, then x2 * 1 / (1 + 1) = 100, capped at 95%.
    SetStat(p, UNITSTAT_item_ignoretargetac, 1);
    CHECK(Rate() > 900);
    SetStat(p, UNITSTAT_item_ignoretargetac, 0);
    // fractionaltargetac 100 removes the whole defense of a normal monster too.
    SetStat(p, UNITSTAT_item_fractionaltargetac, 100);
    CHECK(Rate() > 900);
    SetStat(p, UNITSTAT_item_fractionaltargetac, 0);
    // +to-hit against undead (the skeleton is undead) adds to the rating: a huge bonus wins.
    SetStat(p, UNITSTAT_item_undead_tohit, 10000000);
    CHECK(Rate() > 900);
    SetStat(p, UNITSTAT_item_undead_tohit, 0);
    // +to-hit against demons does nothing for an undead target.
    SetStat(p, UNITSTAT_item_demon_tohit, 10000000);
    CHECK(Rate() < 100);
    SetStat(p, UNITSTAT_item_demon_tohit, 0);
}
