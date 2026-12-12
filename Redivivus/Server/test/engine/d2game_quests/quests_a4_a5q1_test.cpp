// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q1 Siege on Harrogath (Source/D2Game/Quests/A5Q1.cpp) driven through its callbacks, filters and
// object functions with players standing in Harrogath. Expected values are the branches of the 1.14d
// functions and the gossip table (D2Game.cpp A5Q1::aNpcGossipData).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Quests/A5Q1.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Game/Player/PlayerIntro.h"

using namespace d2game_quests_a4;
using D2GamePlayersQuestTest::GameFlag;
using D2GamePlayersQuestTest::GossipStrings;
using D2GamePlayersQuestTest::MakeArg;
using D2GamePlayersQuestTest::Quest;
using D2GamePlayersQuestTest::QuestScope;

namespace {

namespace A5Q1 = D2Game::Quests::QUESTS::A5Q1;
constexpr int16_t kLarzuk = 0x1ff;    // MonStats row 511
constexpr int16_t kQualKehk = 0x203;  // MonStats row 515
constexpr int16_t kMalah = 0x201;     // MonStats row 513, the npc PlayerStartedGameCallback checks

void ClearSiege(D2BitBufferStrc * pRecord) {
    for (int e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_SiegeOnHaggorath, (eD2QuestState)e);
    }
}

}  // namespace

TEST_CASE("quests: A5Q1 InitData wires the Siege on Harrogath slot") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    D2QuestDataStrc tQuest;
    memset(&tQuest, 0, sizeof(tQuest));
    tQuest.pGame = pGame;
    tQuest.nStateFlag = 4;
    A5Q1::InitData(&tQuest);
    CHECK(tQuest.bIsActive == 1);
    CHECK(tQuest.nStateFlag == 0);
    CHECK(tQuest.nQuestIdReal == QUEST_SiegeOnHaggorath);
    CHECK(tQuest.nInitNo == 4);
    CHECK(tQuest.fpStatusFilter == A5Q1::StatusFilter);
    CHECK(tQuest.fpActiveFilter == A5Q1::ActiveFilter);
    CHECK(tQuest.fpSequenceFilter == A5Q1::SequenceFilter);
    // Printed QUEST_UnknownDuplicate1 (32) is consumed as the internal slot 32, Rescue on Mount Arreat.
    CHECK((int)tQuest.nSequenceQuestId == (int)QUESTINT_RescueOnMountArreat);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[8] == A5Q1::MonsterKilledCallback);
    REQUIRE(tQuest.pQuestSpecificData.pA5Q1 != nullptr);
    CHECK(tQuest.pQuestSpecificData.pA5Q1->bShenkSpawned == 0);
    CHECK(GossipStrings(&tQuest, 0, kLarzuk) == std::vector<int>{0x4e6d});
    CHECK(GossipStrings(&tQuest, 1, kQualKehk) == std::vector<int>{0x4e73});
    // Unknown1: introduced at state 0 -> 1, otherwise untouched.
    tQuest.bIsNotIntroduction = 1;
    A5Q1::Unknown1(&tQuest);
    CHECK(tQuest.nStateFlag == 1);
    tQuest.nStateFlag = 3;
    A5Q1::Unknown1(&tQuest);
    CHECK(tQuest.nStateFlag == 3);
    A5Q1::InitFuncLarzukGreeting(nullptr);
}

TEST_CASE("quests: A5Q1 Larzuk's lines accept the quest, close the dialog and take the turn-in") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 4, "qa4SiMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SiegeOnHaggorath);
    D2QuestDataStrc * pRescue = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2QuestDataA5Q1Strc * pBlock = pQuest->pQuestSpecificData.pA5Q1;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pLarzuk = SpawnNear(pGame, tPlayer.pUnit, kLarzuk);
    REQUIRE(pLarzuk != nullptr);
    ClearSiege(pRecord);
    pBlock->bLarzukTalked = 0;
    pBlock->bRewardAccepted = 0;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    pQuest->sQuestGUID.nPlayerCount = 0;
    tPlayer.Drain();

    // Another npc: ignored.
    D2QuestArgStrc tOther = Message(pGame, tPlayer.pUnit, pLarzuk, kQualKehk, 0x4e6d);
    A5Q1::ScrollMessageCallback(pQuest, &tOther);
    CHECK(pBlock->bLarzukTalked == 0);
    // 0x4e6d: latch, state 2, SyncQuestProgress writes Step0x02, gossip packet.
    D2QuestArgStrc tAccept = Message(pGame, tPlayer.pUnit, pLarzuk, kLarzuk, 0x4e6d);
    A5Q1::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pBlock->bLarzukTalked == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x02));
    CHECK(Contains(tPlayer.Drain(), TalkPacket(pLarzuk)));
    // NpcDeactivateCallback: another target -> nothing; Larzuk with the latch -> journal 1.
    D2QuestArgStrc tSelf = MakeArg(pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A5Q1::NpcDeactivateCallback(pQuest, &tSelf);
    CHECK(pBlock->bLarzukTalked == 1);
    D2QuestArgStrc tClose = MakeArg(pGame, 2, tPlayer.pUnit, pLarzuk);
    A5Q1::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bLarzukTalked == 0);

    // 0x4e7a without RewardAwaits: nothing; another message: nothing.
    D2QuestArgStrc tReward = Message(pGame, tPlayer.pUnit, pLarzuk, kLarzuk, 0x4e7a);
    A5Q1::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pBlock->bRewardAccepted == 0);
    D2QuestArgStrc tNoise = Message(pGame, tPlayer.pUnit, pLarzuk, kLarzuk, 0x4e6e);
    A5Q1::ScrollMessageCallback(pQuest, &tNoise);
    CHECK(pBlock->bRewardAccepted == 0);
    // RewardAwaits + JustCompleted at state 3: accepted, steps cleared, Step0x05 marker, state 5, the
    // sequence filter opens Rescue on Mount Arreat (introduced at 0 -> 1), journal 0xd, listed.
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted);
    pQuest->nStateFlag = 3;
    pRescue->bIsNotIntroduction = 1;
    pRescue->nStateFlag = 0;
    A5Q1::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pBlock->bRewardAccepted == 1);
    CHECK_FALSE(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x02));
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x05));
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pRescue->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    // Closing the dialog after the turn-in: journal 4, the latch cleared.
    A5Q1::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(pBlock->bRewardAccepted == 0);
    // At state 5 the finalize block is skipped.
    pQuest->nStateFlagPrev = 1;
    A5Q1::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pQuest->nStateFlagPrev == 1);
    // PlayerLeavesGameCallback drops the player from the list.
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A5Q1::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));

    // ClaimReward: Completed, RewardAwaits cleared (the quest slot exists, so no halt).
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    A5Q1::ClaimReward(pGame, tPlayer.pUnit);
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_FinishedInPreviousGame);
    A5Q1::ClaimReward(pGame, tPlayer.pUnit);
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed));
}

TEST_CASE("quests: A5Q1 gossip, the status icon and the active filter follow the stage") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "qa4SiGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SiegeOnHaggorath);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pLarzuk = SpawnNear(pGame, tPlayer.pUnit, kLarzuk);
    D2UnitStrc * pQual = SpawnNear(pGame, tPlayer.pUnit, kQualKehk, -3, 3);
    REQUIRE(pLarzuk != nullptr);
    REQUIRE(pQual != nullptr);
    ClearSiege(pRecord);
    pQuest->bIsNotIntroduction = 1;
    auto Says = [&](D2UnitStrc * pNpc) { return Gossip(A5Q1::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pNpc); };

    // gdwQuestCallbackAddressQ31 {-1,0,1,2,3,4}: state 0 silent, 1 -> row 0, 2 -> row 1, 3 -> row 2.
    pQuest->nStateFlag = 0;
    CHECK(Says(pLarzuk).empty());
    pQuest->nStateFlag = 1;
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e6d});
    CHECK(Says(pQual).empty());
    pQuest->nStateFlag = 2;
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e6e});
    CHECK(Says(pQual) == std::vector<int>{0x4e73});
    pQuest->nStateFlag = 3;
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e74});
    // State 4 and 5 need JustCompleted (rows 3 and 4, both 0x4e7a for Larzuk).
    pQuest->nStateFlag = 4;
    CHECK(Says(pLarzuk).empty());
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted);
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e7a});
    pQuest->nStateFlag = 5;
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e7a});
    // Not introduced or Completed: silent.
    pQuest->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Says(pLarzuk).empty());
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed);
    CHECK(Says(pLarzuk).empty());
    // RewardAwaits without the Step0x05 marker: row 3; with it: silent.
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    CHECK(Says(pLarzuk) == std::vector<int>{0x4e7a});
    CHECK(Says(pQual) == std::vector<int>{0x4e7f});
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x05);
    CHECK(Says(pLarzuk).empty());

    // StatusFilter: reward pending -> icon 3, with the marker 4; not introduced -> 0; Completed -> 0;
    // CannotComplete -> 0xc; state >= 5 -> 0; otherwise the journal byte.
    uint8_t nIcon = 0xff;
    CHECK(A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon));
    CHECK(nIcon == 4);
    Unset(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x05);
    A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon);
    CHECK(nIcon == 3);
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted);
    A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon);
    CHECK(nIcon == 3);
    ClearSiege(pRecord);
    pQuest->bIsNotIntroduction = 0;
    A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon);
    CHECK(nIcon == 0);
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed);
    nIcon = 0xff;
    A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon);
    CHECK(nIcon == 0);
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon);
    CHECK(nIcon == 0xc);
    ClearSiege(pRecord);
    pQuest->nStateFlag = 5;
    nIcon = 0xff;
    A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon);
    CHECK(nIcon == 0);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 2;
    A5Q1::StatusFilter(pQuest, tPlayer.pUnit, pRecord, pRecord, &nIcon);
    CHECK(nIcon == 2);

    // ActiveFilter: Larzuk at state 1 introduced and not done; with the reward pending and no marker.
    pQuest->nStateFlag = 1;
    CHECK(A5Q1::ActiveFilter(pQuest, kLarzuk, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A5Q1::ActiveFilter(pQuest, kQualKehk, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A5Q1::ActiveFilter(pQuest, kLarzuk, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    CHECK(A5Q1::ActiveFilter(pQuest, kLarzuk, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x05);
    CHECK_FALSE(A5Q1::ActiveFilter(pQuest, kLarzuk, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 1;
    CHECK_FALSE(A5Q1::ActiveFilter(pQuest, kLarzuk, tPlayer.pUnit, pRecord, nullptr));
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed);
    CHECK_FALSE(A5Q1::ActiveFilter(pQuest, kLarzuk, tPlayer.pUnit, pRecord, nullptr));
}

TEST_CASE("quests: A5Q1 levels, the sequence filter and the rejoin restore") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 2, "qa4SiLevel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SiegeOnHaggorath);
    D2QuestDataStrc * pRescue = Quest(pGame, QUESTINT_RescueOnMountArreat);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearSiege(pRecord);
    pQuest->bIsNotIntroduction = 1;

    // Entering 110..112 (Bloody Foothills, Frigid Highlands, Arreat Plateau) at state 1 or 2: state 3;
    // SyncQuestProgress then writes Step0x03 (journal not 2) or Step0x04 (journal 2).
    const int aLevels[3] = {0x6e, 0x6f, 0x70};
    for (int nLevel : aLevels) {
        ClearSiege(pRecord);
        pQuest->nStateFlag = 1;
        pQuest->nStateFlagPrev = 1;
        D2QuestArgStrc t = Level(pGame, tPlayer.pUnit, 0x6d, nLevel);
        A5Q1::ChangedLevelCallback(pQuest, &t);
        CHECK(pQuest->nStateFlag == 3);
        CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x03));
    }
    ClearSiege(pRecord);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 2;
    D2QuestArgStrc tFoothills = Level(pGame, tPlayer.pUnit, 0x6d, 0x6e);
    A5Q1::ChangedLevelCallback(pQuest, &tFoothills);
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x04));
    // At state 3, or not introduced: no change.
    pQuest->nStateFlag = 4;
    A5Q1::ChangedLevelCallback(pQuest, &tFoothills);
    CHECK(pQuest->nStateFlag == 4);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 1;
    A5Q1::ChangedLevelCallback(pQuest, &tFoothills);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->bIsNotIntroduction = 1;

    // Leaving Harrogath (109) to elsewhere at state 2: state 3, journal 0 -> 1.
    ClearSiege(pRecord);
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tLeave = Level(pGame, tPlayer.pUnit, 0x6d, 0x79);
    A5Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    // With a journal already set it stays.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 2;
    A5Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    // RewardAwaits / Completed / another state / another old level: nothing.
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    A5Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed);
    A5Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    ClearSiege(pRecord);
    pQuest->nStateFlag = 1;
    A5Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 2;
    D2QuestArgStrc tElse = Level(pGame, tPlayer.pUnit, 0x79, 0x7a);
    A5Q1::ChangedLevelCallback(pQuest, &tElse);
    CHECK(pQuest->nStateFlag == 2);

    // SyncQuestProgress: Completed / RewardAwaits / other states write nothing.
    ClearSiege(pRecord);
    pQuest->nStateFlag = 1;
    CHECK(A5Q1::SyncQuestProgress(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    A5Q1::SyncQuestProgress(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x02));
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed);
    A5Q1::SyncQuestProgress(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x02));

    // SequenceFilter: live -> true; at 5 -> Rescue on Mount Arreat's filter (0 -> 1).
    pQuest->nStateFlag = 3;
    CHECK(A5Q1::SequenceFilter(pQuest));
    pQuest->nStateFlag = 5;
    pRescue->bIsNotIntroduction = 1;
    pRescue->nStateFlag = 0;
    CHECK(A5Q1::SequenceFilter(pQuest));
    CHECK(pRescue->nStateFlag == 1);

    // PlayerStartedGameCallback: done or reward pending -> journal 5; Step0x04 -> 2/3; Step0x03 -> 1/3;
    // Step0x02 -> 1/2; nothing persisted -> state 1 only after speaking with Malah.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    const eD2QuestState aDone[3] = {QUESTSTATE_Completed, QUESTSTATE_FinishedInPreviousGame, QUESTSTATE_RewardAwaits};
    for (eD2QuestState e : aDone) {
        ClearSiege(pRecord);
        Set(pRecord, QUEST_SiegeOnHaggorath, e);
        pQuest->nStateFlagPrev = 0;
        A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
        CHECK(pQuest->nStateFlagPrev == 5);
    }
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x04);
    A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 3);
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x03);
    A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pQuest->nStateFlag == 3);
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Step0x02);
    A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    ClearSiege(pRecord);
    pQuest->nStateFlag = 0;
    A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    D2Game::PLAYER::PlayerIntro::SetSpokenWithNPC(tPlayer.pUnit, pGame, kMalah);
    pQuest->bIsNotIntroduction = 0;
    A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    pQuest->bIsNotIntroduction = 1;
    A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 2;
    A5Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
}

TEST_CASE("quests: A5Q1 Shenk's death credits nearby players and locks out the rest") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tKiller(4, 4, "qa4SiKiller");
    REQUIRE(tKiller.Ok());
    ActPlayer tMate(4, 5, "qa4SiMate");
    REQUIRE(tMate.Ok());
    D2GamePlayersTest::TestPlayer tAway(0, "qa4SiAway");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tKiller.pGame);
    UnitScope tUnits(tKiller.pGame);
    ::SGAMEDATA * pGame = tKiller.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SiegeOnHaggorath);
    D2QuestDataA5Q1Strc * pBlock = pQuest->pQuestSpecificData.pA5Q1;
    D2BitBufferStrc * pRecord = tKiller.Record();
    D2BitBufferStrc * pMate = tMate.Record();
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearSiege(pRecord);
    ClearSiege(pMate);
    ClearSiege(pAway);
    D2UnitStrc * pShenk = SpawnNear(pGame, tKiller.pUnit, kLarzuk);
    REQUIRE(pShenk != nullptr);
    pBlock->pShenkRoom = nullptr;
    tAway.Drain();
    tKiller.Drain();

    // Not introduced: nothing.
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tKiller.pUnit, pShenk);
    pQuest->bIsNotIntroduction = 0;
    A5Q1::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->pShenkRoom == nullptr);
    // Introduced: the room stored; both Harrogath players see it (reward + JustCompleted); the Act I
    // player is locked out with 0x5d status 0xc; the game record JustCompleted; event 0xf; journal 3.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 0;
    A5Q1::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pBlock->pShenkRoom == D2Common::Units::UnitGetRoom(pShenk));
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted));
    CHECK(Has(pMate, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(Has(pAway, QUEST_SiegeOnHaggorath, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Contains(tAway.Drain(), {0x5d, 0x1f, 0x00, 0x0c}));
    CHECK(Contains(tKiller.Drain(), {0x89, 0x0f}));
    CHECK(GameFlag(pGame, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted));
    CHECK(pQuest->nStateFlagPrev == 3);
    // Journal already 3 or more: kept.
    pQuest->nStateFlagPrev = 4;
    A5Q1::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlagPrev == 4);

    // CheckNearShenk: a room that is neither Shenk's nor adjacent -> nothing; Completed -> nothing.
    ClearSiege(pRecord);
    pBlock->pShenkRoom = D2Common::Units::UnitGetRoom(tAway.pUnit);
    A5Q1::CheckNearShenk(pGame, tKiller.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    pBlock->pShenkRoom = D2Common::Units::UnitGetRoom(tKiller.pUnit);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed);
    A5Q1::CheckNearShenk(pGame, tKiller.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    // An adjacent room counts.
    ClearSiege(pRecord);
    D2RoomStrc ** ppNear = nullptr;
    int nNear = 0;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetAdjacentRoomsList(D2Common::Units::UnitGetRoom(tKiller.pUnit), &ppNear, &nNear);
    for (int i = 0; i < nNear; i++) {
        if (ppNear[i] != D2Common::Units::UnitGetRoom(tKiller.pUnit)) {
            pBlock->pShenkRoom = ppNear[i];
            break;
        }
    }
    A5Q1::CheckNearShenk(pGame, tKiller.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));

    // SetCompleteForPartyMember: Act I -> nothing; Act V -> credited; done or pending -> skipped.
    A5Q1::SetCompleteForPartyMember(pGame, tAway.pUnit, pGame);
    CHECK_FALSE(Has(pAway, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    ClearSiege(pMate);
    A5Q1::SetCompleteForPartyMember(pGame, tMate.pUnit, pGame);
    CHECK(Has(pMate, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(Has(pMate, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted));
    const eD2QuestState aSkip[3] = {QUESTSTATE_Completed, QUESTSTATE_RewardAwaits, QUESTSTATE_JustCompleted};
    for (eD2QuestState e : aSkip) {
        ClearSiege(pMate);
        Set(pMate, QUEST_SiegeOnHaggorath, e);
        A5Q1::SetCompleteForPartyMember(pGame, tMate.pUnit, pGame);
        A5Q1::SetCannotComplete(pGame, tMate.pUnit, nullptr);
        CHECK_FALSE(Has(pMate, QUEST_SiegeOnHaggorath, QUESTSTATE_CannotCompleteQuestInGame));
    }
    // PropagateCompleteToParty: the killer (JustCompleted) spreads it to the party mate in Act V.
    ClearSiege(pMate);
    REQUIRE(MakeParty(pGame, tKiller.pUnit, tMate.pUnit));
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted);
    CHECK(A5Q1::PropagateCompleteToParty(pGame, tKiller.pUnit, nullptr) == 0);
    CHECK(Has(pMate, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    CHECK(A5Q1::PlayCompletionSound(pGame, tKiller.pUnit, nullptr) == 0);
    CHECK(A5Q1::PlayCompletionSound(pGame, tAway.pUnit, nullptr) == 0);

    // NpcGossipHandler: done earlier, not Just/Cannot -> nothing; otherwise 0x5d for 0x1f.
    ClearSiege(pRecord);
    tKiller.Drain();
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed);
    A5Q1::NpcGossipHandler(pGame, tKiller.pUnit, nullptr);
    CHECK_FALSE(Contains(tKiller.Drain(), {0x5d, 0x1f}));
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q1::NpcGossipHandler(pGame, tKiller.pUnit, nullptr);
    CHECK(Contains(tKiller.Drain(), {0x5d, 0x1f}));
    ClearSiege(pRecord);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_JustCompleted);
    A5Q1::NpcGossipHandler(pGame, tKiller.pUnit, nullptr);
    CHECK(Contains(tKiller.Drain(), {0x5d, 0x1f}));
    ClearSiege(pRecord);
    A5Q1::NpcGossipHandler(pGame, tKiller.pUnit, nullptr);
    CHECK(Contains(tKiller.Drain(), {0x5d, 0x1f}));
}

TEST_CASE("quests: A5Q1 the overseer's death, Larzuk's standard and the preset path") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 4, "qa4SiPreset");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_SiegeOnHaggorath);
    D2QuestDataA5Q1Strc * pBlock = pQuest->pQuestSpecificData.pA5Q1;
    memset(pBlock, 0, sizeof(*pBlock));
    pQuest->bIsNotIntroduction = 1;

    // OnOverseerDeath: only a unit with boss number 0x2a (superuniques.txt row 42, Shenk the Overseer)
    // broadcasts journal 2, and only while the journal is below 2.
    D2UnitStrc * pBoss = SpawnNear(pGame, tPlayer.pUnit, kQualKehk);
    REQUIRE(pBoss != nullptr);
    const int16_t nBossWas = D2Game::Monsters::GetBossNo(pBoss);
    pQuest->nStateFlagPrev = 0;
    A5Q1::OnOverseerDeath(pGame, pBoss);
    CHECK(pQuest->nStateFlagPrev == 0);
    D2Game::Monsters::SetBossNo(pBoss, 0x2a);
    A5Q1::OnOverseerDeath(pGame, pBoss);
    CHECK(pQuest->nStateFlagPrev == 2);
    pQuest->nStateFlagPrev = 3;
    A5Q1::OnOverseerDeath(pGame, pBoss);
    CHECK(pQuest->nStateFlagPrev == 3);
    pQuest->nStateFlagPrev = 0;
    pQuest->bIsNotIntroduction = 0;
    A5Q1::OnOverseerDeath(pGame, pBoss);
    CHECK(pQuest->nStateFlagPrev == 0);
    pQuest->bIsNotIntroduction = 1;
    D2Game::Monsters::SetBossNo(pBoss, nBossWas);

    // OnPresetObjectLoad: no map AI -> nothing; a map AI -> copied into the block (not yet spawned).
    D2PathPosStrc aPos[1];
    memset(aPos, 0, sizeof(aPos));
    D2MapAIStrc tMapAI;
    tMapAI.nSize = 1;
    tMapAI.pPosition = aPos;
    A5Q1::OnPresetObjectLoad(pGame, nullptr, nullptr);
    CHECK(pBlock->pPresetDrlgFile == nullptr);
    A5Q1::OnPresetObjectLoad(pGame, nullptr, &tMapAI);
    REQUIRE(pBlock->pPresetDrlgFile != nullptr);
    CHECK(pBlock->pPresetDrlgFile != &tMapAI);
    CHECK(pBlock->pPresetDrlgFile->nSize == 1);
    CHECK(pBlock->bDrlgMapTaken == 0);

    // InitFuncLarzukStandard: spawns monster 0x1ff at the standard, records its GUID, hands it the
    // preset path (bDrlgMapTaken), and does nothing a second time.
    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    tInit.pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    POINT tAt;
    D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);
    tInit.nX = tAt.x + 4;
    tInit.nY = tAt.y + 4;
    A5Q1::InitFuncLarzukStandard(&tInit);
    CHECK(pBlock->bShenkSpawned == 1);
    const std::vector<D2UnitStrc *> aSpawned = tUnits.AddedOfClass(UNIT_MONSTER, kLarzuk);
    REQUIRE(aSpawned.size() == 1);
    CHECK(pBlock->nShenkMonsterGUID == (int)UnitGetId(aSpawned[0]));
    CHECK((aSpawned[0]->eUnitFlags & (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT)) == (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT));
    CHECK(pBlock->bDrlgMapTaken == 1);
    A5Q1::InitFuncLarzukStandard(&tInit);
    CHECK(tUnits.AddedOfClass(UNIT_MONSTER, kLarzuk).size() == 1);

    // OnPresetObjectLoad after the spawn: a fresh copy, and with the guard cleared it is handed over.
    A5Q1::OnPresetObjectLoad(pGame, nullptr, &tMapAI);
    CHECK(pBlock->pPresetDrlgFile != nullptr);
    pBlock->bDrlgMapTaken = 0;
    A5Q1::OnPresetObjectLoad(pGame, nullptr, &tMapAI);
    CHECK(pBlock->bDrlgMapTaken == 1);
    // A GUID that names no monster: the copy stays in the block.
    pBlock->bDrlgMapTaken = 0;
    pBlock->nShenkMonsterGUID = -5;
    A5Q1::OnPresetObjectLoad(pGame, nullptr, &tMapAI);
    CHECK(pBlock->bDrlgMapTaken == 0);
    CHECK(pBlock->pPresetDrlgFile != nullptr);
}
