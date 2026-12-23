// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Forgotten Tower (A1Q5) driven through its callbacks with a player in the shared game: the tower
// tome, the level events, the Countess kill and its credit, the town talk that hands the reward over,
// the gossip, the filters and the journal restore. Expected values are the branches of the 1.14d
// functions (Source/D2Game/Quests/A1Q5.cpp, MATCH).
#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"

#include "Source/D2Game/Quests/A1Q5.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a1;

namespace {

namespace A1Q5 = D2Game::Quests::QUESTS::A1Q5;
constexpr int kTowerTome = 8;   // objects.txt 8: TowerTome, bOperateFunction 6, bInitFunction 4
constexpr int kChest = 387;     // objects.txt 387: chest
constexpr int16_t kAkara = 0x94;
constexpr int16_t kKashya = 0x96;
constexpr int16_t kCharsi = 0x9a;
constexpr int16_t kWarriv = 0x9b;
constexpr int16_t kGheed = 0x93;

D2QuestDataStrc * FreshTower(TestPlayer & tPlayer) {
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_ForgottenTower);
    D2QuestDataA1Q5Strc * pBlock = pQuest->pQuestSpecificData.pA1Q5;
    memset(pBlock, 0, sizeof(*pBlock));
    Q::SetPlayerCountToZero(&pBlock->sQuestGUID);
    pQuest->bIsNotIntroduction = 1;
    pQuest->bIsActive = 1;
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    return pQuest;
}

void AddReward(D2QuestDataA1Q5Strc * pBlock, int32_t nGuid) {
    pBlock->aPlayersForRewardGUIDs[pBlock->nPlayersForRewardCount++] = nGuid;
}

void AddTower(D2QuestDataA1Q5Strc * pBlock, int32_t nGuid) {
    pBlock->aPlayersInTowerGUIDs[pBlock->nPlayersInTowerCount++] = nGuid;
}

}  // namespace

TEST_CASE("quests: A1Q5 reading the tower tome starts the quest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa1Tome");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTower(tPlayer);
    D2QuestDataA1Q5Strc * pBlock = pQuest->pQuestSpecificData.pA1Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedUnit tTome(tPlayer, kTowerTome);
    REQUIRE(tTome.Get() != nullptr);
    // InitFuncTowerTome (on spawn): a live quest leaves the tome neutral; a closed one: mode 3.
    CHECK(tTome.Get()->eAnimMode.eObjectMode == OBJECT_MODE_NEUTRAL);
    pQuest->bIsNotIntroduction = 0;
    D2ObjectInitFnArg tInit = InitArg(tPlayer.pGame, tTome.Get());
    A1Q5::InitFuncTowerTome(&tInit);
    CHECK(tTome.Get()->eAnimMode.eObjectMode == OBJECT_MODE_SPECIAL0);
    // Unknown1 does the same for a closed quest, nothing for a live one.
    D2Common::Units::ChangeAnimMode(tTome.Get(), OBJECT_MODE_NEUTRAL);
    A1Q5::Unknown1(pQuest, &tInit);
    CHECK(tTome.Get()->eAnimMode.eObjectMode == OBJECT_MODE_SPECIAL0);
    pQuest->bIsNotIntroduction = 1;
    D2Common::Units::ChangeAnimMode(tTome.Get(), OBJECT_MODE_NEUTRAL);
    A1Q5::Unknown1(pQuest, &tInit);
    CHECK(tTome.Get()->eAnimMode.eObjectMode == OBJECT_MODE_NEUTRAL);

    // OperateFuncReadTowerTome: a neutral tome opens (mode 1); state 0 -> 2; prev 0 -> the tome read.
    D2ObjectOperateFnArg tOp = OperateArg(tPlayer.pGame, tTome.Get(), tPlayer.pUnit);
    CHECK(A1Q5::OperateFuncReadTowerTome(&tOp) == 0);
    CHECK(tTome.Get()->eAnimMode.eObjectMode == OBJECT_MODE_OPERATING);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bTalkedToNPC == 1);
    // Past state 1 it does not move the state again.
    pQuest->nStateFlag = 3;
    pBlock->bTalkedToNPC = 0;
    A1Q5::OperateFuncReadTowerTome(&tOp);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pBlock->bTalkedToNPC == 0);

    // ScrollMessageCallback, message 0x7f (the tome text closed), tome read and prev 0: prev 1
    // broadcast, state 2 stays, the sync records Step0x02.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    pBlock->bTalkedToNPC = 1;
    D2QuestArgStrc t7f = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, 0, 0x7f);
    A1Q5::ScrollMessageCallback(pQuest, &t7f);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x02));
    // Prev 3 (in the cellar): prev 2 broadcast, state 3, the sync (3/2) records Step0x04.
    pQuest->nStateFlagPrev = 3;
    A1Q5::ScrollMessageCallback(pQuest, &t7f);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x04));
    // Tome not read, state 0: state 2.
    pBlock->bTalkedToNPC = 0;
    pQuest->nStateFlag = 0;
    A1Q5::ScrollMessageCallback(pQuest, &t7f);
    CHECK(pQuest->nStateFlag == 2);
    // A closed quest ignores the tome text.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    A1Q5::ScrollMessageCallback(pQuest, &t7f);
    CHECK(pQuest->nStateFlag == 0);
}

TEST_CASE("quests: A1Q5 town talk after the Countess closes the quest and moves the player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa1TowerTalk");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTower(tPlayer);
    D2QuestDataA1Q5Strc * pBlock = pQuest->pQuestSpecificData.pA1Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    D2QuestDataStrc * pTools = Quest(tPlayer.pGame, QUESTINT_ToolsOfTheTrade);
    pTools->bIsNotIntroduction = 1;
    pTools->nStateFlag = 0;

    // Charsi's message 0x90 with JustCompleted and the quest completed: state 5, the sequence runs
    // (A1Q5 chains to internal 3, Tools of the Trade, 0 -> 1); the player moves from the reward list
    // to the tower list.
    pQuest->nStateFlag = 4;
    pBlock->bQuestCompleted = true;
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted);
    AddReward(pBlock, 0x7777);
    AddReward(pBlock, nGuid);
    D2QuestArgStrc tCharsi = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kCharsi, 0x90);
    A1Q5::ScrollMessageCallback(pQuest, &tCharsi);
    CHECK(pQuest->nStateFlag == 5);
    CHECK_FALSE(pBlock->bQuestCompleted);
    CHECK(pTools->nStateFlag == 1);
    CHECK(pBlock->nPlayersForRewardCount == 1);
    CHECK(pBlock->aPlayersForRewardGUIDs[0] == 0x7777);
    CHECK(pBlock->nPlayersInTowerCount == 1);
    CHECK(pBlock->aPlayersInTowerGUIDs[0] == nGuid);
    // Again (not in the reward list): nothing moves.
    A1Q5::ScrollMessageCallback(pQuest, &tCharsi);
    CHECK(pBlock->nPlayersInTowerCount == 1);
    // Another npc or another message: nothing.
    AddReward(pBlock, nGuid);
    D2QuestArgStrc tOther = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, 0x9c, 0x90);
    A1Q5::ScrollMessageCallback(pQuest, &tOther);
    D2QuestArgStrc tOtherMsg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kAkara, 0x92);
    A1Q5::ScrollMessageCallback(pQuest, &tOtherMsg);
    CHECK(pBlock->nPlayersForRewardCount == 2);
    // The first in the list, not last: the last takes its place.
    pBlock->aPlayersForRewardGUIDs[0] = nGuid;
    pBlock->aPlayersForRewardGUIDs[1] = 0x7777;
    D2QuestArgStrc tKashya = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, kKashya, 0x8c);
    A1Q5::ScrollMessageCallback(pQuest, &tKashya);
    CHECK(pBlock->nPlayersForRewardCount == 1);
    CHECK(pBlock->aPlayersForRewardGUIDs[0] == 0x7777);
    CHECK(pBlock->nPlayersInTowerCount == 2);

    // PlayerLeavesGameCallback: the player leaves the participants, the reward and the tower lists.
    AddReward(pBlock, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUID, nGuid);
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A1Q5::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));
    CHECK(pBlock->nPlayersForRewardCount == 1);
    CHECK(pBlock->nPlayersInTowerCount == 1);
    CHECK(pBlock->aPlayersInTowerGUIDs[0] == nGuid);  // the earlier entry; one removed per list
    A1Q5::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK(pBlock->nPlayersInTowerCount == 0);
}

TEST_CASE("quests: A1Q5 gossip follows the lists, the record and the state") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa1TowerGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTower(tPlayer);
    D2QuestDataA1Q5Strc * pBlock = pQuest->pQuestSpecificData.pA1Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    ScopedNpc tAkara(tPlayer, kAkara);
    REQUIRE(tAkara.Get() != nullptr);

    // NpcActivateCallback: rows gdwQuestDataIntialMask[state] = {-1, -1, 0, 1, 2, 3}.
    pQuest->nStateFlag = 1;
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == GossipStrings(pQuest, 0, kAkara));
    CHECK(!GossipStrings(pQuest, 0, kAkara).empty());
    pQuest->nStateFlag = 3;
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == GossipStrings(pQuest, 1, kAkara));
    // State 4 and up only for a player in one of the lists.
    pQuest->nStateFlag = 4;
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());
    AddTower(pBlock, nGuid);
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == GossipStrings(pQuest, 2, kAkara));
    // Completed and JustCompleted, in the tower list: row 3.
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed);
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == GossipStrings(pQuest, 3, kAkara));
    // In the reward list: row 2 before anything else.
    AddReward(pBlock, nGuid);
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()) == GossipStrings(pQuest, 2, kAkara));
    // Completed in an earlier game (not JustCompleted): silent.
    Unset(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted);
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());
    // A closed quest: silent.
    Unset(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed);
    pQuest->bIsNotIntroduction = 0;
    CHECK(Gossip(A1Q5::NpcActivateCallback, pQuest, tPlayer, tAkara.Get()).empty());

    // ActiveFilter: a player in the reward list sees "!" over every npc but Warriv and Gheed.
    pQuest->bIsNotIntroduction = 1;
    CHECK(A1Q5::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q5::ActiveFilter(pQuest, kWarriv, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q5::ActiveFilter(pQuest, kGheed, tPlayer.pUnit, pRecord, nullptr));
    pBlock->nPlayersForRewardCount = 0;
    CHECK_FALSE(A1Q5::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));

    // SequenceFilter: not yet in the tower or in progress: true; finished (5): Tools's filter.
    D2QuestDataStrc * pTools = Quest(tPlayer.pGame, QUESTINT_ToolsOfTheTrade);
    pQuest->nStateFlag = 1;
    CHECK(A1Q5::SequenceFilter(pQuest));
    pQuest->nStateFlag = 3;
    CHECK(A1Q5::SequenceFilter(pQuest));
    pQuest->nStateFlag = 5;
    pTools->bIsNotIntroduction = 1;
    pTools->nStateFlag = 0;
    CHECK(A1Q5::SequenceFilter(pQuest));
    CHECK(pTools->nStateFlag == 1);
}

TEST_CASE("quests: A1Q5 level events move the journal through the tower") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa1TowerLevels");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTower(tPlayer);
    D2QuestDataA1Q5Strc * pBlock = pQuest->pQuestSpecificData.pA1Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);

    // ChangedLevelCallback: the Forgotten Tower (0x14) at state 0: state 2, prev 3, Step0x02 synced.
    D2QuestArgStrc tTower = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x13, 0x14);
    A1Q5::ChangedLevelCallback(pQuest, &tTower);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x02));
    // At state 3 with prev 1: prev 4, the sync (3/4) records Step0x06.
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;
    A1Q5::ChangedLevelCallback(pQuest, &tTower);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x06));
    // Otherwise unchanged.
    pQuest->nStateFlagPrev = 2;
    A1Q5::ChangedLevelCallback(pQuest, &tTower);
    CHECK(pQuest->nStateFlagPrev == 2);
    // Cellar level 5 (0x19) below state 4, prev not 2: state 3, prev 2, Step0x04.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tCellar = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x18, 0x19);
    A1Q5::ChangedLevelCallback(pQuest, &tCellar);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x04));
    // Leaving town (old level 1) at state 2 without Completed: state 3.
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 2);
    A1Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    // At state 5 the last player in the tower list leaving town makes the quest inactive.
    pQuest->nStateFlag = 5;
    AddTower(pBlock, nGuid);
    A1Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pBlock->nPlayersInTowerCount == 0);
    CHECK(pQuest->bIsActive == 0);
    // With someone still owed the reward it stays active.
    pQuest->bIsActive = 1;
    AddTower(pBlock, nGuid);
    AddReward(pBlock, 0x7777);
    A1Q5::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->bIsActive == 1);

    // CheckAndUpdateOnAreaEntry: entering (flag 1) at state 2: RewardAwaits.
    pQuest->nStateFlag = 2;
    A1Q5::CheckAndUpdateOnAreaEntry(tPlayer.pGame, tPlayer.pUnit, 1);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_RewardAwaits));
    // Leaving (flag 0) with RewardAwaits at state 2: state 3, prev 1 broadcast.
    pQuest->nStateFlagPrev = 0;
    A1Q5::CheckAndUpdateOnAreaEntry(tPlayer.pGame, tPlayer.pUnit, 0);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    // Completed players and states 4+ are ignored.
    pQuest->nStateFlag = 4;
    Unset(pRecord, QUEST_ForgottenTower, QUESTSTATE_RewardAwaits);
    A1Q5::CheckAndUpdateOnAreaEntry(tPlayer.pGame, tPlayer.pUnit, 1);
    CHECK_FALSE(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_RewardAwaits));
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed);
    A1Q5::CheckAndUpdateOnAreaEntry(tPlayer.pGame, tPlayer.pUnit, 1);
    CHECK_FALSE(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_RewardAwaits));
}

TEST_CASE("quests: A1Q5 the Countess kill credits the players in the cellar") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa1Countess");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    LevelRoom tCellar = RoomOf(tPlayer.pGame, LEVEL_TowerCellarLevel5);
    REQUIRE(tCellar.pRoom != nullptr);
    ScopedMove tMove(tPlayer, tCellar);
    REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_TowerCellarLevel5);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTower(tPlayer);
    D2QuestDataA1Q5Strc * pBlock = pQuest->pQuestSpecificData.pA1Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    ScopedNpc tCountess(tPlayer, 45);
    REQUIRE(tCountess.Get() != nullptr);
    ScopedUnit tChest(tPlayer, kChest, -3, 3);
    REQUIRE(tChest.Get() != nullptr);
    pBlock->nCountessChestGUID_0[0] = (int32_t)tChest.Guid();
    pBlock->nCountessChestCount = 1;
    pQuest->nStateFlag = 3;

    // MonsterKilledCallback: the death position, state 5, the completed flag, slots 2 and 8 unhooked,
    // the cellar player Completed and JustCompleted and in the reward list (so slot 10 is hooked and
    // the quest stays active), the game's JustCompleted, the
    // notification timer, and the chest spawner: an actor (monstats 326) and a Towerchestspawner
    // missile, so no retry event.
    D2QuestTimerStrc * pTimerBefore = tPlayer.pGame->pQuestControl->pTimer;
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tCountess.Get());
    A1Q5::MonsterKilledCallback(pQuest, &tKill);
    POINT tAt;
    D2Common::Units::GetCoords(tCountess.Get(), &tAt);
    CHECK(pBlock->ptCountessDeath.x == tAt.x);
    CHECK(pBlock->ptCountessDeath.y == tAt.y);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pBlock->bQuestCompleted);
    CHECK(pBlock->bRewardDistributed);
    CHECK(pQuest->sStateFunctions.pCallback[2] == nullptr);
    CHECK(pQuest->sStateFunctions.pCallback[8] == nullptr);
    CHECK(pQuest->sStateFunctions.pCallback[10] == A1Q5::PlayerLeavesGameCallback);
    CHECK(pQuest->bIsActive == 1);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(pBlock->nPlayersForRewardCount == 1);
    CHECK(pBlock->aPlayersForRewardGUIDs[0] == nGuid);
    CHECK(GameFlag(tPlayer.pGame, QUEST_ForgottenTower, QUESTSTATE_JustCompleted));
    REQUIRE(tPlayer.pGame->pQuestControl->pTimer != pTimerBefore);
    CHECK(tPlayer.pGame->pQuestControl->pTimer->pfUpdate == A1Q5::TimerNotifyCompletion);
    CHECK(pBlock->bDeathEffectPlayed);
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 326) == 1);
    CHECK(tSpawns.Added(UNIT_MISSILE).size() >= 1);
    // Played once: the effect does not run again.
    A1Q5::TriggerCountessDeathEffect(pQuest, tCountess.Get());
    CHECK(tSpawns.AddedOfClass(UNIT_MONSTER, 326) == 1);

    // TimerNotifyCompletion at state 5: prev 0xd, done.
    CHECK(A1Q5::TimerNotifyCompletion(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 0xd);

    // SetRewardForPlayersInTower for a player in the cellar not yet done: the participants list,
    // Completed and JustCompleted.
    for (int s = QUESTSTATE_Completed; s <= QUESTSTATE_FinishedInPreviousGame; s++) {
        Unset(pRecord, QUEST_ForgottenTower, (eD2QuestState)s);
    }
    Q::SetPlayerCountToZero(&pBlock->sQuestGUID);
    A1Q5::SetRewardForPlayersInTower(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUID, nGuid));
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted));
}

TEST_CASE("quests: A1Q5 the Countess kill locks out players elsewhere") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa1CountessAway");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTower(tPlayer);
    D2QuestDataA1Q5Strc * pBlock = pQuest->pQuestSpecificData.pA1Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ScopedNpc tCountess(tPlayer, 45);
    REQUIRE(tCountess.Get() != nullptr);
    pQuest->nStateFlag = 3;
    // In town: CannotComplete (MarkCompleteForPlayersInTower), a 0x5D with filter 0xc
    // (SetCannotCompleteInGame), nobody owed: the quest goes inactive; no chest, no effect.
    tPlayer.Drain();
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tCountess.Get());
    A1Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed));
    CHECK(pQuest->bIsActive == 0);
    CHECK(pBlock->nPlayersForRewardCount == 0);
    bool bLocked = false;
    for (const auto & a : QuestStatePackets(tPlayer.Drain(), 5)) {
        bLocked = bLocked || a[3] == 0xc;
    }
    CHECK(bLocked);
    CHECK_FALSE(pBlock->bDeathEffectPlayed);
    // A closed quest only records the death position.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 3;
    A1Q5::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 3);
    // SetRewardForPlayersInTower and MarkCompleteForPlayersInTower skip a Completed player.
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed);
    Unset(pRecord, QUEST_ForgottenTower, QUESTSTATE_CannotCompleteQuestInGame);
    A1Q5::SetRewardForPlayersInTower(tPlayer.pGame, tPlayer.pUnit, nullptr);
    A1Q5::MarkCompleteForPlayersInTower(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted));
}

TEST_CASE("quests: A1Q5 per-player helpers and the journal restore") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "qa1TowerRecord");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshTower(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    auto Clear = [&]() {
        for (int s = QUESTSTATE_Completed; s <= QUESTSTATE_FinishedInPreviousGame; s++) {
            Unset(pRecord, QUEST_ForgottenTower, (eD2QuestState)s);
        }
    };

    // SyncQuestStepToPlayer: state 2 -> Step0x02; state 3 with prev 1..4 -> Step0x03..Step0x06.
    pQuest->nStateFlag = 2;
    A1Q5::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 3;
    const eD2QuestState aSteps[4] = {QUESTSTATE_Step0x03, QUESTSTATE_Step0x04, QUESTSTATE_Step0x05, QUESTSTATE_Step0x06};
    for (int nPrev = 1; nPrev <= 4; nPrev++) {
        pQuest->nStateFlagPrev = (uint8_t)nPrev;
        A1Q5::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
        CHECK(Has(pRecord, QUEST_ForgottenTower, aSteps[nPrev - 1]));
    }
    // Completed: nothing.
    Clear();
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed);
    A1Q5::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x06));

    // NotifyQuestStateToPlayer: Completed only (not just, not locked) sends nothing; otherwise a 0x5D.
    tPlayer.Drain();
    A1Q5::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(QuestStatePackets(tPlayer.Drain(), 5).empty());
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted);
    A1Q5::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 5).empty());
    Clear();
    A1Q5::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 5).empty());

    // SetCannotCompleteInGame: CannotComplete for a player not done.
    A1Q5::SetCannotCompleteInGame(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_CannotCompleteQuestInGame));
    // SetPartyMemberRewardStates: a party member in Act I gets JustCompleted and Completed.
    A1Q5::SetPartyMemberRewardStates(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed));
    // PropagateRewardToParty: no party (0xffff), nothing more; returns 0.
    CHECK(A1Q5::PropagateRewardToParty(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    // SetCompletionForTrackedPlayers: every listed player not Completed gets JustCompleted + Completed.
    Clear();
    D2QuestGUIDStrc tList;
    Q::SetPlayerCountToZero(&tList);
    Q::AddPlayerToList(&tList, 0x7fff0000);
    Q::AddPlayerToList(&tList, nGuid);
    A1Q5::SetCompletionForTrackedPlayers(tPlayer.pGame, &tList, QUEST_ForgottenTower, 0x25);
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed));
    // TimerNotifyCompletion before state 5: no broadcast, still done.
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 2;
    CHECK(A1Q5::TimerNotifyCompletion(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 2);

    // PlayerStartedGameCallback: Step0x04 -> 3/1, Step0x06 -> 3/4, Step0x05 -> 2/3, Step0x03 -> 3/1,
    // Step0x02 -> 2/1; Completed or finished before: unchanged.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    struct Row {
        eD2QuestState eStep;
        int nState;
        int nPrev;
    };
    const Row aRows[5] = {{QUESTSTATE_Step0x04, 3, 1}, {QUESTSTATE_Step0x06, 3, 4}, {QUESTSTATE_Step0x05, 2, 3},
                          {QUESTSTATE_Step0x03, 3, 1}, {QUESTSTATE_Step0x02, 2, 1}};
    for (const Row & r : aRows) {
        Clear();
        Set(pRecord, QUEST_ForgottenTower, r.eStep);
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
        A1Q5::PlayerStartedGameCallback(pQuest, &tStart);
        CHECK(pQuest->nStateFlag == r.nState);
        CHECK(pQuest->nStateFlagPrev == r.nPrev);
    }
    Clear();
    pQuest->nStateFlag = 0;
    A1Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_Step0x02);
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_FinishedInPreviousGame);
    A1Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRecord, QUEST_ForgottenTower, QUESTSTATE_Completed);
    A1Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
}
