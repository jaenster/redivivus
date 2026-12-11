// Redivivus' own code, not recovered from any Blizzard binary.
//
// Act I quests after the Den (A1Q2 Sisters' Burial Grounds, A1Q6 Sisters to the Slaughter) driven
// through their callbacks with a player in the shared game. Expected values are the branches of the
// 1.14d callbacks (Source/D2Game/Quests/A1Q2.cpp, A1Q6.cpp).
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Game/Quests/A1Q2.h"
#include "Source/D2Game/Quests/A1Q6.h"

using namespace D2GamePlayersQuestTest;
using D2GamePlayersTest::TestPlayer;

namespace {

namespace A1Q2 = D2Game::Quests::QUESTS::A1Q2;
namespace A1Q6 = D2Game::Quests::QUESTS::A1Q6;
constexpr int16_t kAkara = 0x94;
constexpr int16_t kKashya = 0x96;
constexpr int16_t kWarriv = 0x9b;
constexpr int16_t kCain = 0x109;

}  // namespace

TEST_CASE("d2game players: quests Burial Grounds Kashya's dialog accepts and the deactivate acknowledges") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "QBurialAccept");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->nStateFlag = 1;
    // ScrollMessageCallback, Kashya message 0x51: accepted, state 2, Step0x02 synced.
    D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kKashya, 0x51);
    A1Q2::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->pQuestSpecificData.pA1Q2->bAcceptedQuest == 1);
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x02));

    // NpcDeactivateCallback with Kashya: prev 1, accepted cleared, slot 2 unhooked.
    ScopedNpc tKashya(tPlayer, kKashya);
    REQUIRE(tKashya.Get() != nullptr);
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A1Q2::NpcDeactivateCallback;
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tKashya.Get());
    A1Q2::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->pQuestSpecificData.pA1Q2->bAcceptedQuest == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);

    // NpcActivateCallback: state 2 without a reward or participation -> row gdwQuestCallbackAddressQ38[2] = 1.
    CHECK(Gossip(A1Q2::NpcActivateCallback, pQuest, tPlayer, tKashya.Get()) == GossipStrings(pQuest, 1, kKashya));
    Set(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits);
    CHECK(Gossip(A1Q2::NpcActivateCallback, pQuest, tPlayer, tKashya.Get()) == GossipStrings(pQuest, 3, kKashya));
    CHECK(!GossipStrings(pQuest, 3, kKashya).empty());
}

TEST_CASE("d2game players: quests Burial Grounds killing the boss beside the player credits the player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "QBurialKill");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tBoss(tPlayer, kKashya);
    REQUIRE(tBoss.Get() != nullptr);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    // MonsterKilledCallback: state 4, the block's flags, the boss GUID; SetRewardForNearbyPlayers
    // credits a player in the boss's room or beside it (JustCompleted, RewardAwaits); the game's
    // record gets JustCompleted.
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tBoss.Get());
    A1Q2::MonsterKilledCallback(pQuest, &tArg);
    D2QuestDataA1Q2Strc * pBlock = pQuest->pQuestSpecificData.pA1Q2;
    CHECK(pQuest->nStateFlag == 4);
    CHECK(bool(pBlock->bQuestCompleted));
    CHECK(bool(pBlock->bRewardGiven));
    CHECK(bool(pBlock->bBloodRavenKilled));
    CHECK(pBlock->nBloodRavenGUID == (int32_t)UnitGetId(tBoss.Get()));
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(GameFlag(tPlayer.pGame, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted));
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    // TimerNotifyCompletion: broadcasts prev 3 and is done.
    CHECK(A1Q2::TimerNotifyCompletion(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    // QuestDataBool: introduced and state >= 4.
    CHECK(A1Q2::QuestDataBool(pQuest));
    pQuest->nStateFlag = 3;
    CHECK_FALSE(A1Q2::QuestDataBool(pQuest));
}

TEST_CASE("d2game players: quests Burial Grounds reward, filters and journal restore") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "QBurialReward");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersBurialGrounds);
    D2BitBufferStrc * pRecord = Record(tPlayer);

    // ActiveFilter: Kashya at state 1 without a reward: active; another npc: never.
    pQuest->nStateFlag = 1;
    CHECK(A1Q2::ActiveFilter(pQuest, kKashya, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q2::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 3;
    CHECK_FALSE(A1Q2::ActiveFilter(pQuest, kKashya, tPlayer.pUnit, pRecord, nullptr));

    // SequenceFilter: state 0 and introduced -> state 1, true.
    pQuest->nStateFlag = 0;
    pQuest->bIsNotIntroduction = 1;
    CHECK(A1Q2::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);

    // PlayerStartedGameCallback: Step0x03 -> 3/1.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    Set(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x03);
    A1Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);

    // ChangedLevelCallback: entering level 0x11 (Burial Grounds) below state 3 -> 3, broadcast prev 2.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tLevel = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 3, 0x11);
    A1Q2::ChangedLevelCallback(pQuest, &tLevel);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_Step0x04));

    // Per-player helpers: CannotComplete for an uncredited player; ExecuteOnUnitFunc credits a
    // player standing in Act I.
    A1Q2::SetCannotCompleteInGame(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_CannotCompleteQuestInGame));
    A1Q2::ExecuteOnUnitFunc(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits));
    CHECK(A1Q2::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(A1Q2::PlayCompletionSound(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(A1Q2::PropagateRewardToParty(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);

    // ScrollMessageCallback, Kashya message 0x5c with the reward waiting: state 5, Completed,
    // RewardAwaits cleared, the player recorded.
    pQuest->nStateFlag = 4;
    D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kKashya, 0x5c);
    A1Q2::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_SistersBurialGrounds, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A1Q2::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
}

TEST_CASE("d2game players: quests Sisters to the Slaughter Cain accepts, Warriv rewards") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "QAndyCain");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersToTheSlaughter);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestDataA1Q6Strc * pBlock = pQuest->pQuestSpecificData.pA1Q6;
    pQuest->nStateFlag = 1;
    // Cain message 0xa6: state 2, accepted, Step0x02.
    D2QuestArgStrc tAccept = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain, 0xa6);
    A1Q6::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bQuestAccepted == 1);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x02));

    // Cain 0xb8, Akara 0xb3 and Kashya 0xb5 drop the player from that npc's list.
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    Q::AddPlayerToList(&pBlock->sQuestGUIDCain, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDAkara, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDKashya, nGuid);
    D2QuestArgStrc tCain = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCain, 0xb8);
    A1Q6::ScrollMessageCallback(pQuest, &tCain);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDCain, nGuid));
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDAkara, nGuid));
    D2QuestArgStrc tAkara = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAkara, 0xb3);
    A1Q6::ScrollMessageCallback(pQuest, &tAkara);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDAkara, nGuid));
    D2QuestArgStrc tKashya = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kKashya, 0xb5);
    A1Q6::ScrollMessageCallback(pQuest, &tKashya);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDKashya, nGuid));

    // Warriv 0xb7 with RewardAwaits and JustCompleted: state 5, the game's JustCompleted,
    // RewardAwaits cleared, Completed, the player recorded.
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted);
    D2QuestArgStrc tWarriv = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kWarriv, 0xb7);
    A1Q6::ScrollMessageCallback(pQuest, &tWarriv);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(GameFlag(tPlayer.pGame, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits));
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
}

TEST_CASE("d2game players: quests Sisters to the Slaughter level events and gossip") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "QAndyLevels");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersToTheSlaughter);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->bIsNotIntroduction = 1;
    // ChangedLevelCallback: Catacombs 2 (0x22) from state 1 with prev 0 -> state 3; prev set to 1
    // without a broadcast; the sync then records Step0x03.
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tCat2 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x21, 0x22);
    A1Q6::ChangedLevelCallback(pQuest, &tCat2);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x03));
    // Catacombs 4 (0x25) with prev < 2: broadcast prev 2, sync records Step0x04.
    D2QuestArgStrc tCat4 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x24, 0x25);
    A1Q6::ChangedLevelCallback(pQuest, &tCat4);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x04));
    // State 4 and Lut Gholein (0x28): state 5.
    pQuest->nStateFlag = 4;
    D2QuestArgStrc tLut = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 0x28);
    A1Q6::ChangedLevelCallback(pQuest, &tLut);
    CHECK(pQuest->nStateFlag == 5);

    // NpcActivateCallback: Cain at state 1, not completed -> row 0; a player in Cain's list -> row 3.
    ScopedNpc tCain(tPlayer, kCain);
    REQUIRE(tCain.Get() != nullptr);
    pQuest->nStateFlag = 1;
    CHECK(Gossip(A1Q6::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == GossipStrings(pQuest, 0, kCain));
    CHECK(!GossipStrings(pQuest, 0, kCain).empty());
    Q::AddPlayerToList(&pQuest->pQuestSpecificData.pA1Q6->sQuestGUIDCain, (int32_t)UnitGetId(tPlayer.pUnit));
    CHECK(Gossip(A1Q6::NpcActivateCallback, pQuest, tPlayer, tCain.Get()) == GossipStrings(pQuest, 3, kCain));
    // PlayerLeavesGameCallback empties the npc lists of the player.
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A1Q6::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pQuest->pQuestSpecificData.pA1Q6->sQuestGUIDCain, (int32_t)UnitGetId(tPlayer.pUnit)));
    CHECK(A1Q6::PlayCompletionSound(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(A1Q6::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
}
