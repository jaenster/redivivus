// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q2 Rescue on Mount Arreat (Source/D2Game/Quests/A5Q2.cpp): Qual-Kehk's lines and reward, the
// caged prisoners, the barricades and their escape portals, with players standing in Harrogath.
// Expected values are the branches of the 1.14d functions, the gossip table
// (D2Game.cpp A5Q2::aNpcGossipData) and the reward codes in ScrollMessageCallback (r07, r08, r09).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Quests/A5Q2.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Game/Event.h"

using namespace d2game_quests_a4;
using D2GamePlayersQuestTest::GossipStrings;
using D2GamePlayersQuestTest::MakeArg;
using D2GamePlayersQuestTest::Quest;
using D2GamePlayersQuestTest::QuestScope;

namespace {

namespace A5Q2 = D2Game::Quests::QUESTS::A5Q2;
namespace Event = D2Game::GAME::Event;
constexpr int16_t kQualKehk = 0x203;  // MonStats row 515
constexpr int16_t kLarzuk = 0x1ff;    // MonStats row 511
constexpr int kPrisoner = 0x216;      // MonStats row 534 (MonsterUnitPOW, act5pow)
constexpr int kBarricade = 0x1b2;     // MonStats row 434, the class the callbacks treat as a barricade
constexpr int kEscapePortal = 0xbd;   // objects.txt 189, the portal OnBarricadeDestroyed opens
const uint32_t kRunes[3] = {0x20373072, 0x20383072, 0x20393072};  // r07 r08 r09

void ClearRescue(D2BitBufferStrc * pRecord) {
    for (int e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_RescueOnMountArreat, (eD2QuestState)e);
    }
}

int CarriedRunes(::SGAMEDATA * pGame, D2UnitStrc * pPlayer) {
    int n = 0;
    for (uint32_t c : kRunes) {
        n += D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, pPlayer, c) ? 1 : 0;
    }
    return n;
}

void DropRunes(::SGAMEDATA * pGame, D2UnitStrc * pPlayer) {
    for (uint32_t c : kRunes) {
        Q::RemoveQuestItemFromPlayer(pGame, pPlayer, c);
    }
}

}  // namespace

TEST_CASE("quests: A5Q2 InitData wires the Rescue on Mount Arreat slot") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    D2QuestDataStrc tQuest;
    memset(&tQuest, 0, sizeof(tQuest));
    tQuest.pGame = pGame;
    tQuest.nStateFlag = 2;
    A5Q2::InitData(&tQuest);
    CHECK(tQuest.bIsActive == 1);
    CHECK(tQuest.nStateFlag == 0);
    CHECK(tQuest.nQuestIdReal == QUEST_RescueOnMountArreat);
    CHECK(tQuest.nInitNo == 4);
    CHECK(tQuest.fpStatusFilter == nullptr);
    CHECK(tQuest.fpActiveFilter == A5Q2::ActiveFilter);
    CHECK(tQuest.fpSequenceFilter == A5Q2::SequenceFilter);
    // Printed QUEST_SpokeToMalachai (33) is consumed as the internal slot 33, Prison of Ice.
    CHECK((int)tQuest.nSequenceQuestId == (int)QUESTINT_PrisonOfIce);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0xe] == A5Q2::PlayerJoinedGameCallback);
    REQUIRE(tQuest.pQuestSpecificData.pA5Q2 != nullptr);
    CHECK(tQuest.pQuestSpecificData.pA5Q2->sQuestGUID.nPlayerCount == 0);
    CHECK(tQuest.pQuestSpecificData.pA5Q2->nWussieMonsterCount == 0);
    CHECK(GossipStrings(&tQuest, 0, kQualKehk) == std::vector<int>{0x4e80});
    CHECK(GossipStrings(&tQuest, 5, kQualKehk) == std::vector<int>{0x4e88});
}

TEST_CASE("quests: A5Q2 Qual-Kehk accepts the quest and pays one to three runes by the survivors") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 4, "qa4ReMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2QuestDataA5Q2Strc * pBlock = pQuest->pQuestSpecificData.pA5Q2;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pQual = SpawnNear(pGame, tPlayer.pUnit, kQualKehk);
    REQUIRE(pQual != nullptr);
    ClearRescue(pRecord);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    pQuest->sQuestGUID.nPlayerCount = 0;
    DropRunes(pGame, tPlayer.pUnit);
    tPlayer.Drain();

    // Another npc: ignored. 0x4e80: latch, state 2, UpdateQuestStep writes Step0x02, gossip packet.
    D2QuestArgStrc tOther = Message(pGame, tPlayer.pUnit, pQual, kLarzuk, 0x4e80);
    A5Q2::ScrollMessageCallback(pQuest, &tOther);
    CHECK(pBlock->bQualKehkActivated == 0);
    D2QuestArgStrc tAccept = Message(pGame, tPlayer.pUnit, pQual, kQualKehk, 0x4e80);
    A5Q2::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pBlock->bQualKehkActivated == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x02));
    CHECK(Contains(tPlayer.Drain(), TalkPacket(pQual)));

    // NpcDeactivateCallback: another target, or five prisoners lost -> nothing; else journal 1, the
    // latch cleared and slot 2 unhooked.
    D2QuestArgStrc tSelf = MakeArg(pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A5Q2::NpcDeactivateCallback(pQuest, &tSelf);
    D2QuestArgStrc tClose = MakeArg(pGame, 2, tPlayer.pUnit, pQual);
    pBlock->nPrisonersKilledByMonsters = 5;
    A5Q2::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pBlock->bQualKehkActivated == 1);
    pBlock->nPrisonersKilledByMonsters = 0;
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A5Q2::NpcDeactivateCallback;
    A5Q2::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bQualKehkActivated == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);

    // 0x4e8e without RewardAwaits: only the gossip packet; another message: nothing.
    D2QuestArgStrc tReward = Message(pGame, tPlayer.pUnit, pQual, kQualKehk, 0x4e8e);
    A5Q2::ScrollMessageCallback(pQuest, &tReward);
    CHECK(CarriedRunes(pGame, tPlayer.pUnit) == 0);
    D2QuestArgStrc tNoise = Message(pGame, tPlayer.pUnit, pQual, kQualKehk, 0x4e81);
    A5Q2::ScrollMessageCallback(pQuest, &tNoise);
    CHECK(CarriedRunes(pGame, tPlayer.pUnit) == 0);

    // RewardAwaits + JustCompleted, all fifteen saved (no Step0x06/07): state 5, journal 0xd, slot 2
    // unhooked, r07 r08 r09 in the inventory, Completed, the steps cleared, listed, 0x5d alert 2.
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x05);
    pQuest->nStateFlag = 3;
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A5Q2::NpcDeactivateCallback;
    tPlayer.Drain();
    A5Q2::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    CHECK(CarriedRunes(pGame, tPlayer.pUnit) == 3);
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x05));
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x20, 0x02}));
    DropRunes(pGame, tPlayer.pUnit);
    // Step0x06 (fourteen saved): two runes, r07 and r08.
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x06);
    A5Q2::ScrollMessageCallback(pQuest, &tReward);
    CHECK(CarriedRunes(pGame, tPlayer.pUnit) == 2);
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kRunes[2]) == nullptr);
    DropRunes(pGame, tPlayer.pUnit);
    // Step0x07 (fewer): one rune, r07.
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x07);
    A5Q2::ScrollMessageCallback(pQuest, &tReward);
    CHECK(CarriedRunes(pGame, tPlayer.pUnit) == 1);
    CHECK(D2Game::ITEMS::Items::Drop::HasQuestItem(pGame, tPlayer.pUnit, kRunes[0]) != nullptr);
    DropRunes(pGame, tPlayer.pUnit);

    // PlayerLeavesGameCallback drops the player from both lists.
    Q::AddPlayerToList(&pBlock->sQuestGUID, UnitGetId(tPlayer.pUnit));
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A5Q2::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(pBlock->sQuestGUID.nPlayerCount == 0);
}

TEST_CASE("quests: A5Q2 gossip and the active filter for Qual-Kehk and the prisoners") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "qa4ReGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pQual = SpawnNear(pGame, tPlayer.pUnit, kQualKehk);
    D2UnitStrc * pLarzuk = SpawnNear(pGame, tPlayer.pUnit, kLarzuk, -3, 3);
    REQUIRE(pQual != nullptr);
    REQUIRE(pLarzuk != nullptr);
    ClearRescue(pRecord);
    pQuest->sQuestGUID.nPlayerCount = 0;
    pQuest->bIsNotIntroduction = 1;
    auto Says = [&](D2UnitStrc * pNpc) { return Gossip(A5Q2::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pNpc); };

    // gdwQuestCallbackAddressQ32 {-1,0,1,2,3,4,...}: state 0 silent; 1 -> row 0; 2 -> row 1; 3 -> row 2,
    // or row 5 for Qual-Kehk once Step0x04 (a barricade broken) is set.
    pQuest->nStateFlag = 0;
    CHECK(Says(pQual).empty());
    pQuest->nStateFlag = 1;
    CHECK(Says(pQual) == std::vector<int>{0x4e80});
    pQuest->nStateFlag = 2;
    CHECK(Says(pQual) == std::vector<int>{0x4e81});
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e84});
    pQuest->nStateFlag = 3;
    CHECK(Says(pQual) == std::vector<int>{0x4e87});
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e8b});
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x04);
    CHECK(Says(pQual) == std::vector<int>{0x4e88});
    // Only Qual-Kehk switches to row 5; Larzuk keeps row 2.
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e8b});
    Unset(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x04);
    // State 4 and 5 need JustCompleted (rows 3 and 4, 0x4e8e).
    pQuest->nStateFlag = 4;
    CHECK(Says(pQual).empty());
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted);
    CHECK(Says(pQual) == std::vector<int>{0x4e8e});
    pQuest->nStateFlag = 5;
    CHECK(Says(pQual) == std::vector<int>{0x4e8e});
    // Not introduced or Completed: silent.
    pQuest->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Says(pQual).empty());
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Completed);
    CHECK(Says(pQual).empty());
    // A participant: row 4; RewardAwaits: row 3.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Says(pQual) == std::vector<int>{0x4e8e});
    pQuest->sQuestGUID.nPlayerCount = 0;
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    CHECK(Says(pQual) == std::vector<int>{0x4e8e});

    // ActiveFilter: Qual-Kehk at state 1 while not done, or with the reward pending; a prisoner while
    // the quest is not done.
    ClearRescue(pRecord);
    pQuest->nStateFlag = 1;
    CHECK(A5Q2::ActiveFilter(pQuest, kQualKehk, tPlayer.pUnit, pRecord, nullptr));
    CHECK(A5Q2::ActiveFilter(pQuest, kPrisoner, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A5Q2::ActiveFilter(pQuest, kLarzuk, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A5Q2::ActiveFilter(pQuest, kQualKehk, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    CHECK(A5Q2::ActiveFilter(pQuest, kQualKehk, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A5Q2::ActiveFilter(pQuest, kPrisoner, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 1;
    CHECK_FALSE(A5Q2::ActiveFilter(pQuest, kQualKehk, tPlayer.pUnit, pRecord, nullptr));
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Completed);
    CHECK_FALSE(A5Q2::ActiveFilter(pQuest, kQualKehk, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A5Q2::ActiveFilter(pQuest, kPrisoner, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A5Q2 levels, the sequence filter and the join and rejoin restore") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 2, "qa4ReLevel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2QuestDataA5Q2Strc * pBlock = pQuest->pQuestSpecificData.pA5Q2;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearRescue(pRecord);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;

    // Entering 111 or 112 at state 1/2: state 3 and journal 0 -> 1 (slot 2 unhooked); Step0x03.
    const int aLevels[2] = {0x6f, 0x70};
    for (int nLevel : aLevels) {
        ClearRescue(pRecord);
        pQuest->nStateFlag = 2;
        pQuest->nStateFlagPrev = 0;
        pQuest->sStateFunctions.fpQuestStateHandler[2] = A5Q2::NpcDeactivateCallback;
        D2QuestArgStrc t = Level(pGame, tPlayer.pUnit, 0x6e, nLevel);
        A5Q2::ChangedLevelCallback(pQuest, &t);
        CHECK(pQuest->nStateFlag == 3);
        CHECK(pQuest->nStateFlagPrev == 1);
        CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
        CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x03));
    }
    D2QuestArgStrc tHighlands = Level(pGame, tPlayer.pUnit, 0x6e, 0x6f);
    // Journal set and state advanced: the sync runs; journal set and nothing advanced: returns.
    ClearRescue(pRecord);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 2;
    A5Q2::ChangedLevelCallback(pQuest, &tHighlands);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x03));
    ClearRescue(pRecord);
    A5Q2::ChangedLevelCallback(pQuest, &tHighlands);
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x03));
    // Five lost, or not introduced: nothing.
    pQuest->nStateFlag = 1;
    pBlock->nPrisonersKilledByMonsters = 5;
    A5Q2::ChangedLevelCallback(pQuest, &tHighlands);
    CHECK(pQuest->nStateFlag == 1);
    pBlock->nPrisonersKilledByMonsters = 0;
    pQuest->bIsNotIntroduction = 0;
    A5Q2::ChangedLevelCallback(pQuest, &tHighlands);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->bIsNotIntroduction = 1;

    // Leaving Harrogath (109) at state 2: state 3, Step0x03, journal 0 -> 1.
    ClearRescue(pRecord);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tLeave = Level(pGame, tPlayer.pUnit, 0x6d, 0x6e);
    A5Q2::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x03));
    // Journal set: no broadcast.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 2;
    A5Q2::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    // RewardAwaits / Completed / another state: nothing.
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    A5Q2::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Completed);
    A5Q2::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearRescue(pRecord);
    pQuest->nStateFlag = 1;
    A5Q2::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 1);
    // UpdateQuestStep: state 1 writes nothing; Completed / RewardAwaits skip.
    CHECK(A5Q2::UpdateQuestStep(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    A5Q2::UpdateQuestStep(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x02));
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Completed);
    A5Q2::UpdateQuestStep(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x02));

    // SequenceFilter: live at 0 -> 1 and true; at 5 or not introduced it chains to Prison of Ice.
    pQuest->nStateFlag = 0;
    CHECK(A5Q2::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 3;
    CHECK(A5Q2::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 3);
    pQuest->nStateFlag = 5;
    A5Q2::SequenceFilter(pQuest);
    CHECK(pQuest->nStateFlag == 5);

    // PlayerJoinedGameCallback clears Step0x04; PlayerStartedGameCallback too, then restores
    // Step0x03 -> 3/1 and Step0x02 -> 2/1; done, earlier, or pending -> untouched.
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x04);
    D2QuestArgStrc tJoin = MakeArg(pGame, 0xe, tPlayer.pUnit, nullptr);
    A5Q2::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x04));
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x04);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x03);
    A5Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x04));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x02);
    A5Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    const eD2QuestState aDone[3] = {QUESTSTATE_Completed, QUESTSTATE_FinishedInPreviousGame, QUESTSTATE_RewardAwaits};
    for (eD2QuestState e : aDone) {
        ClearRescue(pRecord);
        Set(pRecord, QUEST_RescueOnMountArreat, e);
        Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x03);
        pQuest->nStateFlag = 0;
        A5Q2::PlayerStartedGameCallback(pQuest, &tStart);
        CHECK(pQuest->nStateFlag == 0);
    }
    ClearRescue(pRecord);
    A5Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
}

TEST_CASE("quests: A5Q2 a cage spawns five prisoners per barricade group") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 3, "qa4ReCage");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2QuestDataA5Q2Strc * pBlock = pQuest->pQuestSpecificData.pA5Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    POINT tAt;
    D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    tInit.nX = tAt.x + 5;
    tInit.nY = tAt.y + 5;

    // Not introduced: nothing at all.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 0;
    A5Q2::InitFuncCagedWussie(&tInit);
    CHECK(pQuest->nStateFlag == 0);
    CHECK(A5Q2::SpawnBarricadePrisoners(pQuest, &tInit, 0) == 0);
    CHECK(A5Q2::SpawnBarricadePrisoners(nullptr, &tInit, 0) == 0);
    // Introduced: state 2, journal 1, the first group at this cage with five prisoners (class 534,
    // resurrect+init flags), its GUIDs in group 0.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 0;
    A5Q2::InitFuncCagedWussie(&tInit);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->aBarricadePos[0].x == tInit.nX);
    CHECK(pBlock->aBarricadePos[0].y == tInit.nY);
    CHECK(pBlock->abGroupAllFreed[0] == 1);
    const std::vector<D2UnitStrc *> aPrisoners = tUnits.AddedOfClass(UNIT_MONSTER, kPrisoner);
    CHECK(pBlock->nTotalPrisonersToFree == (int)aPrisoners.size());
    REQUIRE(aPrisoners.size() == 5);
    for (D2UnitStrc * p : aPrisoners) {
        CHECK(A5Q2::FindBarricadeGroup(pQuest, p) == 0);
        CHECK((p->eUnitFlags & UNITFLAG_ISINIT) == UNITFLAG_ISINIT);
    }
    // The same cage again: group 1 sees the position taken and stops.
    A5Q2::InitFuncCagedWussie(&tInit);
    CHECK(pBlock->abGroupAllFreed[1] == 0);
    CHECK(tUnits.AddedOfClass(UNIT_MONSTER, kPrisoner).size() == 5);
    // GetRemainingPrisonersCount: two groups unseen (10) plus the five still caged.
    CHECK(A5Q2::GetRemainingPrisonersCount(pQuest) == 15);
    pBlock->nPrisonersFreed = 5;
    CHECK(A5Q2::GetRemainingPrisonersCount(pQuest) == 10);
    pBlock->abGroupAllFreed[1] = 1;
    pBlock->abGroupAllFreed[2] = 1;
    pBlock->nPrisonersKilledByMonsters = 3;
    CHECK(A5Q2::GetRemainingPrisonersCount(pQuest) == 0);
    // All three groups taken: a further cage does nothing.
    const int nTotal = pBlock->nTotalPrisonersToFree;
    tInit.nX += 10;
    A5Q2::InitFuncCagedWussie(&tInit);
    CHECK(pBlock->nTotalPrisonersToFree == nTotal);
    // Five lost: no journal broadcast.
    pBlock->nPrisonersKilledByMonsters = 5;
    pQuest->nStateFlagPrev = 0;
    A5Q2::InitFuncCagedWussie(&tInit);
    CHECK(pQuest->nStateFlagPrev == 0);
}

TEST_CASE("quests: A5Q2 kills count the guards, the losses and the freed prisoners") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 3, "qa4ReKills");
    REQUIRE(tPlayer.Ok());
    D2GamePlayersTest::TestPlayer tAway(0, "qa4ReAway");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2QuestDataA5Q2Strc * pBlock = pQuest->pQuestSpecificData.pA5Q2;
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearRescue(pAway);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;

    // The barricade (class 434) with two live prisoners beside it.
    D2UnitStrc * pBarricade = SpawnNear(pGame, tPlayer.pUnit, kBarricade);
    REQUIRE(pBarricade != nullptr);
    D2UnitStrc * pP1 = SpawnNear(pGame, pBarricade, kPrisoner, 2, 0);
    D2UnitStrc * pP2 = SpawnNear(pGame, pBarricade, kPrisoner, 0, 2);
    REQUIRE(pP1 != nullptr);
    REQUIRE(pP2 != nullptr);

    // Not introduced: nothing.
    D2QuestArgStrc tBreak = MakeArg(pGame, 8, tPlayer.pUnit, pBarricade);
    pQuest->bIsNotIntroduction = 0;
    A5Q2::MonsterKilledCallback(pQuest, &tBreak);
    CHECK(pBlock->nPrisonersFreed == 0);
    pQuest->bIsNotIntroduction = 1;
    // Breaking the barricade frees every live prisoner within 15 and records their GUIDs.
    A5Q2::MonsterKilledCallback(pQuest, &tBreak);
    CHECK(pBlock->nPrisonersFreed >= 2);
    CHECK((int)pBlock->nWussieMonsterCount == (int)pBlock->nPrisonersFreed);
    bool bP1 = false;
    for (int i = 0; i < pBlock->nWussieMonsterCount; i++) {
        bP1 = bP1 || pBlock->anWussieMonsterGUIDs[i] == (int)UnitGetId(pP1);
    }
    CHECK(bP1);
    D2Common::DUNGEON::Dungeon::ToggleHasPortalFlagRoom(D2Common::Units::UnitGetRoom(pBarricade), 1);

    // A freed prisoner's death counts toward its group (group 1 here) and marks it at 5.
    pBlock->anBarricadeGUIDs[5] = (int)UnitGetId(pP1);
    D2QuestArgStrc tFreed = MakeArg(pGame, 8, tPlayer.pUnit, pP1);
    for (int i = 0; i < 5; i++) {
        A5Q2::MonsterKilledCallback(pQuest, &tFreed);
    }
    CHECK(pBlock->anWussieKillCount[1] == 5);
    CHECK(pBlock->abGroupWussiesKilled[1] == 1);
    CHECK(pBlock->nPrisonersKilledByMonsters == 0);
    // CheckWussieBarricade: a group with kills -> 1; an unknown unit -> 0.
    CHECK(A5Q2::CheckWussieBarricade(pGame, pP1) == 1);
    CHECK(A5Q2::CheckWussieBarricade(pGame, tPlayer.pUnit) == 0);
    // IncrementWussieKillCount: group 2 counts up to 5; an unknown unit does nothing.
    pBlock->anBarricadeGUIDs[10] = (int)UnitGetId(pP2);
    for (int i = 0; i < 5; i++) {
        A5Q2::IncrementWussieKillCount(pGame, 0, pP2);
    }
    CHECK(pBlock->anWussieKillCount[2] == 5);
    CHECK(pBlock->abGroupWussiesKilled[2] == 1);
    A5Q2::IncrementWussieKillCount(pGame, 0, tPlayer.pUnit);
    CHECK(A5Q2::FindBarricadeGroup(pQuest, tPlayer.pUnit) == -1);

    // Any other death is a prisoner lost; the fifth broadcasts journal 12, drops the latch and locks
    // out every player not done (the Act I player gets 0x5d status 0xc).
    D2UnitStrc * pOther = SpawnNear(pGame, tPlayer.pUnit, kLarzuk, -3, 3);
    REQUIRE(pOther != nullptr);
    D2QuestArgStrc tLost = MakeArg(pGame, 8, tPlayer.pUnit, pOther);
    pBlock->bQualKehkActivated = 1;
    pQuest->nStateFlagPrev = 1;
    tAway.Drain();
    for (int i = 0; i < 4; i++) {
        A5Q2::MonsterKilledCallback(pQuest, &tLost);
    }
    CHECK(pBlock->nPrisonersKilledByMonsters == 4);
    CHECK(pQuest->nStateFlagPrev == 1);
    A5Q2::MonsterKilledCallback(pQuest, &tLost);
    CHECK(pBlock->nPrisonersKilledByMonsters == 5);
    CHECK(pQuest->nStateFlagPrev == 12);
    CHECK(pBlock->bQualKehkActivated == 0);
    CHECK(Has(pAway, QUEST_RescueOnMountArreat, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Contains(tAway.Drain(), {0x5d, 0x20, 0x00, 0x0c}));
    // OnWussieAllPrisonersFreed: with five lost nothing; otherwise journal 5 once.
    A5Q2::OnWussieAllPrisonersFreed(pGame, nullptr, nullptr);
    CHECK(pQuest->nStateFlagPrev == 12);
    pBlock->nPrisonersKilledByMonsters = 0;
    A5Q2::OnWussieAllPrisonersFreed(pGame, nullptr, nullptr);
    CHECK(pQuest->nStateFlagPrev == 5);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlagPrev = 1;
    A5Q2::OnWussieAllPrisonersFreed(pGame, nullptr, nullptr);
    CHECK(pQuest->nStateFlagPrev == 1);
}

TEST_CASE("quests: A5Q2 a broken barricade opens the escape portal and grades the rescue") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 3, "qa4RePortal");
    REQUIRE(tPlayer.Ok());
    ActPlayer tMate(4, 2, "qa4ReMate2");
    REQUIRE(tMate.Ok());
    D2GamePlayersTest::TestPlayer tAway(0, "qa4ReFar");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2QuestDataA5Q2Strc * pBlock = pQuest->pQuestSpecificData.pA5Q2;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2BitBufferStrc * pMate = tMate.Record();
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearRescue(pRecord);
    ClearRescue(pMate);
    ClearRescue(pAway);
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;

    // A dead barricade (class 434 in mode Dead) that belongs to group 0.
    D2UnitStrc * pBarricade = SpawnNear(pGame, tPlayer.pUnit, kBarricade);
    REQUIRE(pBarricade != nullptr);
    pBlock->anBarricadeGUIDs[0] = (int)UnitGetId(pBarricade);
    D2Common::Units::GetCoords(pBarricade, &pBlock->aBarricadePos[0]);

    // Not a group member, or the group already done: nothing.
    A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, tPlayer.pUnit);
    pBlock->abBarricadeGroupComplete[0] = 1;
    A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, pBarricade);
    CHECK(tUnits.AddedOfClass(UNIT_OBJECT, kEscapePortal).empty());
    pBlock->abBarricadeGroupComplete[0] = 0;
    // The barricade still standing (not Dead): no portal.
    A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, pBarricade);
    CHECK(pBlock->abBarricadeGroupComplete[0] == 0);
    D2Common::Units::ChangeAnimMode(pBarricade, 12);

    // Dead, other groups still out: the group done, portal 189 two tiles east of the barricade with
    // its event 25 frames on, Step0x04 for the player, journal 2, the latch dropped.
    pBlock->bQualKehkActivated = 1;
    pBlock->nTotalPrisonersToFree = 15;
    A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, pBarricade);
    CHECK(pBlock->abBarricadeGroupComplete[0] == 1);
    const std::vector<D2UnitStrc *> aPortals = tUnits.AddedOfClass(UNIT_OBJECT, kEscapePortal);
    REQUIRE(aPortals.size() == 1);
    CHECK(pBlock->abBarricadePortalSpawned[0] == 1);
    CHECK(pBlock->anBarricadePortalGUID[0] == (int)UnitGetId(aPortals[0]));
    CHECK(Event::GetTimerFrame(pGame, aPortals[0], 7) == pGame->dwGameFrame + 25);
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x04));
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pBlock->bQualKehkActivated == 0);
    // FindBarricadePortal: a group member finds it; another unit does not. FindBarricadeGroup and
    // PrisonerTimerCallback match the GUID alone, not the unit type, and each type numbers its own
    // GUIDs: the stranger is whichever player's GUID is in neither GUID list.
    auto InLists = [&](D2UnitStrc * p) {
        const int32_t n = (int32_t)UnitGetId(p);
        for (size_t i = 0; i < _countof(pBlock->anBarricadeGUIDs); i++) {
            if (pBlock->anBarricadeGUIDs[i] == n) {
                return true;
            }
        }
        for (size_t i = 0; i < _countof(pBlock->anBarricadePortalGUID); i++) {
            if (pBlock->anBarricadePortalGUID[i] == n) {
                return true;
            }
        }
        return false;
    };
    // In a fresh game the two players hold GUIDs 1 and 2, the same numbers as the first objects and
    // monsters; then a spawned monster past them is the stranger.
    auto Stranger = [&]() -> D2UnitStrc * {
        if (!InLists(tPlayer.pUnit)) {
            return tPlayer.pUnit;
        }
        if (!InLists(tMate.pUnit)) {
            return tMate.pUnit;
        }
        for (int i = 0; i < 8; i++) {
            D2UnitStrc * p = SpawnNear(pGame, tPlayer.pUnit, kPrisoner, 3 + i, 3);
            if (p != nullptr && !InLists(p)) {
                return p;
            }
        }
        return nullptr;
    };
    D2UnitStrc * pStranger = Stranger();
    REQUIRE(pStranger != nullptr);
    D2UnitStrc * pFound = nullptr;
    CHECK(A5Q2::FindBarricadePortal(pGame, pBarricade, &pFound) == 1);
    CHECK(pFound == aPortals[0]);
    CHECK(A5Q2::FindBarricadePortal(pGame, pStranger, &pFound) == 0);
    pBlock->anBarricadePortalGUID[0] = -7;
    CHECK(A5Q2::FindBarricadePortal(pGame, pBarricade, &pFound) == 0);
    pBlock->anBarricadePortalGUID[0] = (int)UnitGetId(aPortals[0]);

    // PrisonerTimerCallback on the portal: Neutral -> Walk; Walk counts once its group's guards are
    // dead, past 5 the prisoner arrives -> GetHit; GetHit -> Attack1; every step re-arms 25 frames.
    D2UnitStrc * pWalker = SpawnNear(pGame, tPlayer.pUnit, kPrisoner, -3, -3);
    REQUIRE(pWalker != nullptr);
    pBlock->anBarricadePortalGUID[1] = (int)UnitGetId(pWalker);
    D2Common::Units::ChangeAnimMode(pWalker, 1);
    A5Q2::PrisonerTimerCallback(pQuest, pWalker);
    CHECK(UnitGetMode(pWalker) == 2);
    CHECK(Event::GetTimerFrame(pGame, pWalker, 7) == pGame->dwGameFrame + 25);
    A5Q2::PrisonerTimerCallback(pQuest, pWalker);
    CHECK(pBlock->anPrisonerTimerCount[1] == 0);
    CHECK(UnitGetMode(pWalker) == 2);
    pBlock->abGroupWussiesKilled[1] = 1;
    for (int i = 0; i < 6; i++) {
        A5Q2::PrisonerTimerCallback(pQuest, pWalker);
    }
    CHECK(pBlock->anPrisonerTimerCount[1] == 6);
    CHECK(pBlock->abPrisonerArrivedAtPortal[1] == 1);
    CHECK(UnitGetMode(pWalker) == 3);
    A5Q2::PrisonerTimerCallback(pQuest, pWalker);
    CHECK(UnitGetMode(pWalker) == 4);
    Event::RemoveUnitTimersByType(pGame, pWalker, 7, 0);
    // A unit that is no group's portal: no timer.
    pStranger = Stranger();
    REQUIRE(pStranger != nullptr);
    REQUIRE(Event::GetTimerFrame(pGame, pStranger, 7) == 0);
    A5Q2::PrisonerTimerCallback(pQuest, pStranger);
    CHECK(Event::GetTimerFrame(pGame, pStranger, 7) == 0);

    // The last group: all fifteen accounted for. Twelve or more freed: journal 3, the player credited
    // with the tier step (15 -> Step0x05), the party mate too, the Act I player locked out.
    REQUIRE(MakeParty(pGame, tPlayer.pUnit, tMate.pUnit));
    pBlock->abBarricadeGroupComplete[0] = 0;
    pBlock->abGroupAllFreed[0] = pBlock->abGroupAllFreed[1] = pBlock->abGroupAllFreed[2] = 1;
    pBlock->nPrisonersFreed = 15;
    pBlock->nPrisonersKilledByMonsters = 0;
    ClearRescue(pRecord);
    tAway.Drain();
    A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, pBarricade);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x05));
    CHECK(Has(pMate, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits));
    CHECK(Has(pMate, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x05));
    CHECK(Has(pAway, QUEST_RescueOnMountArreat, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Contains(tAway.Drain(), {0x5d, 0x20, 0x00, 0x0c}));
    // Fourteen: Step0x06; twelve: Step0x07 (with the remainder lost).
    const int aFreed[2] = {14, 12};
    const eD2QuestState aTier[2] = {QUESTSTATE_Step0x06, QUESTSTATE_Step0x07};
    for (int i = 0; i < 2; i++) {
        ClearRescue(pRecord);
        pBlock->abBarricadeGroupComplete[0] = 0;
        pBlock->nPrisonersFreed = aFreed[i];
        pBlock->nPrisonersKilledByMonsters = 15 - aFreed[i];
        A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, pBarricade);
        CHECK(Has(pRecord, QUEST_RescueOnMountArreat, aTier[i]));
    }
    // Already pending: no new tier bits.
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits);
    pBlock->abBarricadeGroupComplete[0] = 0;
    A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, pBarricade);
    CHECK_FALSE(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Step0x07));
    // Fewer than twelve freed: everyone not done is locked out instead.
    ClearRescue(pRecord);
    pBlock->abBarricadeGroupComplete[0] = 0;
    pBlock->nPrisonersFreed = 11;
    pBlock->nPrisonersKilledByMonsters = 4;
    pQuest->nStateFlagPrev = 2;
    A5Q2::OnBarricadeDestroyed(pGame, tPlayer.pUnit, pBarricade);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_CannotCompleteQuestInGame));

    // SetCompleteForPartyMember / SetCannotComplete skip done and pending records, and Act I.
    ClearRescue(pMate);
    Set(pMate, QUEST_RescueOnMountArreat, QUESTSTATE_Completed);
    A5Q2::SetCompleteForPartyMember(pGame, tMate.pUnit, nullptr);
    A5Q2::SetCannotComplete(pGame, tMate.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pMate, QUEST_RescueOnMountArreat, QUESTSTATE_CannotCompleteQuestInGame));
    ClearRescue(pMate);
    Set(pMate, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted);
    A5Q2::SetCannotComplete(pGame, tMate.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_RescueOnMountArreat, QUESTSTATE_CannotCompleteQuestInGame));
    ClearRescue(pAway);
    A5Q2::SetCompleteForPartyMember(pGame, tAway.pUnit, nullptr);
    CHECK_FALSE(Has(pAway, QUEST_RescueOnMountArreat, QUESTSTATE_RewardAwaits));
    CHECK(A5Q2::PlayCompletionSound(pGame, tAway.pUnit, nullptr) == 0);
    CHECK(A5Q2::PropagateCompleteToParty(pGame, tAway.pUnit, nullptr) == 0);

    // NotifyQuestState: done earlier, not Just/Cannot -> nothing; otherwise 0x5d for 0x20.
    ClearRescue(pRecord);
    tPlayer.Drain();
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_FinishedInPreviousGame);
    A5Q2::NotifyQuestState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Contains(tPlayer.Drain(), {0x5d, 0x20}));
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q2::NotifyQuestState(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x20}));
    ClearRescue(pRecord);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_Completed);
    Set(pRecord, QUEST_RescueOnMountArreat, QUESTSTATE_JustCompleted);
    A5Q2::NotifyQuestState(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x20}));
    ClearRescue(pRecord);
    A5Q2::NotifyQuestState(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x20}));
    Event::RemoveUnitTimersByType(pGame, aPortals[0], 7, 0);
}
