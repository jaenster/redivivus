// Redivivus' own code, not recovered from any Blizzard binary.
//
// Sisters' Burial Grounds (A1Q2) per-player helpers and callbacks: the join restore from the
// journal steps, the step sync, the journal notify filter, the party credit gate, the Blood Raven
// proximity credit and the leave-town level change. Expected values from the 1.14d bodies
// (A1Q2.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Game/Quests/A1Q2.h"

using namespace quests3;

namespace {

namespace A1Q2 = D2Game::Quests::QUESTS::A1Q2;

void ClearBurial(D2BitBufferStrc * p) {
    for (int s = 0; s < 16; s++) {
        Unset(p, QUEST_SistersBurialGrounds, (eD2QuestState)s);
    }
}

}  // namespace

TEST_CASE("quests: A1Q2 a starting player's journal steps rebuild the quest state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "q3a1BurJoin");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    REQUIRE(pQuest);
    D2BitBufferStrc * pRec = Record(tPlayer);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 13, tPlayer.pUnit, nullptr);
    struct Row {
        eD2QuestState eStep;
        int nFlag, nPrev;
    };
    // Step0x04 -> 3/2, Step0x03 -> 3/1, Step0x02 -> 2/1 (checked in that order)
    const Row aRows[3] = {{QUESTSTATE_Step0x04, 3, 2}, {QUESTSTATE_Step0x03, 3, 1}, {QUESTSTATE_Step0x02, 2, 1}};
    for (int i = 0; i < 3; i++) {
        ClearBurial(pRec);
        Set(pRec, QUEST_SistersBurialGrounds, aRows[i].eStep);
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
        A1Q2::PlayerStartedGameCallback(pQuest, &tArg);
        CHECK(pQuest->nStateFlag == aRows[i].nFlag);
        CHECK(pQuest->nStateFlagPrev == aRows[i].nPrev);
    }
    // no step: untouched
    ClearBurial(pRec);
    pQuest->nStateFlag = 0;
    A1Q2::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 0);
    // Completed or FinishedInPreviousGame: nothing restored even with a step
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x02);
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_FinishedInPreviousGame);
    A1Q2::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Completed);
    A1Q2::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 0);
    ClearBurial(pRec);
}

TEST_CASE("quests: A1Q2 the step sync and the notify filter follow the record") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "q3a1BurSync");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearBurial(pRec);

    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;
    A1Q2::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x03));
    pQuest->nStateFlagPrev = 2;
    A1Q2::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x04));
    ClearBurial(pRec);
    pQuest->nStateFlag = 4;
    A1Q2::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x04));
    pQuest->nStateFlag = 2;
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits);
    A1Q2::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x02));
    Unset(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits);
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Completed);
    A1Q2::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x02));

    // NotifyQuestStateToPlayer: Completed without JustCompleted/CannotComplete -> no 0x5D
    tPlayer.Drain();
    A1Q2::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(QuestStatePackets(tPlayer.Drain(), 2).empty());
    // Completed and JustCompleted -> SendQuestUpdateToPlayer(.., 2)
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted);
    A1Q2::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(QuestStatePackets(tPlayer.Drain(), 2).empty());
    // FinishedInPreviousGame with CannotComplete -> sent as well
    ClearBurial(pRec);
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_FinishedInPreviousGame);
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_CannotCompleteQuestInGame);
    A1Q2::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(QuestStatePackets(tPlayer.Drain(), 2).empty());
    ClearBurial(pRec);
}

TEST_CASE("quests: A1Q2 party credit and Blood Raven proximity credit gates") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "q3a1BurNear");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawn(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    D2QuestDataA1Q2Strc * pData = pQuest->pQuestSpecificData.pA1Q2;
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearBurial(pRec);

    // ExecuteOnUnitFunc: an unfinished player in Act I -> JustCompleted + RewardAwaits
    A1Q2::ExecuteOnUnitFunc(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted));
    CHECK(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits));
    Unset(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted);
    A1Q2::ExecuteOnUnitFunc(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted));
    ClearBurial(pRec);
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Completed);
    A1Q2::ExecuteOnUnitFunc(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits));
    ClearBurial(pRec);

    // SetRewardForNearbyPlayers: Blood Raven in the player's room -> credit
    D2UnitStrc * pRaven = MonsterBeside(tPlayer, MonsterUnitBloodraven, 3, 3);
    REQUIRE(pRaven);
    REQUIRE(D2Common::Units::UnitGetRoom(pRaven) == D2Common::Units::UnitGetRoom(tPlayer.pUnit));
    pData->nBloodRavenGUID = (int32_t)pRaven->nUnitGUID;
    pData->bRewardGiven = 0;  // not given yet: nothing happens
    CHECK(A1Q2::SetRewardForNearbyPlayers(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits));
    pData->bRewardGiven = 1;
    A1Q2::SetRewardForNearbyPlayers(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted));
    CHECK(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits));
    // already pending: JustCompleted not rewritten
    Unset(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted);
    A1Q2::SetRewardForNearbyPlayers(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted));
    ClearBurial(pRec);
}

TEST_CASE("quests: A1Q2 leaving the Rogue Encampment at state 2 advances to 3 unless done") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "q3a1BurLeave");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearBurial(pRec);
    pQuest->bIsNotIntroduction = 1;

    // old level 1 (town) to the Cold Plains, state 2, unfinished: SetStateFlag 3 and the step sync
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tArg = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, LEVEL_RogueEncampment, LEVEL_ColdPlains);
    A1Q2::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x03));
    // reward pending: stays at 2
    ClearBurial(pRec);
    pQuest->nStateFlag = 2;
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits);
    A1Q2::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 2);
    ClearBurial(pRec);
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Completed);
    A1Q2::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 2);
    // other state: no change
    ClearBurial(pRec);
    pQuest->nStateFlag = 4;
    A1Q2::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 4);
    ClearBurial(pRec);
}

TEST_CASE("quests: A1Q2 the filters and Kashya's turn-in gates") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "q3a1BurFilt");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearBurial(pRec);

    // ActiveFilter (00218540): Kashya only; given and not pending -> active; Completed -> not;
    // pending -> active
    pQuest->nStateFlag = 1;
    CHECK(A1Q2::ActiveFilter(pQuest, 0x96, tPlayer.pUnit, pRec, nullptr));
    CHECK_FALSE(A1Q2::ActiveFilter(pQuest, 0x94, tPlayer.pUnit, pRec, nullptr));
    pQuest->nStateFlag = 3;
    CHECK_FALSE(A1Q2::ActiveFilter(pQuest, 0x96, tPlayer.pUnit, pRec, nullptr));
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits);
    CHECK(A1Q2::ActiveFilter(pQuest, 0x96, tPlayer.pUnit, pRec, nullptr));
    Set(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Completed);
    CHECK_FALSE(A1Q2::ActiveFilter(pQuest, 0x96, tPlayer.pUnit, pRec, nullptr));
    ClearBurial(pRec);

    // SequenceFilter (00218e62): mid-quest -> true; finished with no successor slot -> false
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 2;
    CHECK(A1Q2::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 2);
    pQuest->nStateFlag = 5;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A1Q2::SequenceFilter(pQuest));

    // ScrollMessageCallback: another npc, another message, or 0x5c without the reward: no change
    pQuest->nStateFlag = 4;
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, 0x94, 0x51);
    A1Q2::ScrollMessageCallback(pQuest, &tOther);
    D2QuestArgStrc tMsg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, 0x96, 0x52);
    A1Q2::ScrollMessageCallback(pQuest, &tMsg);
    D2QuestArgStrc tTurnIn = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, 0x96, 0x5c);
    A1Q2::ScrollMessageCallback(pQuest, &tTurnIn);
    CHECK(pQuest->nStateFlag == 4);
    CHECK_FALSE(Has(pRec, QUEST_SistersBurialGrounds, QUESTSTATE_Completed));
}
