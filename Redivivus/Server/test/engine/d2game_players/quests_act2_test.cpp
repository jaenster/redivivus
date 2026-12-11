// Redivivus' own code, not recovered from any Blizzard binary.
//
// Act II quests (A2Q1 Radament's Lair) driven through their callbacks with a player in the shared
// game. Expected values are the branches of the 1.14d callbacks (Source/D2Game/Quests/A2Q1.cpp).
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Game/Quests/A2Q1.h"

using namespace D2GamePlayersQuestTest;
using D2GamePlayersTest::TestPlayer;

namespace {

namespace A2Q1 = D2Game::Quests::QUESTS::A2Q1;
constexpr int16_t kAtma = 0xb0;

}  // namespace

TEST_CASE("d2game players: quests Radament Atma's dialog accepts and rewards") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "QRadaDialog");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataA2Q1Strc * pBlock = pQuest->pQuestSpecificData.pA2Q1;
    pQuest->nStateFlag = 1;
    // Atma 0x130: spoke to Atma, state 2, UpdateQuestRecord records Step0x02.
    D2QuestArgStrc tAccept = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAtma, 0x130);
    A2Q1::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bSpokeToAtma == 1);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x02));

    // NpcDeactivateCallback with Atma: broadcast prev 1, flag cleared, slot 2 unhooked.
    ScopedNpc tAtma(tPlayer, kAtma);
    REQUIRE(tAtma.Get() != nullptr);
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A2Q1::NpcDeactivateCallback;
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tAtma.Get());
    A2Q1::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bSpokeToAtma == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);

    // NpcActivateCallback: RewardAwaits -> row 3.
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 3, kAtma));
    CHECK(!GossipStrings(pQuest, 3, kAtma).empty());

    // Atma 0x14e with RewardAwaits and JustCompleted: prev 0xd, state 5, Completed, RewardAwaits
    // cleared, the player recorded.
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 4;
    pQuest->bIsNotIntroduction = 1;
    D2QuestArgStrc tReward = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAtma, 0x14e);
    A2Q1::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    // A participant hears row 4.
    CHECK(Gossip(A2Q1::NpcActivateCallback, pQuest, tPlayer, tAtma.Get()) == GossipStrings(pQuest, 4, kAtma));
}

TEST_CASE("d2game players: quests Radament killed beside the player credits it and drops no book") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "QRadaKill");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataA2Q1Strc * pBlock = pQuest->pQuestSpecificData.pA2Q1;
    ScopedNpc tBoss(tPlayer, kAtma);
    REQUIRE(tBoss.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    // MonsterKilledCallback: state 4, the game's JustCompleted, killed, the kill room;
    // CheckRadamentKillAndReward credits a player beside it (JustCompleted, RewardAwaits, Step0x05);
    // CheckBookOfSkillAndSound then counts the player (Step0x05, no book) for one book drop.
    const std::vector<uint32_t> aItems = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_ITEM);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tBoss.Get());
    A2Q1::MonsterKilledCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(GameFlag(tPlayer.pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted));
    CHECK(bool(pBlock->bRadamentKilled));
    CHECK(pBlock->pRadamentRoom == D2Common::Units::UnitGetRoom(tBoss.Get()));
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x05));
    CHECK(pBlock->nBookOfSkillDropCount == 1);
    CHECK(bool(pBlock->bEndCallbackScheduled));
    // The book (item code "ass ") dropped on the ground: one new item.
    CHECK(D2GamePlayersTest::RemoveGroundItemsExcept(tPlayer.pGame, aItems) == 1);

    // OnEndCallback: at state 4 it broadcasts prev 3 and clears the schedule flag.
    CHECK(A2Q1::OnEndCallback(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK_FALSE(bool(pBlock->bEndCallbackScheduled));
}

TEST_CASE("d2game players: quests Radament filters, level change and journal restore") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "QRadaFilter");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_RadamentsLair);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // ActiveFilter: Atma, introduced at state 1 -> active; other npcs never.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    CHECK(A2Q1::ActiveFilter(pQuest, kAtma, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A2Q1::ActiveFilter(pQuest, 0x94, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 3;
    CHECK_FALSE(A2Q1::ActiveFilter(pQuest, kAtma, tPlayer.pUnit, pRecord, nullptr));
    CHECK(A2Q1::SequenceFilter(pQuest));

    // ChangedLevelCallback: leaving Lut Gholein (0x28) at state 2 -> state 3, step synced (prev 0: Step0x04).
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tLevel = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x28, 0x29);
    A2Q1::ChangedLevelCallback(pQuest, &tLevel);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x04));
    // Other old levels are ignored.
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tOther = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 2);
    A2Q1::ChangedLevelCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 2);

    // SetCannotComplete for an uncredited player; NotifyRadamentComplete returns 0.
    A2Q1::SetCannotComplete(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(A2Q1::NotifyRadamentComplete(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    // SetRadamentRewardOnPartyMember wants Act II: the player stands in Act I, so nothing.
    A2Q1::SetRadamentRewardOnPartyMember(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits));

    // PlayerStartedGameCallback: Completed with Step0x05 and no book in the inventory -> the
    // completion is wiped; the game gets JustCompleted; the quest leaves introduction at state 0.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x05);
    A2Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x05));
    CHECK(GameFlag(tPlayer.pGame, QUEST_RadamentsLair, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlag == 0);
    CHECK(pQuest->bIsNotIntroduction == 0);
    // FinishedInPreviousGame with RewardAwaits -> reward pending.
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_RadamentsLair, QUESTSTATE_RewardAwaits);
    A2Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(bool(pQuest->pQuestSpecificData.pA2Q1->bRewardPending));
    CHECK(pQuest->nStateFlag == 0);
}
