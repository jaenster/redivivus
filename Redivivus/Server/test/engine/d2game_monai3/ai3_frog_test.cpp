// Redivivus' own code, not recovered from any Blizzard binary.
//
// The swamp dweller and elemental beast thinks (Monster/Ai AI.cpp ThinkFrogDemon 0x005f8260,
// ThinkSecondaryFrogDemon 0x005f81d0, ThinkElementalBeast 0x005f6b70), called directly on monsters
// beside a player in the Cold Plains with the target, distance and engagement each branch needs.
#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/Path/DynamicPath.h"

using namespace d2game_monai3;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

// monstats.txt: 247 frogdemon1 (AI FrogDemon, Skill1 Submerge, Skill2 Emerge in S1), 230 firebeast
// (AI ElementalBeast).
constexpr int kFrog = 247;
constexpr int kFireBeast = 230;
// monstats.txt 19 fallen1.
constexpr int kHost = 19;

constexpr uint32_t kTargetFlags = UNITFLAG_ISVALIDTARGET | UNITFLAG_CANBEATTACKED | UNITFLAG_TARGETABLE;

int32_t Pattern(D2UnitStrc * p) {
    return D2Common::PATH::DynamicPath::GetUnitCollisionPattern(p);
}

}  // namespace

TEST_CASE("ai3 frog: far off, state 0 submerges and clears its collision; then emerges near") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3frog1");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = SpawnRaw(f, kFrog, 4, 0, 0x5101);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    REQUIRE(Aip(pMon, f.Game(), 8) > 3);
    pAi->nArgs[2] = 0;
    // State 0, distance > 12 with Skill1: cast it, nArgs[2] = 1, then ClearCollisionAndResetPath
    // (0x005f2eb0): targetable flags off, collision pattern 5, RestartAiThink(0xc) last.
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 13, 0);
    CHECK(V(pAi->nArgs[2]) == 1);
    CHECK((V(pMon->eUnitFlags) & kTargetFlags) == 0);
    CHECK(Pattern(pMon) == 5);
    CHECK(ThinkIn(f.Game(), pMon) == 12);
    // State 1, closer than aip8: ShrinkCollisionSize (0x005f2fc0) relocates the pattern-5 unit, sets
    // the flags and pattern 1, and Skill2 (Emerge, mode S1) is cast; nArgs[2] = 2.
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 2, 0);
    CHECK(V(pAi->nArgs[2]) == 2);
    CHECK((V(pMon->eUnitFlags) & kTargetFlags) == kTargetFlags);
    CHECK(Pattern(pMon) == 1);
    CHECK(Mode(pMon) == kModeSkill1);
    f.Free(pMon);
}

TEST_CASE("ai3 frog: state 1 out of reach waits 24 frames and counts the wait in nArgs[1]") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3frog2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = SpawnRaw(f, kFrog, 5, 0, 0x5102);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[1] = 3;
    pAi->nArgs[2] = 1;
    // Distance 25: neither aip8 nor the < 0x14 second chance; ClearCollisionAndResetPath, then
    // RestartAiThink(0x18), nArgs[1] + 1, nArgs[2] stays 1.
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 25, 0);
    CHECK(V(pAi->nArgs[1]) == 4);
    CHECK(V(pAi->nArgs[2]) == 1);
    CHECK(ThinkIn(f.Game(), pMon) == 24);
    CHECK(Pattern(pMon) == 5);
    // Distance 19 (< 0x14, >= aip8) after more than 64 waits (nArgs[1] >= 0x41): emerges anyway.
    pAi->nArgs[1] = 0x41;
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 19, 0);
    CHECK(V(pAi->nArgs[2]) == 2);
    CHECK(Pattern(pMon) == 1);
    // At 64 waits exactly it does not.
    pAi->nArgs[2] = 0;
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 13, 0);
    REQUIRE(V(pAi->nArgs[2]) == 1);
    pAi->nArgs[1] = 0x40;
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 19, 0);
    CHECK(V(pAi->nArgs[2]) == 1);
    CHECK(V(pAi->nArgs[1]) == 0x41);
    f.Free(pMon);
}

TEST_CASE("ai3 frog: state 0 near a surfaced frog stands, near a submerged one emerges") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3frog3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = SpawnRaw(f, kFrog, 4, 2, 0x5103);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    REQUIRE(Pattern(pMon) == 1);
    pAi->nArgs[2] = 0;
    // Pattern 1: ShrinkCollisionSize returns 0, its tile has no PLAYER_COLLISION_WW so nArgs[2] = 2,
    // and PlanNextAiMove(0xc) puts it in neutral with the think 12 frames out.
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 4, 0);
    CHECK(V(pAi->nArgs[2]) == 2);
    CHECK(Mode(pMon) == kModeNeutral);
    CHECK(ThinkIn(f.Game(), pMon) == 12);
    // Submerged (pattern 5) the shrink succeeds and state 0 casts Emerge directly.
    AI::ClearCollisionAndResetPath(f.Game(), pMon);
    REQUIRE(Pattern(pMon) == 5);
    pAi->nArgs[2] = 0;
    Think(&AI::ThinkFrogDemon, f.Game(), pMon, f.Player(), 4, 0);
    CHECK(V(pAi->nArgs[2]) == 2);
    CHECK(Pattern(pMon) == 1);
    CHECK(Mode(pMon) == kModeSkill1);
    f.Free(pMon);
}

TEST_CASE("ai3 frog: surfaced, the engaged and the open-field picks follow aip1 to aip7") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3frog4");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = SpawnRaw(f, kFrog, 1, 0, 0x5104);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    // No target: RestartAiThink(0x20).
    pAi->nArgs[2] = 2;
    Think(&AI::ThinkFrogDemon, pGame, pMon, nullptr, 0, 0);
    CHECK(ThinkIn(pGame, pMon) == 32);
    int nSeen[4] = {0, 0, 0, 0};
    for (uint32_t nSeed = 1; nSeed <= 40; nSeed++) {
        CAPTURE(nSeed);
        ToNeutral(pGame, pMon);
        pAi->nArgs[2] = 2;
        SetSeed(pMon, nSeed);
        // Engaged: roll < aip2 Attack2, next roll < aip1 Attack1, next < aip3 approach, else
        // RestartAiThink(aip7).
        const uint32_t r0 = Roll(pMon, 0, 100), r1 = Roll(pMon, 1, 100), r2 = Roll(pMon, 2, 100);
        Think(&AI::ThinkFrogDemon, pGame, pMon, f.Player(), 1, 1);
        if ((int)r0 < Aip(pMon, pGame, 2)) {
            CHECK(Mode(pMon) == kModeAttack2);
            nSeen[0]++;
        } else if ((int)r1 < Aip(pMon, pGame, 1)) {
            CHECK(Mode(pMon) == kModeAttack1);
            nSeen[1]++;
        } else if ((int)r2 < Aip(pMon, pGame, 3)) {
            CHECK(Mode(pMon) != kModeAttack1);
            CHECK(Mode(pMon) != kModeAttack2);
            nSeen[2]++;
        } else {
            CHECK(Mode(pMon) == kModeNeutral);
            CHECK(ThinkIn(pGame, pMon) == Aip(pMon, pGame, 7));
            nSeen[3]++;
        }
    }
    CHECK(nSeen[0] > 0);
    CHECK(nSeen[1] > 0);
    // Not engaged, nearer than aip6: roll < aip5 Attack2, next < aip4 approach, else RestartAiThink(aip7).
    int nNear[3] = {0, 0, 0};
    for (uint32_t nSeed = 41; nSeed <= 80; nSeed++) {
        CAPTURE(nSeed);
        ToNeutral(pGame, pMon);
        pAi->nArgs[2] = 2;
        SetSeed(pMon, nSeed);
        const uint32_t r0 = Roll(pMon, 0, 100), r1 = Roll(pMon, 1, 100);
        Think(&AI::ThinkFrogDemon, pGame, pMon, f.Player(), Aip(pMon, pGame, 6) - 1, 0);
        if ((int)r0 < Aip(pMon, pGame, 5)) {
            CHECK(Mode(pMon) == kModeAttack2);
            nNear[0]++;
        } else if ((int)r1 < Aip(pMon, pGame, 4)) {
            CHECK(Mode(pMon) != kModeAttack2);
            nNear[1]++;
        } else {
            CHECK(ThinkIn(pGame, pMon) == Aip(pMon, pGame, 7));
            nNear[2]++;
        }
    }
    CHECK(nNear[0] > 0);
    CHECK(nNear[2] > 0);
    // Not engaged at aip6 or more: one roll, approach or a walk; never an attack.
    for (uint32_t nSeed = 81; nSeed <= 90; nSeed++) {
        ToNeutral(pGame, pMon);
        pAi->nArgs[2] = 2;
        SetSeed(pMon, nSeed);
        const D2SeedStrc tBefore = pMon->sSeed;
        Think(&AI::ThinkFrogDemon, pGame, pMon, f.Player(), Aip(pMon, pGame, 6) + 4, 0);
        CHECK(Mode(pMon) != kModeAttack1);
        CHECK(Mode(pMon) != kModeAttack2);
        CHECK(V(pMon->sSeed.nSeedLow) != V(tBefore.nSeedLow));
    }
    f.Free(pMon);
}

TEST_CASE("ai3 frog: the secondary think re-submerges a surfaced frog and otherwise hands back") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3frog5");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = SpawnRaw(f, kFrog, 5, -2, 0x5105);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    const int nFunctionId = pAi->nFunctionId;
    REQUIRE(nFunctionId != 10);
    REQUIRE(nFunctionId != 11);
    // nArgs[2] > 1 and Skill1 set: Submerge, nArgs[2] = 1, ClearCollisionAndResetPath (think in 12).
    pAi->nArgs[2] = 2;
    Think(&AI::ThinkSecondaryFrogDemon, f.Game(), pMon, f.Player(), 3, 0);
    CHECK(V(pAi->nArgs[2]) == 1);
    CHECK(ThinkIn(f.Game(), pMon) == 12);
    CHECK(Pattern(pMon) == 5);
    // nArgs[2] 1: AttachCorrectAiFuncToMonster and RestartAiThink(1).
    Think(&AI::ThinkSecondaryFrogDemon, f.Game(), pMon, f.Player(), 3, 0);
    CHECK(V(pAi->nArgs[2]) == 1);
    CHECK(ThinkIn(f.Game(), pMon) == 1);
    // Function 10 hands back whatever nArgs[2] says: no Submerge, so the pattern stays 1.
    REQUIRE(AI::ShrinkCollisionSize(f.Game(), pMon));
    pAi->nArgs[2] = 2;
    pAi->nFunctionId = 10;
    Think(&AI::ThinkSecondaryFrogDemon, f.Game(), pMon, f.Player(), 3, 0);
    CHECK(Pattern(pMon) == 1);
    CHECK(ThinkIn(f.Game(), pMon) == 1);
    D2Game::Monster::AI::AttachCorrectAiFuncToMonster(f.Game(), pMon, pAi, nFunctionId);
    f.Free(pMon);
}

TEST_CASE("ai3 beast: the elemental beast closes, bursts when engaged, and dies on the next think") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3beast");
    REQUIRE(f.Ok());
    // CreateUnit refuses the firebeast row (enabled is empty); a fallen carries its think.
    D2UnitStrc * pMon = f.Spawn(kHost, 6, 0, 0x5106);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    ::SGAMEDATA * pGame = f.Game();
    // nArgs[0] 0, far and not attacking: PlanNextAiMove(aip3), state kept.
    pAi->nArgs[0] = 0;
    ThinkAs(&AI::ThinkElementalBeast, pGame, pMon, kFireBeast, f.Player(), 40, 0);
    CHECK(V(pAi->nArgs[0]) == 0);
    CHECK(Mode(pMon) == kModeNeutral);
    CHECK(ThinkIn(pGame, pMon) == Aip(kFireBeast, pGame, 3));
    // Within aip2: mode 8 (Skill1), nArgs[0] = 1.
    ThinkAs(&AI::ThinkElementalBeast, pGame, pMon, kFireBeast, f.Player(), Aip(kFireBeast, pGame, 2) - 1, 0);
    CHECK(V(pAi->nArgs[0]) == 1);
    // State 1, not engaged: one roll, a walk to the target or a random step; state kept.
    ToNeutral(pGame, pMon);
    const D2SeedStrc tBefore = pMon->sSeed;
    ThinkAs(&AI::ThinkElementalBeast, pGame, pMon, kFireBeast, f.Player(), 20, 0);
    CHECK(V(pAi->nArgs[0]) == 1);
    CHECK(V(pMon->sSeed.nSeedLow) != V(tBefore.nSeedLow));
    // Any other state: PlanNextAiMove(aip3).
    pAi->nArgs[0] = 5;
    ThinkAs(&AI::ThinkElementalBeast, pGame, pMon, kFireBeast, f.Player(), 3, 1);
    CHECK(V(pAi->nArgs[0]) == 5);
    CHECK(ThinkIn(pGame, pMon) == Aip(kFireBeast, pGame, 3));
    // State 1, engaged: mode 8 and nArgs[0] = 2; state 2 then kills it (KillMonster).
    pAi->nArgs[0] = 1;
    ThinkAs(&AI::ThinkElementalBeast, pGame, pMon, kFireBeast, f.Player(), 3, 1);
    CHECK(V(pAi->nArgs[0]) == 2);
    ThinkAs(&AI::ThinkElementalBeast, pGame, pMon, kFireBeast, f.Player(), 3, 1);
    CHECK((Mode(pMon) == kModeDeath || Mode(pMon) == kModeDead));
    f.Free(pMon);
}
