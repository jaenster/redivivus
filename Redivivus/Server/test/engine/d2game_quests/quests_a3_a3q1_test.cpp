// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q1 Lam Esen's Tome (Source/D2Game/Quests/A3Q1.cpp) and Hratli's object inits that share the TU,
// driven through their callbacks with players in the shared game. Expected values are the branches
// of the 1.14d callbacks and docs/quests.md (record 17, internal 15, Alkor 0xfe, tome "bbb ").
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/A3Q1.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q1 = D2Game::Quests::QUESTS::A3Q1;

D2QuestDataStrc * LamEsen(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_LamEsensTome);
}

}  // namespace

TEST_CASE("quests: A3Q1 Alkor's active filter wants the open quest or the tome") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamActive");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->nStateFlag = 1;
    CHECK(A3Q1::ActiveFilter(pQuest, kAlkor, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A3Q1::ActiveFilter(pQuest, kOrmus, tPlayer.pUnit, pRecord, nullptr));
    // Completed, or finished in a previous game: no "!" without the tome.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_FinishedInPreviousGame);
    CHECK_FALSE(A3Q1::ActiveFilter(pQuest, kAlkor, tPlayer.pUnit, pRecord, nullptr));
    Unset(pRecord, QUEST_LamEsensTome, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    CHECK_FALSE(A3Q1::ActiveFilter(pQuest, kAlkor, tPlayer.pUnit, pRecord, nullptr));
    // Carrying the tome always shows it.
    REQUIRE(GiveQuestItem(tPlayer, kTome) != nullptr);
    CHECK(A3Q1::ActiveFilter(pQuest, kAlkor, tPlayer.pUnit, pRecord, nullptr));
    TakeQuestItem(tPlayer, kTome);
    CHECK_FALSE(Holds(tPlayer, kTome));
}

TEST_CASE("quests: A3Q1 status filter journal codes") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamStatus");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    BYTE nCode = 0x55;
    // Act III not open: code 0.
    CHECK(A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode));
    CHECK(nCode == 0);
    Set(pRecord, QUEST_AbleGoToAct3, QUESTSTATE_Completed);
    // Completed: 0xb, with JustCompleted 0xd.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == 0xb);
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == 0xd);
    ClearSlot(pRecord, QUEST_LamEsensTome);
    // Holding the tome: 2.
    REQUIRE(GiveQuestItem(tPlayer, kTome) != nullptr);
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == 2);
    TakeQuestItem(tPlayer, kTome);
    // Not introduced, no party: 0.
    pQuest->bIsNotIntroduction = 0;
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == 0);
    // Introduced at state <= 3: 1; the tome dropped and nobody holds one: 8 single player, else 9.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 2;
    pBlock->bNotifiedPlayers = 0;
    pBlock->nPlayersInArea = 0;
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == 1);
    pBlock->bNotifiedPlayers = 1;
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == (tPlayer.pGame->nGameType != SGAMETYPE_SINGLEPLAYER ? 9 : 8));
    // State 4: 12, or 1 for a player standing in Act III while a tome is in play.
    pQuest->nStateFlag = 4;
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == 12);
    pBlock->nPlayersInArea = 1;
    A3Q1::StatusFilter(pQuest, tPlayer.pUnit, nullptr, pRecord, &nCode);
    CHECK(nCode == 1);
    ClearSlot(pRecord, QUEST_AbleGoToAct3);
}

TEST_CASE("quests: A3Q1 Alkor's gossip rows by state, tome and completion") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamGossip");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tAlkor(tPlayer, kAlkor);
    REQUIRE(tAlkor.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    // gdwQ16QuestStateMessages = {-1, 0, 1, 2, 3, 4}: state 0 none, 1..3 rows 0..2, 4 and up none.
    pQuest->nStateFlag = 0;
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()).empty());
    for (int nState = 1; nState <= 3; nState++) {
        pQuest->nStateFlag = (uint8_t)nState;
        CAPTURE(nState);
        CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()) == GossipStrings(pQuest, nState - 1, kAlkor));
    }
    CHECK(!GossipStrings(pQuest, 0, kAlkor).empty());
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()).empty());
    pQuest->nStateFlag = 2;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()).empty());
    // The tome: row 3.
    REQUIRE(GiveQuestItem(tPlayer, kTome) != nullptr);
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()) == GossipStrings(pQuest, 3, kAlkor));
    TakeQuestItem(tPlayer, kTome);
    // Completed and not just now: nothing. Just completed: row 4 for a participant only.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()).empty());
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()).empty());
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Gossip(A3Q1::NpcActivateCallback, pQuest, tPlayer, tAlkor.Get()) == GossipStrings(pQuest, 4, kAlkor));
}

TEST_CASE("quests: A3Q1 Alkor accepts, then the tome hand-in credits Act III players and locks the rest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamTurnIn");
    TestPlayer tAway(0, "qa3LamAway");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tAway.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pAway = Record(tAway);
    ScopedNpc tAlkor(tPlayer, kAlkor);
    REQUIRE(tAlkor.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;

    // Another npc or a completed player: nothing.
    D2QuestArgStrc tWrong = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kOrmus, 0x225);
    A3Q1::ScrollMessageCallback(pQuest, &tWrong);
    CHECK(pQuest->nStateFlag == 1);
    // 0x225: state 2 (a3q1.cpp:0x1a1), journal prev 1, PlayerUpdateTomeState gives every player
    // without the quest Step0x02.
    D2QuestArgStrc tAccept = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAlkor, 0x225);
    tAccept.pTarget = tAlkor.Get();
    A3Q1::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Step0x02));
    CHECK(Has(pAway, QUEST_LamEsensTome, QUESTSTATE_Step0x02));

    // 0x234 with the tome: taken, hand-in sound armed on slot 2, completion over all players.
    REQUIRE(GiveQuestItem(tPlayer, kTome) != nullptr);
    pBlock->bCanComplete = 1;
    const int32_t nStatPts = StatOf(tPlayer.pUnit, UNITSTAT_statpts);
    D2QuestArgStrc tHandIn = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAlkor, 0x234);
    tHandIn.pTarget = tAlkor.Get();
    A3Q1::ScrollMessageCallback(pQuest, &tHandIn);
    CHECK_FALSE(Holds(tPlayer, kTome));
    CHECK(pBlock->bTomePickedUp == 1);
    CHECK(pBlock->nTomePickerGUID == (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(pQuest->sStateFunctions.pCallback[2] == A3Q1::StateHandlerPlayTomeHandInSound);
    CHECK(pBlock->bCanComplete == 0);
    // CompleteQuestStates: the Act III player gets JustCompleted + Completed + RewardAwaits;
    // RewardStatPoints: +5 stat points (docs/quests.md) and RewardAwaits consumed.
    CHECK(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_RewardAwaits));
    CHECK(StatOf(tPlayer.pUnit, UNITSTAT_statpts) == nStatPts + 5);
    // The Act I player: not credited, locked out for this game.
    CHECK_FALSE(Has(pAway, QUEST_LamEsensTome, QUESTSTATE_Completed));
    CHECK(Has(pAway, QUEST_LamEsensTome, QUESTSTATE_CannotCompleteQuestInGame));
    // Journal 0xd, the turn-in player listed, the game's JustCompleted, state 5.
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(GameFlag(tPlayer.pGame, QUEST_LamEsensTome, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlag == 5);

    // StateHandlerPlayTomeHandInSound: another npc changes nothing; Alkor with the picker clears the flag.
    D2QuestArgStrc tClose = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A3Q1::StateHandlerPlayTomeHandInSound(pQuest, &tClose);
    CHECK(pBlock->bTomePickedUp == 1);
    tClose.pTarget = tAlkor.Get();
    tClose.pPlayer = tAway.pUnit;
    A3Q1::StateHandlerPlayTomeHandInSound(pQuest, &tClose);
    CHECK(pBlock->bTomePickedUp == 1);
    tClose.pPlayer = tPlayer.pUnit;
    A3Q1::StateHandlerPlayTomeHandInSound(pQuest, &tClose);
    CHECK(pBlock->bTomePickedUp == 0);

    // A completed player's hand-in is ignored.
    pQuest->nStateFlag = 4;
    A3Q1::ScrollMessageCallback(pQuest, &tHandIn);
    CHECK(pQuest->nStateFlag == 4);
}

TEST_CASE("quests: A3Q1 per-player writers and the completion notify") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa3LamWriters");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    tPlayer.Drain();
    // PlayerNotifyCompleted: an unfinished player gets the 0x5D of internal 15 (player in Act III).
    CHECK(A3Q1::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_LamEsensTome));
    // Completed without a transient bit: nothing; with CannotComplete: sent again.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    A3Q1::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(HasQuestState(tPlayer.Drain(), QUESTINT_LamEsensTome));
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_CannotCompleteQuestInGame);
    A3Q1::PlayerNotifyCompleted(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(HasQuestState(tPlayer.Drain(), QUESTINT_LamEsensTome));
    ClearSlot(pRecord, QUEST_LamEsensTome);

    // PlayerUpdateTomeState: states 2 and 3 write Step0x02, others nothing; RewardAwaits blocks it.
    pQuest->nStateFlag = 1;
    A3Q1::PlayerUpdateTomeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 3;
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_RewardAwaits);
    A3Q1::PlayerUpdateTomeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Step0x02));
    Unset(pRecord, QUEST_LamEsensTome, QUESTSTATE_RewardAwaits);
    A3Q1::PlayerUpdateTomeState(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Step0x02));

    // CompleteQuestStates skips players with RewardAwaits; RewardStatPoints without it gives nothing.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_RewardAwaits);
    A3Q1::CompleteQuestStates(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed));
    Unset(pRecord, QUEST_LamEsensTome, QUESTSTATE_RewardAwaits);
    const int32_t nStatPts = StatOf(tPlayer.pUnit, UNITSTAT_statpts);
    A3Q1::RewardStatPoints(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(StatOf(tPlayer.pUnit, UNITSTAT_statpts) == nStatPts);
    // LockCompletingQuest leaves a player with RewardAwaits alone.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_RewardAwaits);
    A3Q1::LockCompletingQuest(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_CannotCompleteQuestInGame));
    ClearSlot(pRecord, QUEST_LamEsensTome);
}

TEST_CASE("quests: A3Q1 level changes open the quest and leaving Lower Kurast advances it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamLevel");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    // Entering 0x4f (Lower Kurast, level 79): state 0 -> 1.
    D2QuestArgStrc tEnter = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4e, 0x4f);
    A3Q1::ChangedLevelCallback(pQuest, &tEnter);
    CHECK(pQuest->nStateFlag == 1);
    // Leaving 0x4b (Kurast Docks, level 75) at state 1: nothing more.
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x4b, 0x4c);
    A3Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 1);
    // At state 2: journal prev 1, state 3 (a3q1.cpp:0x166), Step0x02 for the player.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    A3Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_LamEsensTome, QUESTSTATE_Step0x02));
    // A completed player leaving at state 2 leaves the state alone.
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    A3Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearSlot(pRecord, QUEST_LamEsensTome);
}

TEST_CASE("quests: A3Q1 tome pickup, drop, carrier leaving and rejoining") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamItem");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    const uint32_t nGuid = UnitGetId(tPlayer.pUnit);
    // Not introduced: pickup does nothing.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 3;
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 4, tPlayer.pUnit, nullptr);
    A3Q1::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 3);
    // Pickup: journal 2, state 4, the picker listed.
    pQuest->bIsNotIntroduction = 1;
    A3Q1::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, (int32_t)nGuid));
    // Drop: unlisted, state 3, journal 1.
    A3Q1::ItemDroppedCallback(pQuest, &tArg);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, (int32_t)nGuid));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);

    // PlayerDroppedWithQuestItemCallback: the last tome leaves the game -> all left, journal 8.
    pBlock->nPlayersInArea = 1;
    pBlock->bNotifiedPlayers = 1;
    pBlock->bAllPlayersLeft = 0;
    A3Q1::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
    CHECK(pBlock->nPlayersInArea == 0);
    CHECK(bool(pBlock->bAllPlayersLeft));
    CHECK(pQuest->nStateFlagPrev == 8);
    // A second carrier still in the game: only the count drops.
    pBlock->nPlayersInArea = 2;
    pBlock->bAllPlayersLeft = 0;
    A3Q1::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
    CHECK(pBlock->nPlayersInArea == 1);
    CHECK_FALSE(bool(pBlock->bAllPlayersLeft));

    // PlayerJoinedGameCallback: without the tome nothing; with it the count rises and, if it was the
    // only one after all had left, journal 2 and the flag cleared.
    pBlock->nPlayersInArea = 0;
    pBlock->bAllPlayersLeft = 1;
    A3Q1::PlayerJoinedGameCallback(pQuest, &tArg);
    CHECK(pBlock->nPlayersInArea == 0);
    REQUIRE(GiveQuestItem(tPlayer, kTome) != nullptr);
    A3Q1::PlayerJoinedGameCallback(pQuest, &tArg);
    CHECK(pBlock->nPlayersInArea == 1);
    CHECK_FALSE(bool(pBlock->bAllPlayersLeft));
    CHECK(pQuest->nStateFlagPrev == 2);
    TakeQuestItem(tPlayer, kTome);
}

TEST_CASE("quests: A3Q1 a loaded player restores the stage from the record or the tome") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamStart");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    // Nothing recorded: untouched.
    pQuest->nStateFlag = 0;
    A3Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    // Step0x02: 2/1. Step0x03: 3/1.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Step0x02);
    A3Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Step0x03);
    A3Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    // The tome: 4/2, one more carrier, object mode 2, notified, listed.
    pBlock->nPlayersInArea = 0;
    REQUIRE(GiveQuestItem(tPlayer, kTome) != nullptr);
    A3Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->nPlayersInArea == 1);
    CHECK(pBlock->nTomeObjectMode == 2);
    CHECK(pBlock->bNotifiedPlayers == 1);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, (int32_t)UnitGetId(tPlayer.pUnit)));
    TakeQuestItem(tPlayer, kTome);
    // Completed: the game's JustCompleted.
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    A3Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(GameFlag(tPlayer.pGame, QUEST_LamEsensTome, QUESTSTATE_JustCompleted));
    ClearSlot(pRecord, QUEST_LamEsensTome);
}

TEST_CASE("quests: A3Q1 sequence filter and InitData") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_LamEsensTome);
    // Unfinished and live: true, no state bump (unlike the other Act III filters).
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(A3Q1::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 0);
    // Finished: hands over to internal nSequenceQuestId = 19, the Blackened Temple, whose filter is
    // true while it is live and below state 7 (A3Q5 SequenceFilter, no bump).
    D2QuestDataStrc * pNext = Quest(pGame, (eD2QuestsInternal)pQuest->nSequenceQuestId);
    REQUIRE(pNext != nullptr);
    CHECK(pNext->nQuestNoInternal == QUESTINT_TheBlackenedTemple);
    pQuest->nStateFlag = 5;
    pNext->bIsNotIntroduction = 1;
    pNext->nStateFlag = 0;
    CHECK(A3Q1::SequenceFilter(pQuest));
    CHECK(pNext->nStateFlag == 0);
    // Not live either: the same hand-over.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 1;
    CHECK(A3Q1::SequenceFilter(pQuest));

    A3Q1::InitData(pQuest);
    CHECK(pQuest->nQuestIdReal == QUEST_LamEsensTome);
    CHECK(pQuest->nSequenceQuestId == QUEST_BladeOfTheOldReligion);
    CHECK(pQuest->sStateFunctions.pCallback[4] == A3Q1::ItemPickedUpCallback);
    CHECK(pQuest->sStateFunctions.pCallback[5] == A3Q1::ItemDroppedCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERDROPPEDWITHQUESTITEM] == A3Q1::PlayerDroppedWithQuestItemCallback);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERJOINEDGAME] == A3Q1::PlayerJoinedGameCallback);
    CHECK(pQuest->pStatusFilter == A3Q1::StatusFilter);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q1 != nullptr);
    CHECK(pQuest->pQuestSpecificData.pA3Q1->bCanComplete == 1);
    CHECK(pQuest->pQuestSpecificData.pA3Q1->nPlayersInArea == 0);
}

TEST_CASE("quests: A3Q1 the tome object drops the tome once and opens the hand-in") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3LamObject");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = LamEsen(tPlayer);
    D2QuestDataA3Q1Strc * pBlock = pQuest->pQuestSpecificData.pA3Q1;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    // objects.txt row 193 LamTome: bOperateFunction 28, bInitFunction 23.
    ScopedObject tTome(tPlayer, 193);
    REQUIRE(tTome.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    // InitObjectMode: introduced -> the block's mode (set it to 0 = neutral first).
    pBlock->nTomeObjectMode = 0;
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, tTome.Get());
    A3Q1::InitObjectMode(pQuest, &tInit);
    CHECK(UnitGetMode(tTome.Get()) == OBJECT_MODE_NEUTRAL);
    A3Q1::InitObjectMode(nullptr, &tInit);  // no quest: nothing, no crash
    // Completed: only a sound, no drop.
    D2ObjectOperateFnArg tOp = MakeOperateArg(tPlayer, tTome.Get());
    Set(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    CHECK(A3Q1::OperateFuncActivateLamEsensTome(&tOp) == 0);
    CHECK(pBlock->nPlayersInArea == 0);
    Unset(pRecord, QUEST_LamEsensTome, QUESTSTATE_Completed);
    // Not completed: drops the tome, object mode 2, counters and handlers, state 3, journal 1.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    pBlock->nPlayersInArea = 0;
    CHECK(A3Q1::OperateFuncActivateLamEsensTome(&tOp) == 0);
    CHECK(UnitGetMode(tTome.Get()) == OBJECT_MODE_OPENED);
    CHECK(pBlock->nPlayersInArea == 1);
    CHECK(pBlock->bNotifiedPlayers == 1);
    CHECK(bool(pBlock->bCheckPartyForTome));
    CHECK(pBlock->nTomeObjectMode == 2);
    CHECK(pBlock->nTomeObjectGUID == (int32_t)UnitGetId(tTome.Get()));
    CHECK(pQuest->sStateFunctions.pCallback[0] == A3Q1::NpcActivateCallback);
    CHECK(pQuest->sStateFunctions.pCallback[0xb] == A3Q1::ScrollMessageCallback);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    // A second operate on the opened object (mode 2, not neutral) drops nothing.
    CHECK(A3Q1::OperateFuncActivateLamEsensTome(&tOp) == 0);
    CHECK(pBlock->nPlayersInArea == 1);
    // One item (the tome) on the ground.
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);
    // InitObjectMode, not introduced: mode 2 whatever the block says.
    pBlock->nTomeObjectMode = 0;
    pQuest->bIsNotIntroduction = 0;
    A3Q1::InitObjectMode(pQuest, &tInit);
    CHECK(UnitGetMode(tTome.Get()) == OBJECT_MODE_OPENED);
    // Not introduced: the operate function returns at once.
    CHECK(A3Q1::OperateFuncActivateLamEsensTome(&tOp) == 0);
}

TEST_CASE("quests: A3Q1 Hratli's start and end object inits spawn him once") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3HratliInit");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataA3Q0Strc * pBlock = Quest(tPlayer.pGame, QUESTINT_SpokeToHratli)->pQuestSpecificData.pA3Q0;
    memset(pBlock, 0, sizeof(*pBlock));
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, nullptr);
    // Start, game JustCompleted set: Hratli is at his end spot, no spawn.
    Q::SetQuestRecordState(tPlayer.pGame, QUEST_SpokeToHratli, QUESTSTATE_JustCompleted);
    A3Q1::InitFuncHratliStart(&tInit);
    CHECK_FALSE(bool(pBlock->bHratliSpawned));
    // End with JustCompleted: coordinates kept, Hratli (0xfd) spawned with the map-AI flag.
    A3Q1::InitFuncHratliEnd(&tInit);
    CHECK(pBlock->bHratliCoordsValid == 1);
    CHECK(pBlock->nHratliX == tInit.nX);
    CHECK(pBlock->nHratliY == tInit.nY);
    CHECK(bool(pBlock->bHratliMapAiSet));
    UNIT * pHratli = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_MONSTER, pBlock->nHratliGUID);
    REQUIRE(pHratli != nullptr);
    CHECK(UnitGetClass(pHratli) == kHratli);
    // InitHratliMapAi with no map: stores it and stops there.
    A3Q1::InitHratliMapAi(tPlayer.pGame, nullptr);
    CHECK(pBlock->pDrlgMap == nullptr);
    CHECK_FALSE(bool(pBlock->bDrlgMapTaken));
    // A second end init: the flag is set, nothing more.
    A3Q1::InitFuncHratliEnd(&tInit);
    CHECK(pBlock->nHratliGUID == (int32_t)UnitGetId(pHratli));
    FreeSpawned(tPlayer.pGame, pHratli);

    // Start without JustCompleted: spawns Hratli at the start spot and records him; a second call
    // finds him alive and spawns no other.
    memset(pBlock, 0, sizeof(*pBlock));
    D2Common::QuestRecord::UnsetQuestState(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_SpokeToHratli, QUESTSTATE_JustCompleted);
    A3Q1::InitFuncHratliStart(&tInit);
    REQUIRE(bool(pBlock->bHratliSpawned));
    const int32_t nFirst = pBlock->nHratliGUID;
    A3Q1::InitFuncHratliStart(&tInit);
    CHECK(pBlock->nHratliGUID == nFirst);
    // End without JustCompleted: only the coordinates.
    A3Q1::InitFuncHratliEnd(&tInit);
    CHECK(pBlock->bHratliCoordsValid == 1);
    CHECK_FALSE(bool(pBlock->bHratliMapAiSet));
    FreeMonsterByGuid(tPlayer.pGame, (uint32_t)nFirst);
}
