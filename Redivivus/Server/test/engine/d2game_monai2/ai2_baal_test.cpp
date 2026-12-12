// Redivivus' own code, not recovered from any Blizzard binary.
//
// Baal's fight (Monster/Ai Baal.cpp): each action of ExecuteAction on the crab Baal beside a player in
// the Cold Plains, the clone it splits off and how the clone ends with its owner, and the tentacles
// SpawnTentacle raises, checked against the decompilation and monstats.txt.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Client/Unit/Monster.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Monster/Ai/Baal.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Headers/D2UnitAccess.h"

using namespace d2game_monai2;
using d2game_units::Stat;
using d2game_units::UnitScope;
using d2game_units::UnitsOfType;

namespace {

namespace Baal = D2Game::Monster::AI::Baal;

// monstats.txt hcIdx: 544 baalcrab, 570 baalclone.
constexpr int kBaalCrab = 544;
constexpr int kBaalClone = 570;

uint32_t NextLow(D2SeedStrc tSeed) {
    return (uint32_t)((uint64_t)(uint32_t)tSeed.nSeedLow * 0x6ac690c5u + (uint64_t)(uint32_t)tSeed.nSeedHigh);
}

std::vector<D2UnitStrc *> NewMonsters(const UnitScope & tScope, int nClass) {
    std::vector<D2UnitStrc *> a;
    for (D2UnitStrc * p : UnitsOfType(UNIT_MONSTER)) {
        if (p->nClassId == nClass && !tScope.tBefore.count(std::make_pair((int)UNIT_MONSTER, p->nUnitGUID))) {
            a.push_back(p);
        }
    }
    return a;
}

}  // namespace

TEST_CASE("ai2 baal: each skill action casts its monstats skill in the mode ExecuteAction names") {
    UNITS_TEST_REQUIRE_WORLD();
    // ExecuteAction (0x005fcb60): 9 Baal Tentacle in mode 9 (S2), 11 Baal Nova (added first) in 10
    // (S3), 12 Baal Inferno in 8 (S1), 13 Baal Cold Missiles in 4 (A1), 10 Attack2 (5), 8 Skill6
    // (Defense Curse, Sk6mode S3 = 10) at a target whose max life exceeds its max mana.
    struct Case {
        int nAction;
        uint32_t eMode;
    };
    const Case kCases[] = {{9, 9}, {11, 10}, {12, 8}, {13, 4}, {10, 5}, {8, 10}};
    for (const Case & c : kCases) {
        CAPTURE(c.nAction);
        UnitScope tScope;
        Field f(1, "ai2baal1");
        REQUIRE(f.Ok());
        D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x2f00 + (uint32_t)c.nAction);
        REQUIRE(pBaal != nullptr);
        REQUIRE(Mode(pBaal) == eD2MonsterAnimMode_ns::Neutral);
        Baal::ExecuteAction(f.Game(), pBaal, AiOf(pBaal), f.Player(), c.nAction, nullptr);
        CHECK(Mode(pBaal) == c.eMode);
        if (c.nAction == 11) {
            CHECK(D2Common::Skills::GetSkillByEnum(pBaal, SKILL_BaalNova) != nullptr);
        }
        f.Run(40);
    }
}

TEST_CASE("ai2 baal: the movement and idle actions never cast") {
    UNITS_TEST_REQUIRE_WORLD();
    for (int nAction : {0, 1, 2, 3, 4, 5, 6, 7, 16}) {
        CAPTURE(nAction);
        UnitScope tScope;
        Field f(1, "ai2baal2");
        REQUIRE(f.Ok());
        D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x2f20 + (uint32_t)nAction);
        REQUIRE(pBaal != nullptr);
        Baal::ExecuteAction(f.Game(), pBaal, AiOf(pBaal), f.Player(), nAction, nullptr);
        // Walks (2..6) or a planned think (0, 1, 7, 16): no skill or attack mode.
        const uint32_t e = Mode(pBaal);
        CHECK((e == eD2MonsterAnimMode_ns::Neutral || e == eD2MonsterAnimMode_ns::Walk || e == eD2MonsterAnimMode_ns::Run));
    }
}

TEST_CASE("ai2 baal: the teleport action casts Baal Teleport, without a target it idles") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2baal3");
    REQUIRE(f.Ok());
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x2f30);
    REQUIRE(pBaal != nullptr);
    // 14 without a target falls back to action 0 (a planned think).
    Baal::ExecuteAction(f.Game(), pBaal, AiOf(pBaal), nullptr, 14, nullptr);
    CHECK(Mode(pBaal) == eD2MonsterAnimMode_ns::Neutral);
    // 14 at a target: Skill5 (Baal Teleport, Sk5mode A1 = 4) to a spot 25 tiles away from it, or
    // action 0 when no spot is free.
    Baal::ExecuteAction(f.Game(), pBaal, AiOf(pBaal), f.Player(), 14, nullptr);
    const uint32_t e = Mode(pBaal);
    CHECK((e == 4 || e == eD2MonsterAnimMode_ns::Neutral));
    f.Run(30);
}

TEST_CASE("ai2 baal: the clone action splits off one clone with a third of Baal's life") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2baal4");
    REQUIRE(f.Ok());
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 5, 0, 0x2f40);
    REQUIRE(pBaal != nullptr);
    const uint32_t nBaal = pBaal->nUnitGUID;
    D2AiGeneralStrc * pAi = AiOf(pBaal);
    const int32_t nClonesBefore = pAi->nArgs[1];
    Baal::ExecuteAction(f.Game(), pBaal, pAi, f.Player(), 15, nullptr);
    // sSpawnClone: one baalclone within 12 tiles of the target, owned by Baal, NOXP and NOTC, max life
    // a third of Baal's, no regeneration; the clone count in nArgs[1] goes up by one.
    std::vector<D2UnitStrc *> aClones = NewMonsters(tScope, kBaalClone);
    REQUIRE(aClones.size() == 1);
    D2UnitStrc * pClone = aClones[0];
    const uint32_t nClone = pClone->nUnitGUID;
    CHECK(V(pAi->nArgs[1]) == nClonesBefore + 1);
    CHECK((V(pClone->eUnitFlags) & UNITFLAG_NOXP) != 0);
    CHECK((V(pClone->eUnitFlags) & UNITFLAG_NOTC) != 0);
    CHECK(Stat(pClone, UNITSTAT_maxhp) == D2Common::Stats::StatsEx::GetMaxLifeFromUnit(pBaal) / 3);
    CHECK(Stat(pClone, UNITSTAT_hpregen) == 0);
    CHECK(D2Game::Ai::AiGeneral::GetOwnerUnit(pClone) == pBaal);
    CHECK(Distance(pClone, f.Player()) <= 13);
    // A living clone holds a second one back.
    Baal::ExecuteAction(f.Game(), pBaal, pAi, f.Player(), 15, nullptr);
    CHECK(NewMonsters(tScope, kBaalClone).size() == 1);
    CHECK(V(pAi->nArgs[1]) == nClonesBefore + 1);
    // The clone fights (ThinkBaalCrabClone) while Baal lives, and kills itself once he is dead.
    for (int i = 0; i < 60; i++) {
        f.Run(1);
        if (FindMonster(nBaal)) {
            MakeSturdy(FindMonster(nBaal));
        }
    }
    REQUIRE(FindMonster(nClone) != nullptr);
    CHECK(!UnitIsDead(FindMonster(nClone)));
    D2Game::UNIT::SUnitDmg::KillMonster(f.Game(), FindMonster(nBaal), nullptr, 1);
    bool bCloneDied = false;
    for (int i = 0; i < 120 && !bCloneDied; i++) {
        f.Run(1);
        D2UnitStrc * p = FindMonster(nClone);
        bCloneDied = !p || UnitIsDead(p);
    }
    CHECK(bCloneDied);
}

TEST_CASE("ai2 baal: a tentacle rises beside Baal, its kind from the seed's low bit") {
    UNITS_TEST_REQUIRE_WORLD();
    for (uint32_t nSeed = 1; nSeed <= 6; nSeed++) {
        CAPTURE(nSeed);
        UnitScope tScope;
        Field f(1, "ai2baal5");
        REQUIRE(f.Ok());
        D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 6, 0, 0x2f50 + nSeed);
        REQUIRE(pBaal != nullptr);
        D2Common::Seed::InitSeedParam666(&pBaal->sSeed, (int32_t)(nSeed * 2654435761u));
        // SpawnTentacle (0x005fd0f0): bit 0 of the next seed low word picks 0x2dc (mode Neutral) or
        // 0x2db (mode 7); the tentacle is NOXP and in STATE_uberminion.
        const int nExpect = (NextLow(pBaal->sSeed) & 1) ? 0x2db : 0x2dc;
        Baal::SpawnTentacle(f.Game(), pBaal);
        std::vector<D2UnitStrc *> a = NewMonsters(tScope, nExpect);
        std::vector<D2UnitStrc *> aOther = NewMonsters(tScope, nExpect == 0x2db ? 0x2dc : 0x2db);
        CHECK(aOther.empty());
        REQUIRE(a.size() == 1);
        CHECK((a[0]->eUnitFlags & UNITFLAG_NOXP) != 0);
        CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(a[0], STATE_uberminion));
        CHECK(Distance(a[0], pBaal) <= 4);
    }
}

TEST_CASE("ai2 baal: the crab Baal fights a player beside it") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2baal6");
    REQUIRE(f.Ok());
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 6, 0, 0x2f60);
    REQUIRE(pBaal != nullptr);
    const uint32_t nBaal = pBaal->nUnitGUID;
    REQUIRE(V(AiOf(pBaal)->fpFunction) == &D2Game::Monster::AI::Baal::ThinkBaalCrab);
    // ThinkBaalCrab: a target, the anchor command (10, Baal's spawn spot) made on the first think, an
    // action, the next think in 25 frames.
    int nHurt = 0;
    for (int i = 0; i < 400; i++) {
        d2game_units::Tick();
        nHurt += Stat(f.Player(), UNITSTAT_hitpoints) < kSturdyHp ? 1 : 0;
        f.UpdateClient();
        MakeSturdy(f.Player());
        D2UnitStrc * p = FindMonster(nBaal);
        REQUIRE(p != nullptr);
        MakeSturdy(p);
    }
    CHECK(nHurt > 0);
    D2MonsterAiCmdStrc * pAnchor = D2Game::Ai::AiGeneral::FindMonsterAiCmd(FindMonster(nBaal), 10, 0);
    REQUIRE(pAnchor != nullptr);
    CHECK(V(pAnchor->nCmdArg[0]) == 10);
}

TEST_CASE("ai2 baal: the random target is the player on Baal's level, one seed step per candidate") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(2, "ai2baal7");
    REQUIRE(f.Ok());
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 7, 0, 0x2f70);
    REQUIRE(pBaal != nullptr);
    D2Common::Seed::InitSeedParam666(&pBaal->sSeed, 0x2f71);
    const D2SeedStrc tBefore = pBaal->sSeed;
    // BaalFindRandomTargetPlayer (0x005f8010): every player node on the same level,
    // alive and within 1020, rolls once; class weight + roll % 20 is never below 0, so the last such
    // player is the target. The only player in the Cold Plains is this one.
    CHECK(D2Game::Monster::AI::BaalFindRandomTargetPlayer(f.Game(), pBaal) == f.Player());
    D2SeedStrc tOne = tBefore;
    const uint64_t n = (uint64_t)(uint32_t)tOne.nSeedLow * 0x6ac690c5u + (uint64_t)(uint32_t)tOne.nSeedHigh;
    CHECK(V(pBaal->sSeed.nSeedLow) == (uint32_t)n);
    CHECK(V(pBaal->sSeed.nSeedHigh) == (uint32_t)(n >> 32));
}

TEST_CASE("ai2 baal: an Uber minion rises at the boss, its kind from the seed's low three bits") {
    UNITS_TEST_REQUIRE_WORLD();
    // UberBossSpawnMinion (0x005f7f10): classes 0x2d5, 0x2d5, 0x2d6, 0x2d6, 0x2d7, 0x2d8, 0x2d9, 0x2da by
    // seed low & 7, all in mode 8, within 4 of the anchor, NOXP and STATE_uberminion.
    const int kKinds[8] = {0x2d5, 0x2d5, 0x2d6, 0x2d6, 0x2d7, 0x2d8, 0x2d9, 0x2da};
    int nRisen = 0;
    for (uint32_t nSeed = 1; nSeed <= 8; nSeed++) {
        CAPTURE(nSeed);
        UnitScope tScope;
        Field f(1, "ai2uber");
        REQUIRE(f.Ok());
        D2UnitStrc * pBoss = f.Spawn(0, 6, 0, 0x2f80 + nSeed);
        REQUIRE(pBoss != nullptr);
        D2Common::Seed::InitSeedParam666(&pBoss->sSeed, (int32_t)(nSeed * 40503u));
        const int nExpect = kKinds[NextLow(pBoss->sSeed) & 7];
        D2Game::Monster::AI::UberBossSpawnMinion(f.Game(), pBoss, nSeed % 2 ? nullptr : f.Player());
        std::vector<D2UnitStrc *> a = NewMonsters(tScope, nExpect);
        if (a.empty()) {
            continue;  // no free tile within 4
        }
        REQUIRE(a.size() == 1);
        nRisen++;
        CHECK(Mode(a[0]) == 8);
        CHECK((a[0]->eUnitFlags & UNITFLAG_NOXP) != 0);
        CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(a[0], STATE_uberminion));
        CHECK(Distance(a[0], nSeed % 2 ? pBoss : f.Player()) <= 6);
    }
    CHECK(nRisen >= 6);
}

TEST_CASE("ai2 baal: the inferno reset drops the state, keeps the think and gives the anchor back") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2baal8");
    REQUIRE(f.Ok());
    D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 7, 0, 0x2f90);
    REQUIRE(pBaal != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pBaal);
    const int nFunction = V(pAi->nFunctionId);
    D2MonsterAiCmdStrc tAnchor;
    memset(&tAnchor, 0, sizeof(tAnchor));
    tAnchor.nCmdArg[0] = 10;
    tAnchor.nCmdArg[1] = 0x1234;
    tAnchor.nCmdArg[2] = 0x2345;
    D2Game::Ai::AiGeneral::CreateAiCmdAndFill(f.Game(), pBaal, &tAnchor);
    D2Common::DATATBLS::ItemStats::SetState(pBaal, STATE_inferno, 1);
    REQUIRE(D2Common::DATATBLS::ItemStats::StatsGetState(pBaal, STATE_inferno));
    // ResetInfernoAndReattach (0x005fcf30): saves the anchor command's spot, clears STATE_inferno,
    // re-attaches the think of the same function id, re-creates the anchor at the saved spot when it
    // is gone, and thinks again next frame. The crab's AI list entry (AiThink.cpp) has this function
    // as its fpSecondary, so the first re-attach, from ThinkBaalCrab, only swaps the think to it.
    D2AiParamStrc tParam;
    memset(&tParam, 0, sizeof(tParam));
    tParam.pMonsterAiGeneral = pAi;
    Baal::ResetInfernoAndReattach(f.Game(), pBaal, &tParam);
    CHECK(!D2Common::DATATBLS::ItemStats::StatsGetState(pBaal, STATE_inferno));
    CHECK(V(pAi->nFunctionId) == nFunction);
    CHECK(V(pAi->fpFunction) == &Baal::ResetInfernoAndReattach);
    D2MonsterAiCmdStrc * pAnchor = D2Game::Ai::AiGeneral::FindMonsterAiCmd(pBaal, 10, 0);
    REQUIRE(pAnchor != nullptr);
    CHECK(V(pAnchor->nCmdArg[1]) == 0x1234);
    CHECK(V(pAnchor->nCmdArg[2]) == 0x2345);
    // The second, from the secondary, is a full re-attach (the AI commands reset) back to
    // ThinkBaalCrab, and the anchor is made again at the saved spot.
    Baal::ResetInfernoAndReattach(f.Game(), pBaal, &tParam);
    CHECK(V(pAi->fpFunction) == &Baal::ThinkBaalCrab);
    pAnchor = D2Game::Ai::AiGeneral::FindMonsterAiCmd(pBaal, 10, 0);
    REQUIRE(pAnchor != nullptr);
    CHECK(V(pAnchor->nCmdArg[1]) == 0x1234);
    CHECK(V(pAnchor->nCmdArg[2]) == 0x2345);
}

TEST_CASE("ai2 baal: the crab Baal with its anchor far from the target still fights soundly") {
    UNITS_TEST_REQUIRE_WORLD();
    // sEvaluateCombatAction (Baal.cpp): the target beyond 0x4b of the anchor is "very far", beyond
    // 100 "beyond the limit"; both feed sSelectActionWeighted / sThroneRoomChooseAction.
    for (int nOff : {0x50, 0x80}) {
        CAPTURE(nOff);
        UnitScope tScope;
        Field f(1, "ai2baal9");
        REQUIRE(f.Ok());
        D2UnitStrc * pBaal = f.Spawn(kBaalCrab, 9, 0, 0x2fa0 + (uint32_t)nOff);
        REQUIRE(pBaal != nullptr);
        const uint32_t nBaal = pBaal->nUnitGUID;
        const POINT tPl = Coords(f.Player());
        D2MonsterAiCmdStrc tAnchor;
        memset(&tAnchor, 0, sizeof(tAnchor));
        tAnchor.nCmdArg[0] = 10;
        tAnchor.nCmdArg[1] = tPl.x + nOff;
        tAnchor.nCmdArg[2] = tPl.y;
        D2Game::Ai::AiGeneral::CreateAiCmdAndFill(f.Game(), pBaal, &tAnchor);
        for (int i = 0; i < 300; i++) {
            d2game_units::Tick();
            f.UpdateClient();
            MakeSturdy(f.Player());
            D2UnitStrc * p = FindMonster(nBaal);
            REQUIRE(p != nullptr);
            MakeSturdy(p);
            CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
        }
        CHECK(V(AiOf(FindMonster(nBaal))->fpFunction) == &Baal::ThinkBaalCrab);
    }
}
