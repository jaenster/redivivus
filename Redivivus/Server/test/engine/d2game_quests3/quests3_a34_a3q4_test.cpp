// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q4 The Golden Bird branches the Act III quest cases leave out: the party sync and the pickup
// skipping a Completed player, an item drop with another bird item still out, and Meshif's line with
// no npc. Expected values are the branches of the 1.14d functions (A3Q4.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Quests/A3Q4.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q4 = D2Game::Quests::QUESTS::A3Q4;

}  // namespace

TEST_CASE("quests: A3Q4 the party sync and the pickup skip a Completed player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Bird");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheGoldenBird);
    D2QuestDataA3Q4Strc * pBlock = pQuest->pQuestSpecificData.pA3Q4;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_TheGoldenBird);

    // Completed: the leader's step is not copied
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    pBlock->nGoldenBirdState = QUESTSTATE_Step0x04;
    A3Q4::PlayerSetGoldenBirdQuestState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04));
    // open: copied
    ClearSlot(pRecord, QUEST_TheGoldenBird);
    A3Q4::PlayerSetGoldenBirdQuestState(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x04));
    ClearSlot(pRecord, QUEST_TheGoldenBird);

    // the jade picked up by a Completed player: no state change, no Step0x06
    D2UnitStrc * pJade = GiveQuestItem(tPlayer, kJade);
    REQUIRE(pJade);
    Set(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Completed);
    pQuest->nStateFlag = 0;
    D2QuestArgStrc tArg = MakeArg(pGame, 4, tPlayer.pUnit, pJade);
    A3Q4::ItemPickedUpCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x06));
    TakeQuestItem(tPlayer, kJade);
    ClearSlot(pRecord, QUEST_TheGoldenBird);
}

TEST_CASE("quests: A3Q4 a dropped bird item with another still out only counts, Meshif with no npc") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34BirdDrop");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheGoldenBird);
    D2QuestDataA3Q4Strc * pBlock = pQuest->pQuestSpecificData.pA3Q4;
    pBlock->nBirdItemCount = 2;
    pBlock->bBirdItemGiven = true;
    pBlock->bReShowPending = 0;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    D2QuestArgStrc tArg = MakeArg(pGame, 9, tPlayer.pUnit, nullptr);
    A3Q4::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
    CHECK(pBlock->nBirdItemCount == 1);
    CHECK(pBlock->bReShowPending == 0);
    // the last one: the re-show guard and state 6
    A3Q4::PlayerDroppedWithQuestItemCallback(pQuest, &tArg);
    CHECK(pBlock->nBirdItemCount == 0);
    CHECK(pBlock->bReShowPending == 1);
    CHECK(pQuest->nStateFlagPrev == 6);

    CHECK(Gossip(A3Q4::NpcActivateCallback, pQuest, tPlayer, nullptr).empty());
}
