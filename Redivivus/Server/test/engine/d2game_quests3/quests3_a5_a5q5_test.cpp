// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q5 Rite of Passage on the Arreat Summit: the per-player credit when the Ancients fall
// (OnAncientsDefeated, the party share, the level gate and the experience reward), the arena
// bookkeeping on a death or a departure (OnPlayerDeath, OnPlayerLeaveArreatSummit,
// OnPlayerLeavesSummit with CountLivingPlayersOnSummit). Expected values are the branches of the
// 1.14d functions (Source/D2Game/Quests/A5Q5.cpp, a5q5.cpp in the asm paths).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Quests/A5Q5.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"

using namespace quests3;
using d2game_quests_a5::MakeAct5Player;
using d2game_quests_a5::ClearQuest;
using d2game_quests_a5::SetLevel;
using d2game_quests_a5::ScopedParty;

namespace {

namespace A5Q5 = D2Game::Quests::QUESTS::A5Q5;

int32_t Stat(UNIT * pUnit, int nStat) {
    return D2Common::Stats::StatsEx::GetUnitStat(pUnit, nStat, 0);
}

// No statue, ancient or altar GUID of the block names a live unit, so sResetAncientsArena touches
// nothing of the shared game besides the block.
void DetachArena(D2QuestDataA5Q5Strc * p) {
    for (int i = 0; i < 3; i++) {
        p->anStatueObjectGUID[i] = -2;
        p->anAncientMonsterGUID[i] = -2;
        p->abAncientSpawned[i] = 0;
        p->abAncientDead[i] = 1;
        p->anStatueMode[i] = 4;
    }
    p->nAltarGUID = -2;
    p->nAltarObjectMode = 2;
    p->bAncientsSpawned = 1;
}

}  // namespace

TEST_CASE("quests: A5Q5 the Ancients' fall credits level 20 players on the summit and their party") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> pA = MakeAct5Player(4, "q3a5Rite");
    std::unique_ptr<TestPlayer> pB = MakeAct5Player(1, "q3a5RiteB");
    REQUIRE(pA);
    REQUIRE(pB);
    REQUIRE(pA->Ok());
    REQUIRE(pB->Ok());
    ::SGAMEDATA * pGame = pA->pGame;
    QuestScope tQuests(pGame);
    EngineTest::WildernessScope tWild(*pA, LEVEL_ArreatSummit);
    REQUIRE(tWild.Ok());
    REQUIRE(d2game_quests_a5::LevelOf(pA->pUnit) == LEVEL_ArreatSummit);
    D2BitBufferStrc * pRecA = Record(*pA);
    D2BitBufferStrc * pRecB = Record(*pB);
    ClearQuest(pRecA, QUEST_RiteOfPassage);
    ClearQuest(pRecB, QUEST_RiteOfPassage);

    // Level 19 on normal is below (difficulty + 1) * 0x14: nothing.
    SetLevel(pA->pUnit, 19);
    A5Q5::OnAncientsDefeated(pGame, pA->pUnit, nullptr);
    CHECK_FALSE(Has(pRecA, QUEST_RiteOfPassage, QUESTSTATE_Completed));

    // Level 20 on the summit: JustCompleted + Completed, experience grows (RewardExperienceFromAncients,
    // 1,400,000 on normal capped to one level), and the party member in Act V (Harrogath) shares it.
    SetLevel(pA->pUnit, 20);
    SetLevel(pB->pUnit, 20);
    const int32_t nExpA = Stat(pA->pUnit, UNITSTAT_experience);
    const int32_t nExpB = Stat(pB->pUnit, UNITSTAT_experience);
    {
        ScopedParty tParty(pGame, pA->pUnit, pB->pUnit);
        A5Q5::OnAncientsDefeated(pGame, pA->pUnit, nullptr);
    }
    CHECK(Has(pRecA, QUEST_RiteOfPassage, QUESTSTATE_Completed));
    CHECK(Has(pRecA, QUEST_RiteOfPassage, QUESTSTATE_JustCompleted));
    CHECK(Stat(pA->pUnit, UNITSTAT_experience) > nExpA);
    CHECK(Has(pRecB, QUEST_RiteOfPassage, QUESTSTATE_Completed));
    CHECK(Has(pRecB, QUEST_RiteOfPassage, QUESTSTATE_JustCompleted));
    CHECK(Stat(pB->pUnit, UNITSTAT_experience) > nExpB);

    // Already Completed: no second reward.
    const int32_t nExpA2 = Stat(pA->pUnit, UNITSTAT_experience);
    A5Q5::OnAncientsDefeated(pGame, pA->pUnit, nullptr);
    CHECK(Stat(pA->pUnit, UNITSTAT_experience) == nExpA2);

    // The party share has the same level gate.
    ClearQuest(pRecB, QUEST_RiteOfPassage);
    SetLevel(pB->pUnit, 19);
    A5Q5::SetCompleteForPartyMember(pGame, pB->pUnit, nullptr);
    CHECK_FALSE(Has(pRecB, QUEST_RiteOfPassage, QUESTSTATE_Completed));
    ClearQuest(pRecA, QUEST_RiteOfPassage);
    ClearQuest(pRecB, QUEST_RiteOfPassage);
}

TEST_CASE("quests: A5Q5 a death on the summit resets the arena and counts a resurrection") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Death");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RiteOfPassage);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    DetachArena(pBlock);
    pBlock->bAncientsDefeated = 0;
    pBlock->nResurrectionCount = 0;
    pBlock->bAncientsActive = 1;
    pBlock->bAncientsFightStarted = 1;

    // In Harrogath: all three hooks return before reading the block.
    A5Q5::OnPlayerDeath(pGame, p->pUnit);
    A5Q5::OnPlayerLeaveArreatSummit(pGame, p->pUnit);
    A5Q5::OnPlayerLeavesSummit(pGame, p->pUnit);
    CHECK(pBlock->nResurrectionCount == 0);
    CHECK(pBlock->bAncientsActive == 1);

    EngineTest::WildernessScope tWild(*p, LEVEL_ArreatSummit);
    REQUIRE(tWild.Ok());
    // Ancients defeated: a death changes nothing.
    pBlock->bAncientsDefeated = 1;
    A5Q5::OnPlayerDeath(pGame, p->pUnit);
    CHECK(pBlock->nResurrectionCount == 0);
    // Not defeated: count + 1, fight and active cleared, statue modes and dead flags zeroed.
    pBlock->bAncientsDefeated = 0;
    A5Q5::OnPlayerDeath(pGame, p->pUnit);
    CHECK(pBlock->nResurrectionCount == 1);
    CHECK(pBlock->bAncientsFightStarted == 0);
    CHECK(pBlock->bAncientsActive == 0);
    CHECK(pBlock->bAncientsSpawned == 0);
    CHECK(pBlock->anStatueMode[0] == 0);
    CHECK(pBlock->abAncientDead[2] == 0);
    CHECK(pBlock->nAltarObjectMode == 0);

    // Leaving: count - 1; back to 0 with the fight active sets bAncientsFightStarted.
    pBlock->bAncientsActive = 1;
    pBlock->nResurrectionCount = 2;
    A5Q5::OnPlayerLeaveArreatSummit(pGame, p->pUnit);
    CHECK(pBlock->nResurrectionCount == 1);
    CHECK(pBlock->bAncientsFightStarted == 0);
    A5Q5::OnPlayerLeaveArreatSummit(pGame, p->pUnit);
    CHECK(pBlock->nResurrectionCount == 0);
    CHECK(pBlock->bAncientsFightStarted == 1);
}

TEST_CASE("quests: A5Q5 the arena resets only when no living player stays on the summit") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Leave");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RiteOfPassage);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    EngineTest::WildernessScope tWild(*p, LEVEL_ArreatSummit);
    REQUIRE(tWild.Ok());
    pQuest->bIsNotIntroduction = 1;
    DetachArena(pBlock);
    pBlock->nResurrectionCount = 0;
    pBlock->bAncientsDefeated = 0;
    pBlock->bAncientsActive = 1;

    // Fight not started: returns before the count.
    pBlock->bAncientsFightStarted = 0;
    pBlock->nPlayersOnSummit = 7;
    A5Q5::OnPlayerLeavesSummit(pGame, p->pUnit);
    CHECK(pBlock->nPlayersOnSummit == 7);
    // A resurrection pending: same.
    pBlock->bAncientsFightStarted = 1;
    pBlock->nResurrectionCount = 1;
    A5Q5::OnPlayerLeavesSummit(pGame, p->pUnit);
    CHECK(pBlock->nPlayersOnSummit == 7);
    // Closed quest: same.
    pBlock->nResurrectionCount = 0;
    pQuest->bIsNotIntroduction = 0;
    A5Q5::OnPlayerLeavesSummit(pGame, p->pUnit);
    CHECK(pBlock->nPlayersOnSummit == 7);
    pQuest->bIsNotIntroduction = 1;

    // The player still stands on the summit alive: the recount finds one, so no reset.
    A5Q5::OnPlayerLeavesSummit(pGame, p->pUnit);
    CHECK(pBlock->nPlayersOnSummit == 1);
    CHECK(pBlock->bAncientsFightStarted == 1);
    CHECK(pBlock->bAncientsActive == 1);

    // CountLivingPlayersOnSummit on its own: one more for a living player on the summit.
    pBlock->nPlayersOnSummit = 0;
    A5Q5::CountLivingPlayersOnSummit(pGame, p->pUnit, nullptr);
    CHECK(pBlock->nPlayersOnSummit == 1);
}

TEST_CASE("quests: A5Q5 the last player off the summit mid-fight puts the arena back") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Empty");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RiteOfPassage);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    // A unit left standing on the summit after the player went home (the hook reads only its room).
    UNIT * pLeaver = nullptr;
    {
        EngineTest::WildernessScope tWild(*p, LEVEL_ArreatSummit);
        REQUIRE(tWild.Ok());
        pLeaver = MonsterBeside(*p, MonsterUnitSkeleton1, 3, 3);
    }
    REQUIRE(pLeaver);
    REQUIRE(d2game_quests_a5::LevelOf(pLeaver) == LEVEL_ArreatSummit);
    pQuest->bIsNotIntroduction = 1;
    DetachArena(pBlock);
    pBlock->nResurrectionCount = 0;
    pBlock->bAncientsDefeated = 0;
    pBlock->bAncientsActive = 1;
    pBlock->bAncientsFightStarted = 1;
    pBlock->nPlayersOnSummit = 5;

    // Nobody alive on the summit: count 0, fight and active cleared, sResetAncientsArena zeroes the
    // statue modes, the dead flags and bAncientsSpawned.
    A5Q5::OnPlayerLeavesSummit(pGame, pLeaver);
    CHECK(pBlock->nPlayersOnSummit == 0);
    CHECK(pBlock->bAncientsFightStarted == 0);
    CHECK(pBlock->bAncientsActive == 0);
    CHECK(pBlock->bAncientsSpawned == 0);
    CHECK(pBlock->anStatueMode[1] == 0);
    CHECK(pBlock->abAncientDead[0] == 0);
}

TEST_CASE("quests: A5Q5 each Ancient's death marks its own slot and the last one ends the fight") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Kill");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RiteOfPassage);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_RiteOfPassage);
    DetachArena(pBlock);
    for (int i = 0; i < 3; i++) {
        pBlock->abAncientDead[i] = 0;
    }
    pBlock->bAncientsFightStarted = 1;
    pBlock->bAncientsActive = 1;
    pBlock->nResurrectionCount = 0;
    pBlock->bResetTimerAdded = 1;  // no ResetAncientsStatues timer
    pBlock->bAncientsDefeated = 0;
    pBlock->nAncientsAlive = 3;
    UNIT * pKorlic = MonsterBeside(*p, 0x21d, 3, 3);
    UNIT * pMadawc = MonsterBeside(*p, 0x21e, -3, 3);
    UNIT * pTalic = MonsterBeside(*p, 0x21c, 3, -3);
    REQUIRE((pKorlic && pMadawc && pTalic));

    // 0x21d sets abAncientDead[0], 0x21e abAncientDead[1]; each takes one off nAncientsAlive.
    D2QuestArgStrc tKill = MakeArg(pGame, 8, p->pUnit, pKorlic);
    A5Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->abAncientDead[0] == 1);
    CHECK(pBlock->nAncientsAlive == 2);
    tKill.pTarget = pMadawc;
    A5Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->abAncientDead[1] == 1);
    CHECK(pBlock->abAncientDead[2] == 0);
    CHECK(pBlock->nAncientsAlive == 1);
    CHECK(pBlock->bAncientsDefeated == 0);

    // The last (0x21c, slot 2) on a closed quest: bAncientsDefeated, then the return before any credit.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 3;
    tKill.pTarget = pTalic;
    A5Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->abAncientDead[2] == 1);
    CHECK(pBlock->bAncientsDefeated == 1);
    CHECK(pQuest->nStateFlag == 3);
    CHECK_FALSE(Has(pRec, QUEST_RiteOfPassage, QUESTSTATE_Completed));

    // Live quest whose journal already shows 0xd: state 5 and the Worldstone portal 0x231 at the
    // kill, but no second broadcast (nStateFlagPrev stays 0xd); a level 1 killer gets no credit.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 0xd;
    pQuest->nQuestPacketFlags = 0x55;
    pBlock->nAncientsAlive = 1;
    A5Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nQuestPacketFlags == 0x55);
    CHECK(tSpawn.AddedOfClass(UNIT_OBJECT, 0x231) == 1);
    CHECK_FALSE(Has(pRec, QUEST_RiteOfPassage, QUESTSTATE_Completed));

    // Another class: the switch default returns.
    pBlock->nAncientsAlive = 5;
    tKill.pTarget = p->pUnit;
    A5Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->nAncientsAlive == 5);
    ClearQuest(pRec, QUEST_RiteOfPassage);
}

TEST_CASE("quests: A5Q5 the Worldstone portal and stairs open once the Ancients are dead") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "q3a5Door");
    REQUIRE(p);
    REQUIRE(p->Ok());
    ::SGAMEDATA * pGame = p->pGame;
    QuestScope tQuests(pGame);
    SpawnScope tSpawn(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RiteOfPassage);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRec = Record(*p);
    ClearQuest(pRec, QUEST_RiteOfPassage);
    ScopedUnit tPortal(*p, 0x231, 3, 3);
    REQUIRE(tPortal.Get());
    d2game_quests_a5::PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(tPortal.Get()));
    D2ObjectOperateFnArg tOp = OperateArg(pGame, tPortal.Get(), p->pUnit);

    // Stairs: Opened with the Ancients dead and spawned -> mode 0 and door mode 0 (then the Operating
    // arm, also mode 0).
    pBlock->bAncientsDefeated = 1;
    pBlock->bAncientsSpawned = 1;
    pBlock->nSummitDoorObjectMode = 2;
    D2Common::Units::ChangeAnimMode(tPortal.Get(), OBJECT_MODE_OPENED);
    CHECK(A5Q5::OperateFuncWorldstoneStairPortal(&tOp) == 0);
    CHECK(tPortal.Get()->eAnimMode.field_1c == 0);
    CHECK(pBlock->nSummitDoorObjectMode == 0);
    // Neutral with the Ancients dead: TakeStairs (no warp in a Harrogath room), the mode stays.
    CHECK(A5Q5::OperateFuncWorldstoneStairPortal(&tOp) == 0);
    CHECK(tPortal.Get()->eAnimMode.field_1c == 0);
    CHECK(d2game_quests_a5::LevelOf(p->pUnit) == LEVEL_Harrogath);

    // The portal: Completed record, Ancients dead, quest closed -> the Opened arm takes the stairs.
    Set(pRec, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    pQuest->bIsNotIntroduction = 0;
    pBlock->bAncientsSpawned = 0;
    D2Common::Units::ChangeAnimMode(tPortal.Get(), OBJECT_MODE_OPENED);
    CHECK(A5Q5::OperateFuncWorldstonePortalActivate(&tOp) == 0);
    CHECK(tPortal.Get()->eAnimMode.field_1c == 2);
    CHECK(d2game_quests_a5::LevelOf(p->pUnit) == LEVEL_Harrogath);
    ClearQuest(pRec, QUEST_RiteOfPassage);
}
