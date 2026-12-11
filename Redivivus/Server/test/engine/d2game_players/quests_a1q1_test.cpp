// Redivivus' own code, not recovered from any Blizzard binary.
//
// Den of Evil (A1Q1) driven through its callbacks with a player in the shared game: Akara's dialog,
// the level and kill events, the per-player record sync and the filters. Expected values are the
// branches of the 1.14d callbacks (addresses are the Mac build's, as Source/D2Game/Quests/A1Q1.cpp
// lists them).
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"

#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Text/Text.h"
#include "Source/D2Game/Quests/A1Q1.h"
#include "Source/D2Game/Unit/SUnit.h"

using namespace D2GamePlayersQuestTest;
using D2GamePlayersTest::TestPlayer;

namespace {

namespace A1Q1 = D2Game::Quests::QUESTS::A1Q1;
constexpr int16_t kAkara = 0x94;

std::vector<int> ListStrings(D2SCmdPresetTalkMessageListStrc * pList) {
    std::vector<int> a;
    for (D2SCmdPresetTalkMessageStrc * p = pList->pMessage; p; p = p->pPrev) {
        a.insert(a.begin(), (uint16_t)p->nMessage);
    }
    return a;
}

}  // namespace

TEST_CASE("d2game players: quests Den of Evil accepting from Akara moves to state 2 and records step 2") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDenAccept");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    REQUIRE(pQuest != nullptr);
    pQuest->nStateFlag = 1;
    pQuest->pQuestSpecificData.pA1Q1->bAcceptedQuest = 0;

    // ScrollMessageCallback (0021809f), message 0x40: accepted, state 2, SyncQuestStepToPlayer sets Step0x02.
    D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAkara, 0x40);
    A1Q1::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->pQuestSpecificData.pA1Q1->bAcceptedQuest == 1);
    CHECK(Has(Record(tPlayer), QUEST_DenOfEvil, QUESTSTATE_Step0x02));

    // Another npc's message is ignored.
    pQuest->nStateFlag = 1;
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, 0x96, 0x40);
    A1Q1::ScrollMessageCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 1);

    // NpcDeactivateCallback (00218027): only with Akara as the target; the player is not Akara.
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A1Q1::NpcDeactivateCallback;
    D2QuestArgStrc tDeact = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A1Q1::NpcDeactivateCallback(pQuest, &tDeact);
    CHECK(pQuest->pQuestSpecificData.pA1Q1->bAcceptedQuest == 1);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == A1Q1::NpcDeactivateCallback);
}

TEST_CASE("d2game players: quests Den of Evil reward from Akara completes the quest and grants a skill point") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDenReward");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    REQUIRE(pQuest != nullptr);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nSkillsBefore = D2Common::Stats::StatsEx::GetUnitStat(tPlayer.pUnit, UNITSTAT_newskills, 0);

    // Message 0x4c without RewardAwaits does nothing.
    D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAkara, 0x4c);
    A1Q1::ScrollMessageCallback(pQuest, &tArg);
    CHECK_FALSE(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_Completed));
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(tPlayer.pUnit, UNITSTAT_newskills, 0) == nSkillsBefore);

    // With RewardAwaits and JustCompleted: state 5, Completed, RewardAwaits cleared, the Respec
    // sub-quest gets JustCompleted and RewardAwaits, the step states go, newskills + 1 (0021809f).
    pQuest->nStateFlag = 4;
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x04);
    A1Q1::ScrollMessageCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x04));
    CHECK(Has(pRecord, QUEST_Respec, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_Respec, QUESTSTATE_RewardAwaits));
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(tPlayer.pUnit, UNITSTAT_newskills, 0) == nSkillsBefore + 1);
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_newskills, nSkillsBefore, 0);

    // The respec sub-quest helpers (00217633, 00217686).
    A1Q1::DeactivateRespecQuest(tPlayer.pGame, tPlayer.pUnit);
    CHECK(Has(pRecord, QUEST_Respec, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_Respec, QUESTSTATE_RewardAwaits));
    CHECK(Quest(tPlayer.pGame, QUESTINT_Respec)->bIsActive == 0);
    A1Q1::RespecGrantRespecReward(tPlayer.pGame, tPlayer.pUnit);
    CHECK(Has(pRecord, QUEST_Respec, QUESTSTATE_RewardAwaits));
}

TEST_CASE("d2game players: quests Den of Evil active filter follows Akara and the record") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDenFilter");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // ActiveFilter (00217820): Akara only; introduced and state 1 without a reward: active.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    CHECK(A1Q1::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q1::ActiveFilter(pQuest, 0x96, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A1Q1::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits);
    CHECK(A1Q1::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_Completed);
    CHECK_FALSE(A1Q1::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));

    // SequenceFilter (002183f3): not finished and introduced: true without touching the chain.
    pQuest->nStateFlag = 3;
    CHECK(A1Q1::SequenceFilter(pQuest));
}

TEST_CASE("d2game players: quests Den of Evil rebuilds its state from the journal steps on join") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDenStart");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    // PlayerStartedGameCallback (0021831c): Step0x02 -> 2/1, Step0x03 -> 3/1, Step0x04 -> 3/2.
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    A1Q1::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 1);
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x02);
    A1Q1::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x03);
    A1Q1::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x04);
    A1Q1::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    // A completed record leaves the state alone.
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_Completed);
    A1Q1::PlayerStartedGameCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 1);
}

TEST_CASE("d2game players: quests Den of Evil entering the den moves to state 3") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDenEnter");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    // ChangedLevelCallback (00217a2a): new level 8 (Den of Evil) from state 1 -> 3, entered, prev 2.
    D2QuestArgStrc tArg = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 2, 8);
    A1Q1::ChangedLevelCallback(pQuest, &tArg);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(bool(pQuest->pQuestSpecificData.pA1Q1->bEnteredDen));
    // SyncQuestStepToPlayer with state 3 and prev 2: Step0x04.
    CHECK(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x04));

    // Leaving town (old level 1) at state 2 without a reward: state 3; the step sync runs before the
    // broadcast sets prev 1, so with prev 0 it records Step0x04; then prev 1.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 2);
    A1Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x04));
    CHECK_FALSE(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_Step0x03));
}

TEST_CASE("d2game players: quests Den of Evil per-player completion helpers") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDenHelpers");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // SetCannotCompleteInGame (00221906): neither Completed nor RewardAwaits -> CannotComplete.
    A1Q1::SetCannotCompleteInGame(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_CannotCompleteQuestInGame));
    // SetPartyMemberRewardStates (0021775c): the player stands in Act I town -> JustCompleted, RewardAwaits.
    A1Q1::SetPartyMemberRewardStates(tPlayer.pGame, tPlayer.pUnit, tPlayer.pGame);
    CHECK(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits));
    // Both are no-ops once the reward awaits; the predicate and sound return 0.
    CHECK(A1Q1::MarkCompleteQuest(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(A1Q1::PlayCompletionSound(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(A1Q1::PropagateRewardToParty(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);

    // GetDenMonstersLeftToKillCount (0021780f) reads the block.
    pQuest->pQuestSpecificData.pA1Q1->nDenMonstersLeftToKillCount = 7;
    CHECK(A1Q1::GetDenMonstersLeftToKillCount(pQuest) == 7);

    // TimerNotifyCompletion (002219fc): at state 4 it broadcasts prev 5; clears the notified flag; done.
    pQuest->nStateFlag = 4;
    pQuest->pQuestSpecificData.pA1Q1->bNotifiedCompletion = true;
    CHECK(A1Q1::TimerNotifyCompletion(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 5);
    CHECK_FALSE(bool(pQuest->pQuestSpecificData.pA1Q1->bNotifiedCompletion));

    // PlayerLeavesGameCallback (002179d7) drops the player from both lists.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    Q::AddPlayerToList(&pQuest->pQuestSpecificData.pA1Q1->sQuestGUID, UnitGetId(tPlayer.pUnit));
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A1Q1::PlayerLeavesGameCallback(pQuest, &tArg);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit)));
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pQuest->pQuestSpecificData.pA1Q1->sQuestGUID, UnitGetId(tPlayer.pUnit)));
}

TEST_CASE("d2game players: quests Den of Evil gossip picks the reward line when the reward awaits") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "QDenGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tAkara(tPlayer, kAkara);
    D2UnitStrc * pAkara = tAkara.Get();
    REQUIRE(pAkara != nullptr);
    REQUIRE(UnitGetClass(pAkara) == kAkara);
    D2SCmdPresetTalkMessageListStrc * pList = D2Common::Text::AllocTxtMessageForPacket0x27(tPlayer.pGame->pMemoryPool);
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 0, tPlayer.pUnit, pAkara);
    tArg.sQuestArgs.sNpcActivate.pTextControl = pList;
    // NpcActivateCallback (00217ee7): RewardAwaits -> row 3 of the gossip table for Akara.
    Set(pRecord, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits);
    A1Q1::NpcActivateCallback(pQuest, &tArg);
    CHECK(ListStrings(pList) == GossipStrings(pQuest, 3, kAkara));
    CHECK(!ListStrings(pList).empty());
    D2Common::Text::FreeTxtMessageForPacket0x27(pList);

    // Introduced at state 2 without a reward: row gdwQuestCallbackAddressQ37[2] = 1.
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 2;
    pList = D2Common::Text::AllocTxtMessageForPacket0x27(tPlayer.pGame->pMemoryPool);
    tArg.sQuestArgs.sNpcActivate.pTextControl = pList;
    A1Q1::NpcActivateCallback(pQuest, &tArg);
    CHECK(ListStrings(pList) == GossipStrings(pQuest, 1, kAkara));
    D2Common::Text::FreeTxtMessageForPacket0x27(pList);
}
