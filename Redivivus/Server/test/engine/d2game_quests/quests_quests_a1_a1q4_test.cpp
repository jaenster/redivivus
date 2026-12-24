// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Search for Cain (A1Q4) driven through its event callbacks with a player in the shared game:
// Akara's and Cain's dialog, the gossip rows, the filters, the journal restore on join, the item
// events and the per-player record helpers. Expected values are the branches of the 1.14d callbacks
// (Mac addresses as Source/D2Game/Quests/A1Q4.cpp lists them; every function there is MATCH).
#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"

#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Quests/A1Q4.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a1;

namespace {

namespace A1Q4 = D2Game::Quests::QUESTS::A1Q4;
constexpr int16_t kAkara = 0x94;
constexpr int16_t kCainTristram = 0x92;  // cain1
constexpr int16_t kCainTown = 0x109;     // cain5
constexpr uint32_t kRing = 0x206e6972;   // 'rin '

D2QuestDataA1Q4Strc * Block(D2QuestDataStrc * pQuest) {
    return pQuest->pQuestSpecificData.pA1Q4;
}

}  // namespace

TEST_CASE("quests: A1Q4 Akara starts the quest, deciphers the scroll and rewards the ring") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainAkara");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    REQUIRE(pQuest != nullptr);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tAkara(tPlayer, kAkara);
    REQUIRE(tAkara.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;

    // ScrollMessageCallback (0021c62c), Akara 0x61: the talk flag and state 2.
    D2QuestArgStrc t61 = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAkara, 0x61);
    t61.pTarget = tAkara.Get();
    A1Q4::ScrollMessageCallback(pQuest, &t61);
    CHECK(Block(pQuest)->sSub.bNpcDialogState2 == 1);
    CHECK(pQuest->nStateFlag == 2);

    // NpcDeactivateCallback (0021cafe) with Akara: prev 1, the flag cleared, Step0x02 synced (state 2).
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tAkara.Get());
    A1Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Block(pQuest)->sSub.bNpcDialogState2 == 0);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x02));

    // 0x70 without the Scroll of Inifuss does nothing.
    D2QuestArgStrc t70 = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAkara, 0x70);
    t70.pTarget = tAkara.Get();
    A1Q4::ScrollMessageCallback(pQuest, &t70);
    CHECK(pQuest->nStateFlag == 2);

    // With it: 'bks ' taken, 'bkd ' given, the deciphered flags and its GUID, state 5, prev 3.
    REQUIRE(GiveItem(tPlayer, kScrollOfInifuss) != nullptr);
    A1Q4::ScrollMessageCallback(pQuest, &t70);
    CHECK_FALSE(HasItem(tPlayer, kScrollOfInifuss));
    UNIT * pBkd = D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, kDecipheredScroll);
    REQUIRE(pBkd != nullptr);
    CHECK(Block(pQuest)->sSub.nScrollItemGUID == (int32_t)UnitGetId(pBkd));
    CHECK(Block(pQuest)->sSub.bScrollDecipheredTalkPending == 1);
    CHECK(Block(pQuest)->sSub.bScrollItemGUIDSet == 1);
    CHECK(Block(pQuest)->sSub.bScrollDeciphered == 1);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 3);

    // Deactivating Akara with the talk pending: prev 3 broadcast, the sync at state 5 records Step0x03.
    pQuest->nStateFlagPrev = 0;
    A1Q4::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(Block(pQuest)->sSub.bScrollDecipheredTalkPending == 0);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x03));

    // Cain in Tristram (0x92) as the target sets the deactivated flag IsTristramActive reads.
    ScopedNpc tCainTris(tPlayer, kCainTristram);
    REQUIRE(tCainTris.Get() != nullptr);
    CHECK(A1Q4::IsTristramActive(tPlayer.pGame) == 0);
    D2QuestArgStrc tDeactCain = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tCainTris.Get());
    A1Q4::NpcDeactivateCallback(pQuest, &tDeactCain);
    CHECK(A1Q4::IsTristramActive(tPlayer.pGame) == 1);

    // 0x76 without RewardAwaits: no reward.
    D2QuestArgStrc t76 = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAkara, 0x76);
    t76.pTarget = tAkara.Get();
    A1Q4::ScrollMessageCallback(pQuest, &t76);
    CHECK_FALSE(HasItem(tPlayer, kRing));
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed));

    // With RewardAwaits and JustCompleted: Completed, the reward bit gone, the player recorded, a
    // ring (normal difficulty: magic, item level 7), 0x5D with alert 2, prev 0xd, state 6, the game's
    // JustCompleted, and the sequence filter opens Tools of the Trade (0 -> 1).
    D2QuestDataStrc * pTools = Quest(tPlayer.pGame, QUESTINT_ToolsOfTheTrade);
    pTools->bIsNotIntroduction = 1;
    pTools->nStateFlag = 0;
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    tPlayer.Drain();
    A1Q4::ScrollMessageCallback(pQuest, &t76);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    UNIT * pRing = D2Game::ITEMS::Items::Drop::HasQuestItem(tPlayer.pGame, tPlayer.pUnit, kRing);
    REQUIRE(pRing != nullptr);
    CHECK(D2Common::ITEMS::Items::GetItemQuality(pRing) == QUALITY_MAGIC);
    CHECK(D2Common::ITEMS::Items::GetItemDataItemLevel(pRing) == 7);
    bool bAlert = false;
    for (const auto & a : QuestStatePackets(tPlayer.Drain(), 4)) {
        bAlert = bAlert || a[2] == 2;
    }
    CHECK(bAlert);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 6);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(pTools->nStateFlag == 1);
}

TEST_CASE("quests: A1Q4 Cain's lines in town fill the two player lists") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainTown");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    ScopedNpc tCain(tPlayer, kCainTown);
    REQUIRE(tCain.Get() != nullptr);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID1, nGuid);

    // Cain 0x7d: the participant list gains the player, list 1 loses it.
    D2QuestArgStrc t7d = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCainTown, 0x7d);
    t7d.pTarget = tCain.Get();
    A1Q4::ScrollMessageCallback(pQuest, &t7d);
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    CHECK_FALSE(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID1, nGuid));
    CHECK_FALSE(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID2, nGuid));

    // 0x7e and 0x7b: list 2 gains the player.
    D2QuestArgStrc t7e = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCainTown, 0x7e);
    t7e.pTarget = tCain.Get();
    A1Q4::ScrollMessageCallback(pQuest, &t7e);
    CHECK(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID2, nGuid));
    Q::RemovePlayerFromList(&Block(pQuest)->sQuestGUID2, nGuid);
    D2QuestArgStrc t7b = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCainTown, 0x7b);
    t7b.pTarget = tCain.Get();
    A1Q4::ScrollMessageCallback(pQuest, &t7b);
    CHECK(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID2, nGuid));

    // Another message of Cain's changes nothing.
    Q::RemovePlayerFromList(&Block(pQuest)->sQuestGUID2, nGuid);
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCainTown, 0x7c);
    tOther.pTarget = tCain.Get();
    A1Q4::ScrollMessageCallback(pQuest, &tOther);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID2, nGuid));

    // PlayerLeavesGameCallback (event 10) drops the player from both lists.
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID1, nGuid);
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID2, nGuid);
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A1Q4::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID1, nGuid));
    CHECK_FALSE(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID2, nGuid));

    // RemovePlayerFromList (the exported helper) drops it from list 1 only.
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID1, nGuid);
    A1Q4::RemovePlayerFromList(tPlayer.pGame, tPlayer.pUnit);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID1, nGuid));
}

TEST_CASE("quests: A1Q4 gossip picks the row from the lists, the record and the state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tAkara(tPlayer, kAkara);
    ScopedNpc tCain(tPlayer, kCainTown);
    ScopedNpc tCainTris(tPlayer, kCainTristram);
    REQUIRE(tAkara.Get() != nullptr);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tCainTris.Get() != nullptr);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    pQuest->bIsNotIntroduction = 1;
    auto Rows = [&](std::initializer_list<int> aRows, int nNpc) {
        std::vector<int> a;
        for (int nRow : aRows) {
            for (int n : GossipStrings(pQuest, nRow, nNpc)) {
                a.push_back(n);
            }
        }
        return a;
    };

    // NpcActivateCallback (0021c241). State 1, nothing else: row gdwQuestCallbackAddressQ40[1] = 0.
    pQuest->nStateFlag = 1;
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({0}, kAkara));
    CHECK(!GossipStrings(pQuest, 0, kAkara).empty());
    // State 3 -> row 2 from the table; state 0 -> nothing.
    pQuest->nStateFlag = 3;
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({2}, kAkara));
    pQuest->nStateFlag = 0;
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());
    // State 4 without the scroll: row 2; with the Scroll of Inifuss: row 3.
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({2}, kAkara));
    REQUIRE(GiveItem(tPlayer, kScrollOfInifuss) != nullptr);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({3}, kAkara));
    Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, kScrollOfInifuss);

    // Cain in Tristram (0x92) always adds row 9 first, then the state row (state 4: row 2).
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tCainTris.Get()) == Rows({9, 2}, kCainTristram));

    // With the stones solved, a carried deciphered scroll is taken from the player.
    Block(pQuest)->sSub.bStoneSequenceComplete = 1;
    REQUIRE(GiveItem(tPlayer, kDecipheredScroll) != nullptr);
    Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get());
    CHECK_FALSE(HasItem(tPlayer, kDecipheredScroll));
    Block(pQuest)->sSub.bStoneSequenceComplete = 0;

    // Finished in a previous game, Completed, or locked out: no state row.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_FinishedInPreviousGame);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());

    // A participant locked out: row 8; a participant with Completed: row 7; neither: nothing.
    Q::AddPlayerToList(&pQuest->sQuestGUID, nGuid);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({8}, kAkara));
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({7}, kAkara));
    // A participant talking to Cain in town, not in list 2: row 5.
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == Rows({5}, kCainTown));
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    Q::RemovePlayerFromList(&pQuest->sQuestGUID, nGuid);

    // In list 1 (closed out at the rescue): row 6.
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID1, nGuid);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({6}, kAkara));
    Q::RemovePlayerFromList(&Block(pQuest)->sQuestGUID1, nGuid);

    // RewardAwaits: Akara row 5; Cain row 5, or row 7 once the player is in list 2.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == Rows({5}, kAkara));
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == Rows({5}, kCainTown));
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID2, nGuid);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == Rows({7}, kCainTown));
    CHECK(!GossipStrings(pQuest, 7, kCainTown).empty());
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    // JustCompleted and Cain, not in list 2: row 5 before anything else.
    Q::RemovePlayerFromList(&Block(pQuest)->sQuestGUID2, nGuid);
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A1Q4::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == Rows({5}, kCainTown));
}

TEST_CASE("quests: A1Q4 active filter follows Akara, Cain and the record") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainFilter");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);

    // ActiveFilter (A1Q4.cpp): Akara at state 1 without a reward: active; state 2: not.
    pQuest->nStateFlag = 1;
    CHECK(A1Q4::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A1Q4::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    // State 4 and the Scroll of Inifuss carried: active.
    pQuest->nStateFlag = 4;
    CHECK_FALSE(A1Q4::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    REQUIRE(GiveItem(tPlayer, kScrollOfInifuss) != nullptr);
    CHECK(A1Q4::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    // State 6 with JustCompleted and not Completed: active.
    pQuest->nStateFlag = 6;
    CHECK_FALSE(A1Q4::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    CHECK(A1Q4::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    // Cain: JustCompleted and not in list 2: active; in list 2: not; in list 1: active.
    CHECK(A1Q4::ActiveFilter(pQuest, kCainTown, tPlayer.pUnit, pRecord, nullptr));
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID2, nGuid);
    CHECK_FALSE(A1Q4::ActiveFilter(pQuest, kCainTown, tPlayer.pUnit, pRecord, nullptr));
    Q::AddPlayerToList(&Block(pQuest)->sQuestGUID1, nGuid);
    CHECK(A1Q4::ActiveFilter(pQuest, kCainTown, tPlayer.pUnit, pRecord, nullptr));
    // RewardAwaits: Akara active at any state; another npc never.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 3;
    CHECK(A1Q4::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q4::ActiveFilter(pQuest, 0x96, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A1Q4 sequence filter opens the quest or hands on to Tools of the Trade") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainSeq");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2QuestDataStrc * pTools = Quest(tPlayer.pGame, QUESTINT_ToolsOfTheTrade);
    // SequenceFilter (A1Q4.cpp): state 0 and live -> state 1, true.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    CHECK(A1Q4::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    // In progress: true, unchanged.
    pQuest->nStateFlag = 3;
    CHECK(A1Q4::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 3);
    // Finished (state 6): the next quest is internal 3 (docs/quests.md, the decoded chain): Tools
    // of the Trade at state 0 opens (-> 1) and its filter's true comes back.
    CHECK(pQuest->nSequenceQuestId == 3);
    pQuest->nStateFlag = 6;
    pTools->bIsNotIntroduction = 1;
    pTools->nStateFlag = 0;
    CHECK(A1Q4::SequenceFilter(pQuest));
    CHECK(pTools->nStateFlag == 1);
    // Closed for the game, Tools in progress: Tools's filter answers true and leaves it.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 2;
    pTools->nStateFlag = 2;
    CHECK(A1Q4::SequenceFilter(pQuest));
    CHECK(pTools->nStateFlag == 2);
}

TEST_CASE("quests: A1Q4 rebuilds the state from the record and the carried scrolls on join") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainStart");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    auto Reset = [&]() {
        memset(&pBlock->sSub, 0, sizeof(pBlock->sSub));
        pQuest->nStateFlag = 1;
        pQuest->nStateFlagPrev = 0;
    };

    // PlayerStartedGameCallback (A1Q4.cpp). Nothing recorded, nothing carried: unchanged.
    Reset();
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 0);
    // Step0x02 -> 2/1; Step0x03 -> 3/1.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x02);
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x03);
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    // Step0x04 (stones solved) -> 5/4 and the stone flags.
    Reset();
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x04);
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pBlock->sSub.bStonesRestorePending == 1);
    CHECK(pBlock->sSub.bScrollDeciphered == 1);
    CHECK(pBlock->sSub.bStonesSolved == 1);
    CHECK(pBlock->sSub.bScrollOfInifussFound == 1);
    CHECK(pBlock->sSub.nStonesUnitGUID == 1);
    // FinishedInPreviousGame: the Cain flags, the reward flag, the stones solved; state untouched.
    Reset();
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_FinishedInPreviousGame);
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 1);
    CHECK(pBlock->sSub.bPendingCairnActivation == 1);
    CHECK(pBlock->sSub.bRewardReady == 1);
    CHECK(pBlock->sSub.nCairnAnimState == 3);
    CHECK(pBlock->sSub.bStonesRestorePending == 1);
    CHECK(pBlock->sSub.bStonesSolved == 1);
    // Completed: the game's JustCompleted as well, no reward flag.
    Reset();
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(GameFlag(tPlayer.pGame, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(pBlock->sSub.bPendingCairnActivation == 1);
    CHECK(pBlock->sSub.bRewardReady == 0);
    CHECK(pBlock->sSub.nCairnAnimState == 3);
    CHECK(pBlock->sSub.bStonesSolved == 1);

    // A clean record but the Scroll of Inifuss carried: 4/2, one held item counted.
    for (int s = QUESTSTATE_Completed; s <= QUESTSTATE_FinishedInPreviousGame; s++) {
        Unset(pRecord, QUEST_TheSearchForCain, (eD2QuestState)s);
    }
    Reset();
    REQUIRE(GiveItem(tPlayer, kScrollOfInifuss) != nullptr);
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->sSub.bScrollOfInifussFound == 1);
    CHECK(pBlock->sSub.nStonesUnitGUID == 1);
    CHECK(pBlock->sSub.nRewardRetryCount == 1);
    // Both scrolls: the deciphered one wins, 5/3, two counted.
    Reset();
    REQUIRE(GiveItem(tPlayer, kDecipheredScroll) != nullptr);
    A1Q4::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pBlock->sSub.bScrollDeciphered == 1);
    CHECK(pBlock->sSub.nRewardRetryCount == 2);

    // PlayerJoinedGameCallback (event 14) counts each carried scroll once more.
    D2QuestArgStrc tJoin = MakeArg(tPlayer.pGame, 0xe, tPlayer.pUnit, nullptr);
    A1Q4::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->sSub.nRewardRetryCount == 4);
    Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, kDecipheredScroll);
    A1Q4::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(pBlock->sSub.nRewardRetryCount == 5);
}

TEST_CASE("quests: A1Q4 dropping the last scroll puts the quest back to the stones") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainDrop");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    UNIT * pScroll = GiveItem(tPlayer, kScrollOfInifuss);
    REQUIRE(pScroll != nullptr);
    ScopedUnit tTree(tPlayer, 30);  // Inifuss (objects.txt 30)
    REQUIRE(tTree.Get() != nullptr);

    // PlayerDroppedWithQuestItemCallback (event 9): a closed quest ignores it.
    pQuest->bIsNotIntroduction = 0;
    pBlock->sSub.nRewardRetryCount = 1;
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 9, tPlayer.pUnit, pScroll);
    A1Q4::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
    CHECK(pBlock->sSub.nRewardRetryCount == 1);

    // Live at state 4, the tree operated and the last scroll gone: the count drops to 0, state 3,
    // DeactivateCairnStones puts the tree back to mode 0, broadcasts prev 1, clears the stones GUID
    // and syncs Step0x03.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 4;
    pBlock->sSub.bTreeObjectSaved = 1;
    pBlock->sSub.nTreeObjectGUID = (int32_t)tTree.Guid();
    pBlock->sSub.nStonesUnitGUID = 1;
    D2Common::Units::ChangeAnimMode(tTree.Get(), OBJECT_MODE_OPERATING);
    A1Q4::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
    CHECK(pBlock->sSub.nRewardRetryCount == 0);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->sSub.nStonesUnitGUID == 0);
    CHECK(tTree.Get()->eAnimMode.eObjectMode == OBJECT_MODE_NEUTRAL);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x03));

    // CallbackUnknown1 (event 6) without the tree: state 3, prev 1, stones GUID cleared.
    pBlock->sSub.bTreeObjectSaved = 0;
    pBlock->sSub.nStonesUnitGUID = 1;
    pQuest->nStateFlag = 4;
    pQuest->nStateFlagPrev = 2;
    D2QuestArgStrc t6 = MakeArg(tPlayer.pGame, 6, tPlayer.pUnit, nullptr);
    A1Q4::CallbackUnknown1(pQuest, &t6);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->sSub.nStonesUnitGUID == 0);
    // Once the stones are solved it does nothing.
    pBlock->sSub.bStoneSequenceComplete = 1;
    pQuest->nStateFlag = 4;
    A1Q4::CallbackUnknown1(pQuest, &t6);
    CHECK(pQuest->nStateFlag == 4);

    // ItemPickedUpCallback (event 4) on a live quest syncs the step: state 2 -> Step0x02.
    pQuest->nStateFlag = 2;
    D2QuestArgStrc t4 = MakeArg(tPlayer.pGame, 4, tPlayer.pUnit, pScroll);
    A1Q4::ItemPickedUpCallback(pQuest, &t4);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x02));
}

TEST_CASE("quests: A1Q4 per-player record helpers") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainRecord");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);

    // SyncQuestStepToPlayer (00220ee6): state 2 -> Step0x02, state 4 -> Step0x03, state 6 -> none.
    pQuest->nStateFlag = 6;
    CHECK(A1Q4::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x03));
    pQuest->nStateFlag = 4;
    A1Q4::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x03));
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x02));

    // HandleNpcInteraction (party credit at the stones): a player standing in Act I -> Step0x04.
    A1Q4::HandleNpcInteraction(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x04));

    // NotifyQuestStateToPlayer (0021abc1): neither Completed nor finished before -> a 0x5D.
    tPlayer.Drain();
    CHECK(A1Q4::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 4).empty());
    // Completed and not JustCompleted nor locked: nothing sent.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    A1Q4::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(QuestStatePackets(tPlayer.Drain(), 4).empty());
    // Completed and JustCompleted: sent.
    Set(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    A1Q4::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 4).empty());

    // A Completed player is skipped by every per-player helper.
    CHECK(A1Q4::MarkCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    A1Q4::SetQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    A1Q4::AutoCompleteForActIPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID1, nGuid));
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Completed);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);

    // MarkCannotComplete (0021d18c): CannotComplete and list 1.
    CHECK(A1Q4::MarkCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Q::SearchForValueInIntArray32(&Block(pQuest)->sQuestGUID1, nGuid));
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame);
    // SetQuestCannotComplete: CannotComplete plus a 0x5D with filter status 0xc (SendQuestStatePacket).
    tPlayer.Drain();
    A1Q4::SetQuestCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_CannotCompleteQuestInGame));
    bool bLocked = false;
    for (const auto & a : QuestStatePackets(tPlayer.Drain(), 4)) {
        bLocked = bLocked || a[3] == 0xc;
    }
    CHECK(bLocked);
    // AutoCompleteForActIPlayer: a player in Act I gets JustCompleted and RewardAwaits.
    A1Q4::AutoCompleteForActIPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    // SyncQuestStepToPlayer leaves a player whose reward awaits alone.
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x02);
    pQuest->nStateFlag = 2;
    A1Q4::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_Step0x02));

    // CompleteOnEnterTristram and RegisterTristramVisitor ignore a player in town.
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits);
    Unset(pRecord, QUEST_TheSearchForCain, QUESTSTATE_JustCompleted);
    A1Q4::CompleteOnEnterTristram(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheSearchForCain, QUESTSTATE_RewardAwaits));
    CHECK(A1Q4::RegisterTristramVisitor(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);

    // SendQuestStatePacket (0022121f): a 0x5D for quest 4 with alert flags 1.
    tPlayer.Drain();
    A1Q4::SendQuestStatePacket(tPlayer.pUnit);
    const auto aPackets = QuestStatePackets(tPlayer.Drain(), 4);
    REQUIRE(aPackets.size() == 1);
    CHECK(aPackets[0][2] == 1);
}

TEST_CASE("quests: A1Q4 small accessors of the quest block") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainFlags");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    memset(&pBlock->sSub, 0, sizeof(pBlock->sSub));

    A1Q4::SetScrollActivatedFlag(tPlayer.pGame);
    CHECK(pBlock->sSub.bPendingCairnActivation == 1);
    A1Q4::SetCainRescuedFlag(tPlayer.pGame);
    CHECK(pBlock->sSub.bRewardReady == 1);
    CHECK(A1Q4::GetPortalCreatedFlag(tPlayer.pGame) == 0);
    pBlock->sSub.bStonesRolled = true;
    CHECK(A1Q4::GetPortalCreatedFlag(tPlayer.pGame) == 1);
    A1Q4::SetTristramActiveFlag(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->sSub.bCainTownPortalClosing == 1);
    A1Q4::SetCainUnitGUID(tPlayer.pGame, 0x1234);
    CHECK(pBlock->nCainUnitGUID == 0x1234);
    A1Q4::SetRescueTrigger(tPlayer.pGame, pQuest, tPlayer.pUnit);
    CHECK(pBlock->sSub.bRescueArmed);
    CHECK(pBlock->sSub.nUnitGUID == (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(A1Q4::CubeSpecialOutputQuest(tPlayer.pGame, tPlayer.pUnit) == 0);
    CHECK(A1Q4::CubeSpecialOutputQuest2(tPlayer.pGame, tPlayer.pUnit) == 0);

    // GetCainPortalCoordinates: only with the town-portal byte set and the closing flag clear.
    int32_t aCoords[2] = {0, 0};
    pBlock->sSub.bCainTownPortalClosing = 0;
    pBlock->nPortalX = 111;
    pBlock->nPortalY = 222;
    pQuest->bIsNotIntroduction = 1;
    CHECK(A1Q4::GetCainPortalCoordinates(tPlayer.pGame, tPlayer.pUnit, aCoords) == 0);
    *((uint8_t *)&pBlock->sSub.dwCainPortalSpawnFlags + 2) = 1;
    CHECK(A1Q4::GetCainPortalCoordinates(tPlayer.pGame, tPlayer.pUnit, aCoords) == 1);
    CHECK(aCoords[0] == 111);
    CHECK(aCoords[1] == 222);
    pBlock->sSub.bCainTownPortalClosing = 1;
    CHECK(A1Q4::GetCainPortalCoordinates(tPlayer.pGame, tPlayer.pUnit, aCoords) == 0);

    // StoreCairnStonesPosition stores the unit's position once; GetCainPosition returns it while the
    // cage byte is set, else the unit's own position.
    POINT tAt;
    D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);
    CHECK(A1Q4::StoreCairnStonesPosition(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(pBlock->ptCainPos.x == tAt.x);
    CHECK(pBlock->ptCainPos.y == tAt.y);
    CHECK(pBlock->sSub.bAllStonesActivated == 1);
    CHECK(A1Q4::StoreCairnStonesPosition(tPlayer.pGame, tPlayer.pUnit) == 0);
    POINT tGot = {0, 0};
    CHECK(A1Q4::GetCainPosition(tPlayer.pGame, tPlayer.pUnit, &tGot) == 1);
    CHECK(tGot.x == tAt.x);
    pBlock->ptCainPos.x = 5;
    pBlock->ptCainPos.y = 6;
    *((uint8_t *)&pBlock->sSub.dwCainPortalSpawnFlags + 1) = 1;
    CHECK(A1Q4::GetCainPosition(tPlayer.pGame, tPlayer.pUnit, &tGot) == 1);
    CHECK(tGot.x == 5);
    CHECK(tGot.y == 6);
    // SpawnCainCage does nothing once the cage byte is set.
    CHECK(A1Q4::SpawnCainCage(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(pBlock->ptCainPos.x == 5);
}

TEST_CASE("quests: A1Q4 the stone order is a permutation and goes to the client as 0..4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa1CainStones");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_TheSearchForCain);
    D2QuestDataA1Q4Strc * pBlock = Block(pQuest);
    const int16_t * aStones = (const int16_t *)pBlock;  // the stone order at +0 (docs/quests.md)

    // RollStonesOrder: each of the classes 0x11..0x15 once, the operated count back to 0.
    for (int nRound = 0; nRound < 8; nRound++) {
        A1Q4::RollStonesOrder(pQuest);
        int nSeen = 0;
        for (int i = 0; i < 5; i++) {
            REQUIRE(aStones[i] >= 0x11);
            REQUIRE(aStones[i] <= 0x15);
            nSeen |= 1 << (aStones[i] - 0x11);
        }
        CHECK(nSeen == 0x1f);
        CHECK(aStones[6] == 0);  // nStoneIndex at +0xc
    }

    // SendStonesOrderToClient: rolls once if not rolled, then a 0x50 of type 4 with stone - 0x11.
    pBlock->sSub.bStoneOrderRolled = 0;
    tPlayer.Drain();
    A1Q4::SendStonesOrderToClient(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->sSub.bStoneOrderRolled == 1);
    const std::vector<uint8_t> aStream = tPlayer.Drain();
    bool bFound = false;
    for (size_t i = 0; i + 13 <= aStream.size() && !bFound; i++) {
        if (aStream[i] != 0x50 || aStream[i + 1] != 4 || aStream[i + 2] != 0) {
            continue;
        }
        bool bAll = true;
        for (int s = 0; s < 5; s++) {
            bAll = bAll && D2GamePlayersTest::ReadU16(&aStream[i + 3 + 2 * s]) == (uint16_t)(aStones[s] - 0x11);
        }
        bFound = bAll;
    }
    CHECK(bFound);
}
