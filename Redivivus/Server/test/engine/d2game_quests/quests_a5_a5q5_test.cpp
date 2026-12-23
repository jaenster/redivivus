// Redivivus' own code, not recovered from any Blizzard binary.
//
// A5Q5 Rite of Passage: Qual-Kehk (MonStats 0x203) sends the player up the Arreat Summit, the altar wakes
// the three Ancient statues (objects 0x1da/0x1db/0x1dc), each becomes a superunique Ancient (0x21c..0x21e),
// and the last kill completes the quest for every player of level (difficulty + 1) * 20 and opens the
// Worldstone Keep portal (object 0x231). Expected values are the branches of the 1.14d functions
// (Source/D2Game/Quests/A5Q5.cpp) and docs/quests.md. The summit itself is never entered: a case that
// needs the player on LEVEL_ArreatSummit (0x78) checks the town branch only.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a5_fixture.h"

#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Quests/A5Q5.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a5;

namespace {

namespace A5Q5 = D2Game::Quests::QUESTS::A5Q5;

D2QuestDataStrc * Rite(::SGAMEDATA * pGame) {
    return Quest(pGame, QUESTINT_RiteOfPassage);
}

constexpr int16_t kStatueMadawc = 0x1da;  // slot 1
constexpr int16_t kStatueTalic = 0x1db;   // slot 0
constexpr int16_t kStatueKorlic = 0x1dc;  // slot 2

UNIT * MakeObject(TestPlayer & t, int nClass, int nDx, int nDy) {
    return D2Game::UNIT::SUnit::CreateUnit(UNIT_OBJECT, nClass, D2Common::Units::GetXPosFromDynamicPathUnit(t.pUnit) + nDx,
                                           D2Common::Units::GetYPosFromDynamicPathUnit(t.pUnit) + nDy, t.pGame,
                                           D2Common::Units::UnitGetRoom(t.pUnit), 1, 0, 0);
}

D2ObjectInitFnArg InitArg(TestPlayer & t, UNIT * pObject) {
    D2ObjectInitFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.pGame = t.pGame;
    tArg.pObject = pObject;
    tArg.pRoom = D2Common::Units::UnitGetRoom(pObject);
    return tArg;
}

D2ObjectOperateFnArg OperateArg(TestPlayer & t, UNIT * pObject) {
    D2ObjectOperateFnArg tArg;
    memset(&tArg, 0, sizeof(tArg));
    tArg.sArg.pGame = t.pGame;
    tArg.sArg.hObject = pObject;
    tArg.hPlayer = t.pUnit;
    tArg.nObjectClassId = pObject ? UnitGetClass(pObject) : 0;
    return tArg;
}

void DropTimers(::SGAMEDATA * pGame, UNIT * pUnit) {
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pUnit, (eD2TimerTypeDWORD)1, 0);
    D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pUnit, (eD2TimerTypeDWORD)7, 0);
}

bool HasTimer(::SGAMEDATA * pGame, UNIT * pUnit, int nType) {
    return D2Game::GAME::Event::GetTimerFrame(pGame, pUnit, (eD2TimerTypeDWORD)nType) != 0;
}

// A 0x27 preset-talk packet for the object nGuid (SendNpcInfoPacket: [0x27][unit type 2][guid u32]...).
bool Talked(const std::vector<uint8_t> & aStream, uint32_t nGuid) {
    for (size_t i = 0; i + 6 <= aStream.size(); i++) {
        uint32_t n = 0;
        memcpy(&n, &aStream[i + 2], 4);
        if (aStream[i] == 0x27 && aStream[i + 1] == 2 && n == nGuid) {
            return true;
        }
    }
    return false;
}

int32_t Stat(UNIT * pUnit, eD2UnitStat eStat) {
    return D2Common::Stats::StatsEx::GetUnitStat(pUnit, eStat, 0);
}

}  // namespace

TEST_CASE("quests: A5Q5 filters, getters and the rejoin restore") {
    ENGINE_TEST_REQUIRE_DATA();
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q5Filter");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Rite(pGame);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRecord = Record(*p);
    pQuest->bIsNotIntroduction = 1;

    // ActiveFilter: Qual-Kehk at state 1 until Completed.
    pQuest->nStateFlag = 1;
    CHECK(A5Q5::ActiveFilter(pQuest, kQualKehk, p->pUnit, pRecord, nullptr));
    CHECK_FALSE(A5Q5::ActiveFilter(pQuest, kMalah, p->pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A5Q5::ActiveFilter(pQuest, kQualKehk, p->pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    CHECK_FALSE(A5Q5::ActiveFilter(pQuest, kQualKehk, p->pUnit, pRecord, nullptr));
    ClearQuest(pRecord, QUEST_RiteOfPassage);

    // SequenceFilter: below state 5 open (0 -> 1); at 5 chains to Eve of Destruction.
    pQuest->nStateFlag = 0;
    CHECK(A5Q5::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 5;
    CHECK(A5Q5::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 5);

    // PlayerStarted: Completed or FinishedInPreviousGame latch bQuestCompleted; Step0x03 -> 3; Step0x02 -> 2.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, p->pUnit, nullptr);
    pBlock->bQuestCompleted = 0;
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_FinishedInPreviousGame);
    A5Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bQuestCompleted == 1);
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    pBlock->bQuestCompleted = 0;
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    A5Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bQuestCompleted == 1);
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    pQuest->nStateFlag = 0;
    pQuest->nStateFlagPrev = 0;
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x03);
    A5Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x02);
    A5Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    pQuest->nStateFlag = 0;
    A5Q5::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);

    // The getters read the block.
    pBlock->bAncientsFightStarted = 0;
    CHECK(A5Q5::GetQuestDataAncients(pGame) == 1);
    CHECK(A5Q5::IsAncientsActive(pGame) == 0);
    pBlock->bAncientsFightStarted = 1;
    CHECK(A5Q5::GetQuestDataAncients(pGame) == 0);
    CHECK(A5Q5::IsAncientsActive(pGame) == 1);
    pBlock->nResurrectionCount = 2;
    CHECK(A5Q5::GetAncientsState(pGame) == 2);
    pBlock->nResurrectionCount = 0;
    pBlock->bAncientsSpawned = 1;
    pBlock->nAncientsAlive = 1;
    CHECK(A5Q5::AreAncientsReadyToFight(pGame) == 0);
    pBlock->nAncientsAlive = 0;
    CHECK(A5Q5::AreAncientsReadyToFight(pGame) == 1);
    pBlock->bAncientsSpawned = 0;
    CHECK(A5Q5::AreAncientsReadyToFight(pGame) == 0);
    pBlock->bAncientsDefeated = 0;
    CHECK(A5Q5::CheckQuestNotStarted(pGame, nullptr, 0) == 1);
    pBlock->bAncientsDefeated = 1;
    CHECK(A5Q5::CheckQuestNotStarted(pGame, nullptr, 0) == 0);
    pQuest->bIsNotIntroduction = 0;
    CHECK(A5Q5::CheckQuestNotStarted(pGame, nullptr, 0) == 0);
    pQuest->bIsNotIntroduction = 1;
    pBlock->bAncientsDefeated = 0;
    pBlock->nSpawnedAncientCount = 1;
    pBlock->anAncientMonsterGUID[0] = -1;
    CHECK(A5Q5::FindAncientByClassId(pGame, 0x21c) == nullptr);
    pBlock->nSpawnedAncientCount = 0;
    A5Q5::OnUniqueMonsterSpawned(pGame, p->pUnit);

    // The summit hooks for a player in Harrogath: nothing changes.
    pBlock->nResurrectionCount = 1;
    pBlock->bAncientsFightStarted = 1;
    pBlock->bAncientsActive = 1;
    A5Q5::OnPlayerDeath(pGame, p->pUnit);
    A5Q5::OnPlayerLeaveArreatSummit(pGame, p->pUnit);
    CHECK(pBlock->nResurrectionCount == 1);
    CHECK(pBlock->bAncientsFightStarted == 1);
    pBlock->nResurrectionCount = 0;
    A5Q5::OnPlayerLeavesSummit(pGame, p->pUnit);
    CHECK(pBlock->bAncientsFightStarted == 1);
    pBlock->nPlayersOnSummit = 0;
    A5Q5::CountLivingPlayersOnSummit(pGame, p->pUnit, nullptr);
    CHECK(pBlock->nPlayersOnSummit == 0);
    // No town portal of the player's: booting changes no object.
    const std::vector<uint32_t> aObjects = D2GamePlayersTest::UnitGuids(pGame, UNIT_OBJECT);
    A5Q5::BootAllPlayersFromSummit(pGame);
    CHECK(D2GamePlayersTest::UnitGuids(pGame, UNIT_OBJECT) == aObjects);

    // NotifyQuestState: the 0x5D of quest 0x23 unless done earlier without fresh news.
    p->Drain();
    pQuest->nQuestPacketFlags = 0;
    A5Q5::NotifyQuestState(pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x23, 0));
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_FinishedInPreviousGame);
    A5Q5::NotifyQuestState(pGame, p->pUnit, nullptr);
    CHECK_FALSE(HasAlert(p->Drain(), 0x23, 0));
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_JustCompleted);
    A5Q5::NotifyQuestState(pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x23, 0));
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_CannotCompleteQuestInGame);
    A5Q5::NotifyQuestState(pGame, p->pUnit, nullptr);
    CHECK(HasAlert(p->Drain(), 0x23, 0));
    ClearQuest(pRecord, QUEST_RiteOfPassage);

    // SetCannotComplete: locks out a player with neither Completed nor JustCompleted.
    A5Q5::SetCannotComplete(pGame, p->pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(HasAlert(p->Drain(), 0x23, 0, 0xc));
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_JustCompleted);
    A5Q5::SetCannotComplete(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_CannotCompleteQuestInGame));
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    A5Q5::SetCannotComplete(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_CannotCompleteQuestInGame));
    ClearQuest(pRecord, QUEST_RiteOfPassage);

    // Party credit: Completed, under level 20, or outside Act V -> nothing; else Completed + JustCompleted.
    SetLevel(p->pUnit, 19);
    A5Q5::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed));
    TestPlayer tFar(0, "qa5q5FilterFar");
    REQUIRE(tFar.Ok());
    SetLevel(tFar.pUnit, 20);
    A5Q5::SetCompleteForPartyMember(pGame, tFar.pUnit, nullptr);
    CHECK_FALSE(Has(Record(tFar), QUEST_RiteOfPassage, QUESTSTATE_Completed));
    SetLevel(p->pUnit, 20);
    A5Q5::SetCompleteForPartyMember(pGame, p->pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_JustCompleted));
    // OnAncientsDefeated for a player off the summit: nothing.
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    A5Q5::OnAncientsDefeated(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed));
    SetLevel(p->pUnit, 1);
    A5Q5::OnAncientsDefeated(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed));
}

TEST_CASE("quests: A5Q5 Qual-Kehk's dialog, the town lines and the summit entry") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q5Talk");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Rite(pGame);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRecord = Record(*p);
    ScopedNpc tQual(*p, kQualKehk);
    ScopedNpc tLarzuk(*p, kLarzuk);
    ScopedNpc tCain(*p, kCain);
    ScopedNpc tAnya(*p, kAnya);
    ScopedNpc tMalah(*p, kMalah);
    ScopedNpc tStatue(*p, MonsterUnitAncientStatue1);
    REQUIRE(tQual.Get() != nullptr);
    REQUIRE(tLarzuk.Get() != nullptr);
    REQUIRE(tCain.Get() != nullptr);
    REQUIRE(tAnya.Get() != nullptr);
    REQUIRE(tMalah.Get() != nullptr);
    REQUIRE(tStatue.Get() != nullptr);
    SetLevel(p->pUnit, 20);
    pQuest->bIsNotIntroduction = 1;

    // 0x4eb9 (Qual-Kehk's charge): closed or not at state 1 -> nothing.
    D2QuestArgStrc tCharge = NpcMessage(pGame, p->pUnit, tQual.Get(), kQualKehk, 0x4eb9);
    pQuest->nStateFlag = 2;
    A5Q5::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pBlock->bQualKehkTalked == 0);
    pQuest->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 0;
    A5Q5::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->bIsNotIntroduction = 1;
    // At state 1: state 2, journal 1, Step0x02 for a level-20 player, Qual-Kehk marked talked.
    pQuest->nStateFlagPrev = 0;
    A5Q5::ScrollMessageCallback(pQuest, &tCharge);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x02));
    CHECK(pBlock->bQualKehkTalked == 1);
    // NpcDeactivate: another npc -> nothing; Qual-Kehk -> journal 1 broadcast, talked cleared.
    D2QuestArgStrc tLeaveOther = MakeArg(pGame, 2, p->pUnit, tMalah.Get());
    A5Q5::NpcDeactivateCallback(pQuest, &tLeaveOther);
    CHECK(pBlock->bQualKehkTalked == 1);
    D2QuestArgStrc tLeave = MakeArg(pGame, 2, p->pUnit, tQual.Get());
    A5Q5::NpcDeactivateCallback(pQuest, &tLeave);
    CHECK(pBlock->bQualKehkTalked == 0);
    A5Q5::NpcDeactivateCallback(pQuest, &tLeave);
    CHECK(pBlock->bQualKehkTalked == 0);
    // UpdateQuestStep below the level gate or Completed: nothing; state 3 -> Step0x03.
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    pQuest->nStateFlag = 3;
    SetLevel(p->pUnit, 19);
    A5Q5::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x03));
    SetLevel(p->pUnit, 20);
    A5Q5::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    A5Q5::UpdateQuestStep(pGame, p->pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_RiteOfPassage);

    // The town lines after the fight: each npc's message sets its own step (Larzuk 0x4ec7 -> 5,
    // Cain 0x4ec5 -> 6, Anya 0x4ec6 -> 7, Malah 0x4ec8 -> 8, Qual-Kehk 0x4ec4 -> 9); the wrong message
    // sets nothing. 0x4ec9 (the altar's line) sets Step0x04.
    struct Line {
        UNIT * pNpc;
        int16_t nNpc;
        uint16_t nMessage;
        eD2QuestState eStep;
    };
    const Line aLines[5] = {
        {tLarzuk.Get(), kLarzuk, 0x4ec7, QUESTSTATE_Step0x05},
        {tCain.Get(), kCain, 0x4ec5, QUESTSTATE_Step0x06},
        {tAnya.Get(), kAnya, 0x4ec6, QUESTSTATE_Step0x07},
        {tMalah.Get(), kMalah, 0x4ec8, QUESTSTATE_Step0x08},
        {tQual.Get(), kQualKehk, 0x4ec4, QUESTSTATE_Step0x09},
    };
    for (const Line & l : aLines) {
        D2QuestArgStrc tWrong = NpcMessage(pGame, p->pUnit, l.pNpc, l.nNpc, 0x4ec3);
        A5Q5::ScrollMessageCallback(pQuest, &tWrong);
        CHECK_FALSE(Has(pRecord, QUEST_RiteOfPassage, l.eStep));
        D2QuestArgStrc tLine = NpcMessage(pGame, p->pUnit, l.pNpc, l.nNpc, l.nMessage);
        A5Q5::ScrollMessageCallback(pQuest, &tLine);
        CHECK(Has(pRecord, QUEST_RiteOfPassage, l.eStep));
    }
    D2QuestArgStrc tCharge2 = NpcMessage(pGame, p->pUnit, tMalah.Get(), kMalah, 0x4eb9);
    A5Q5::ScrollMessageCallback(pQuest, &tCharge2);
    D2QuestArgStrc tAltar = NpcMessage(pGame, p->pUnit, tQual.Get(), kQualKehk, 0x4ec9);
    A5Q5::ScrollMessageCallback(pQuest, &tAltar);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x04));

    // Gossip once Completed: an npc whose step is set and the quest just done -> row 3; step set, not
    // just done -> nothing; step missing -> row 5.
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    for (const Line & l : aLines) {
        CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, l.pNpc).empty());
    }
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_JustCompleted);
    for (const Line & l : aLines) {
        CHECK(!GossipStrings(pQuest, 3, l.nNpc).empty());
        CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, l.pNpc) == GossipStrings(pQuest, 3, l.nNpc));
    }
    for (const Line & l : aLines) {
        D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_RiteOfPassage, l.eStep);
        CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, l.pNpc) == GossipStrings(pQuest, 5, l.nNpc));
    }
    CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, tStatue.Get()).empty());
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    // Before completion: a statue npc adds row 4 while the Ancients are not active, then the state row
    // {-1, 0, 1, 2, 3, 4, 0}[state]; closed -> nothing.
    pQuest->nStateFlag = 2;
    pBlock->bAncientsActive = 0;
    std::vector<int> aStatue = GossipStrings(pQuest, 4, MonsterUnitAncientStatue1);
    const std::vector<int> aRow1 = GossipStrings(pQuest, 1, MonsterUnitAncientStatue1);
    aStatue.insert(aStatue.end(), aRow1.begin(), aRow1.end());
    CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, tStatue.Get()) == aStatue);
    pBlock->bAncientsActive = 1;
    CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, tStatue.Get()) == aRow1);
    CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, tQual.Get()) == GossipStrings(pQuest, 1, kQualKehk));
    pQuest->nStateFlag = 0;
    CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, tQual.Get()).empty());
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 2;
    CHECK(Gossip(A5Q5::NpcActivateCallback, pQuest, *p, tQual.Get()).empty());
    pQuest->bIsNotIntroduction = 1;

    // Leaving Harrogath at state 2: the player leaves the list, state 3, journal 1, Step0x03.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tOut = MakeLevelArg(pGame, p->pUnit, LEVEL_Harrogath, 0x6e);
    A5Q5::ChangedLevelCallback(pQuest, &tOut);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(p->pUnit)));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x03));
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    // Completed player at state 2: nothing; closed quest: nothing.
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    pQuest->nStateFlag = 2;
    A5Q5::ChangedLevelCallback(pQuest, &tOut);
    CHECK(pQuest->nStateFlag == 2);
    ClearQuest(pRecord, QUEST_RiteOfPassage);
    pQuest->bIsNotIntroduction = 0;
    A5Q5::ChangedLevelCallback(pQuest, &tOut);
    CHECK(pQuest->nStateFlag == 2);
    pQuest->bIsNotIntroduction = 1;
    // Entering the summit (0x78) at state 2: state 3 and the steps synced.
    D2QuestArgStrc tSummit = MakeLevelArg(pGame, p->pUnit, 0x77, LEVEL_ArreatSummit);
    A5Q5::ChangedLevelCallback(pQuest, &tSummit);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x03));
    // Past state 2 with journal below 2: journal 2.
    pQuest->nStateFlag = 4;
    pQuest->nStateFlagPrev = 1;
    A5Q5::ChangedLevelCallback(pQuest, &tSummit);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->nStateFlag == 4);
    // The summit door, known and in mode 0, opens (mode 2) on entry while the Ancients live.
    UNIT * pDoor = MakeObject(*p, kStatueTalic, 6, 2);
    REQUIRE(pDoor != nullptr);
    pBlock->bAncientsDefeated = 0;
    pBlock->bSummitDoorInitialized = 1;
    pBlock->nSummitDoorGUID = UnitGetId(pDoor);
    pBlock->nSummitDoorObjectMode = 0;
    A5Q5::ChangedLevelCallback(pQuest, &tSummit);
    CHECK(pBlock->nSummitDoorObjectMode == 2);
    CHECK(UnitGetMode(pDoor) == OBJECT_MODE_OPERATING);
    ClearQuest(pRecord, QUEST_RiteOfPassage);
}

TEST_CASE("quests: A5Q5 the altar wakes the statues and the third Ancient's death completes the rite") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q5Fight");
    REQUIRE(p);
    REQUIRE(p->Ok());
    TestPlayer tFar(0, "qa5q5FightFar");
    REQUIRE(tFar.Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Rite(pGame);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRecord = Record(*p);
    ScopedNpc tMalah(*p, kMalah);
    REQUIRE(tMalah.Get() != nullptr);
    PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(p->pUnit));
    pQuest->bIsNotIntroduction = 1;
    memset(pBlock, 0, sizeof(*pBlock));

    // The statues: each init records its GUID in its slot (Talic 0, Madawc 1, Korlic 2) and takes the
    // slot's mode.
    UNIT * apStatue[3] = {MakeObject(*p, kStatueTalic, 4, 4), MakeObject(*p, kStatueMadawc, 6, 4), MakeObject(*p, kStatueKorlic, 8, 4)};
    REQUIRE(apStatue[0] != nullptr);
    REQUIRE(apStatue[1] != nullptr);
    REQUIRE(apStatue[2] != nullptr);
    PortalFlagReset tFlag0(D2Common::Units::UnitGetRoom(apStatue[0]));
    PortalFlagReset tFlag1(D2Common::Units::UnitGetRoom(apStatue[1]));
    PortalFlagReset tFlag2(D2Common::Units::UnitGetRoom(apStatue[2]));
    pBlock->anStatueMode[0] = 0;
    pBlock->anStatueMode[1] = 1;
    pBlock->anStatueMode[2] = 0;
    D2ObjectInitFnArg tInit0 = InitArg(*p, apStatue[0]);
    D2ObjectInitFnArg tInit1 = InitArg(*p, apStatue[1]);
    D2ObjectInitFnArg tInit2 = InitArg(*p, apStatue[2]);
    A5Q5::InitFuncAncientStatue2(&tInit0);
    A5Q5::InitFuncAncientStatue3(&tInit1);
    A5Q5::InitFuncAncientStatue1(&tInit2);
    CHECK(pBlock->anStatueObjectGUID[0] == (int)UnitGetId(apStatue[0]));
    CHECK(pBlock->anStatueObjectGUID[1] == (int)UnitGetId(apStatue[1]));
    CHECK(pBlock->anStatueObjectGUID[2] == (int)UnitGetId(apStatue[2]));
    CHECK(UnitGetMode(apStatue[1]) == OBJECT_MODE_OPERATING);
    // A statue init on an object of another class records the slot but sets no mode.
    D2ObjectInitFnArg tInitOther = InitArg(*p, tMalah.Get());
    pBlock->anStatueObjectGUID[2] = 0;
    A5Q5::InitFuncAncientStatue1(&tInitOther);
    CHECK(pBlock->anStatueObjectGUID[2] == (int)UnitGetId(tMalah.Get()));
    pBlock->anStatueObjectGUID[2] = UnitGetId(apStatue[2]);
    D2Common::Units::ChangeAnimMode(apStatue[1], OBJECT_MODE_NEUTRAL);
    pBlock->anStatueMode[1] = 0;

    // 0x4e22 (the altar's challenge): journal 3, then the statues shatter (mode 3, event 7 in 20 frames)
    // and the fight is on.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 1;
    D2QuestArgStrc tChallenge = NpcMessage(pGame, p->pUnit, tMalah.Get(), kQualKehk, 0x4e22);
    A5Q5::ScrollMessageCallback(pQuest, &tChallenge);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pBlock->bAncientsActive == 1);
    CHECK(pBlock->bAncientsFightStarted == 1);
    for (int i = 0; i < 3; i++) {
        CHECK(UnitGetMode(apStatue[i]) == OBJECT_MODE_SPECIAL0);
        CHECK(pBlock->anStatueMode[i] == 3);
        CHECK(HasTimer(pGame, apStatue[i], 7));
        DropTimers(pGame, apStatue[i]);
    }
    // Statues already awake: a second challenge changes nothing.
    pBlock->bAncientsActive = 0;
    A5Q5::ScrollMessageCallback(pQuest, &tChallenge);
    CHECK(pBlock->bAncientsActive == 0);
    pBlock->bAncientsActive = 1;
    // With a resurrection pending it stops before the statues.
    pBlock->nResurrectionCount = 1;
    A5Q5::ScrollMessageCallback(pQuest, &tChallenge);
    pBlock->nResurrectionCount = 0;
    // A statue missing: PrepareAncientsForBattle fails.
    const int nKept = pBlock->anStatueObjectGUID[1];
    pBlock->anStatueObjectGUID[1] = -1;
    CHECK(A5Q5::PrepareAncientsForBattle(pQuest, pBlock) == 0);
    pBlock->anStatueObjectGUID[1] = nKept;

    // The spawn timer: no unit or not a statue -> nothing; each statue raises its superunique Ancient
    // (Talic, Madawc, Korlic) and goes to mode 4.
    A5Q5::SpawnAncientTimer(pQuest, nullptr);
    A5Q5::SpawnAncientTimer(pQuest, tMalah.Get());
    CHECK(pBlock->nSpawnedAncientCount == 0);
    for (int i = 0; i < 3; i++) {
        A5Q5::SpawnAncientTimer(pQuest, apStatue[i]);
        DropTimers(pGame, apStatue[i]);
    }
    REQUIRE(pBlock->nSpawnedAncientCount == 3);
    CHECK(pBlock->nAncientsAlive == 3);
    CHECK(pBlock->bAncientsSpawned == 1);
    for (int i = 0; i < 3; i++) {
        CHECK(UnitGetMode(apStatue[i]) == OBJECT_MODE_SPECIAL1);
        CHECK(pBlock->anStatueMode[i] == 4);
        CHECK(pBlock->abAncientSpawned[i] == 1);
    }
    // A statue in mode 4 (GetHit) spawns no fourth.
    A5Q5::SpawnAncientTimer(pQuest, apStatue[0]);
    CHECK(pBlock->nSpawnedAncientCount == 3);
    UNIT * apAncient[3];
    for (int i = 0; i < 3; i++) {
        apAncient[i] = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, pBlock->anAncientMonsterGUID[i]);
        REQUIRE(apAncient[i] != nullptr);
        CHECK(UnitGetClass(apAncient[i]) >= 0x21c);
        CHECK(UnitGetClass(apAncient[i]) <= 0x21e);
        CHECK(A5Q5::FindAncientByClassId(pGame, UnitGetClass(apAncient[i])) == apAncient[i]);
    }
    CHECK(A5Q5::AreAncientsReadyToFight(pGame) == 0);

    // The kills. Not active -> nothing.
    pBlock->bAncientsActive = 0;
    D2QuestArgStrc tKill0 = MakeArg(pGame, 8, p->pUnit, apAncient[0]);
    A5Q5::MonsterKilledCallback(pQuest, &tKill0);
    CHECK(pBlock->nAncientsAlive == 3);
    pBlock->bAncientsActive = 1;
    // A kill that is not an Ancient arms the reset timer only.
    D2QuestArgStrc tKillOther = MakeArg(pGame, 8, p->pUnit, tMalah.Get());
    A5Q5::MonsterKilledCallback(pQuest, &tKillOther);
    CHECK(pBlock->bResetTimerAdded == 1);
    CHECK(pBlock->nAncientsAlive == 3);
    // The killer is level 20 with the experience of that level: the reward is min(1,400,000, the gap to
    // level 21) on normal (RewardExperienceFromAncients, Experience.txt).
    SetLevel(p->pUnit, 20);
    const uint32_t nExp20 = D2Common::DATATBLS::DataTbls::ExperienceGetLineLevel(4, 20);
    const uint32_t nExp21 = D2Common::DATATBLS::DataTbls::ExperienceGetLineLevel(4, 21);
    D2Common::Stats::StatsEx::SetUnitStat(p->pUnit, UNITSTAT_experience, (int32_t)nExp20, 0);
    D2Common::Stats::StatsEx::SetUnitStat(p->pUnit, UNITSTAT_nextexp, (int32_t)nExp21, 0);
    const uint32_t nGain = nExp21 - nExp20 < 1400000 ? nExp21 - nExp20 : 1400000;
    p->Drain();
    for (int i = 0; i < 3; i++) {
        D2QuestArgStrc tKill = MakeArg(pGame, 8, p->pUnit, apAncient[i]);
        A5Q5::MonsterKilledCallback(pQuest, &tKill);
        CHECK(pBlock->nAncientsAlive == 2 - i);
        // Each Ancient class marks its statue slot dead: 0x21d -> 0, 0x21e -> 1, 0x21c -> 2.
        const int nSlot = UnitGetClass(apAncient[i]) == 0x21d ? 0 : UnitGetClass(apAncient[i]) == 0x21e ? 1 : 2;
        CHECK(pBlock->abAncientDead[nSlot] == 1);
    }
    CHECK(HasByte(p->Drain(), 0x89));
    CHECK(pBlock->bAncientsDefeated == 1);
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_RiteOfPassage, QUESTSTATE_JustCompleted));
    CHECK((uint32_t)Stat(p->pUnit, UNITSTAT_experience) == nExp20 + nGain);
    CHECK(Has(Record(tFar), QUEST_RiteOfPassage, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    bool bPortal = false;
    for (UNIT * pObject : NewUnits(pGame, UNIT_OBJECT, std::vector<uint32_t>())) {
        bPortal = bPortal || UnitGetClass(pObject) == 0x231;
    }
    CHECK(bPortal);
    CHECK(A5Q5::AreAncientsReadyToFight(pGame) == 1);

    // ResetAncientsStatues: each dead slot's statue goes back to mode 1 with event 1 armed, slot mode 2.
    CHECK(A5Q5::ResetAncientsStatues(pGame, pQuest) == 1);
    CHECK(pBlock->bResetTimerAdded == 0);
    for (int i = 0; i < 3; i++) {
        CHECK(pBlock->abAncientDead[i] == 0);
        CHECK(pBlock->anStatueMode[i] == 2);
        CHECK(UnitGetMode(apStatue[i]) == OBJECT_MODE_OPERATING);
        CHECK(HasTimer(pGame, apStatue[i], 1));
        DropTimers(pGame, apStatue[i]);
    }
    // A dead slot whose statue is gone: returns 0 and keeps the timer guard.
    pBlock->bResetTimerAdded = 1;
    pBlock->abAncientDead[1] = 1;
    pBlock->anStatueObjectGUID[1] = -1;
    CHECK(A5Q5::ResetAncientsStatues(pGame, pQuest) == 0);
    CHECK(pBlock->bResetTimerAdded == 1);
    pBlock->anStatueObjectGUID[1] = nKept;
    pBlock->abAncientDead[1] = 0;

    // The arena reset (spawn timer with a resurrection pending): every spawned Ancient is killed and taken
    // out of its room, the counts drop, the statues and the altar go back to mode 0.
    pBlock->nResurrectionCount = 1;
    pBlock->anStatueMode[0] = 0;
    D2Common::Units::ChangeAnimMode(apStatue[0], OBJECT_MODE_NEUTRAL);
    pBlock->nAltarGUID = UnitGetId(apStatue[2]);
    pBlock->nAltarObjectMode = 2;
    pBlock->abAncientSpawned[2] = 1;
    pBlock->anAncientMonsterGUID[2] = -1;
    pBlock->nSpawnedAncientCount = 2;
    A5Q5::SpawnAncientTimer(pQuest, apStatue[0]);
    CHECK(pBlock->bAncientsSpawned == 0);
    CHECK(pBlock->nSpawnedAncientCount == 0);
    CHECK(pBlock->nAncientsAlive == -2);
    for (int i = 0; i < 3; i++) {
        CHECK(pBlock->abAncientSpawned[i] == 0);
        CHECK(pBlock->anStatueMode[i] == 0);
        CHECK(UnitGetMode(apStatue[i]) == OBJECT_MODE_NEUTRAL);
    }
    CHECK(pBlock->nAltarObjectMode == 0);
    CHECK(D2Common::Units::UnitGetRoom(apAncient[0]) == nullptr);
    CHECK(D2Common::Units::UnitGetRoom(apAncient[1]) == nullptr);
    pBlock->nResurrectionCount = 0;
}

TEST_CASE("quests: A5Q5 the summit objects open only for the right record and stage") {
    ENGINE_TEST_REQUIRE_DATA();
    d2game_units::UnitScope tUnits;
    std::unique_ptr<TestPlayer> p = MakeAct5Player(4, "qa5q5Objects");
    REQUIRE(p);
    REQUIRE(p->Ok());
    QuestScope tScope(p->pGame);
    ::SGAMEDATA * pGame = p->pGame;
    D2QuestDataStrc * pQuest = Rite(pGame);
    D2QuestDataA5Q5Strc * pBlock = pQuest->pQuestSpecificData.pA5Q5;
    D2BitBufferStrc * pRecord = Record(*p);
    PortalFlagReset tFlag(D2Common::Units::UnitGetRoom(p->pUnit));
    pQuest->bIsNotIntroduction = 1;
    UNIT * pObject = MakeObject(*p, kStatueTalic, 5, 5);
    REQUIRE(pObject != nullptr);
    PortalFlagReset tObjectFlag(D2Common::Units::UnitGetRoom(pObject));
    D2ObjectInitFnArg tInit = InitArg(*p, pObject);
    D2ObjectOperateFnArg tOp = OperateArg(*p, pObject);

    // The altar init records its GUID and takes the stored mode.
    pBlock->nAltarObjectMode = 1;
    A5Q5::InitFuncAncientsAltar(&tInit);
    CHECK(pBlock->nAltarGUID == (int)UnitGetId(pObject));
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPERATING);
    // The Worldstone Keep door: mode 2 once the rite is done, else 0.
    pBlock->bQuestCompleted = 1;
    A5Q5::InitFuncAncientsDoor(&tInit);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPENED);
    pBlock->bQuestCompleted = 0;
    A5Q5::InitFuncAncientsDoor(&tInit);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    // The summit door: records itself; while the Ancients live it opens (mode 1, stored 2).
    pBlock->bAncientsDefeated = 0;
    pBlock->nSummitDoorObjectMode = 0;
    A5Q5::InitFuncSummitDoor(&tInit);
    CHECK(pBlock->bSummitDoorInitialized == 1);
    CHECK(pBlock->nSummitDoorGUID == (int)UnitGetId(pObject));
    CHECK(pBlock->nSummitDoorObjectMode == 2);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPERATING);
    // Ancients dead: it keeps the stored mode.
    pBlock->bAncientsDefeated = 1;
    pBlock->nSummitDoorObjectMode = 0;
    A5Q5::InitFuncSummitDoor(&tInit);
    CHECK(pBlock->nSummitDoorObjectMode == 0);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);

    // The trigger-sound objects only play the locked sound.
    CHECK(A5Q5::OperateFuncAncientsTriggerSound1(&tOp) == 0);
    CHECK(A5Q5::OperateFuncAncientsTriggerSound2(&tOp) == 0);
    CHECK(A5Q5::OperateFuncAncientsTriggerSound3(&tOp) == 0);

    // The altar: an object not in mode 0 does nothing.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_OPERATING);
    pBlock->nAltarObjectMode = 0;
    p->Drain();
    A5Q5::OperateFuncAncientsAltarActivate(&tOp);
    CHECK(pBlock->nAltarObjectMode == 0);
    // Mode 0, open quest below state 2: the challenge (0x27 with 0x4e22), state 2, journal 3, altar lit.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 1;
    A5Q5::OperateFuncAncientsAltarActivate(&tOp);
    CHECK(Talked(p->Drain(), UnitGetId(pObject)));
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pBlock->nAltarObjectMode == 2);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPERATING);
    // With a resurrection pending (boots summit portals first) and closed: still the challenge.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
    pBlock->nResurrectionCount = 1;
    pQuest->bIsNotIntroduction = 0;
    A5Q5::OperateFuncAncientsAltarActivate(&tOp);
    CHECK(Talked(p->Drain(), UnitGetId(pObject)));
    pQuest->bIsNotIntroduction = 1;
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
    pQuest->nStateFlag = 3;
    A5Q5::OperateFuncAncientsAltarActivate(&tOp);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Talked(p->Drain(), UnitGetId(pObject)));
    pBlock->nResurrectionCount = 0;
    // From state 4: no challenge, the altar still lights.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
    pQuest->nStateFlag = 4;
    pBlock->nAltarObjectMode = 0;
    A5Q5::OperateFuncAncientsAltarActivate(&tOp);
    CHECK_FALSE(Talked(p->Drain(), UnitGetId(pObject)));
    CHECK(pBlock->nAltarObjectMode == 2);

    // The altar query: Completed without Step0x04 -> the 0x4ec9 line (0x27); otherwise nothing.
    CHECK(A5Q5::OperateFuncAncientsQuestStateQuery(&tOp) == 0);
    CHECK_FALSE(Talked(p->Drain(), UnitGetId(pObject)));
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Completed);
    A5Q5::OperateFuncAncientsQuestStateQuery(&tOp);
    CHECK(Talked(p->Drain(), UnitGetId(pObject)));
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_Step0x04);
    A5Q5::OperateFuncAncientsQuestStateQuery(&tOp);
    CHECK_FALSE(Talked(p->Drain(), UnitGetId(pObject)));
    ClearQuest(pRecord, QUEST_RiteOfPassage);

    // The Worldstone portal: locked without Completed/RewardAwaits, and while the Ancients live.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
    pBlock->bAncientsDefeated = 0;
    A5Q5::OperateFuncWorldstonePortalActivate(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    Set(pRecord, QUEST_RiteOfPassage, QUESTSTATE_RewardAwaits);
    A5Q5::OperateFuncWorldstonePortalActivate(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    pQuest->bIsNotIntroduction = 0;
    pBlock->bAncientsSpawned = 1;
    A5Q5::OperateFuncWorldstonePortalActivate(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    pBlock->bAncientsSpawned = 0;
    pQuest->bIsNotIntroduction = 1;
    // Ancients dead, portal in mode 0: it opens (mode 1) with event 1 armed.
    pBlock->bAncientsDefeated = 1;
    A5Q5::OperateFuncWorldstonePortalActivate(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPERATING);
    CHECK(HasTimer(pGame, pObject, 1));
    DropTimers(pGame, pObject);
    // Mode 1 (operating): nothing more.
    A5Q5::OperateFuncWorldstonePortalActivate(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPERATING);
    ClearQuest(pRecord, QUEST_RiteOfPassage);

    // The stair portal: mode 0 with the Ancients alive opens to mode 1 (stored 2).
    pBlock->bAncientsDefeated = 0;
    pBlock->nSummitDoorObjectMode = 0;
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);
    A5Q5::OperateFuncWorldstoneStairPortal(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPERATING);
    CHECK(pBlock->nSummitDoorObjectMode == 2);
    // Mode 1 with the Ancients alive: locked, back to mode 2.
    A5Q5::OperateFuncWorldstoneStairPortal(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPENED);
    // Mode 2 with the Ancients alive: locked twice over, stays 2.
    A5Q5::OperateFuncWorldstoneStairPortal(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_OPENED);
    // Mode 2, Ancients dead and spawned: closes to mode 0, stored 0.
    pBlock->bAncientsDefeated = 1;
    pBlock->bAncientsSpawned = 1;
    pBlock->nSummitDoorObjectMode = 2;
    A5Q5::OperateFuncWorldstoneStairPortal(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    CHECK(pBlock->nSummitDoorObjectMode == 0);
    // Mode 1 with the Ancients dead: mode 0.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_OPERATING);
    pBlock->nSummitDoorObjectMode = 2;
    A5Q5::OperateFuncWorldstoneStairPortal(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    CHECK(pBlock->nSummitDoorObjectMode == 0);
    // Mode 3: nothing.
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_SPECIAL0);
    A5Q5::OperateFuncWorldstoneStairPortal(&tOp);
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_SPECIAL0);
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_NEUTRAL);

    // The player-leaves hook drops the GUID.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(p->pUnit));
    D2QuestArgStrc tGone = MakeArg(pGame, 10, p->pUnit, nullptr);
    A5Q5::PlayerLeavesGameCallback(pQuest, &tGone);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(p->pUnit)));
}
