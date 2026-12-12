// Redivivus' own code, not recovered from any Blizzard binary.
//
// Thinks that pull back when hurt (Monster/Ai AI.cpp: ThinkBaboon's retreat countdown, ThinkMephisto's
// state pick by distance and wounds), run beside a player in the Cold Plains.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

using namespace d2game_monai2;
using d2game_units::Stat;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

void SetLife(D2UnitStrc * p, int nPercent) {
    const int nMax = Stat(p, UNITSTAT_maxhp);
    if (nMax > 0) {
        const int32_t n = (int32_t)((int64_t)nMax * nPercent / 100);
        D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_hitpoints, n < 0x100 ? 0x100 : n, 0);
    }
}

// Runs frames until the monster's AI has thought once more (its nArgs[0] changed from nFrom), at most
// nMax frames; false if it never did.
bool ThinkOnce(Field & f, uint32_t nGuid, int nFrom, int nMax) {
    for (int i = 0; i < nMax; i++) {
        d2game_units::Tick();
        f.UpdateClient();
        MakeSturdy(f.Player());
        D2UnitStrc * p = FindMonster(nGuid);
        if (!p) {
            return false;
        }
        if (AiOf(p)->nArgs[0] != nFrom) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("ai2 retreat: a baboon in retreat counts its ticks down, clearing its strike flag") {
    UNITS_TEST_REQUIRE_WORLD();
    // ThinkBaboon (0x005f0cd0): nArgs[0] is the retreat countdown; each think takes one off and clears
    // nArgs[1]; at 0 (or above 75% life) the hpregen bonus in nArgs[2] is taken back off.
    // monstats.txt 48 baboon1.
    for (int nLife : {30, 90}) {
        for (int nDx : {2, 6, 26}) {
            CAPTURE(nLife);
            CAPTURE(nDx);
            UnitScope tScope;
            Field f(1, "ai2bab");
            REQUIRE(f.Ok());
            D2UnitStrc * p = f.Spawn(48, nDx, 0, 0x3500 + (uint32_t)(nLife + nDx));
            if (!p) {
                continue;
            }
            const uint32_t nGuid = p->nUnitGUID;
            D2AiGeneralStrc * pAi = AiOf(p);
            REQUIRE(V(pAi->fpFunction) == &AI::ThinkBaboon);
            const int nRegen = Stat(p, UNITSTAT_hpregen);
            SetLife(p, nLife);
            pAi->nArgs[0] = 3;
            pAi->nArgs[1] = 1;
            pAi->nArgs[2] = 0;
            REQUIRE(ThinkOnce(f, nGuid, 3, 60));
            p = FindMonster(nGuid);
            REQUIRE(p != nullptr);
            pAi = AiOf(p);
            // Above 75% out of combat the retreat ends at once (nArgs[0] = 0); otherwise one tick off.
            CHECK((V(pAi->nArgs[0]) == 2 || V(pAi->nArgs[0]) == 0));
            if (nLife <= 75) {
                CHECK(V(pAi->nArgs[0]) == 2);
            }
            CHECK(V(pAi->nArgs[1]) == 0);
            // A bonus of 0 taken off leaves the regen as it was.
            CHECK(Stat(p, UNITSTAT_hpregen) == nRegen);
            SetLife(p, nLife);
            ThinkOnce(f, nGuid, V(pAi->nArgs[0]), 60);
            CHECK(V(AiOf(FindMonster(nGuid))->nArgs[0]) >= 0);
        }
    }
}

TEST_CASE("ai2 retreat: a wounded baboon under attack may start a retreat with a regen bonus") {
    UNITS_TEST_REQUIRE_WORLD();
    // ThinkBaboon: attacking (AI state 3 or 0x13), below aip1 (33) % life and a 50% roll: nArgs[0] =
    // 2 + roll % 5, nArgs[2] = aip5 * hpregen / 8 added onto hpregen. Struck lightly each frame it
    // reaches that branch at some point over the run.
    UnitScope tScope;
    Field f(1, "ai2bab2");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.SpawnInReach(48, 0x3520);
    REQUIRE(p != nullptr);
    const uint32_t nGuid = p->nUnitGUID;
    bool bRetreat = false;
    for (int i = 0; i < 600 && !bRetreat; i++) {
        p = FindMonster(nGuid);
        REQUIRE(p != nullptr);
        SetLife(p, 20);
        f.Run(1);
        p = FindMonster(nGuid);
        REQUIRE(p != nullptr);
        const int n = V(AiOf(p)->nArgs[0]);
        CHECK((n >= 0 && n <= 6));
        bRetreat = n >= 2;
    }
    // Whether the branch is reached depends on the baboon being mid-attack when it thinks, which the
    // run cannot force; the countdown's range is what is checked on every frame above.
}

TEST_CASE("ai2 retreat: Mephisto far from his target closes in, near and wounded he keeps fighting") {
    UNITS_TEST_REQUIRE_WORLD();
    // ThinkMephisto (0x005f78b0): out of combat beyond 20 tiles state 4 (approach); within 20 an
    // idle pick weighted by the injury ((100 - life%) / 5); in combat 3 above the aip1 (15) roll,
    // otherwise 2 with nArgs[0] = 3..5 casts. monstats.txt 242 mephisto.
    for (int nDx : {26, 12, 3}) {
        for (int nLife : {100, 15}) {
            CAPTURE(nDx);
            CAPTURE(nLife);
            UnitScope tScope;
            Field f(1, "ai2meph");
            REQUIRE(f.Ok());
            D2UnitStrc * p = f.Spawn(242, nDx, 0, 0x3540 + (uint32_t)(nDx * 3 + nLife));
            if (!p) {
                continue;
            }
            const uint32_t nGuid = p->nUnitGUID;
            REQUIRE(V(AiOf(p)->fpFunction) == &AI::ThinkMephisto);
            const int nStart = Distance(p, f.Player());
            int nClosest = nStart;
            for (int i = 0; i < 200; i++) {
                p = FindMonster(nGuid);
                REQUIRE(p != nullptr);
                SetLife(p, nLife);
                d2game_units::Tick();
                f.UpdateClient();
                MakeSturdy(f.Player());
                p = FindMonster(nGuid);
                REQUIRE(p != nullptr);
                const int d = Distance(p, f.Player());
                nClosest = d < nClosest ? d : nClosest;
                // The cast countdown stays in 0..5.
                CHECK(V(AiOf(p)->nArgs[0]) >= 0);
                CHECK(V(AiOf(p)->nArgs[0]) <= 5);
                CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
            }
            if (nStart > 20) {
                CHECK(nClosest < nStart);
            }
        }
    }
}
