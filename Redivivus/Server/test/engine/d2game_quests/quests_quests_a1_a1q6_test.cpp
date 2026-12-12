// Redivivus' own code, not recovered from any Blizzard binary.
//
// Sisters to the Slaughter (A1Q6) driven through its callbacks with a player in the shared game:
// Cain's offer, the Catacombs level events, the Andariel kill and its timer, Warriv's turn-in, the
// gossip and active filter, the journal restore and the Countess chest init. Expected values are the
// branches of the 1.14d functions (Source/D2Game/Quests/A1Q6.cpp, MATCH).
#include "Redivivus/Server/test/engine/d2game_quests/quests_quests_a1_fixture.h"

#include "Source/D2Game/Quests/A1Q5.h"
#include "Source/D2Game/Quests/A1Q6.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a1;

namespace {

namespace A1Q6 = D2Game::Quests::QUESTS::A1Q6;
constexpr int16_t kAkara = 0x94;
constexpr int16_t kKashya = 0x96;
constexpr int16_t kWarriv = 0x9b;
constexpr int16_t kCain = 0x109;      // MonStats 265: cain5, Cain in the Rogue Encampment
constexpr int16_t kCharsi = 0x9a;
constexpr uint32_t kAndariel = 156;   // MonStats 156: andariel
constexpr int kChest = 387;           // objects.txt 387: chest

D2QuestDataStrc * FreshSisters(TestPlayer & tPlayer) {
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_SistersToTheSlaughter);
    D2QuestDataA1Q6Strc * pBlock = pQuest->pQuestSpecificData.pA1Q6;
    memset(pBlock, 0, sizeof(*pBlock));
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDCain);
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDAkara);
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDKashya);
    Q::SetPlayerCountToZero(&pQuest->sQuestGUID);
    pQuest->bIsNotIntroduction = 1;
    pQuest->bIsActive = 1;
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    return pQuest;
}

void ClearRecord(D2BitBufferStrc * pRecord) {
    for (int s = QUESTSTATE_Completed; s <= QUESTSTATE_FinishedInPreviousGame; s++) {
        Unset(pRecord, QUEST_SistersToTheSlaughter, (eD2QuestState)s);
    }
}

D2QuestArgStrc Talk(TestPlayer & tPlayer, D2UnitStrc * pNpc, int16_t nNpc, uint16_t nMessage) {
    D2QuestArgStrc tArg = MakeMessageArg(tPlayer.pGame, tPlayer.pUnit, nNpc, nMessage);
    tArg.pTarget = pNpc;
    return tArg;
}

}  // namespace

TEST_CASE("quests: A1Q6 Cain's offer, the town npcs' lines and Warriv's turn-in") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1Sisters");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshSisters(tPlayer);
    D2QuestDataA1Q6Strc * pBlock = pQuest->pQuestSpecificData.pA1Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    ScopedNpc tCain(tPlayer, kCain);
    ScopedNpc tWarriv(tPlayer, kWarriv);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tWarriv.Get() != nullptr);

    // Cain's message 0xa6 (he asks the player to kill Andariel): state 2, accepted, Step0x02 synced.
    D2QuestArgStrc tOffer = Talk(tPlayer, tCain.Get(), kCain, 0xa6);
    A1Q6::ScrollMessageCallback(pQuest, &tOffer);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pBlock->bQuestAccepted == 1);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x02));
    // NpcDeactivateCallback on Cain after the offer: prev 1 broadcast, accepted cleared, slot 2 off.
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A1Q6::NpcDeactivateCallback;
    D2QuestArgStrc tLeaveCain = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tCain.Get());
    A1Q6::NpcDeactivateCallback(pQuest, &tLeaveCain);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bQuestAccepted == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    // Not accepted, or another npc: nothing.
    pQuest->nStateFlagPrev = 0;
    A1Q6::NpcDeactivateCallback(pQuest, &tLeaveCain);
    pBlock->bQuestAccepted = 1;
    D2QuestArgStrc tLeaveWarriv = MakeArg(tPlayer.pGame, 2, tPlayer.pUnit, tWarriv.Get());
    A1Q6::NpcDeactivateCallback(pQuest, &tLeaveWarriv);
    CHECK(pQuest->nStateFlagPrev == 0);
    CHECK(pBlock->bQuestAccepted == 1);

    // Cain 0xb8, Akara 0xb3, Kashya 0xb5: the player leaves that npc's list (its reward line said).
    Q::AddPlayerToList(&pBlock->sQuestGUIDCain, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDAkara, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDKashya, nGuid);
    D2QuestArgStrc tCainDone = Talk(tPlayer, tCain.Get(), kCain, 0xb8);
    A1Q6::ScrollMessageCallback(pQuest, &tCainDone);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDCain, nGuid));
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDAkara, nGuid));
    D2QuestArgStrc tAkaraDone = Talk(tPlayer, tCain.Get(), kAkara, 0xb3);
    A1Q6::ScrollMessageCallback(pQuest, &tAkaraDone);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDAkara, nGuid));
    D2QuestArgStrc tKashyaWrong = Talk(tPlayer, tCain.Get(), kKashya, 0xb3);
    A1Q6::ScrollMessageCallback(pQuest, &tKashyaWrong);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDKashya, nGuid));
    D2QuestArgStrc tKashyaDone = Talk(tPlayer, tCain.Get(), kKashya, 0xb5);
    A1Q6::ScrollMessageCallback(pQuest, &tKashyaDone);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDKashya, nGuid));

    // Warriv's 0xb7 without the reward pending: only his gossip.
    pQuest->nStateFlag = 4;
    D2QuestArgStrc tWarrivTalk = Talk(tPlayer, tWarriv.Get(), kWarriv, 0xb7);
    A1Q6::ScrollMessageCallback(pQuest, &tWarrivTalk);
    CHECK(pQuest->nStateFlag == 4);
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed));
    // With RewardAwaits and JustCompleted: prev 0xd, state 5, the game's JustCompleted; RewardAwaits
    // cleared, Completed set, the player in the participants.
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted);
    A1Q6::ScrollMessageCallback(pQuest, &tWarrivTalk);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(GameFlag(tPlayer.pGame, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed));
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    // RewardAwaits alone (not just completed): Completed without the game-wide step.
    ClearRecord(pRecord);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 4;
    A1Q6::ScrollMessageCallback(pQuest, &tWarrivTalk);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed));
    // Another npc (Charsi): nothing.
    ClearRecord(pRecord);
    D2QuestArgStrc tCharsi = Talk(tPlayer, tWarriv.Get(), kCharsi, 0xb7);
    A1Q6::ScrollMessageCallback(pQuest, &tCharsi);
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed));

    // PlayerLeavesGameCallback: out of the three npc lists; out of the participants only when
    // RewardAwaits and Completed (SetRewardAndFinishFlags).
    Q::AddPlayerToList(&pBlock->sQuestGUIDCain, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDAkara, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDKashya, nGuid);
    D2QuestArgStrc tLeave = MakeArg(tPlayer.pGame, 10, tPlayer.pUnit, nullptr);
    A1Q6::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDCain, nGuid));
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDAkara, nGuid));
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDKashya, nGuid));
    CHECK(Q::HasPlayerParticipated(pQuest, nGuid));
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    A1Q6::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, nGuid));
}

TEST_CASE("quests: A1Q6 gossip and the active filter") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1SistersGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshSisters(tPlayer);
    D2QuestDataA1Q6Strc * pBlock = pQuest->pQuestSpecificData.pA1Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    ScopedNpc tCain(tPlayer, kCain);
    ScopedNpc tAkara(tPlayer, kAkara);
    ScopedNpc tKashya(tPlayer, kKashya);
    ScopedNpc tWarriv(tPlayer, kWarriv);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tAkara.Get() != nullptr);
    REQUIRE(tKashya.Get() != nullptr);
    REQUIRE(tWarriv.Get() != nullptr);
    auto G = [&](ScopedNpc & n) { return Gossip(A1Q6::NpcActivateCallback, pQuest, tPlayer, n.Get()); };

    // State 0: silent. State 1 at Cain, not done: row 0. Rows by state {-1, 0, 1, 2, 3, 4, 0}.
    CHECK(G(tCain).empty());
    pQuest->nStateFlag = 1;
    CHECK(G(tCain) == GossipStrings(pQuest, 0, kCain));
    CHECK(G(tAkara) == GossipStrings(pQuest, 0, kAkara));
    pQuest->nStateFlag = 2;
    CHECK(G(tAkara) == GossipStrings(pQuest, 1, kAkara));
    pQuest->nStateFlag = 3;
    CHECK(G(tKashya) == GossipStrings(pQuest, 2, kKashya));
    // State 4 and up only for a player who took part (JustCompleted).
    pQuest->nStateFlag = 4;
    CHECK(G(tAkara).empty());
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted);
    CHECK(G(tAkara) == GossipStrings(pQuest, 3, kAkara));
    // Completed and JustCompleted together: silent.
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    CHECK(G(tAkara).empty());
    ClearRecord(pRecord);
    // Completed without having taken part: silent.
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    pQuest->nStateFlag = 2;
    CHECK(G(tAkara).empty());
    ClearRecord(pRecord);
    // Reward pending: row 3 at Warriv (and every npc but the three), row 4 at Cain, Akara, Kashya.
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    CHECK(G(tWarriv) == GossipStrings(pQuest, 3, kWarriv));
    CHECK(G(tCain) == GossipStrings(pQuest, 4, kCain));
    CHECK(G(tKashya) == GossipStrings(pQuest, 4, kKashya));
    ClearRecord(pRecord);
    // A participant: row 4.
    Q::AddPlayerToList(&pQuest->sQuestGUID, nGuid);
    CHECK(G(tWarriv) == GossipStrings(pQuest, 4, kWarriv));
    Q::SetPlayerCountToZero(&pQuest->sQuestGUID);
    // In an npc's own list: that npc's row 3 first.
    Q::AddPlayerToList(&pBlock->sQuestGUIDCain, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDAkara, nGuid);
    Q::AddPlayerToList(&pBlock->sQuestGUIDKashya, nGuid);
    CHECK(G(tCain) == GossipStrings(pQuest, 3, kCain));
    CHECK(G(tAkara) == GossipStrings(pQuest, 3, kAkara));
    CHECK(G(tKashya) == GossipStrings(pQuest, 3, kKashya));

    // ActiveFilter: Cain, Akara and Kashya by their lists; Cain also at state 1 when not done.
    CHECK(A1Q6::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    CHECK(A1Q6::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    CHECK(A1Q6::ActiveFilter(pQuest, kKashya, tPlayer.pUnit, pRecord, nullptr));
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDCain);
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDAkara);
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDKashya);
    CHECK_FALSE(A1Q6::ActiveFilter(pQuest, kAkara, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q6::ActiveFilter(pQuest, kKashya, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 1;
    CHECK(A1Q6::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    CHECK_FALSE(A1Q6::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    // Warriv: active exactly while the reward awaits and the quest is not Completed.
    CHECK(A1Q6::ActiveFilter(pQuest, kWarriv, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    CHECK_FALSE(A1Q6::ActiveFilter(pQuest, kWarriv, tPlayer.pUnit, pRecord, nullptr));
    ClearRecord(pRecord);
    CHECK_FALSE(A1Q6::ActiveFilter(pQuest, kWarriv, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A1Q6::ActiveFilter(pQuest, kCharsi, tPlayer.pUnit, pRecord, nullptr));

    // GetQuestSpecificFlag: Andariel's kill flag on a live quest, 1 on a closed one.
    CHECK(A1Q6::GetQuestSpecificFlag(pQuest) == 0);
    pBlock->bAndarielKilled = true;
    CHECK(A1Q6::GetQuestSpecificFlag(pQuest) == 1);
    pBlock->bAndarielKilled = false;
    pQuest->bIsNotIntroduction = 0;
    CHECK(A1Q6::GetQuestSpecificFlag(pQuest) == 1);

    // SequenceFilter: a live quest at state 0 arms QuestUpdate (20 frames); always true.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 0;
    D2QuestTimerStrc * pBefore = tPlayer.pGame->pQuestControl->pTimer;
    CHECK(A1Q6::SequenceFilter(pQuest));
    REQUIRE(tPlayer.pGame->pQuestControl->pTimer != pBefore);
    CHECK(tPlayer.pGame->pQuestControl->pTimer->pfUpdate == A1Q6::QuestUpdate);
    pBefore = tPlayer.pGame->pQuestControl->pTimer;
    pQuest->nStateFlag = 1;
    CHECK(A1Q6::SequenceFilter(pQuest));
    CHECK(tPlayer.pGame->pQuestControl->pTimer == pBefore);
    // QuestUpdate: state 0 -> 1; done either way.
    pQuest->nStateFlag = 0;
    CHECK(A1Q6::QuestUpdate(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 3;
    CHECK(A1Q6::QuestUpdate(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlag == 3);
}

TEST_CASE("quests: A1Q6 level events through the Catacombs") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1SistersLevels");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshSisters(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);

    // Catacombs 1..3 (0x22..0x24) from state 0: state 3, prev 1, the sync (3/1) records Step0x03.
    D2QuestArgStrc tCat2 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x22, 0x23);
    A1Q6::ChangedLevelCallback(pQuest, &tCat2);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x03));
    // Catacombs 4 (0x25) with prev below 2: prev 2, the sync (3/2) records Step0x04.
    D2QuestArgStrc tCat4 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 0x24, 0x25);
    A1Q6::ChangedLevelCallback(pQuest, &tCat4);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x04));
    // Catacombs 4 from state 2 with prev 2: state 3 and a sync, no broadcast.
    ClearRecord(pRecord);
    pQuest->nStateFlag = 2;
    A1Q6::ChangedLevelCallback(pQuest, &tCat4);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x04));
    // Catacombs 2 from state 1 with prev set: state 3, a sync only.
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 1;
    A1Q6::ChangedLevelCallback(pQuest, &tCat2);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    // Already at state 3: no change.
    A1Q6::ChangedLevelCallback(pQuest, &tCat2);
    CHECK(pQuest->nStateFlag == 3);
    // A closed quest: the catacombs do nothing; level 1 is not left: nothing.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    A1Q6::ChangedLevelCallback(pQuest, &tCat2);
    CHECK(pQuest->nStateFlag == 0);
    pQuest->bIsNotIntroduction = 1;
    // State 4 entering Lut Gholein (0x28): state 5.
    pQuest->nStateFlag = 4;
    D2QuestArgStrc tAct2 = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 0x28);
    A1Q6::ChangedLevelCallback(pQuest, &tAct2);
    CHECK(pQuest->nStateFlag == 5);
    // Leaving town at state 2: out of the participants; state 3 and a sync for a player not done.
    ClearRecord(pRecord);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    Q::AddPlayerToList(&pQuest->sQuestGUID, nGuid);
    D2QuestArgStrc tLeave = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 1, 2);
    A1Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, nGuid));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x03));
    // A Completed or rewarded player does not move it; another state does not either.
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    A1Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearRecord(pRecord);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    A1Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    pQuest->nStateFlag = 1;
    A1Q6::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 1);
    D2QuestArgStrc tElse = MakeLevelArg(tPlayer.pGame, tPlayer.pUnit, 3, 4);
    A1Q6::ChangedLevelCallback(pQuest, &tElse);
    CHECK(pQuest->nStateFlag == 1);
}

TEST_CASE("quests: A1Q6 the Andariel kill rewards the player in Catacombs 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1Andariel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    LevelRoom tCat4 = RoomOf(tPlayer.pGame, LEVEL_CatacombsLevel4);
    REQUIRE(tCat4.pRoom != nullptr);
    ScopedMove tMove(tPlayer, tCat4);
    REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_CatacombsLevel4);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshSisters(tPlayer);
    D2QuestDataA1Q6Strc * pBlock = pQuest->pQuestSpecificData.pA1Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    const int32_t nGuid = (int32_t)UnitGetId(tPlayer.pUnit);
    ScopedNpc tAndariel(tPlayer, kAndariel);
    REQUIRE(tAndariel.Get() != nullptr);
    pQuest->nStateFlag = 3;
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A1Q6::NpcDeactivateCallback;
    pQuest->sStateFunctions.fpQuestStateHandler[8] = A1Q6::MonsterKilledCallback;

    // MonsterKilledCallback by a player not done: JustCompleted + RewardAwaits, two 'g?? ' gems from
    // gaNpcGossipData_Q37 and one from gaNpcGossipData_Q06 dropped (three ground items), the drop code
    // reset; the Catacombs 4 player in all three npc lists; nobody locked out; Andariel's GUID, the
    // counter 1, the timer, the kill flag, state 4; slot 10 hooked, slots 2 and 8 off.
    D2QuestTimerStrc * pBefore = tPlayer.pGame->pQuestControl->pTimer;
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, tAndariel.Get());
    A1Q6::MonsterKilledCallback(pQuest, &tKill);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(tSpawns.Added(UNIT_ITEM).size() == 3);
    CHECK(tAndariel.Get()->dwDropItemCode == 0);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDCain, nGuid));
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDAkara, nGuid));
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDKashya, nGuid));
    CHECK(pBlock->nAndarielGUID == (int32_t)UnitGetId(tAndariel.Get()));
    CHECK(pBlock->nDeathEventCounter == 1);
    CHECK(pBlock->bAndarielKilled);
    CHECK(pQuest->nStateFlag == 4);
    REQUIRE(tPlayer.pGame->pQuestControl->pTimer != pBefore);
    CHECK(tPlayer.pGame->pQuestControl->pTimer->pfUpdate == A1Q6::TimerSpawnPortalAndNotify);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[10] == A1Q6::PlayerLeavesGameCallback);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[8] == nullptr);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);

    // OnPlayerEnterCatacombsL4 directly for a fresh player there: the lists and the reward.
    ClearRecord(pRecord);
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDCain);
    CHECK(A1Q6::OnPlayerEnterCatacombsL4(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDCain, nGuid));
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits));
    // RegisterActIPlayerForCompletion: any Act I level counts; a rewarded player is skipped.
    Q::SetPlayerCountToZero(&pBlock->sQuestGUIDKashya);
    A1Q6::RegisterActIPlayerForCompletion(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDKashya, nGuid));
    ClearRecord(pRecord);
    A1Q6::RegisterActIPlayerForCompletion(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Q::SearchForValueInIntArray32(&pBlock->sQuestGUIDKashya, nGuid));
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted));
    // PropagateRewardToParty: a JustCompleted player without a party: nothing more; returns 0.
    CHECK(A1Q6::PropagateRewardToParty(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    // PlayCompletionSound: returns 0 whether or not the reward is pending.
    CHECK(A1Q6::PlayCompletionSound(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    ClearRecord(pRecord);
    CHECK(A1Q6::PlayCompletionSound(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);

    // TimerSpawnPortalAndNotify: counts; at 10 a town portal (objects.txt 59) beside each player in
    // Catacombs 4 (SpawnReturnPortal), not done; at 12 prev 3 broadcast, done.
    pBlock->nDeathEventCounter = 8;
    CHECK(A1Q6::TimerSpawnPortalAndNotify(tPlayer.pGame, pQuest) == 0);
    CHECK(tSpawns.AddedOfClass(UNIT_OBJECT, 59) == 0);
    CHECK(A1Q6::TimerSpawnPortalAndNotify(tPlayer.pGame, pQuest) == 0);
    CHECK(pBlock->nDeathEventCounter == 10);
    CHECK(tSpawns.AddedOfClass(UNIT_OBJECT, 59) >= 1);
    CHECK(A1Q6::TimerSpawnPortalAndNotify(tPlayer.pGame, pQuest) == 0);
    pQuest->nStateFlagPrev = 1;
    CHECK(A1Q6::TimerSpawnPortalAndNotify(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    // Prev already 0xd: no broadcast.
    pBlock->nDeathEventCounter = 11;
    pQuest->nStateFlagPrev = 0xd;
    CHECK(A1Q6::TimerSpawnPortalAndNotify(tPlayer.pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 0xd);
}

TEST_CASE("quests: A1Q6 a kill seen from town locks the player out") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1AndyTown");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    SpawnScope tSpawns(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshSisters(tPlayer);
    D2QuestDataA1Q6Strc * pBlock = pQuest->pQuestSpecificData.pA1Q6;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);
    ScopedNpc tAndariel(tPlayer, kAndariel);
    REQUIRE(tAndariel.Get() != nullptr);

    // Killed with no killing player: the town player is not in Catacombs 4 (no lists, no reward)
    // and so is locked out (SetCannotCompleteInGame), still state 4 and the timer.
    D2QuestArgStrc tKill = MakeArg(tPlayer.pGame, 8, nullptr, tAndariel.Get());
    A1Q6::MonsterKilledCallback(pQuest, &tKill);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits));
    CHECK(pBlock->sQuestGUIDCain.nPlayerCount == 0);
    CHECK(tSpawns.Added(UNIT_ITEM).empty());
    CHECK(pQuest->nStateFlag == 4);
    // SpawnReturnPortal outside Catacombs 4: nothing, 0.
    CHECK(A1Q6::SpawnReturnPortal(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(tSpawns.AddedOfClass(UNIT_OBJECT, 59) == 0);
    // SetCannotCompleteInGame skips a rewarded player.
    ClearRecord(pRecord);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    A1Q6::SetCannotCompleteInGame(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_CannotCompleteQuestInGame));
    // OnPlayerEnterCatacombsL4 in town: nothing.
    ClearRecord(pRecord);
    A1Q6::OnPlayerEnterCatacombsL4(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits));
    // A closed quest: no reward work, only the bookkeeping (state 4, no timer).
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    D2QuestTimerStrc * pBefore = tPlayer.pGame->pQuestControl->pTimer;
    A1Q6::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(tPlayer.pGame->pQuestControl->pTimer == pBefore);
}

TEST_CASE("quests: A1Q6 per-player helpers, the journal restore and the Countess chest") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "qa1SistersRecord");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = FreshSisters(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearRecord(pRecord);

    // SyncQuestStepToPlayer: state 2 -> Step0x02; 3/1 -> Step0x03; 3/other -> Step0x04.
    pQuest->nStateFlag = 2;
    A1Q6::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;
    A1Q6::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x03));
    pQuest->nStateFlagPrev = 0;
    A1Q6::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x04));
    // Other states, a rewarded or Completed player: nothing.
    ClearRecord(pRecord);
    pQuest->nStateFlag = 4;
    A1Q6::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    A1Q6::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    Unset(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    A1Q6::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x02));

    // NotifyQuestStateToPlayer: Completed only sends nothing; Completed + JustCompleted, Completed +
    // locked out, or not done: a 0x5D for quest 6.
    tPlayer.Drain();
    A1Q6::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(QuestStatePackets(tPlayer.Drain(), 6).empty());
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_CannotCompleteQuestInGame);
    A1Q6::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 6).empty());
    ClearRecord(pRecord);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_JustCompleted);
    A1Q6::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 6).empty());
    ClearRecord(pRecord);
    A1Q6::NotifyQuestStateToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(!QuestStatePackets(tPlayer.Drain(), 6).empty());

    // PlayerStartedGameCallback: Step0x04 -> 3/2, Step0x03 -> 3/1, Step0x02 -> 2/1.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    struct Row {
        eD2QuestState eStep;
        int nState;
        int nPrev;
    };
    const Row aRows[3] = {{QUESTSTATE_Step0x04, 3, 2}, {QUESTSTATE_Step0x03, 3, 1}, {QUESTSTATE_Step0x02, 2, 1}};
    for (const Row & r : aRows) {
        ClearRecord(pRecord);
        Set(pRecord, QUEST_SistersToTheSlaughter, r.eStep);
        pQuest->nStateFlag = 0;
        pQuest->nStateFlagPrev = 0;
        A1Q6::PlayerStartedGameCallback(pQuest, &tStart);
        CHECK(pQuest->nStateFlag == r.nState);
        CHECK(pQuest->nStateFlagPrev == r.nPrev);
    }
    pQuest->nStateFlag = 0;
    ClearRecord(pRecord);
    A1Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Step0x02);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_FinishedInPreviousGame);
    A1Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRecord, QUEST_SistersToTheSlaughter, QUESTSTATE_Completed);
    A1Q6::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);

    // InitFuncCountessChest (the Countess's chests, filed into the Forgotten Tower block): a chest is
    // recorded once, up to eight.
    D2QuestDataStrc * pTower = Quest(tPlayer.pGame, QUESTINT_ForgottenTower);
    D2QuestDataA1Q5Strc * pTowerBlock = pTower->pQuestSpecificData.pA1Q5;
    memset(pTowerBlock, 0, sizeof(*pTowerBlock));
    Q::SetPlayerCountToZero(&pTowerBlock->sQuestGUID);
    SpawnScope tSpawns(tPlayer.pGame);
    {
        ScopedUnit tChest(tPlayer, kChest);
        REQUIRE(tChest.Get() != nullptr);
        D2ObjectInitFnArg tInit = InitArg(tPlayer.pGame, tChest.Get());
        A1Q6::InitFuncCountessChest(&tInit);
        CHECK(pTowerBlock->nCountessChestCount == 1);
        CHECK(pTowerBlock->nCountessChestGUID_0[0] == (int32_t)tChest.Guid());
        A1Q6::InitFuncCountessChest(&tInit);
        CHECK(pTowerBlock->nCountessChestCount == 1);
        // Full (8): not recorded.
        pTowerBlock->nCountessChestCount = 8;
        for (int i = 0; i < 8; i++) {
            pTowerBlock->nCountessChestGUID_0[i] = 0x7fff0000 + i;
        }
        A1Q6::InitFuncCountessChest(&tInit);
        CHECK(pTowerBlock->nCountessChestCount == 8);
        // Rewards out but the effect not played: SpawnCountessDeathEffect plays it (the actor and
        // the Towerchestspawner missile), so no retry event is needed.
        pTowerBlock->nCountessChestCount = 0;
        pTowerBlock->bRewardDistributed = true;
        A1Q6::InitFuncCountessChest(&tInit);
        CHECK(pTowerBlock->nCountessChestCount == 1);
        CHECK(pTowerBlock->bDeathEffectPlayed);
    }
}
