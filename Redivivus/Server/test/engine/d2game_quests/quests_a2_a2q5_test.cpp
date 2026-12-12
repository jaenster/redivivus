// Redivivus' own code, not recovered from any Blizzard binary.
//
// A2Q5 The Summoner driven through its callbacks, the kill credit, the end timer and the record
// helpers with a player in the shared game. Expected values are the branches of the 1.14d functions
// (Source/D2Game/Quests/A2Q5.cpp) and the A2Q5 row of docs/quests.md.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a2_fixture.h"

#include "Source/D2Game/Quests/A2Q5.h"

using namespace d2game_quests_a2;

namespace {

namespace A2Q5 = D2Game::Quests::QUESTS::A2Q5;

constexpr int16_t kDrognan = 0xb1;

void Unset(D2BitBufferStrc * pRecord, eD2Quests nQuest, eD2QuestState eState) {
    D2Common::QuestRecord::UnsetQuestState(pRecord, nQuest, eState);
}

}  // namespace

TEST_CASE("quests: A2Q5 Summoner gossip and the reward exclamation") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa2SumTalk");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSummoner);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->sQuestGUID.nPlayerCount = 0;
    ScopedNpc tDrognan(tPlayer, kDrognan);
    REQUIRE(tDrognan.Get() != nullptr);
    auto Talk = [&]() { return Gossip(A2Q5::NpcActivateCallback, pQuest, tPlayer, tDrognan.Get()); };

    // gdwQ11QuestStateMessages {-1,0,1,2}: state 1 -> row 0; 2 and 3 only with JustCompleted.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(Talk().empty());
    pQuest->nStateFlag = 1;
    CHECK(Talk() == GossipStrings(pQuest, 0, kDrognan));
    CHECK_FALSE(GossipStrings(pQuest, 0, kDrognan).empty());
    pQuest->nStateFlag = 2;
    CHECK(Talk().empty());
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    CHECK(Talk() == GossipStrings(pQuest, 1, kDrognan));
    pQuest->nStateFlag = 3;
    CHECK(Talk() == GossipStrings(pQuest, 2, kDrognan));
    // Completed with JustCompleted still talks; without it is silent.
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    CHECK(Talk() == GossipStrings(pQuest, 2, kDrognan));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 1;
    CHECK(Talk().empty());
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    // Closed: silent.
    pQuest->bIsNotIntroduction = 0;
    CHECK(Talk().empty());
    // RewardAwaits: row 1; a participant: row 2.
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    CHECK(Talk() == GossipStrings(pQuest, 1, kDrognan));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    Q::AddPlayerToList(&pQuest->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Talk() == GossipStrings(pQuest, 2, kDrognan));

    // ActiveFilter: the town npcs while RewardAwaits.
    CHECK_FALSE(A2Q5::ActiveFilter(pQuest, kDrognan, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    for (int32_t nNpc : {0xb0, 0xaf, 199, 0xb1, 0xca, 0xf4, 0xd2, 0xc9, 200, 0xb2}) {
        CAPTURE(nNpc);
        CHECK(A2Q5::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr));
    }
    CHECK_FALSE(A2Q5::ActiveFilter(pQuest, 0xc6, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A2Q5 the reward answers complete the quest once") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "qa2SumMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSummoner);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pFlags = pGame->pQuestControl->pQuestFlags;
    ScopedNpc tDrognan(tPlayer, kDrognan);
    REQUIRE(tDrognan.Get() != nullptr);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    pQuest->sQuestGUID.nPlayerCount = 0;

    // Another message: nothing.
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    Message(A2Q5::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x1a2, tDrognan.Get());
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    // 0x1a3 with RewardAwaits and JustCompleted: journal 0xd, game JustCompleted, state 3, Completed,
    // the player listed.
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    ClearGameFlag(pGame, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 2;
    Message(A2Q5::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x1a3, tDrognan.Get());
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pFlags, QUEST_TheSummoner, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    // Without JustCompleted: only the record and the list; without RewardAwaits: only the gossip.
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 2;
    Message(A2Q5::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x1ad, tDrognan.Get());
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed));
    tPlayer.Drain();
    Message(A2Q5::ScrollMessageCallback, pQuest, tPlayer, kDrognan, 0x1a8, tDrognan.Get());
    CHECK_FALSE(tPlayer.Drain().empty());
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));

    // Leaving Lut Gholein for Act II (old 0x28, new >= 0x28): off the list; other changes keep it.
    D2QuestArgStrc tAct1 = MakeLevelArg(pGame, tPlayer.pUnit, 0x28, 0x1);
    pQuest->bIsNotIntroduction = 1;
    A2Q5::ChangedLevelCallback(pQuest, &tAct1);
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    D2QuestArgStrc tLeave = MakeLevelArg(pGame, tPlayer.pUnit, 0x28, 0x29);
    pQuest->bIsNotIntroduction = 0;
    A2Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    pQuest->bIsNotIntroduction = 1;
    A2Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, nGuid));
    // Leaving the game: SetRewardAndFinishFlags.
    D2QuestArgStrc tGone = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A2Q5::PlayerLeavesGameCallback(pQuest, &tGone);
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed));
}

TEST_CASE("quests: A2Q5 the record helpers and the rejoin state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa2SumRecord");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSummoner);
    D2QuestDataA2Q5Strc * pBlock = pQuest->pQuestSpecificData.pA2Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2UnitStrc * pUnit = tPlayer.pUnit;

    // UpdateQuestRecord: Step0x02 at state 1 only, not once done.
    pQuest->nStateFlag = 2;
    A2Q5::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    A2Q5::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_Step0x02));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_Step0x02));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::UpdateQuestRecord(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_Step0x02));

    // PlayerStartedGame: Step0x02 -> state 1, journal 2; Completed or FinishedInPreviousGame: left.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, pUnit, nullptr);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_FinishedInPreviousGame);
    A2Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 2);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Step0x02);
    pQuest->nStateFlag = 0;
    A2Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);

    // SetCannotComplete: CannotComplete and the 0x5d packet (quest 0xc, status 0xc) unless done.
    tPlayer.Drain();
    A2Q5::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_CannotCompleteQuestInGame));
    const std::vector<uint8_t> aAlert = QuestAlert(tPlayer);
    REQUIRE(aAlert.size() == 6);
    CHECK(aAlert[1] == 0xc);
    CHECK(aAlert[3] == 0xc);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_CannotCompleteQuestInGame);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    A2Q5::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_CannotCompleteQuestInGame));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::SetCannotComplete(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_CannotCompleteQuestInGame));

    // NotifySummonerComplete: an Act II quest sends nothing to a player in Act I.
    tPlayer.Drain();
    A2Q5::NotifySummonerComplete(pGame, pUnit, nullptr);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::NotifySummonerComplete(pGame, pUnit, nullptr);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_FinishedInPreviousGame);
    A2Q5::NotifySummonerComplete(pGame, pUnit, nullptr);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_CannotCompleteQuestInGame);
    A2Q5::NotifySummonerComplete(pGame, pUnit, nullptr);
    CHECK(QuestAlert(tPlayer).empty());
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_FinishedInPreviousGame);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_CannotCompleteQuestInGame);

    // PlayCompletionSound: JustCompleted outside the Arcane Sanctuary plays nothing.
    pUnit->uSideData.pServerSide.nEventSound = 0;
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    A2Q5::PlayCompletionSound(pGame, pUnit, nullptr);
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    A2Q5::PlayCompletionSound(pGame, pUnit, nullptr);
    CHECK(pUnit->uSideData.pServerSide.nEventSound == 0);
    // SetSummonerRewardOnPartyMember: a member outside Act II gets nothing; done members are skipped.
    A2Q5::SetSummonerRewardOnPartyMember(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    A2Q5::SetSummonerRewardOnPartyMember(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::SetSummonerRewardOnPartyMember(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    // PropagateRewardToParty: no party, nobody reached.
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    A2Q5::PropagateRewardToParty(pGame, pUnit, nullptr);
    A2Q5::PropagateRewardToParty(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);

    // CheckSummonerKillAndReward: credit only in the Summoner's room or one next to it.
    pBlock->pSummonerRoom = nullptr;
    A2Q5::CheckSummonerKillAndReward(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    D2RoomStrc ** ppNear = nullptr;
    int nNear = 0;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetAdjacentRoomsList(pRoom, &ppNear, &nNear);
    for (int i = 0; i < nNear; i++) {
        if (ppNear[i] != pRoom) {
            pBlock->pSummonerRoom = ppNear[i];
            break;
        }
    }
    if (pBlock->pSummonerRoom) {
        A2Q5::CheckSummonerKillAndReward(pGame, pUnit, nullptr);
        CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
        Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits);
        Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted);
    }
    pBlock->pSummonerRoom = pRoom;
    Set(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::CheckSummonerKillAndReward(pGame, pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    Unset(pRecord, QUEST_TheSummoner, QUESTSTATE_Completed);
    A2Q5::CheckSummonerKillAndReward(pGame, pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted));
}

TEST_CASE("quests: A2Q5 the Summoner's death credits the players near him and arms the end timer") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa2SumKill");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheSummoner);
    D2QuestDataA2Q5Strc * pBlock = pQuest->pQuestSpecificData.pA2Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tVictim(tPlayer, kDrognan);
    REQUIRE(tVictim.Get() != nullptr);
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tPlayer.pUnit, tVictim.Get());

    // Closed quest: only the 0x89 event 7.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    tPlayer.Drain();
    A2Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 0);
    const std::vector<uint8_t> aEvent = D2GamePlayersTest::FindPacket(tPlayer.Drain(), 0x89, 2);
    REQUIRE(aEvent.size() == 2);
    CHECK(aEvent[1] == 7);

    // Live: state 2, one end timer, the Summoner's room kept, the player in that room credited.
    pQuest->bIsNotIntroduction = 1;
    pBlock->bEndCallbackScheduled = 0;
    pBlock->bCompletionSoundPlayed = 1;
    D2QuestTimerStrc * pHead = pGame->pQuestControl->pTimer;
    A2Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bEndCallbackScheduled == 1);
    CHECK(pBlock->bCompletionSoundPlayed == 0);
    CHECK(pBlock->bSummonerKilled == 1);
    CHECK(pBlock->pSummonerRoom == D2Common::Units::UnitGetRoom(tVictim.Get()));
    CHECK(pGame->pQuestControl->pTimer != pHead);
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_TheSummoner, QUESTSTATE_CannotCompleteQuestInGame));
    D2QuestTimerStrc * pArmed = pGame->pQuestControl->pTimer;
    A2Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pGame->pQuestControl->pTimer == pArmed);

    // OnEndCallbackAndNotify: first the completion sound pass (returns 0), then journal 4 (returns 1).
    pBlock->bCompletionSoundPlayed = 0;
    pQuest->nStateFlagPrev = 2;
    CHECK(A2Q5::OnEndCallbackAndNotify(pGame, pQuest) == 0);
    CHECK(pBlock->bCompletionSoundPlayed == 1);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(A2Q5::OnEndCallbackAndNotify(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pBlock->bEndCallbackScheduled == 0);
}
