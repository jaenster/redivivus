// Redivivus' own code, not recovered from any Blizzard binary.
//
// The hireling think (Monster/Ai AiThink4.cpp ThinkHireable 0x005ed6b0 area) entered directly on
// the four hireling rows (271 rogue, 338 guard, 560 and 561 the act 5 barbarians): the owner checks,
// the follow distances (24 far and 16 near, or 2n and n for nArgs[0] in 17..19) and the busy-mode
// reschedule.
#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Game/Ai/AiGeneral.h"

using namespace d2game_monai3;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

constexpr int kFallen = 19;
const int kHirelings[4] = {271, 338, 560, 561};

// GetOwnerUnit looks the owner up through the AI record's game (set by the owner
// assignment, null on a plain spawn), so the case sets it with the owner.
void Own(D2UnitStrc * pMon, D2UnitStrc * pOwner, ::SGAMEDATA * pGame) {
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->pGame = pGame;
    pAi->nOwnerGUIDEx = pOwner ? (int)pOwner->nUnitGUID : -1;
    pAi->eOwnerTypeEx = pOwner ? pOwner->eUnitType : UNIT_MONSTER;
}

void FreeHireling(Field & f, D2UnitStrc * p) {
    if (p) {
        Own(p, nullptr, nullptr);
        f.Free(p);
    }
}

// A hireling of row nClass dx tiles from the player (east, else west, south or north, in whatever
// room holds the spot), owned by pOwner, in GetHit mode (not neutral, not walking), its AI states
// cleared. Null when no spot takes it or the mode change to GetHit does not take (it does not for
// 560 and 561 here).
D2UnitStrc * Hireling(Field & f, int nClass, int dx, D2UnitStrc * pOwner, uint32_t nSeed) {
    D2UnitStrc * p = f.Spawn(nClass, dx, 0, nSeed);
    const int kTries[4][2] = {{dx, 0}, {-dx, 0}, {0, dx}, {0, -dx}};
    for (int i = 0; !p && i < 4; i++) {
        p = SpawnRaw(f, nClass, kTries[i][0], kTries[i][1], nSeed);
    }
    if (!p || !AiOf(p)) {
        return nullptr;
    }
    Own(p, pOwner, f.Game());
    AI::ChangeModeAndTargetUnit(f.Game(), p, (int32_t)kModeGetHit, nullptr);
    D2AiGeneralStrc * pAi = AiOf(p);
    pAi->nArgs[0] = 0;
    pAi->nArgs[1] = 0;
    pAi->nArgs[2] = 0;
    if (Mode(p) != kModeGetHit) {
        FreeHireling(f, p);
        return nullptr;
    }
    return p;
}

}  // namespace

TEST_CASE("ai3 hireling: with a monster as owner it takes the town think and waits 10 frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3hire1");
    REQUIRE(f.Ok());
    D2UnitStrc * pBoss = f.Spawn(kFallen, -5, 0, 0x7201);
    REQUIRE(pBoss != nullptr);
    int nDone = 0;
    for (int nClass : kHirelings) {
        CAPTURE(nClass);
        D2UnitStrc * pMon = Hireling(f, nClass, 4, pBoss, 0x7210 + (uint32_t)nClass);
        if (!pMon) {
            continue;
        }
        // An owner that is no player: AttachCorrectAiFuncToMonster (5 for the rogue, 6 the rest) and
        // PlanNextAiMove(10), which sets the neutral mode.
        Think(&AI::ThinkHireable, f.Game(), pMon, f.Player(), 4, 0);
        CHECK(ThinkIn(f.Game(), pMon) == 10);
        CHECK(Mode(pMon) == kModeNeutral);
        FreeHireling(f, pMon);
        nDone++;
    }
    CHECK(nDone >= 2);
}

TEST_CASE("ai3 hireling: a busy hireling near its player is rescheduled in 5 and loses inferno") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3hire2");
    REQUIRE(f.Ok());
    int nDone = 0;
    for (int nClass : kHirelings) {
        CAPTURE(nClass);
        D2UnitStrc * pMon = Hireling(f, nClass, 6, f.Player(), 0x7220 + (uint32_t)nClass);
        if (!pMon) {
            continue;
        }
        const int nDist = AI::GetDistance(pMon, f.Player());
        REQUIRE(nDist <= 16);
        D2Common::DATATBLS::ItemStats::SetState(pMon, STATE_inferno, 1);
        // Owner a player, inside the near distance, mode GetHit: the inferno state is cleared, the
        // think timers removed and PlanNextAiMove(5).
        Think(&AI::ThinkHireable, f.Game(), pMon, f.Player(), nDist, 0);
        CHECK_FALSE(D2Common::DATATBLS::ItemStats::StatsGetState(pMon, STATE_inferno));
        CHECK(ThinkIn(f.Game(), pMon) == 5);
        CHECK(Mode(pMon) == kModeNeutral);
        FreeHireling(f, pMon);
        nDone++;
    }
    CHECK(nDone >= 2);
}

TEST_CASE("ai3 hireling: nArgs[0] of 17 to 19 stretches the far follow distance to twice itself") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3hire3");
    REQUIRE(f.Ok());
    int nDone = 0;
    for (int nClass : kHirelings) {
        CAPTURE(nClass);
        D2UnitStrc * pMon = Hireling(f, nClass, 30, f.Player(), 0x7230 + (uint32_t)nClass);
        if (!pMon) {
            continue;
        }
        const int nDist = AI::GetDistance(pMon, f.Player());
        CAPTURE(nDist);
        if (nDist <= 24 || nDist > 36) {
            FreeHireling(f, pMon);
            continue;
        }
        // nArgs[0] 18: far 36, near 18. The player stands (no walk, no run), so past the near
        // distance nothing follows and the GetHit mode gets PlanNextAiMove(5).
        AiOf(pMon)->nArgs[0] = 18;
        Think(&AI::ThinkHireable, f.Game(), pMon, f.Player(), nDist, 0);
        CHECK(ThinkIn(f.Game(), pMon) == 5);
        CHECK(Mode(pMon) == kModeNeutral);
        // nArgs[0] 0: far 24, so the hireling follows (HirelingFollowOwnerAction action 1), which
        // is no PlanNextAiMove(5) in neutral.
        AI::ChangeModeAndTargetUnit(f.Game(), pMon, (int32_t)kModeGetHit, nullptr);
        AiOf(pMon)->nArgs[0] = 0;
        const int nBefore = ThinkIn(f.Game(), pMon);
        Think(&AI::ThinkHireable, f.Game(), pMon, f.Player(), nDist, 0);
        const bool bRescheduled = ThinkIn(f.Game(), pMon) == 5 && Mode(pMon) == kModeNeutral && nBefore != 5;
        CHECK_FALSE(bRescheduled);
        FreeHireling(f, pMon);
        nDone++;
    }
    CHECK(nDone >= 2);
}
