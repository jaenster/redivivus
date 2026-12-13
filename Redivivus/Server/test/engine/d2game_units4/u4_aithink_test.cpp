// Redivivus' own code, not recovered from any Blizzard binary.
//
// HirelingFarWander of D2Game Monster/Ai/AiThink.cpp, the idle wander of a hireling whose owner is
// out of reach: far away it walks once toward the owner and marks that in its first AI argument;
// otherwise two seed rolls pick a short random walk or clearing the mark. Driven on a fallen beside
// a player in the Cold Plains, with the player as the wander target.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Client/Unit/Monster.h"
#include "Source/D2Game/Monster/Ai/AI.h"

#include <string.h>

using namespace d2game_monai2;
using d2game_units::UnitScope;

namespace units4_aithink {

namespace AI = D2Game::Monster::AI;

constexpr int kFallen = 19;  // monstats.txt fallen1

// One step of the unit seed (D2_SEED_NEXT, d2_platform.h): low * 0x6ac690c5 + high, split in two.
void SeedStep(uint32_t & nLow, uint32_t & nHigh) {
    const uint64_t v = (uint64_t)nLow * 0x6ac690c5u + nHigh;
    nLow = (uint32_t)v;
    nHigh = (uint32_t)(v >> 32);
}

D2AiParamStrc Param(D2UnitStrc * pMon, D2UnitStrc * pTarget, int nDistance) {
    D2AiParamStrc t;
    memset(&t, 0, sizeof(t));
    t.pMonsterAiGeneral = AiOf(pMon);
    t.pTarget = pTarget;
    t.nDistanceToTarget = nDistance;
    return t;
}

}  // namespace units4_aithink

using namespace units4_aithink;

TEST_CASE("units4: a far hireling walks toward its owner once, then marks the walk done") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4Wander");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(kFallen, 5, 0, 0x4801);
    REQUIRE(p != nullptr);
    D2AiGeneralStrc * pAi = AiOf(p);
    REQUIRE(pAi != nullptr);
    const int32_t nArg0 = pAi->nArgs[0];
    // Over 10 away with the mark clear (AiThink.cpp 673): the mark is set, no seed roll is made.
    pAi->nArgs[0] = 0;
    D2AiParamStrc t = Param(p, f.Player(), 11);
    AI::HirelingFarWander(f.Game(), p, &t);
    CHECK(pAi->nArgs[0] == 1);
    pAi->nArgs[0] = nArg0;
}

TEST_CASE("units4: a wandering hireling's seed picks a short walk or clears the walk mark") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4Wand2");
    REQUIRE(f.Ok());
    int nWalks = 0;
    int nCleared = 0;
    int nKept = 0;
    for (uint32_t nSeed = 0x4810; nSeed < 0x4830; nSeed++) {
        CAPTURE(nSeed);
        UnitScope tEach;
        D2UnitStrc * p = f.Spawn(kFallen, 5, 1, nSeed);
        REQUIRE(p != nullptr);
        D2AiGeneralStrc * pAi = AiOf(p);
        REQUIRE(pAi != nullptr);
        if (AI::IsMonsterAttacking(p)) {
            continue;
        }
        // The mark set (or 4..10 away): one step of the unit seed; low byte < 0x4d walks 4 at random,
        // else a second step's low byte < 0x1a clears the mark, and the next think is in 10 frames.
        pAi->nArgs[0] = 1;
        uint32_t nLow = (uint32_t)p->sSeed.nSeedLow;
        uint32_t nHigh = (uint32_t)p->sSeed.nSeedHigh;
        SeedStep(nLow, nHigh);
        const bool bWalk = (nLow & 0xff) < 0x4d;
        bool bClear = false;
        if (!bWalk) {
            SeedStep(nLow, nHigh);
            bClear = (nLow & 0xff) < 0x1a;
        }
        D2AiParamStrc t = Param(p, f.Player(), 7);
        AI::HirelingFarWander(f.Game(), p, &t);
        if (bWalk) {
            nWalks++;
            CHECK(pAi->nArgs[0] == 1);
        } else {
            // Both seed words are stored back after the second step.
            CHECK((uint32_t)p->sSeed.nSeedLow == nLow);
            CHECK((uint32_t)p->sSeed.nSeedHigh == nHigh);
            CHECK(pAi->nArgs[0] == (bClear ? 0 : 1));
            (bClear ? nCleared : nKept)++;
        }
    }
    CHECK(nWalks > 0);
    CHECK(nKept + nCleared > 0);
}
