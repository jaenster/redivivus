// Redivivus' own code, not recovered from any Blizzard binary.
//
// Monster AI helpers no think reached in the other cases: the AI command ring (Ai/AiGeneral.cpp
// CreateAiCmdStrc, SetCurrentAiCommand, FindMonsterAiCmd, CreateCmdIfNotExists, FreeAi,
// ResetAiGeneralStrc), the AI arguments, the minion list's owner links (AddMinionToList,
// FreeAiOfMinions, FreeAiOfMinionsLessSafe), and the move commands of Monster/Ai/AiTactics.cpp
// (CommandWalkAwayFromUnit, CommandMoveToCoordsRetry, BloodRaven MoveRandomNearTarget,
// GetAliveKillerUnit), on monsters beside a player in the Cold Plains.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Game/Monster/Ai/BloodRaven.h"

using namespace d2game_monai2;
using d2game_units::UnitScope;

namespace units4_ai {

namespace AiG = D2Game::Ai::AiGeneral;
namespace AI = D2Game::Monster::AI;

constexpr int kFallen = 19;  // monstats.txt fallen1

// The fields of a monster's AI block these cases write, put back on destruction.
struct AiKeep {
    D2AiGeneralStrc * p;
    D2AiGeneralStrc tSaved;
    explicit AiKeep(D2AiGeneralStrc * pAi) : p(pAi), tSaved(*pAi) {}
    ~AiKeep() {
        p->nArgs[0] = tSaved.nArgs[0];
        p->nArgs[1] = tSaved.nArgs[1];
        p->nArgs[2] = tSaved.nArgs[2];
        p->nOwnerGUIDEx = tSaved.nOwnerGUIDEx;
        p->eOwnerTypeEx = tSaved.eOwnerTypeEx;
        p->pGame = tSaved.pGame;
    }
};

POINT Target(D2UnitStrc * p) {
    POINT t;
    t.x = p->pPath.pDynamicPath->tTargetCoord.nX;
    t.y = p->pPath.pDynamicPath->tTargetCoord.nY;
    return t;
}

}  // namespace units4_ai

using namespace units4_ai;

TEST_CASE("units4: the AI command ring adds, steps, finds and frees commands") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4AiCmd");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(kFallen, 4, 0, 0x4501);
    REQUIRE(p != nullptr);
    D2AiGeneralStrc * pAi = AiOf(p);
    REQUIRE(pAi != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    AiG::ResetAiGeneralStrc(pGame, p);
    REQUIRE(pAi->pCmdLast == nullptr);
    CHECK(AiG::GetAiCmd(p) == nullptr);
    CHECK(AiG::FindMonsterAiCmd(p, 1, 0) == nullptr);

    // CreateAiCmdStrc (0x65 in AiGeneral.cpp): the first node rings itself and is current and last;
    // later nodes go in before the current one.
    D2MonsterAiCmdStrc * a = AiG::CreateAiCmdStrc(pGame, p);
    REQUIRE(a != nullptr);
    CHECK(a->pNext == a);
    CHECK(a->pPrev == a);
    CHECK(pAi->pCmdCurrent == a);
    CHECK(pAi->pCmdLast == a);
    a->nCmdArg[0] = 10;
    D2MonsterAiCmdStrc * b = AiG::CreateAiCmdStrc(pGame, p);
    b->nCmdArg[0] = 20;
    D2MonsterAiCmdStrc * c = AiG::CreateAiCmdStrc(pGame, p);
    c->nCmdArg[0] = 30;
    // Ring along pNext from a: a -> b -> c -> a (each new node linked before the current a).
    CHECK(a->pNext == b);
    CHECK(b->pNext == c);
    CHECK(c->pNext == a);
    CHECK(a->pPrev == c);
    CHECK(pAi->pCmdCurrent == a);

    // SetCurrentAiCommand: a node makes it current; null steps nStepDelta along pNext, or back along
    // pPrev when negative.
    AiG::SetCurrentAiCommand(p, 2, nullptr);
    CHECK(pAi->pCmdCurrent == c);
    AiG::SetCurrentAiCommand(p, -1, nullptr);
    CHECK(pAi->pCmdCurrent == b);
    AiG::SetCurrentAiCommand(p, 0, a);
    CHECK(pAi->pCmdCurrent == a);

    // FindMonsterAiCmd searches from the node after the current one; bSetCurrent moves the current.
    CHECK(AiG::FindMonsterAiCmd(p, 30, 0) == c);
    CHECK(pAi->pCmdCurrent == a);
    CHECK(AiG::FindMonsterAiCmd(p, 99, 0) == nullptr);
    CHECK(AiG::FindMonsterAiCmd(p, 20, 1) == b);
    CHECK(pAi->pCmdCurrent == b);
    // CreateCmdIfNotExists returns an existing command, or adds one with that id and the rest zero.
    CHECK(AiG::CreateCmdIfNotExists(pGame, p, 10, 0) == a);
    D2MonsterAiCmdStrc * d = AiG::CreateCmdIfNotExists(pGame, p, 40, 0);
    REQUIRE(d != nullptr);
    CHECK(d->nCmdArg[0] == 40);
    CHECK(d->nCmdArg[1] == 0);
    CHECK(d->nCmdArg[4] == 0);

    // FreeAi frees the current node and makes its successor current.
    AiG::SetCurrentAiCommand(p, 0, b);
    AiG::FreeAi(pGame, p);
    CHECK(pAi->pCmdCurrent == c);
    CHECK(AiG::FindMonsterAiCmd(p, 20, 0) == nullptr);
    // ResetAiGeneralStrc frees them all.
    AiG::ResetAiGeneralStrc(pGame, p);
    CHECK(pAi->pCmdLast == nullptr);
    CHECK(pAi->pCmdCurrent == nullptr);
    // A lone node: FreeAi empties the ring.
    AiG::CreateAiCmdStrc(pGame, p);
    AiG::FreeAi(pGame, p);
    CHECK(pAi->pCmdCurrent == nullptr);
    CHECK(pAi->pCmdLast == nullptr);
    // Not a monster: nothing.
    CHECK(AiG::CreateAiCmdStrc(pGame, f.Player()) == nullptr);
}

TEST_CASE("units4: AI arguments 1 to 3 map to nArgs, others read 0") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4AiArg");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(kFallen, 4, 0, 0x4502);
    REQUIRE(p != nullptr);
    D2AiGeneralStrc * pAi = AiOf(p);
    AiKeep tKeep(pAi);
    AiG::SetAiArgument(p, 1, 111);
    AiG::SetAiArgument(p, 2, 222);
    AiG::SetAiArgument(p, 3, 333);
    AiG::SetAiArgument(p, 4, 444);
    CHECK(V(pAi->nArgs[0]) == 111);
    CHECK(V(pAi->nArgs[1]) == 222);
    CHECK(V(pAi->nArgs[2]) == 333);
    CHECK(AiG::GetAiArgument(p, 1) == 111);
    CHECK(AiG::GetAiArgument(p, 2) == 222);
    CHECK(AiG::GetAiArgument(p, 3) == 333);
    CHECK(AiG::GetAiArgument(p, 0) == 0);
    CHECK(AiG::GetAiArgument(p, 4) == 0);
    // A player has no AI block.
    CHECK(AiG::GetAiArgument(f.Player(), 1) == 0);
    AiG::SetAiArgument(f.Player(), 1, 5);
}

TEST_CASE("units4: a boss's minion list releases its minions' owner links") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4AiMin");
    REQUIRE(f.Ok());
    ::SGAMEDATA * pGame = f.Game();
    D2UnitStrc * pBoss = f.Spawn(kFallen, 4, 0, 0x4503);
    D2UnitStrc * pM1 = f.Spawn(kFallen, 4, 2, 0x4504);
    D2UnitStrc * pM2 = f.Spawn(kFallen, 4, -2, 0x4505);
    REQUIRE(pBoss != nullptr);
    REQUIRE(pM1 != nullptr);
    REQUIRE(pM2 != nullptr);
    D2AiGeneralStrc * pBossAi = AiOf(pBoss);
    D2AiGeneralStrc * pAi1 = AiOf(pM1);
    D2AiGeneralStrc * pAi2 = AiOf(pM2);
    // A spawned fallen may already lead its group: its list is set aside and put back.
    D2MonsterDataMinionList * pSavedList = pBossAi->pMinionList;
    pBossAi->pMinionList = nullptr;
    struct ListBack {
        D2AiGeneralStrc * p;
        D2MonsterDataMinionList * pList;
        ~ListBack() { p->pMinionList = pList; }
    } tListBack{pBossAi, pSavedList};
    AiKeep k0(pBossAi);
    AiKeep k1(pAi1);
    AiKeep k2(pAi2);
    // The boss owns itself (what FreeAiOfMinionsLessSafe requires) and both minions point at it.
    for (D2AiGeneralStrc * pAi : {pBossAi, pAi1, pAi2}) {
        pAi->nOwnerGUIDEx = (int)pBoss->nUnitGUID;
        pAi->eOwnerTypeEx = UNIT_MONSTER;
        pAi->pGame = pGame;
    }
    CHECK(AiG::GetOwnerUnit(pM1) == pBoss);
    uint32_t nOwner = 0;
    int eType = -1;
    AiG::GetOwnerData(pM1, &nOwner, &eType);
    CHECK(nOwner == pBoss->nUnitGUID);
    CHECK(eType == UNIT_MONSTER);
    // A player has no owner: -1.
    AiG::GetOwnerData(f.Player(), &nOwner, &eType);
    CHECK(nOwner == 0xffffffffu);

    // AddMinionToList puts each new minion at the head.
    AiG::AddMinionToList(pGame, pBoss, pM1);
    AiG::AddMinionToList(pGame, pBoss, pM2);
    REQUIRE(pBossAi->pMinionList != nullptr);
    CHECK(V(pBossAi->pMinionList->nMinionGUID) == (int)pM2->nUnitGUID);
    REQUIRE(pBossAi->pMinionList->pNext != nullptr);
    CHECK(V(pBossAi->pMinionList->pNext->nMinionGUID) == (int)pM1->nUnitGUID);

    // FreeAiOfMinions (on a minion) unlinks that minion's node and clears its owner (-1, monster).
    AiG::FreeAiOfMinions(pM2);
    CHECK(V(pAi2->nOwnerGUIDEx) == -1);
    REQUIRE(pBossAi->pMinionList != nullptr);
    CHECK(V(pBossAi->pMinionList->nMinionGUID) == (int)pM1->nUnitGUID);
    CHECK(pBossAi->pMinionList->pNext == nullptr);

    // FreeAiOfMinionsLessSafe on a minion (its owner is not itself) does nothing.
    AiG::FreeAiOfMinionsLessSafe(pM1);
    CHECK(pBossAi->pMinionList != nullptr);
    // On the boss: every node freed, each minion's owner cleared.
    AiG::AddMinionToList(pGame, pBoss, pM2);
    AiG::FreeAiOfMinionsLessSafe(pBoss);
    CHECK(pBossAi->pMinionList == nullptr);
    CHECK(V(pAi1->nOwnerGUIDEx) == -1);
    CHECK(V(pAi2->nOwnerGUIDEx) == -1);
    CHECK(V(pAi1->eOwnerTypeEx) == (eD2UnitType)UNIT_MONSTER);
}

TEST_CASE("units4: CommandWalkAwayFromUnit walks the monster away from the unit on both axes") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4AiFlee");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(kFallen, 3, 3, 0x4506);
    REQUIRE(p != nullptr);
    const POINT tMon = Coords(p);
    const POINT tPl = Coords(f.Player());
    REQUIRE(tMon.x != tPl.x);
    REQUIRE(tMon.y != tPl.y);
    // AiTactics CommandWalkAwayFromUnit: nFleeDistance per axis away from the unit, as a Walk
    // (StartMonsterMove with mode 2). The path stores where it can get to on that line, so the
    // target lies on the away side of the monster on both axes, at most the distance off.
    AI::CommandWalkAwayFromUnit(f.Game(), p, f.Player(), 6);
    CHECK(Mode(p) == (uint32_t)Walk);
    const POINT t = Target(p);
    const int nSx = tMon.x > tPl.x ? 1 : -1;
    const int nSy = tMon.y > tPl.y ? 1 : -1;
    CHECK((t.x - tMon.x) * nSx > 0);
    CHECK((t.y - tMon.y) * nSy > 0);
    CHECK((t.x - tMon.x) * nSx <= 6);
    CHECK((t.y - tMon.y) * nSy <= 6);
}

TEST_CASE("units4: CommandMoveToCoordsRetry runs, or walks while decrepified") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4AiMove");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(kFallen, 4, 0, 0x4507);
    REQUIRE(p != nullptr);
    const POINT tMon = Coords(p);
    // A free target a few subtiles off: the move starts in Run (15) and aims at the target.
    CHECK(AI::CommandMoveToCoordsRetry(f.Game(), p, tMon.x, tMon.y + 3) != 0);
    CHECK(Mode(p) == (uint32_t)eD2MonsterAnimMode_ns::Run);
    // The path may stop short of the exact cell when another unit stands near it.
    CHECK(Target(p).y > tMon.y);
    CHECK(Target(p).y <= tMon.y + 3);
    // Decrepify makes it a Walk (ResetEngagedCombatAndStats, mode 2).
    D2Common::DATATBLS::ItemStats::SetState(p, STATE_decrepify, 1);
    CHECK(AI::CommandMoveToCoordsRetry(f.Game(), p, tMon.x, tMon.y - 3) != 0);
    CHECK(Mode(p) == (uint32_t)Walk);
    CHECK(AI::CommandMoveToCoords(f.Game(), p, tMon.x + 2, tMon.y) != 0);
    CHECK(Mode(p) == (uint32_t)Walk);
    D2Common::DATATBLS::ItemStats::SetState(p, STATE_decrepify, 0);
}

TEST_CASE("units4: Blood Raven's random move ends one radius off the target on one axis") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4AiRaven");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(kFallen, 5, 0, 0x4508);
    REQUIRE(p != nullptr);
    const POINT tPl = Coords(f.Player());
    // MoveRandomNearTarget: one axis offset is exactly the radius, the other a roll below it,
    // each sign rolled; the move is a Run. The path keeps the reachable end of that line, so each
    // target is within the radius box and some reach its edge.
    int nOnEdge = 0;
    for (uint32_t nSeed = 1; nSeed <= 6; nSeed++) {
        CAPTURE(nSeed);
        D2Common::Seed::InitSeedParam666(&p->sSeed, (int32_t)(0x4600 + nSeed));
        if (!AI::BloodRaven::MoveRandomNearTarget(f.Game(), p, f.Player(), 4)) {
            continue;
        }
        CHECK(Mode(p) == (uint32_t)eD2MonsterAnimMode_ns::Run);
        const POINT t = Target(p);
        const int dx = t.x > tPl.x ? t.x - tPl.x : tPl.x - t.x;
        const int dy = t.y > tPl.y ? t.y - tPl.y : tPl.y - t.y;
        nOnEdge += (dx == 4 || dy == 4) ? 1 : 0;
        CHECK(dx <= 4);
        CHECK(dy <= 4);
    }
    CHECK(nOnEdge > 0);
}

TEST_CASE("units4: GetAliveKillerUnit returns a living player killer and drops a friendly monster") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4AiKill");
    REQUIRE(f.Ok());
    D2UnitStrc * p = f.Spawn(kFallen, 4, 0, 0x4509);
    D2UnitStrc * q = f.Spawn(kFallen, 4, 2, 0x450a);
    REQUIRE(p != nullptr);
    REQUIRE(q != nullptr);
    const uint32_t nFlags = p->eUnitFlagsEx;
    // No stored attacker (UNITFLAGEX_STORELASTATTACKER clear): no killer.
    p->eUnitFlagsEx &= ~UNITFLAGEX_STORELASTATTACKER;
    CHECK(AI::GetAliveKillerUnit(f.Game(), p) == nullptr);
    p->eUnitFlagsEx |= UNITFLAGEX_STORELASTATTACKER;
    p->eKillerType = UNIT_PLAYER;
    p->nKillerGUID = f.Player()->nUnitGUID;
    CHECK(AI::GetAliveKillerUnit(f.Game(), p) == f.Player());
    // Another monster of the same side cannot be attacked (CheckIfCanAttackTarget): null.
    p->eKillerType = UNIT_MONSTER;
    p->nKillerGUID = q->nUnitGUID;
    CHECK(AI::GetAliveKillerUnit(f.Game(), p) == nullptr);
    p->eUnitFlagsEx = nFlags;
}
