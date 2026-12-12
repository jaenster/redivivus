// Redivivus' own code, not recovered from any Blizzard binary.
//
// The scripted AI commands the town and quest thinks run before their own logic (Monster/Ai AiThink4
// ExecuteAiCommands 0x005e6ae0: command 4 walk to a spot a number of times, 5 wander or wait, 7 play a
// mode at a spot), each queued on a monster in the Cold Plains with CreateAiCmdAndFill and checked
// against the decompiled counters.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include <stdlib.h>
#include <string.h>

#include "Source/D2Client/Unit/Monster.h"

using namespace d2game_monai2;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;
namespace Gen = D2Game::Ai::AiGeneral;

D2MonsterAiCmdStrc * Queue(Field & f, D2UnitStrc * p, int a0, int a1, int a2, int a3, int a4) {
    D2MonsterAiCmdStrc t;
    memset(&t, 0, sizeof(t));
    t.nCmdArg[0] = a0;
    t.nCmdArg[1] = a1;
    t.nCmdArg[2] = a2;
    t.nCmdArg[3] = a3;
    t.nCmdArg[4] = a4;
    Gen::CreateAiCmdAndFill(f.Game(), p, &t);
    return Gen::FindMonsterAiCmd(p, a0, 0);
}

bool Execute(Field & f, D2UnitStrc * p) {
    D2AiParamStrc tParam;
    memset(&tParam, 0, sizeof(tParam));
    tParam.pMonsterAiGeneral = AiOf(p);
    return AI::ExecuteAiCommands(f.Game(), p, &tParam);
}

}  // namespace

TEST_CASE("ai2 cmds: without a command nothing runs") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2cmd0");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(0, 5, 0, 0x3300);
    REQUIRE(p != nullptr);
    CHECK(Gen::FindMonsterAiCmd(p, 4, 0) == nullptr);
    CHECK(!Execute(f, p));
}

TEST_CASE("ai2 cmds: the walk command walks to its spot and counts its repeats down") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2cmd4");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(0, 5, 0, 0x3304);
    REQUIRE(p != nullptr);
    const POINT tPlayer = Coords(f.Player());
    // Command 4: arg 1/2 the spot (here the player's, more than 3 away), arg 3 the repeats, arg 4 the
    // wait once there.
    D2MonsterAiCmdStrc * pCmd = Queue(f, p, 4, tPlayer.x - 3, tPlayer.y, 2, 10);
    REQUIRE(pCmd != nullptr);
    CHECK(Execute(f, p));
    CHECK(V(pCmd->nCmdArg[3]) == 1);
    CHECK(Execute(f, p));
    CHECK(V(pCmd->nCmdArg[3]) == 0);
    // Repeats used up: the command no longer runs and nothing else is queued.
    CHECK(!Execute(f, p));
    CHECK(V(pCmd->nCmdArg[3]) == 0);
}

TEST_CASE("ai2 cmds: the walk command at its spot waits instead") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2cmd4b");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(0, 5, 0, 0x3305);
    REQUIRE(p != nullptr);
    const POINT t = Coords(p);
    // Within 3 of the spot (or a spot of 0): PlanNextAiMove(arg 4), one repeat used.
    D2MonsterAiCmdStrc * pCmd = Queue(f, p, 4, t.x, t.y, 1, 12);
    REQUIRE(pCmd != nullptr);
    CHECK(Execute(f, p));
    CHECK(V(pCmd->nCmdArg[3]) == 0);
    CHECK(Coords(p).x == t.x);
    CHECK(Coords(p).y == t.y);
}

TEST_CASE("ai2 cmds: the wander command alternates a wander and a wait") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2cmd5");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(0, 5, 0, 0x3306);
    REQUIRE(p != nullptr);
    // Command 5: arg 1 the steps (odd: wander within arg 2), arg 3 the waits of arg 4 frames.
    D2MonsterAiCmdStrc * pCmd = Queue(f, p, 5, 3, 4, 1, 10);
    REQUIRE(pCmd != nullptr);
    CHECK(Execute(f, p));  // 3 is odd: a wander
    CHECK(V(pCmd->nCmdArg[1]) == 2);
    CHECK(V(pCmd->nCmdArg[3]) == 1);
    CHECK(Execute(f, p));  // 2 is even, a wait left: a wait
    CHECK(V(pCmd->nCmdArg[1]) == 1);
    CHECK(V(pCmd->nCmdArg[3]) == 0);
    CHECK(Execute(f, p));  // 1 is odd: a wander
    CHECK(V(pCmd->nCmdArg[1]) == 0);
    // No steps and no waits left: the command is done.
    CHECK(!Execute(f, p));
}

TEST_CASE("ai2 cmds: the wander command with even steps and no wait left steps down silently") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2cmd5b");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(0, 5, 0, 0x3307);
    REQUIRE(p != nullptr);
    D2MonsterAiCmdStrc * pCmd = Queue(f, p, 5, 2, 4, 0, 10);
    REQUIRE(pCmd != nullptr);
    // Even, no wait: arg 1 - 1 and on to command 7 (none): false.
    CHECK(!Execute(f, p));
    CHECK(V(pCmd->nCmdArg[1]) == 1);
    // No steps, a wait left: the wait.
    pCmd->nCmdArg[1] = 0;
    pCmd->nCmdArg[3] = 1;
    CHECK(Execute(f, p));
    CHECK(V(pCmd->nCmdArg[3]) == 0);
}

TEST_CASE("ai2 cmds: the mode command plays a skill mode at its spot, other modes are dropped") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2cmd7");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(0, 5, 0, 0x3308);
    REQUIRE(p != nullptr);
    const POINT t = Coords(p);
    // Command 7: arg 1 the mode, arg 2/3 the spot, arg 4 the walk tries. Mode 0: not run.
    D2MonsterAiCmdStrc * pCmd = Queue(f, p, 7, 0, t.x, t.y, 0);
    REQUIRE(pCmd != nullptr);
    CHECK(!Execute(f, p));
    // A mode other than 8..11: cleared, a wait of 50.
    pCmd->nCmdArg[1] = 3;
    CHECK(Execute(f, p));
    CHECK(V(pCmd->nCmdArg[1]) == 0);
    // Mode 8 at the unit's own spot: ChangeModeAndTargetUnit(8), the command cleared.
    pCmd->nCmdArg[1] = 8;
    CHECK(Execute(f, p));
    CHECK(V(pCmd->nCmdArg[1]) == 0);
    // Mode 9 at a spot 4 away with a walk try left: a walk, the try used, the mode kept.
    pCmd->nCmdArg[1] = 9;
    pCmd->nCmdArg[2] = t.x + 4;
    pCmd->nCmdArg[4] = 1;
    CHECK(Execute(f, p));
    CHECK(V(pCmd->nCmdArg[4]) == 0);
    CHECK(V(pCmd->nCmdArg[1]) == 9);
    // No tries left and more than 1 away: the mode is dropped (arg 1 = 0) and the command plays
    // mode 0, Death, which it never does: false.
    CHECK(!Execute(f, p));
    CHECK(V(pCmd->nCmdArg[1]) == 0);
}

TEST_CASE("ai2 cmds: the Countess's guard think keeps a home command and goes back to it") {
    UNITS_TEST_REQUIRE_WORLD();
    // arrSpecialStateAiList[13] is ThinkSpecialCountess (0x005e5c50): it creates a home command 10 at
    // the unit's spot on its first think, walks back when the unit's grid cell is not the home's,
    // and otherwise fights or waits by the target. monstats.txt 0 skeleton1 with the player beside.
    for (int nAway : {0, 30}) {
        CAPTURE(nAway);
        UnitScope tScope;
        Field f(1, "ai2cnt");
        REQUIRE(f.Ok());
        D2UnitStrc * p = f.Spawn(0, 4, 0, 0x3600 + (uint32_t)nAway);
        REQUIRE(p != nullptr);
        const uint32_t nGuid = p->nUnitGUID;
        D2AiGeneralStrc * pAi = AiOf(p);
        AI::AttachCorrectAiFuncToMonster(f.Game(), p, pAi, 13);
        REQUIRE(V(pAi->fpFunction) == &AI::ThinkSpecialCountess);
        const POINT tSpawn = Coords(p);
        // A home command placed nAway tiles off, across the player's open ground (0: let the think
        // make its own).
        if (nAway) {
            Queue(f, p, 10, tSpawn.x - nAway, tSpawn.y, 0, 0);
        }
        f.Run(3);
        p = FindMonster(nGuid);
        REQUIRE(p != nullptr);
        D2MonsterAiCmdStrc * pHome = Gen::FindMonsterAiCmd(p, 10, 0);
        REQUIRE(pHome != nullptr);
        if (!nAway) {
            // Made from the unit's own spot on the first think (it may have stepped since).
            CHECK(std::abs(V(pHome->nCmdArg[1]) - tSpawn.x) <= 2);
            CHECK(std::abs(V(pHome->nCmdArg[2]) - tSpawn.y) <= 2);
        }
        const int nHomeX = V(pHome->nCmdArg[1]);
        const int nHomeY = V(pHome->nCmdArg[2]);
        const int nStart = std::abs(Coords(p).x - nHomeX) + std::abs(Coords(p).y - nHomeY);
        int nBest = nStart;
        for (int i = 0; i < 200; i++) {
            f.Run(1);
            p = FindMonster(nGuid);
            REQUIRE(p != nullptr);
            MakeSturdy(p);
            const int d = std::abs(Coords(p).x - nHomeX) + std::abs(Coords(p).y - nHomeY);
            nBest = d < nBest ? d : nBest;
        }
        // It keeps its think, and a unit sent home 30 tiles off gets closer to it.
        CHECK(V(AiOf(p)->fpFunction) == &AI::ThinkSpecialCountess);
        if (nAway) {
            CHECK(nBest < nStart);
        }
    }
}
