// Redivivus' own code, not recovered from any Blizzard binary.
//
// Tools of the Trade (A1Q3) driven through its callbacks with a player in the shared game: Charsi's
// offer and the Malus turn-in, the Malus stand in the Barracks, the Malus counted in and out of the
// player's hands, the gossip, the three filters and the journal restore. Expected values are the
// branches of the 1.14d functions (Source/D2Game/Quests/A1Q3.cpp, MATCH).
#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"

#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Quests/A1Q3.h"
#include "Source/D2Game/Quests/A1Q6.h"
#include "Source/D2Headers/D2OriginalLimits.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a1;

namespace {

namespace A1Q3 = D2Game::Quests::QUESTS::A1Q3;
constexpr int16_t kCharsi = 0x9a;
constexpr int16_t kAkara = 0x94;
constexpr int kMalusObject = 108;  // objects.txt 108: Malus (0x6c, the class MallusHandler checks)

D2QuestDataStrc * FreshTools(TestPlayer & tPlayer) {
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_ToolsOfTheTrade);
    D2QuestDataA1Q3Strc * pBlock = pQuest->pQuestSpecificData.pA1Q3;
    memset(pBlock, 0, sizeof(*pBlock));
    Q::SetPlayerCountToZero(&pBlock->sQuestGUID);
    pQuest->bInThisGame = 1;
    pQuest->bIsActive = 1;
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    return pQuest;
}

void ClearRecord(D2BitBufferStrc * pRecord) {
    for (int s = QUESTSTATE_Completed; s <= QUESTSTATE_FinishedInPreviousGame; s++) {
        Unset(pRecord, QUEST_ToolsOfTheTrade, (eD2QuestState)s);
    }
}

void SetLevel(TestPlayer & tPlayer, int32_t nLevel) {
    D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, STATS_LEVEL, nLevel, 0);
}

}  // namespace

TEST_CASE("quests: A1Q3 Charsi's offer and the Malus turn-in") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1Tools");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTools(tPlayer);
    D2QuestDataA1Q3Strc * pBlock = pQuest->pQuestSpecificData.pA1Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    ScopedNpc tCharsi(tPlayer, kCharsi);
    REQUIRE(tCharsi.Get() != nullptr);
    D2QuestDataStrc * pSisters = Quest(tPlayer.pGame, QUESTINT_SistersToTheSlaughter);
    pSisters->bInThisGame = 1;
    pSisters->nStateFlag = 0;
    auto Talk = [&](int16_t nNpc, uint16_t nMessage) {
        D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, nNpc, nMessage);
        tArg.pTarget = tCharsi.Get();
        A1Q3::ScrollMessageCallback(pQuest, &tArg);
    };

    // Message 0x92 (Charsi asks for the Malus): state 2, the notified flag.
    Talk(kCharsi, 0x92);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bCharsiNotified == 1);
    // NpcDeactivateCallback on Charsi: the sync records Step0x02, prev 1, the flag cleared.
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tCharsi.Get());
    A1Q3::NpcDeactivateCallback(pQuest, &tLeave);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x02));
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bCharsiNotified == 0);
    // Neither flag: nothing. Accepted: prev 0xd, cleared.
    A1Q3::NpcDeactivateCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlagPrev == 1);
    pBlock->bQuestAccepted = 1;
    A1Q3::NpcDeactivateCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pBlock->bQuestAccepted == 0);
    // Another npc: nothing.
    pBlock->bQuestAccepted = 1;
    D2QuestArgStrc tLeaveSelf = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, nullptr);
    A1Q3::NpcDeactivateCallback(pQuest, &tLeaveSelf);
    CHECK(pBlock->bQuestAccepted == 1);
    pBlock->bQuestAccepted = 0;

    // Message 0xa3 without the Malus: the player is recorded, nothing completes.
    Talk(kCharsi, 0xa3);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));
    CHECK_FALSE(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));
    // With the Malus at state 4: JustCompleted + RewardAwaits (the free imbue), the Malus taken out of
    // the inventory and its count down, state 5, accepted, the game's JustCompleted, and the sequence
    // filter run (state 5 chains to nSequenceQuestId 6, Sisters, whose filter arms QuestUpdate).
    REQUIRE(GiveItem(tPlayer, kMalus) != nullptr);
    pBlock->nQuestItemCount = 1;
    pQuest->nStateFlag = 4;
    D2QuestTimerStrc * pBefore = tPlayer.pGame->hsQuestList->pTimer;
    Talk(kCharsi, 0xa3);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(HasItem(tPlayer, kMalus));
    CHECK(pBlock->nQuestItemCount == 0);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pBlock->bQuestAccepted == 1);
    CHECK(GameFlag(tPlayer.pGame, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted));
    REQUIRE(tPlayer.pGame->hsQuestList->pTimer != pBefore);
    CHECK(tPlayer.pGame->hsQuestList->pTimer->pfUpdate == D2Game::Quests::QUESTS::A1Q6::QuestUpdate);
    // With the Malus at another state and bSequenceReady: the next quest's filter is run directly.
    ClearRecord(pRecord);
    REQUIRE(GiveItem(tPlayer, kMalus) != nullptr);
    pQuest->nStateFlag = 3;
    pBlock->bSequenceReady = 1;
    pBefore = tPlayer.pGame->hsQuestList->pTimer;
    Talk(kCharsi, 0xa3);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(tPlayer.pGame->hsQuestList->pTimer != pBefore);
    CHECK_FALSE(HasItem(tPlayer, kMalus));
    // A Completed player: nothing at all.
    Q::SetPlayerCountToZero(&pBlock->sQuestGUID);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    Talk(kCharsi, 0xa3);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));
    // Another npc or message: nothing.
    ClearRecord(pRecord);
    pQuest->nStateFlag = 1;
    Talk(kAkara, 0x92);
    Talk(kCharsi, 0x93);
    CHECK(pQuest->nStateFlag == 1);

    // PlayerLeavesGameCallback: out of the list.
    Q::AddPlayerToList(&pBlock->sQuestGUID, nGuid);
    D2QuestArgStrc tGone = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A1Q3::PlayerLeavesGameCallback(pQuest, &tGone);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));

    // DeactivateToolsOfTrade: Completed, RewardAwaits cleared, the quest inactive; one finished in a
    // previous game leaves the quest active.
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    A1Q3::DeactivateToolsOfTrade(tPlayer.pGame, tPlayer.pUnit);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
    CHECK(pQuest->bIsActive == 0);
    pQuest->bIsActive = 1;
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_FinishedInPreviousGame);
    A1Q3::DeactivateToolsOfTrade(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pQuest->bIsActive == 1);
}

TEST_CASE("quests: A1Q3 using the Malus stand") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1Malus");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTools(tPlayer);
    D2QuestDataA1Q3Strc * pBlock = pQuest->pQuestSpecificData.pA1Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    ScopedUnit tStand(tPlayer, kMalusObject);
    REQUIRE(tStand.Get() != nullptr);
    D2ObjectOperateFnArg tOp = OperateArg(tPlayer.pGame, tStand.Get(), tPlayer.pUnit);

    // A closed quest: the stand opens (mode 2), no Malus.
    pQuest->bInThisGame = 0;
    D2Common::Units::ChangeAnimMode(tStand.Get(), OBJECT_MODE_NEUTRAL);
    CHECK(A1Q3::OperateFuncUseMalus(&tOp) == 0);
    CHECK(tStand.Get()->eAnimMode.eObjectMode == OBJECT_MODE_OPENED);
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    pQuest->bInThisGame = 1;
    // Live, but the stand not neutral: nothing.
    pQuest->nStateFlag = 2;
    SetLevel(tPlayer, 8);
    A1Q3::OperateFuncUseMalus(&tOp);
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    D2Common::Units::ChangeAnimMode(tStand.Get(), OBJECT_MODE_NEUTRAL);
    // Below level 8: no Malus (the "I can't" sound only).
    SetLevel(tPlayer, 7);
    A1Q3::OperateFuncUseMalus(&tOp);
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    CHECK(tStand.Get()->eAnimMode.eObjectMode == OBJECT_MODE_NEUTRAL);
    // Completed or rewarded: nothing.
    SetLevel(tPlayer, 8);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    A1Q3::OperateFuncUseMalus(&tOp);
    ClearRecord(pRecord);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    A1Q3::OperateFuncUseMalus(&tOp);
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    ClearRecord(pRecord);
    // Level 8: the Malus drops ('hdm '), the stand opens, taken with mode 2, count 1, the stand's
    // GUID, state 4 and Step0x03 synced, prev 1.
    A1Q3::OperateFuncUseMalus(&tOp);
    const std::vector<uint32_t> aItems = tSpawns.Added(UNIT_ITEM);
    REQUIRE(aItems.size() == 1);
    UNIT * pDropped = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, aItems[0]);
    REQUIRE(pDropped != nullptr);
    CHECK(D2Common::ITEMS::Items::GetItemsTxtCode(pDropped) == kMalus);
    CHECK(tStand.Get()->eAnimMode.eObjectMode == OBJECT_MODE_OPENED);
    CHECK(pBlock->bMalusTaken == 1);
    CHECK(pBlock->nMalusMode == 2);
    CHECK(pBlock->nQuestItemCount == 1);
    CHECK(pBlock->nMalusGUID == (int32_t)tStand.Guid());
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x03));
    CHECK(pQuest->nStateFlagPrev == 1);

    // The Malus lost again (CallbackUnknown1, slot 6): count 0 at mode 2 runs MallusHandler: mode 0,
    // state 3, prev 1, and the stand back to neutral so it can be used again.
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tLost = MakeArg(tPlayer.pGame, 6, tPlayer.pUnit, nullptr);
    A1Q3::CallbackUnknown1(pQuest, &tLost);
    CHECK(pBlock->nQuestItemCount == 0);
    CHECK(pBlock->nMalusMode == 0);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(tStand.Get()->eAnimMode.eObjectMode == OBJECT_MODE_NEUTRAL);
    // A stale stand GUID: bMalusTaken cleared.
    pBlock->nQuestItemCount = 1;
    pBlock->nMalusMode = 2;
    pBlock->nMalusGUID = 0x7fff0000;
    A1Q3::CallbackUnknown1(pQuest, &tLost);
    CHECK(pBlock->bMalusTaken == 0);
    // Not taken: MallusHandler stops after clearing the mode.
    pBlock->nQuestItemCount = 1;
    pBlock->nMalusMode = 2;
    pQuest->nStateFlag = 4;
    A1Q3::CallbackUnknown1(pQuest, &tLost);
    CHECK(pBlock->nMalusMode == 0);
    CHECK(pQuest->nStateFlag == 4);
    // Count not at 0, or a closed quest: no handler.
    pBlock->nQuestItemCount = 2;
    pBlock->nMalusMode = 2;
    A1Q3::CallbackUnknown1(pQuest, &tLost);
    CHECK(pBlock->nMalusMode == 2);
    pQuest->bInThisGame = 0;
    A1Q3::CallbackUnknown1(pQuest, &tLost);
    CHECK(pBlock->nQuestItemCount == 1);
}

TEST_CASE("quests: A1Q3 the Malus counted in and out of the player's hands") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1MalusCount");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTools(tPlayer);
    D2QuestDataA1Q3Strc * pBlock = pQuest->pQuestSpecificData.pA1Q3;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);

    // ItemPickedUpCallback: Step0x06 once (the pickup sound), prev 2.
    D2QuestArgStrc tPick = MakeArg(tPlayer.pGame, 4, tPlayer.pUnit, nullptr);
    A1Q3::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x06));
    CHECK(pQuest->nStateFlagPrev == 2);
    pQuest->nStateFlagPrev = 0;
    A1Q3::ItemPickedUpCallback(pQuest, &tPick);
    CHECK(pQuest->nStateFlagPrev == 2);

    // PlayerJoinedGameCallback without the Malus: nothing. With it: count up; the first holder with
    // the stand used (taken, mode 2) sets prev 2.
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tJoin = MakeArg(tPlayer.pGame, 0xe, tPlayer.pUnit, nullptr);
    A1Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nQuestItemCount == 0);
    REQUIRE(GiveItem(tPlayer, kMalus) != nullptr);
    A1Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nQuestItemCount == 1);
    CHECK(pQuest->nStateFlagPrev == 0);
    pBlock->nQuestItemCount = 0;
    pBlock->bMalusTaken = 1;
    pBlock->nMalusMode = 2;
    A1Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nQuestItemCount == 1);
    CHECK(pQuest->nStateFlagPrev == 2);
    // At state 5 not counted.
    pQuest->nStateFlag = 5;
    A1Q3::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->nQuestItemCount == 1);
    pQuest->nStateFlag = 4;

    // PlayerDroppedWithQuestItemCallback: count down; at 0 with the stand used: prev 3.
    D2QuestArgStrc tDrop = MakeArg(tPlayer.pGame, 9, tPlayer.pUnit, nullptr);
    A1Q3::PlayerDroppedWithQuestItemCallback(pQuest, &tDrop);
    CHECK(pBlock->nQuestItemCount == 0);
    CHECK(pQuest->nStateFlagPrev == 3);
    pBlock->nQuestItemCount = 2;
    pQuest->nStateFlagPrev = 0;
    A1Q3::PlayerDroppedWithQuestItemCallback(pQuest, &tDrop);
    CHECK(pBlock->nQuestItemCount == 1);
    CHECK(pQuest->nStateFlagPrev == 0);
    pQuest->nStateFlag = 5;
    A1Q3::PlayerDroppedWithQuestItemCallback(pQuest, &tDrop);
    CHECK(pBlock->nQuestItemCount == 1);

    // PlayerStartedGameCallback: the Malus counts and readies the sequence; Step0x02 -> 2/1,
    // Step0x03 -> 3/1; Completed or finished before: state untouched.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    pQuest->nStateFlag = 0;
    pBlock->nQuestItemCount = 0;
    A1Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->nQuestItemCount == 1);
    CHECK(pBlock->bSequenceReady == 1);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x02);
    A1Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    ClearRecord(pRecord);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x03);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    A1Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    pQuest->nStateFlag = 0;
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_FinishedInPreviousGame);
    A1Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    A1Q3::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);

    // CheckPlayerHasMalus: a holder sets the party flag.
    pBlock->bPartyHasMalus = false;
    A1Q3::CheckPlayerHasMalus(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(pBlock->bPartyHasMalus);
}

TEST_CASE("quests: A1Q3 gossip, level change and the three filters") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1ToolsFilters");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTools(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    ScopedNpc tCharsi(tPlayer, kCharsi);
    REQUIRE(tCharsi.Get() != nullptr);
    auto G = [&]() { return Gossip(A1Q3::NpcActivateCallback, pQuest, tPlayer, tCharsi.Get()); };
    uint8_t nStatus = 0xff;

    // Without the Malus: rows {-1, 0, 1, 2, 3, 4}[state], state 0 and 4 silent.
    CHECK(G().empty());
    pQuest->nStateFlag = 1;
    CHECK(G() == GossipStrings(pQuest, 0, kCharsi));
    CHECK(!GossipStrings(pQuest, 0, kCharsi).empty());
    pQuest->nStateFlag = 2;
    CHECK(G() == GossipStrings(pQuest, 1, kCharsi));
    pQuest->nStateFlag = 3;
    CHECK(G() == GossipStrings(pQuest, 2, kCharsi));
    pQuest->nStateFlag = 4;
    CHECK(G().empty());
    pQuest->nStateFlag = 5;
    CHECK(G() == GossipStrings(pQuest, 4, kCharsi));
    // Completed (this game, JustCompleted): no row without the Malus; Completed earlier: silent.
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted);
    CHECK(G().empty());
    Unset(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted);
    CHECK(G().empty());
    ClearRecord(pRecord);
    // With the Malus at level 8 and not done: row 3 ("return the Malus"); below 8 or done: silent.
    REQUIRE(GiveItem(tPlayer, kMalus) != nullptr);
    SetLevel(tPlayer, 7);
    CHECK(G().empty());
    SetLevel(tPlayer, 8);
    CHECK(G() == GossipStrings(pQuest, 3, kCharsi));

    // ActiveFilter: Charsi only; with the Malus at level 8: active.
    CHECK(A1Q3::ActiveFilter(pQuest, kCharsi, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q3::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    SetLevel(tPlayer, 7);
    CHECK_FALSE(A1Q3::ActiveFilter(pQuest, kCharsi, tPlayer.pUnit, pRecord, nullptr));
    // State 1 without RewardAwaits: active; with it: not (level 7).
    pQuest->nStateFlag = 1;
    CHECK(A1Q3::ActiveFilter(pQuest, kCharsi, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    CHECK_FALSE(A1Q3::ActiveFilter(pQuest, kCharsi, tPlayer.pUnit, pRecord, nullptr));
    // Completed: never.
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    CHECK_FALSE(A1Q3::ActiveFilter(pQuest, kCharsi, tPlayer.pUnit, pRecord, nullptr));

    // StatusFilter: RewardAwaits -> 0x0a.
    CHECK(A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus));
    CHECK(nStatus == 0x0a);
    // The Malus held and not done -> 2; done -> 0.
    Unset(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    CHECK(A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus));
    CHECK(nStatus == 0);
    Unset(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    CHECK(A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus));
    CHECK(nStatus == 2);
    // Without the Malus (no party to ask): JustCompleted -> 0xd; locked out -> 0xc; state < 5 ->
    // prev; state 5 with the game's JustCompleted: 4 below level 8, 0xc from 8; without it 0.
    Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, kMalus);
    REQUIRE_FALSE(HasItem(tPlayer, kMalus));
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted);
    A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus);
    CHECK(nStatus == 0xd);
    ClearRecord(pRecord);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_CannotCompleteQuestInGame);
    A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus);
    CHECK(nStatus == 0xc);
    ClearRecord(pRecord);
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 2;
    A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus);
    CHECK(nStatus == 2);
    pQuest->nStateFlag = 5;
    A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus);
    CHECK(nStatus == 0);
    Set(tPlayer.pGame->hsQuestList->pQuestFlags, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted);
    A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus);
    CHECK(nStatus == 4);
    SetLevel(tPlayer, 8);
    A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus);
    CHECK(nStatus == 0xc);
    // A closed quest: 0, still true.
    pQuest->bInThisGame = 0;
    CHECK(A1Q3::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nStatus));
    CHECK(nStatus == 0);
    pQuest->bInThisGame = 1;

    // SequenceFilter: state 0 live -> 1; in progress -> true; state 5 chains to Sisters (state 0
    // there: its QuestUpdate timer).
    pQuest->nStateFlag = 0;
    CHECK(A1Q3::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 3;
    CHECK(A1Q3::SequenceFilter(pQuest));
    D2QuestDataStrc * pSisters = Quest(tPlayer.pGame, QUESTINT_SistersToTheSlaughter);
    pSisters->bInThisGame = 1;
    pSisters->nStateFlag = 0;
    pQuest->nStateFlag = 5;
    D2QuestTimerStrc * pBefore = tPlayer.pGame->hsQuestList->pTimer;
    CHECK(A1Q3::SequenceFilter(pQuest));
    REQUIRE(tPlayer.pGame->hsQuestList->pTimer != pBefore);
    CHECK(tPlayer.pGame->hsQuestList->pTimer->pfUpdate == D2Game::Quests::QUESTS::A1Q6::QuestUpdate);

    // ChangedLevelCallback: leaving town at state 2, not done: prev 1, state 3, Step0x03, slot 3 off.
    ClearRecord(pRecord);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    pQuest->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] = A1Q3::ChangedLevelCallback;
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 2);
    A1Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x03));
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] == nullptr);
    // Another level, another state, a Completed or rewarded player: nothing.
    pQuest->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] = A1Q3::ChangedLevelCallback;
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tOther = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 2, 3);
    A1Q3::ChangedLevelCallback(pQuest, &tOther);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    A1Q3::ChangedLevelCallback(pQuest, &tLeave);
    ClearRecord(pRecord);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    A1Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] == A1Q3::ChangedLevelCallback);
    // A closed quest unhooks the slot.
    pQuest->bInThisGame = 0;
    A1Q3::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_CHANGEDLEVEL] == nullptr);
}

TEST_CASE("quests: A1Q3 per-player journal helpers") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1ToolsRecord");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTools(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);

    // SyncQuestProgress: 2 -> Step0x02, 3 and 4 -> Step0x03; done or rewarded: nothing.
    pQuest->nStateFlag = 2;
    A1Q3::SyncQuestProgress(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 4;
    A1Q3::SyncQuestProgress(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x03));
    ClearRecord(pRecord);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    A1Q3::SyncQuestProgress(tPlayer.pGame, tPlayer.pUnit, nullptr);
    ClearRecord(pRecord);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    A1Q3::SyncQuestProgress(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x03));
    pQuest->nStateFlag = 1;
    ClearRecord(pRecord);
    A1Q3::SyncQuestProgress(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Step0x02));

    // NpcGossipHandler: Completed only: no 0x5D; Completed + locked out, or not done: one for quest 3.
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed);
    tPlayer.Drain();
    A1Q3::NpcGossipHandler(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(QuestStatePackets(tPlayer.Drain(), 3).empty());
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_CannotCompleteQuestInGame);
    A1Q3::NpcGossipHandler(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 3).empty());
    ClearRecord(pRecord);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_JustCompleted);
    A1Q3::NpcGossipHandler(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 3).empty());
    ClearRecord(pRecord);
    A1Q3::NpcGossipHandler(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 3).empty());
}
