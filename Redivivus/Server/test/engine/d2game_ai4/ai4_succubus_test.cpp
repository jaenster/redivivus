// Redivivus' own code, not recovered from any Blizzard binary.
//
// The succubus and the succubus witch (ThinkSuccubus 0x0029e7b6 mac, ThinkSuccubusWitch 0x0029e971
// mac): the curse block by distance, the target's life and life against mana, the engaged melee
// roll, the ranged bolt and the walk, each branch reached with the seed rolls predicted.
#include "Redivivus/Server/test/engine/d2game_ai4/ai4_world.h"

using namespace d2game_ai4;

namespace {

namespace AI = D2Game::Monster::AI;

// monstats.txt rows: succubus1 (AI Succubus: Skill3 Defense Curse, Skill4 Blood Mana, Skill5
// SuccubusBolt, Sk3mode/Sk4mode S2) and succubuswitch1 (AI SuccubusWitch: Skill1 Amplify Damage,
// Skill2 Weaken, Skill3 Defense Curse, Skill4 Blood Mana, all S2, Skill5 SuccubusBolt).
constexpr int kSuccubus = 469;
constexpr int kWitch = 474;

// The skill and mode a cast left, or -1 when the monster cast nothing.
struct Cast {
    int32_t nSkill;
    uint32_t nMode;
};

Cast After(D2UnitStrc * pMon) {
    Cast t;
    t.nSkill = Mode(pMon) >= kModeAttack1 && Mode(pMon) <= kModeSkill4 ? CastSkill(pMon) : -1;
    t.nMode = Mode(pMon);
    return t;
}

void Reset(::SGAMEDATA * pGame, D2UnitStrc * pMon, uint32_t nSeed) {
    ToNeutral(pGame, pMon);
    D2Common::Units::SetCurrentSkill(pMon, nullptr);
    SetSeed(pMon, nSeed);
}

}  // namespace

TEST_CASE("ai4 succubus: in range it curses a player whose life beats its mana, else drains its mana") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4suc1");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kSuccubus, 4, 0, 0x4401);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    REQUIRE(Skill(pMon, 1) <= 0);
    REQUIRE(Skill(pMon, 2) <= 0);
    REQUIRE(Skill(pMon, 3) > 0);
    REQUIRE(Skill(pMon, 4) > 0);
    const int nDist = Aip(pMon, pGame, 4) - 1;
    int nCasts = 0;
    for (uint32_t nSeed = 1; nSeed <= 24; nSeed++) {
        CAPTURE(nSeed);
        Reset(pGame, pMon, nSeed);
        // Distance under aip4 and roll % 100 < aip3: Skill1 and Skill2 are empty, so Skill3 when the
        // target's max life is above its max mana (the field player has 200000 life).
        const uint32_t r0 = Roll(pMon, 0, 100);
        Think(&AI::ThinkSuccubus, pGame, pMon, f.Player(), nDist, 0);
        if ((int)r0 < Aip(pMon, pGame, 3)) {
            const Cast t = After(pMon);
            CHECK(t.nSkill == Skill(pMon, 3));
            CHECK(t.nMode == SkMode(pMon, 3));
            nCasts++;
        } else {
            CHECK(CastSkill(pMon) != Skill(pMon, 3));
        }
    }
    CHECK(nCasts > 0);
    // With more mana than life the player gets Skill4 (Blood Mana: players only).
    const int32_t nMana = Stat(f.Player(), UNITSTAT_maxmana);
    D2Common::Stats::StatsEx::SetUnitStat(f.Player(), UNITSTAT_maxmana, kSturdyHp * 2, 0);
    for (uint32_t nSeed = 1; nSeed <= 24; nSeed++) {
        Reset(pGame, pMon, nSeed);
        if ((int)Roll(pMon, 0, 100) >= Aip(pMon, pGame, 3)) {
            continue;
        }
        Think(&AI::ThinkSuccubus, pGame, pMon, f.Player(), nDist, 0);
        const Cast t = After(pMon);
        CHECK(t.nSkill == Skill(pMon, 4));
        CHECK(t.nMode == SkMode(pMon, 4));
        break;
    }
    D2Common::Stats::StatsEx::SetUnitStat(f.Player(), UNITSTAT_maxmana, nMana, 0);
    f.Free(pMon);
}

TEST_CASE("ai4 succubus: engaged out of curse range it strikes on aip1, else waits aip5 frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4suc2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kSuccubus, 4, 1, 0x4402);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    // At aip4 or more the curse block draws no roll; engaged: roll % 100 < aip1 Attack1, else
    // PlanNextAiMove(aip5).
    const int nDist = Aip(pMon, pGame, 4);
    int nHits = 0;
    int nWaits = 0;
    for (uint32_t nSeed = 1; nSeed <= 40; nSeed++) {
        CAPTURE(nSeed);
        Reset(pGame, pMon, nSeed);
        const uint32_t r0 = Roll(pMon, 0, 100);
        Think(&AI::ThinkSuccubus, pGame, pMon, f.Player(), nDist, 1);
        if ((int)r0 < Aip(pMon, pGame, 1)) {
            CHECK(Mode(pMon) == kModeAttack1);
            nHits++;
        } else {
            CHECK(Mode(pMon) == kModeNeutral);
            CHECK(ThinkIn(pGame, pMon) == Aip(pMon, pGame, 5));
            nWaits++;
        }
    }
    CHECK(nHits > 0);
    CHECK(nWaits > 0);
    f.Free(pMon);
}

TEST_CASE("ai4 succubus: out of combat it bolts, walks up or waits aip6 frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4suc3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kSuccubus, 8, 0, 0x4403);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    REQUIRE(Skill(pMon, 5) > 0);
    const int nDist = Aip(pMon, pGame, 4);
    int nBolts = 0;
    int nWalks = 0;
    int nWaits = 0;
    for (uint32_t nSeed = 1; nSeed <= 60; nSeed++) {
        CAPTURE(nSeed);
        Reset(pGame, pMon, nSeed);
        Think(&AI::ThinkSuccubus, pGame, pMon, f.Player(), nDist, 0);
        // Skill5 with aip8 > 0 and a target found: roll % 100 < aip8 casts it (Sk5mode); otherwise
        // roll % 100 < aip2 walks to the target, else PlanNextAiMove(aip6).
        const Cast t = After(pMon);
        if (t.nSkill == Skill(pMon, 5)) {
            CHECK(t.nMode == SkMode(pMon, 5));
            nBolts++;
        } else if (t.nMode == kModeWalk) {
            nWalks++;
        } else {
            CHECK(t.nMode == kModeNeutral);
            CHECK(ThinkIn(pGame, pMon) == Aip(pMon, pGame, 6));
            nWaits++;
        }
    }
    if (Aip(pMon, pGame, 8) > 0) {
        CHECK(nBolts > 0);
    }
    CHECK(nWalks > 0);
    CHECK(nWaits > 0);
    f.Free(pMon);
}

TEST_CASE("ai4 succubus witch: the curse goes by target life, own life and the target's mana") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4wit1");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kWitch, 4, -1, 0x4404);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    // aip3 is the curse chance; normal difficulty has 0 for succubuswitch1, so the row is edited to
    // 100 (every roll % 100 passes) for the curse block.
    EngineTest::TxtRowScope<D2MonStatsTxt> tRow(EngineTest::MonStatsRow(kWitch));
    REQUIRE(tRow.Ok());
    tRow.Row()->aip[2][pGame->nDifficulty] = 100;
    tRow.Row()->aip[3][pGame->nDifficulty] = 20;
    const int nDist = 10;
    // Target life % >= aip7: Skill1 (Amplify Damage).
    tRow.Row()->aip[6][pGame->nDifficulty] = 50;
    Reset(pGame, pMon, 5);
    Think(&AI::ThinkSuccubusWitch, pGame, pMon, f.Player(), nDist, 0);
    CHECK(After(pMon).nSkill == Skill(pMon, 1));
    CHECK(After(pMon).nMode == SkMode(pMon, 1));
    // Target under aip7 and own life % <= aip8: Skill2 (Weaken).
    tRow.Row()->aip[6][pGame->nDifficulty] = 101;
    tRow.Row()->aip[7][pGame->nDifficulty] = 100;
    Reset(pGame, pMon, 6);
    Think(&AI::ThinkSuccubusWitch, pGame, pMon, f.Player(), nDist, 0);
    CHECK(After(pMon).nSkill == Skill(pMon, 2));
    // Own life above aip8: Skill3 when the target's max life is above its max mana.
    tRow.Row()->aip[7][pGame->nDifficulty] = 0;
    Reset(pGame, pMon, 7);
    Think(&AI::ThinkSuccubusWitch, pGame, pMon, f.Player(), nDist, 0);
    CHECK(After(pMon).nSkill == Skill(pMon, 3));
    // More mana than life: Skill4 (Blood Mana) on the player.
    const int32_t nMana = Stat(f.Player(), UNITSTAT_maxmana);
    D2Common::Stats::StatsEx::SetUnitStat(f.Player(), UNITSTAT_maxmana, kSturdyHp * 2, 0);
    Reset(pGame, pMon, 8);
    Think(&AI::ThinkSuccubusWitch, pGame, pMon, f.Player(), nDist, 0);
    CHECK(After(pMon).nSkill == Skill(pMon, 4));
    D2Common::Stats::StatsEx::SetUnitStat(f.Player(), UNITSTAT_maxmana, nMana, 0);
    // Beyond aip4 no curse: engaged, the walk-in roll (< aip3, now 100) runs WalkTowardsUnitOffset.
    Reset(pGame, pMon, 9);
    Think(&AI::ThinkSuccubusWitch, pGame, pMon, f.Player(), 30, 1);
    CHECK(CastSkill(pMon) != Skill(pMon, 1));
    f.Free(pMon);
}

TEST_CASE("ai4 succubus witch: engaged with the walk roll failing it strikes on aip1, else waits") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4wit2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kWitch, 3, 1, 0x4405);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    // Normal difficulty aip3 is 0: the curse block is skipped after its roll (roll % 100 < 0 never),
    // the engaged walk roll fails too; then roll % 100 < aip1 Attack1, else PlanNextAiMove(aip6).
    REQUIRE(Aip(pMon, pGame, 3) == 0);
    int nHits = 0;
    int nWaits = 0;
    for (uint32_t nSeed = 1; nSeed <= 40; nSeed++) {
        CAPTURE(nSeed);
        Reset(pGame, pMon, nSeed);
        const bool bCurseRoll = 5 < Aip(pMon, pGame, 4);
        const uint32_t r = Roll(pMon, bCurseRoll ? 2 : 1, 100);
        Think(&AI::ThinkSuccubusWitch, pGame, pMon, f.Player(), 5, 1);
        if ((int)r < Aip(pMon, pGame, 1)) {
            CHECK(Mode(pMon) == kModeAttack1);
            nHits++;
        } else {
            CHECK(ThinkIn(pGame, pMon) == Aip(pMon, pGame, 6));
            nWaits++;
        }
    }
    CHECK(nHits > 0);
    CHECK(nWaits > 0);
    f.Free(pMon);
}

TEST_CASE("ai4 succubus witch: out of combat it bolts, walks up or waits aip6 frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4wit3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kWitch, 8, -1, 0x4406);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    int nOther = 0;
    int nWaits = 0;
    for (uint32_t nSeed = 1; nSeed <= 60; nSeed++) {
        CAPTURE(nSeed);
        Reset(pGame, pMon, nSeed);
        Think(&AI::ThinkSuccubusWitch, pGame, pMon, f.Player(), 25, 0);
        // Skill5 (bolt) on roll < aip5 and roll < aip8, a walk on roll < aip2, else an approach
        // (SetCombatStateAndApproachTarget) on roll < 0x32 or PlanNextAiMove(aip6).
        const Cast t = After(pMon);
        if (t.nSkill == Skill(pMon, 5)) {
            CHECK(t.nMode == SkMode(pMon, 5));
            nOther++;
        } else if (t.nMode != kModeNeutral) {
            CHECK(t.nMode == kModeWalk);
            nOther++;
        } else {
            CHECK(ThinkIn(pGame, pMon) == Aip(pMon, pGame, 6));
            nWaits++;
        }
    }
    CHECK(nOther > 0);
    CHECK(nWaits > 0);
    f.Free(pMon);
}
