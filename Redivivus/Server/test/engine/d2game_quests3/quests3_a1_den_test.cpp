// Redivivus' own code, not recovered from any Blizzard binary.
//
// Den of Evil (A1Q1) kill handler and per-player helpers: MonsterKilledCallback read against the
// Den's monster region (spawn - kill count, room count), SyncQuestStepToPlayer's step mapping and
// SetPartyMemberRewardStates' gates. Expected values from the 1.14d bodies (A1Q1.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"

#include "Source/D2Game/Monster/D2MonsterRegionStrc.h"
#include "Source/D2Game/Quests/A1Q1.h"

using namespace quests3;

namespace {

namespace A1Q1 = D2Game::Quests::QUESTS::A1Q1;

// Saves the three region counters the cases rewrite.
struct RegionSave {
    D2MonsterRegionStrc * p;
    int nRooms, nSpawn, nKill;
    explicit RegionSave(D2MonsterRegionStrc * pRegion) : p(pRegion), nRooms(pRegion->nRoomsCount), nSpawn(pRegion->dwMonSpawnCount), nKill(pRegion->dwMonKillCount) {}
    ~RegionSave() {
        p->nRoomsCount = nRooms;
        p->dwMonSpawnCount = nSpawn;
        p->dwMonKillCount = nKill;
    }
    void Set(int nRoomsCount, int nSpawnCount, int nKillCount) {
        p->nRoomsCount = nRoomsCount;
        p->dwMonSpawnCount = nSpawnCount;
        p->dwMonKillCount = nKillCount;
    }
};

bool Listed(const D2QuestGUIDStrc & t, uint32_t nGuid) {
    for (int i = 0; i < t.nPlayerCount && i < 32; i++) {
        if ((uint32_t)t.aPlayerGUID[i] == nGuid) {
            return true;
        }
    }
    return false;
}

void ClearDen(D2BitBufferStrc * p) {
    for (int s = 0; s < 16; s++) {
        Unset(p, QUEST_DenOfEvil, (eD2QuestState)s);
    }
}

}  // namespace

TEST_CASE("quests: A1Q1 the last Den kill completes the quest for the killer and the game") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a1DenLast");
    REQUIRE(tPlayer.Ok());
    D2MonsterRegionStrc * pRegion = EngineTest::MonsterRegion(tPlayer.pGame, LEVEL_DenOfEvil);
    REQUIRE(pRegion);  // the callback halts without it (a1q1.cpp line 0x1e4)
    QuestScope tScope(tPlayer.pGame);
    RegionSave tRegion(pRegion);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    REQUIRE(pQuest);
    D2QuestDataA1Q1Strc * pData = pQuest->pQuestSpecificData.pA1Q1;
    pQuest->bIsNotIntroduction = 1;
    pData->sQuestGUID.nPlayerCount = 0;
    pData->bQuestCompleted = 0;
    pData->bNotifiedCompletion = 0;
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A1Q1::NpcDeactivateCallback;
    pQuest->sStateFunctions.fpQuestStateHandler[8] = A1Q1::MonsterKilledCallback;
    ClearDen(Record(tPlayer));
    Unset(tPlayer.pGame->pQuestControl->pQuestFlags, QUEST_DenOfEvil, QUESTSTATE_JustCompleted);
    // every room counted (populated <= nRoomsCount) and kill == spawn
    tRegion.Set(10000, 30, 30);

    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 8, tPlayer.pUnit, nullptr);
    A1Q1::MonsterKilledCallback(pQuest, &tArg);
    CHECK(pData->nDenMonstersLeftToKillCount == 0);
    CHECK(Listed(pData->sQuestGUID, tPlayer.pUnit->nUnitGUID));
    CHECK(pData->bQuestCompleted == 1);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[8] == nullptr);
    CHECK(GameFlag(tPlayer.pGame, QUEST_DenOfEvil, QUESTSTATE_JustCompleted));
    // SetSuccessFinishStates: the listed killer gets JustCompleted + RewardAwaits
    CHECK(Has(Record(tPlayer), QUEST_DenOfEvil, QUESTSTATE_JustCompleted));
    CHECK(Has(Record(tPlayer), QUEST_DenOfEvil, QUESTSTATE_RewardAwaits));
    // the completion timer is armed once
    CHECK(pData->bNotifiedCompletion == 1);
    CHECK(tPlayer.pGame->pQuestControl->pTimer != nullptr);
    ClearDen(Record(tPlayer));
}

TEST_CASE("quests: A1Q1 five or fewer Den monsters left flags the journal with 0x20 and state 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a1DenFew");
    REQUIRE(tPlayer.Ok());
    D2MonsterRegionStrc * pRegion = EngineTest::MonsterRegion(tPlayer.pGame, LEVEL_DenOfEvil);
    REQUIRE(pRegion);
    QuestScope tScope(tPlayer.pGame);
    RegionSave tRegion(pRegion);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2QuestDataA1Q1Strc * pData = pQuest->pQuestSpecificData.pA1Q1;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 3;
    pQuest->nQuestPacketFlags = 0;
    pData->bQuestCompleted = 0;
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A1Q1::NpcDeactivateCallback;
    tRegion.Set(10000, 30, 25);  // 5 left: the "<= 5" arm

    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 8, nullptr, nullptr);
    A1Q1::MonsterKilledCallback(pQuest, &tArg);
    CHECK(pData->nDenMonstersLeftToKillCount == 5);
    CHECK(pData->bQuestCompleted == 0);
    CHECK(pQuest->nQuestPacketFlags == 0x20);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
}

TEST_CASE("quests: A1Q1 with rooms still unpopulated a kill only rebroadcasts when the journal shows 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a1DenMany");
    REQUIRE(tPlayer.Ok());
    D2MonsterRegionStrc * pRegion = EngineTest::MonsterRegion(tPlayer.pGame, LEVEL_DenOfEvil);
    REQUIRE(pRegion);
    QuestScope tScope(tPlayer.pGame);
    RegionSave tRegion(pRegion);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2QuestDataA1Q1Strc * pData = pQuest->pQuestSpecificData.pA1Q1;
    pQuest->bIsNotIntroduction = 1;
    pData->bQuestCompleted = 0;
    // nRoomsCount -1: populated rooms (>= 0) exceed it, so neither the finish nor the "<= 5" arm runs,
    // even with kill == spawn
    tRegion.Set(-1, 10, 10);
    pQuest->nStateFlagPrev = 2;
    pQuest->nQuestPacketFlags = 0;
    D2QuestArgStrc tArg = MakeArg(tPlayer.pGame, 8, nullptr, nullptr);
    A1Q1::MonsterKilledCallback(pQuest, &tArg);
    CHECK(pData->bQuestCompleted == 0);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nQuestPacketFlags == 0);

    // journal at 4 and more than five left: 0x20 and state 4 again
    tRegion.Set(10000, 40, 10);
    pQuest->nStateFlagPrev = 4;
    A1Q1::MonsterKilledCallback(pQuest, &tArg);
    CHECK(pData->nDenMonstersLeftToKillCount == 30);
    CHECK(pQuest->nQuestPacketFlags == 0x20);
    CHECK(pQuest->nStateFlagPrev == 4);

    // a closed quest (bIsNotIntroduction 0) ignores the event
    pQuest->bIsNotIntroduction = 0;
    pData->nDenMonstersLeftToKillCount = 77;
    A1Q1::MonsterKilledCallback(pQuest, &tArg);
    CHECK(pData->nDenMonstersLeftToKillCount == 77);
}

TEST_CASE("quests: A1Q1 SyncQuestStepToPlayer maps the quest state to journal steps") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a1DenSync");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Quest(tPlayer.pGame, QUESTINT_DenOfEvil);
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearDen(pRec);

    pQuest->nStateFlag = 3;
    pQuest->nStateFlagPrev = 1;  // 3 with prev 1: Step0x03
    CHECK(A1Q1::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_Step0x03));
    pQuest->nStateFlagPrev = 4;  // 3 otherwise: Step0x04
    A1Q1::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_Step0x04));
    ClearDen(pRec);
    pQuest->nStateFlag = 1;  // neither 2 nor 3: no step
    A1Q1::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_Step0x02));
    CHECK_FALSE(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_Step0x04));
    // Completed or RewardAwaits: nothing written
    pQuest->nStateFlag = 2;
    Set(pRec, QUEST_DenOfEvil, QUESTSTATE_Completed);
    A1Q1::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_Step0x02));
    Unset(pRec, QUEST_DenOfEvil, QUESTSTATE_Completed);
    Set(pRec, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits);
    A1Q1::SyncQuestStepToPlayer(tPlayer.pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_Step0x02));
    ClearDen(pRec);
}

TEST_CASE("quests: A1Q1 a party member in Act I shares the Den credit unless already done") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a1DenParty");
    REQUIRE(tPlayer.Ok());
    D2BitBufferStrc * pRec = Record(tPlayer);
    ClearDen(pRec);
    // the Rogue Encampment is an Act I level: JustCompleted + RewardAwaits
    A1Q1::SetPartyMemberRewardStates(tPlayer.pGame, tPlayer.pUnit, tPlayer.pGame);
    CHECK(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_JustCompleted));
    CHECK(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits));
    // RewardAwaits already set: JustCompleted stays cleared
    Unset(pRec, QUEST_DenOfEvil, QUESTSTATE_JustCompleted);
    A1Q1::SetPartyMemberRewardStates(tPlayer.pGame, tPlayer.pUnit, tPlayer.pGame);
    CHECK_FALSE(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_JustCompleted));
    ClearDen(pRec);
    Set(pRec, QUEST_DenOfEvil, QUESTSTATE_Completed);
    A1Q1::SetPartyMemberRewardStates(tPlayer.pGame, tPlayer.pUnit, tPlayer.pGame);
    CHECK_FALSE(Has(pRec, QUEST_DenOfEvil, QUESTSTATE_RewardAwaits));
    ClearDen(pRec);
}
