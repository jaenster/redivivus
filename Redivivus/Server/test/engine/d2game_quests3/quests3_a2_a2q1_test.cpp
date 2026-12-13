// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q1 Radament's Lair: the branches of its callbacks and record helpers driven one state at a time
// with a fixture player and Atma (MonStats 0xb0) beside it. Expected values are the branches of the
// 1.14d bodies (Source/D2Game/Quests/A2Q1.cpp, byte-matched; a2q1.cpp line numbers in comments).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Game/Quests/A2Q1.h"

using namespace quests3;

namespace {

namespace A2Q1 = D2Game::Quests::QUESTS::A2Q1;

constexpr int16_t kAtma = 0xb0;

void Clear(D2BitBufferStrc * pRecord, eD2Quests nQuest) {
    for (int i = 0; i < 16; i++) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, (eD2QuestState)i);
    }
}

}  // namespace

TEST_CASE("quests: A2Q1 rejoin rebuilds the live state from the journal steps") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3a2RadJoin");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);

    struct Row {
        eD2QuestState eStep;
        int nState;
        int nPrev;
    };
    // Step0x04 -> 3/2, Step0x03 -> 3/1, Step0x02 -> 2/1 (checked in that order).
    const Row aRows[3] = {{QUESTSTATE_Step0x04, 3, 2}, {QUESTSTATE_Step0x03, 3, 1}, {QUESTSTATE_Step0x02, 2, 1}};
    for (int i = 0; i < 3; i++) {
        Clear(pRecord, QUEST_RadamentsLair);
        Set(pRecord, QUEST_RadamentsLair, aRows[i].eStep);
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
        A2Q1::PlayerStartedGameCallback(pQuest, &tArg);
        CHECK(pQuest->nStateFlag == aRows[i].nState);
        CHECK(pQuest->nStateFlagPrev == aRows[i].nPrev);
    }
    // No step: nothing changes.
    Clear(pRecord, QUEST_RadamentsLair);
    pQuest->nStateFlag = 7;
    pQuest->nStateFlagPrev = 7;
    A2Q1::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 7);
    CHECK(pQuest->nStateFlagPrev == 7);
    Clear(pRecord, QUEST_RadamentsLair);
}

TEST_CASE("quests: A2Q1 the record mirror and the active filter follow the quest state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3a2RadRec");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_RadamentsLair);

    // Completed or RewardAwaits: no step is written.
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed);
    A2Q1::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x02));
    Clear(pRecord, QUEST_RadamentsLair);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    A2Q1::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x02));
    Clear(pRecord, QUEST_RadamentsLair);
    // 2 -> Step0x02; 3 with journal 1 -> Step0x03; 3 otherwise -> Step0x04; 4 -> nothing.
    A2Q1::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;
    A2Q1::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x03));
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x04));
    pQuest->nStateFlagPrev = 2;
    A2Q1::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x04));
    Clear(pRecord, QUEST_RadamentsLair);
    pQuest->nStateFlag = 4;
    A2Q1::UpdateQuestRecord(pGame, tPlayer.pUnit, nullptr);
    for (int i = 2; i <= 4; i++) {
        CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, (eD2QuestState)i));
    }

    // Active filter: only Atma; Completed false; live state 1 true unless finished before, then only
    // RewardAwaits makes it true.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    CHECK_FALSE(A2Q1::ActiveFilter(pQuest, 0x9a, tPlayer.pUnit, pRecord, nullptr));
    CHECK(A2Q1::ActiveFilter(pQuest, kAtma, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_FinishedInPreviousGame);
    CHECK_FALSE(A2Q1::ActiveFilter(pQuest, kAtma, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    CHECK(A2Q1::ActiveFilter(pQuest, kAtma, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed);
    CHECK_FALSE(A2Q1::ActiveFilter(pQuest, kAtma, tPlayer.pUnit, pRecord, nullptr));
    Clear(pRecord, QUEST_RadamentsLair);

    // NotifyRadamentComplete returns 0 on every path (a broadcast callback).
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed);
    CHECK(A2Q1::NotifyRadamentComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK(A2Q1::NotifyRadamentComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    CHECK(A2Q1::NotifyRadamentComplete(pGame, tPlayer.pUnit, nullptr) == 0);
    Clear(pRecord, QUEST_RadamentsLair);

    // Sequence filter: live and not 5 -> true; finished with an unknown successor slot -> false.
    pQuest->nStateFlag = 2;
    CHECK(A2Q1::SequenceFilter(pQuest));
    pQuest->nStateFlag = 5;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A2Q1::SequenceFilter(pQuest));
}

TEST_CASE("quests: A2Q1 Atma's dialog closing and the level change move the quest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3a2RadNpc");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RadamentsLair);
    D2QuestDataA2Q1Strc * pBlock = pQuest->pQuestSpecificData.pA2Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_RadamentsLair);
    ScopedNpc tAtma(tPlayer, kAtma);
    ScopedNpc tOther(tPlayer, 0x9a);
    REQUIRE((tAtma.Get() && tOther.Get()));

    // Deactivate: another npc or no marker -> nothing; Atma with the marker -> journal 1, marker
    // cleared, slot 2 unhooked (a2q1.cpp Callback_02).
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A2Q1::NpcDeactivateCallback;
    pQuest->nStateFlagPrev = 0;
    pBlock->bSpokeToAtma = 1;
    D2QuestArgStrc tOtherArg = MakeArg(pGame, 2, tPlayer.pUnit, tOther.Get());
    A2Q1::NpcDeactivateCallback(pQuest, &tOtherArg);
    CHECK(pBlock->bSpokeToAtma == 1);
    D2QuestArgStrc tAtmaArg = MakeArg(pGame, 2, tPlayer.pUnit, tAtma.Get());
    pBlock->bSpokeToAtma = 0;
    A2Q1::NpcDeactivateCallback(pQuest, &tAtmaArg);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] != nullptr);
    pBlock->bSpokeToAtma = 1;
    A2Q1::NpcDeactivateCallback(pQuest, &tAtmaArg);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bSpokeToAtma == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);

    // Level change: only leaving Lut Gholein (0x28) and only from state 2 without Completed or
    // RewardAwaits moves to 3 (a2q1.cpp:0x227), which writes Step0x03 with journal 1.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tElse = MakeLevelArg(pGame, tPlayer.pUnit, 0x29, 0x2a);
    A2Q1::ChangedLevelCallback(pQuest, &tElse);
    CHECK(pQuest->nStateFlag == 2);
    D2QuestArgStrc tLeave = MakeLevelArg(pGame, tPlayer.pUnit, 0x28, 0x29);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed);
    A2Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    Clear(pRecord, QUEST_RadamentsLair);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    A2Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    Clear(pRecord, QUEST_RadamentsLair);
    A2Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x03));
    pQuest->nStateFlag = 4;
    A2Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 4);

    // Monster killed while the quest is closed for the game: nothing.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tPlayer.pUnit, tOther.Get());
    A2Q1::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 2);
    Clear(pRecord, QUEST_RadamentsLair);
}

TEST_CASE("quests: A2Q1 Atma's gossip picks the row of the state and the reward") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3a2RadGos");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_RadamentsLair);
    ScopedNpc tAtma(tPlayer, kAtma);
    REQUIRE(tAtma.Get());
    pQuest->sQuestGUID.nPlayerCount = 0;

    // RewardAwaits -> row 3.
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 3, kAtma));
    Clear(pRecord, QUEST_RadamentsLair);
    // Completed, not a participant -> nothing.
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed);
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()).empty());
    Clear(pRecord, QUEST_RadamentsLair);
    // State 0, and state 4 without JustCompleted -> nothing.
    pQuest->nStateFlag = 0;
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()).empty());
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()).empty());
    // gdwQ09QuestStateMessages {-1,0,1,2,3,4,0}: state 2 -> row 1, state 4 with JustCompleted -> row 3.
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 1, kAtma));
    pQuest->nStateFlag = 4;
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 3, kAtma));
    Clear(pRecord, QUEST_RadamentsLair);
    // A participant -> row 4.
    Q::AddPlayerToList(&pQuest->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 4, kAtma));
}

TEST_CASE("quests: A2Q1 the reward answer completes the quest and opens the next one") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "q3a2RadRew");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RadamentsLair);
    D2QuestDataA2Q1Strc * pBlock = pQuest->pQuestSpecificData.pA2Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    Clear(pRecord, QUEST_RadamentsLair);
    ScopedNpc tAtma(tPlayer, kAtma);
    REQUIRE(tAtma.Get());
    auto Answer = [&](int16_t nNpc, uint16_t nMessage) {
        D2QuestArgStrc tArg = MakeMessageArg(pGame, tPlayer.pUnit, nNpc, nMessage);
        tArg.pTarget = tAtma.Get();
        A2Q1::ScrollMessageCallback(pQuest, &tArg);
    };

    // Another npc, and 0x14e without RewardAwaits: nothing.
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    Answer(0x9a, 0x14e);
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));
    Clear(pRecord, QUEST_RadamentsLair);
    Answer(kAtma, 0x14e);
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));
    Answer(kAtma, 0x150);
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));

    // RewardAwaits + JustCompleted below 5: journal 0xd, state 5, slot 2 unhooked; the record turns
    // RewardAwaits into Completed and the player joins the participant list.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 4;
    pQuest->sQuestGUID.nPlayerCount = 0;
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A2Q1::NpcDeactivateCallback;
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    Answer(kAtma, 0x14e);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, (int32_t)UnitGetId(tPlayer.pUnit)));

    // Closed for the game (bIsNotIntroduction 0): the game record gets JustCompleted instead.
    Clear(pRecord, QUEST_RadamentsLair);
    D2Common::QuestRecord::UnsetQuestState(pGame->pQuestControl->pQuestFlags, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    pQuest->bIsNotIntroduction = 0;
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    Answer(kAtma, 0x14e);
    CHECK(GameFlag(pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));

    // A reward carried from an earlier game (no JustCompleted, bRewardPending): the successor's
    // sequence filter runs (Seven Tombs, internal 13: 0 -> 1 when live and unfinished).
    Clear(pRecord, QUEST_RadamentsLair);
    D2QuestDataStrc * pNext = Quest(pGame, (eD2QuestsInternal)pQuest->nSequenceQuestId);
    REQUIRE(pNext);
    pNext->bIsNotIntroduction = 1;
    pNext->nStateFlag = 0;
    pBlock->bRewardPending = 1;
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    Answer(kAtma, 0x14e);
    CHECK(pNext->nStateFlag == 1);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));
    Clear(pRecord, QUEST_RadamentsLair);
}
