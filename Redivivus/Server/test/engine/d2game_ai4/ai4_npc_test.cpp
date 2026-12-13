// Redivivus' own code, not recovered from any Blizzard binary.
//
// The stationary NPC think beside a player (ThinkNpcStationary mac 002a0b6c: the 60-think greeting
// countdown) and the Countess's map-AI casts (TryCastRateLimitedSkill mac 0029a0a8, called from
// ThinkSpecialCountess): one cast per spawn point, the index reset after 700 idle frames.
#include "Redivivus/Server/test/engine/d2game_ai4/ai4_world.h"

using namespace d2game_ai4;

namespace {

namespace AI = D2Game::Monster::AI;
namespace Gen = D2Game::Ai::AiGeneral;

// monstats.txt rows: zombie1 (interact 0), corruptrogue3 45 (the Countess's base: Skill1
// CountessFirewall in Sk1mode A1).
constexpr int kZombie = 5;
constexpr int kCountess = 45;

}  // namespace

TEST_CASE("ai4 npc: a stationary NPC by a player counts its greeting down from 60") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4npc1");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    // A zombie is not an interact row, so FindNearestUnit (TargetCallbackFindNearbyPlayer) takes the
    // player within 15 as the nearest unit.
    D2UnitStrc * pMon = f.Spawn(kZombie, 3, 1, 0x4901);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    REQUIRE(pAi != nullptr);
    // Within 24 with nArgs[1] 0: the countdown starts at 60 (and the greeting sound 18 plays); each
    // later think takes one off. The next think is in 20 either way.
    pAi->nArgs[1] = 0;
    Think(&AI::ThinkNpcStationary, pGame, pMon, f.Player(), 3, 0);
    CHECK(V(pAi->nArgs[1]) == 60);
    CHECK(ThinkIn(pGame, pMon) == 20);
    Think(&AI::ThinkNpcStationary, pGame, pMon, f.Player(), 3, 0);
    CHECK(V(pAi->nArgs[1]) == 59);
    pAi->nArgs[1] = 1;
    Think(&AI::ThinkNpcStationary, pGame, pMon, f.Player(), 3, 0);
    CHECK(V(pAi->nArgs[1]) == 0);
    Think(&AI::ThinkNpcStationary, pGame, pMon, f.Player(), 3, 0);
    CHECK(V(pAi->nArgs[1]) == 60);
    f.Free(pMon);
}

TEST_CASE("ai4 npc: the Countess casts once per map-AI point and starts over after 700 frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai4npc2");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    f.Run(5);
    D2UnitStrc * pMon = f.Spawn(kCountess, 4, 0, 0x4902);
    REQUIRE(pMon != nullptr);
    MakeSturdy(pMon);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    REQUIRE(pAi != nullptr);
    REQUIRE(Skill(pMon, 1) >= 0);
    const POINT tPl = Coords(f.Player());
    D2PathPosStrc aPoints[2];
    aPoints[0].nDirection = 0;
    aPoints[0].nXpos = tPl.x;
    aPoints[0].nYpos = tPl.y;
    aPoints[1] = aPoints[0];
    aPoints[1].nXpos = tPl.x + 1;
    D2MapAIStrc tMap;
    tMap.nSize = 2;
    tMap.pPosition = aPoints;
    D2MapAIStrc * pSaved = pAi->pMapAi;
    pAi->pMapAi = &tMap;
    pAi->nArgs[0] = 0;
    // First think: the home command is made at the Countess's spot, she is home, and point 0 gets
    // her Skill1 in mode 4 (UnitCastSkill); nArgs[0] counts the point and nArgs[1] keeps the frame.
    Think(&AI::ThinkSpecialCountess, pGame, pMon, f.Player(), 4, 0);
    REQUIRE(Gen::FindMonsterAiCmd(pMon, 10, 0) != nullptr);
    CHECK(CastSkill(pMon) == Skill(pMon, 1));
    CHECK(V(pAi->nArgs[0]) == 1);
    CHECK(V(pAi->nArgs[1]) == (int32_t)pGame->dwGameFrame);
    ToNeutral(pGame, pMon);
    Think(&AI::ThinkSpecialCountess, pGame, pMon, f.Player(), 4, 0);
    CHECK(V(pAi->nArgs[0]) == 2);
    ToNeutral(pGame, pMon);
    // Every point used: no cast. Within 700 frames of the last the index stays; past 700 it resets.
    pAi->nArgs[1] = (int32_t)pGame->dwGameFrame - 10;
    Think(&AI::ThinkSpecialCountess, pGame, pMon, f.Player(), 4, 0);
    CHECK(V(pAi->nArgs[0]) == 2);
    ToNeutral(pGame, pMon);
    pAi->nArgs[1] = (int32_t)pGame->dwGameFrame + 701;
    Think(&AI::ThinkSpecialCountess, pGame, pMon, f.Player(), 4, 0);
    CHECK(V(pAi->nArgs[0]) == 0);
    ToNeutral(pGame, pMon);
    // A home command at 0, 0 is refilled from her own spot.
    D2MonsterAiCmdStrc * pHome = Gen::FindMonsterAiCmd(pMon, 10, 0);
    REQUIRE(pHome != nullptr);
    pHome->nCmdArg[1] = 0;
    pHome->nCmdArg[2] = 0;
    pAi->nArgs[0] = 2;
    const POINT tAt = Coords(pMon);
    Think(&AI::ThinkSpecialCountess, pGame, pMon, f.Player(), 4, 0);
    CHECK(V(pHome->nCmdArg[1]) == tAt.x);
    CHECK(V(pHome->nCmdArg[2]) == tAt.y);
    pAi->pMapAi = pSaved;
    ToNeutral(pGame, pMon);
    f.Free(pMon);
}
