// Redivivus' own code, not recovered from any Blizzard binary.
//
// A4Q2 Terror's End (Source/D2Game/Quests/A4Q2.cpp, its seal operate functions in
// Quests/A4Q2Seals.cpp and the three A4Q2 helpers filed under A4Q3) driven through its callbacks,
// object functions and timer with players in the Pandemonium Fortress. Expected values are the
// branches of the 1.14d functions, the gossip table (D2Game.cpp A4Q2::aNpcGossipData) and
// docs/quests.md (Act IV table, O39-O43).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Quests/A4Q2.h"
#include "Source/D2Game/Quests/A4Q3.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Game/Event.h"

using namespace d2game_quests_a4;
using D2GamePlayersQuestTest::GossipStrings;
using D2GamePlayersQuestTest::MakeArg;
using D2GamePlayersQuestTest::Quest;
using D2GamePlayersQuestTest::QuestScope;

namespace D2Game::Quests::QUESTS {
BOOL __fastcall OperateFuncA4Q2DiabloSealCreateGlow1(D2ObjectOperateFnArg * pOperation);
BOOL __fastcall OperateFuncA4Q2DiabloSealCreateGlow2(D2ObjectOperateFnArg * pOperation);
BOOL __fastcall OperateFuncA4Q2DiabloSealCreateGlow3(D2ObjectOperateFnArg * pOperation);
}  // namespace D2Game::Quests::QUESTS

namespace {

namespace A4Q2 = D2Game::Quests::QUESTS::A4Q2;
namespace A4Q3 = D2Game::Quests::QUESTS::A4Q3;
constexpr int16_t kTyrael = 0xf6 + 0x79;  // 0x16f tyrael2
constexpr int16_t kCain = 0xf6;           // cain4 (named Hadriel in the callback comments)
constexpr int kDiablo = 0xf3;             // MonStats row 243
constexpr int kLastPortal = 0x236;        // objects.txt 566, the red portal to Harrogath
constexpr int kSeal1 = 0x188;             // objects.txt 392..396, the Chaos Sanctuary seals

void ClearTerrorsEnd(D2BitBufferStrc * pRecord) {
    for (int e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_TerrorsEnd, (eD2QuestState)e);
    }
}

D2ObjectOperateFnArg Operate(::SGAMEDATA * pGame, D2UnitStrc * pVictim, D2UnitStrc * pAttacker, int nClass) {
    D2ObjectOperateFnArg t;
    memset(&t, 0, sizeof(t));
    t.sArg.pGame = pGame;
    t.sArg.pVictim = pVictim;
    t.pAttacker = pAttacker;
    t.nObjectClassId = nClass;
    return t;
}

D2ObjectInitFnArg Init(::SGAMEDATA * pGame, D2UnitStrc * pObject) {
    D2ObjectInitFnArg t;
    memset(&t, 0, sizeof(t));
    t.pGame = pGame;
    t.pObject = pObject;
    if (pObject) {
        t.pRoom = D2Common::Units::UnitGetRoom(pObject);
        t.nX = D2Common::Units::GetXPosFromDynamicPathUnit(pObject);
        t.nY = D2Common::Units::GetYPosFromDynamicPathUnit(pObject);
    }
    return t;
}

// Restores the game's expansion flag after a case looked at the classic branches.
struct ExpansionScope {
    ::SGAMEDATA * pGame;
    int nWas;
    ExpansionScope(::SGAMEDATA * p, int nNow) : pGame(p), nWas(p->bExpansion) { pGame->bExpansion = nNow; }
    ~ExpansionScope() { pGame->bExpansion = nWas; }
};

}  // namespace

TEST_CASE("quests: A4Q2 InitData wires the Terror's End slot") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    D2QuestDataStrc tQuest;
    memset(&tQuest, 0, sizeof(tQuest));
    tQuest.pGame = pGame;
    tQuest.nStateFlag = 7;
    A4Q2::InitData(&tQuest);
    CHECK(tQuest.bIsActive == 1);
    CHECK(tQuest.nStateFlag == 0);
    CHECK(tQuest.nQuestIdReal == QUEST_TerrorsEnd);
    CHECK(tQuest.nInitNo == 4);
    CHECK(tQuest.fpActiveFilter == A4Q2::ActiveFilter);
    CHECK(tQuest.fpSequenceFilter == A4Q2::SequenceFilter);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0] == A4Q2::NpcActivateCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[2] == A4Q2::NpcDeactivateCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[3] == A4Q2::ChangedLevelCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[8] == A4Q2::KillHandlerCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0xb] == A4Q2::ScrollMessageCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0xd] == A4Q2::PlayerStartedGameCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0xe] == A4Q2::PlayerJoinedGameCallback);
    REQUIRE(tQuest.pQuestSpecificData.pA4Q2 != nullptr);
    CHECK(tQuest.pQuestSpecificData.pA4Q2->nSealBossKillCount == 0);
    CHECK(GossipStrings(&tQuest, 0, kTyrael) == std::vector<int>{0x2a9});
}

TEST_CASE("quests: A4Q2 Tyrael's and Cain's messages set the Terror's End steps and open the portal") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 0, "qa4TeMsg");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pTyrael = SpawnNear(pGame, tPlayer.pUnit, kTyrael);
    REQUIRE(pTyrael != nullptr);
    ClearTerrorsEnd(pRecord);
    pQuest->nStateFlag = 1;
    pBlock->bTyraelTalked = 0;
    pBlock->bPortalSpawned = 0;
    pBlock->bExpansionPortalCheck = 1;
    tPlayer.Drain();

    // Tyrael 0x2a9 (a4q2.cpp:0xe1): latch, state 2, Step0x02 by PlayerUpdateTerrorsEndState, gossip.
    D2QuestArgStrc tAccept = Message(pGame, tPlayer.pUnit, pTyrael, kTyrael, 0x2a9);
    A4Q2::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pBlock->bTyraelTalked == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x02));
    CHECK(Contains(tPlayer.Drain(), TalkPacket(pTyrael)));
    // 0x2ac clears Step0x07; Cain 0x2ad clears Step0x06, 0x4e21 sets Step0x08.
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x07);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x06);
    D2QuestArgStrc t2ac = Message(pGame, tPlayer.pUnit, pTyrael, kTyrael, 0x2ac);
    A4Q2::ScrollMessageCallback(pQuest, &t2ac);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x07));
    D2QuestArgStrc t2ad = Message(pGame, tPlayer.pUnit, nullptr, kCain, 0x2ad);
    A4Q2::ScrollMessageCallback(pQuest, &t2ad);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x06));
    D2QuestArgStrc t4e21 = Message(pGame, tPlayer.pUnit, nullptr, kCain, 0x4e21);
    A4Q2::ScrollMessageCallback(pQuest, &t4e21);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x08));
    // Tyrael 20000 in an expansion game: Step0x09 and SpawnDiabloPortal: object 566 five tiles east of
    // Tyrael (FindSpawnableLocation), bPortalSpawned set, bExpansionPortalCheck cleared.
    D2QuestArgStrc t20000 = Message(pGame, tPlayer.pUnit, pTyrael, kTyrael, 20000);
    A4Q2::ScrollMessageCallback(pQuest, &t20000);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09));
    CHECK(pBlock->bPortalSpawned == 1);
    CHECK(pBlock->bExpansionPortalCheck == 0);
    REQUIRE(tUnits.AddedOfClass(UNIT_OBJECT, kLastPortal).size() == 1);
    D2UnitStrc * pPortal = tUnits.AddedOfClass(UNIT_OBJECT, kLastPortal)[0];
    CHECK((pPortal->eUnitFlags & (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT)) == (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT));
    // A second 20000: the portal exists, no second one.
    A4Q2::ScrollMessageCallback(pQuest, &t20000);
    CHECK(tUnits.AddedOfClass(UNIT_OBJECT, kLastPortal).size() == 1);
    // In a classic game 20000 does nothing.
    {
        ExpansionScope tClassic(pGame, 0);
        Unset(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09);
        A4Q2::ScrollMessageCallback(pQuest, &t20000);
        CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09));
    }

    // NpcDeactivateCallback: Tyrael with the latch -> journal 1, latch cleared; with the expansion check
    // pending and no portal it spawns one.
    pQuest->nStateFlagPrev = 0;
    pBlock->bPortalSpawned = 0;
    pBlock->bExpansionPortalCheck = 1;
    D2QuestArgStrc tClose = MakeArg(pGame, 2, tPlayer.pUnit, pTyrael);
    A4Q2::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bTyraelTalked == 0);
    CHECK(pBlock->bPortalSpawned == 1);
    CHECK(tUnits.AddedOfClass(UNIT_OBJECT, kLastPortal).size() == 2);
    // Another target: nothing.
    pQuest->nStateFlagPrev = 0;
    pBlock->bTyraelTalked = 1;
    D2QuestArgStrc tSelf = MakeArg(pGame, 2, tPlayer.pUnit, tPlayer.pUnit);
    A4Q2::NpcDeactivateCallback(pQuest, &tSelf);
    CHECK(pQuest->nStateFlagPrev == 0);
    CHECK(pBlock->bTyraelTalked == 1);
}

TEST_CASE("quests: A4Q2 gossip follows the stage and the expansion follow-up steps") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "qa4TeGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pTyrael = SpawnNear(pGame, tPlayer.pUnit, kTyrael);
    D2UnitStrc * pCain = SpawnNear(pGame, tPlayer.pUnit, kCain, -3, 3);
    REQUIRE(pTyrael != nullptr);
    REQUIRE(pCain != nullptr);
    ClearTerrorsEnd(pRecord);
    pQuest->bIsNotIntroduction = 1;
    auto Says = [&](D2UnitStrc * pNpc) { return Gossip(A4Q2::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pNpc); };

    // gdwQ14QuestStateMessages {-1,0,1,-1,-1}: state 1 -> row 0 (0x2a9), state 2 -> row 1 (Tyrael
    // 0x2ab, Cain 0x2aa), state 3 and state 0 silent.
    pQuest->nStateFlag = 1;
    CHECK(Says(pTyrael) == std::vector<int>{0x2a9});
    pQuest->nStateFlag = 2;
    CHECK(Says(pTyrael) == std::vector<int>{0x2ab});
    CHECK(Says(pCain) == std::vector<int>{0x2aa});
    pQuest->nStateFlag = 3;
    CHECK(Says(pTyrael).empty());
    pQuest->nStateFlag = 0;
    CHECK(Says(pTyrael).empty());
    // State 4 needs JustCompleted (row index 4 is past the table: -1, silent either way).
    pQuest->nStateFlag = 4;
    CHECK(Says(pTyrael).empty());
    pQuest->nStateFlag = 1;
    pQuest->bIsNotIntroduction = 0;
    CHECK(Says(pTyrael).empty());
    pQuest->bIsNotIntroduction = 1;

    // Expansion, Completed: without Step0x09 Tyrael row 4, Cain row 5; without Step0x08 Cain row 4,
    // Tyrael row 5. No dedupe in AddNewGossipText, so with neither bit Tyrael says 0x4e20 twice.
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    CHECK(Says(pTyrael) == (std::vector<int>{0x4e20, 0x4e20}));
    CHECK(Says(pCain) == (std::vector<int>{0x4e21, 0x4e21}));
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09);
    CHECK(Says(pTyrael) == std::vector<int>{0x4e20});
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x08);
    CHECK(Says(pTyrael).empty());
    CHECK(Says(pCain).empty());

    // Classic: Step0x07 -> Tyrael row 2 (0x2ac), Cain row 3 (0x2ad); Step0x06 -> Cain row 2, Tyrael row 3.
    {
        ExpansionScope tClassic(pGame, 0);
        ClearTerrorsEnd(pRecord);
        Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x07);
        CHECK(Says(pTyrael) == std::vector<int>{0x2ac});
        CHECK(Says(pCain) == std::vector<int>{0x2ad});
        Unset(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x07);
        Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x06);
        CHECK(Says(pCain) == std::vector<int>{0x2ad});
        CHECK(Says(pTyrael) == std::vector<int>{0x2ac});
        CHECK(Says(tPlayer.pUnit).empty());
        // Classic and Completed with neither step: silent.
        Unset(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x06);
        Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
        CHECK(Says(pTyrael).empty());
        // A Step0x07 record with nobody to hear it.
        Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x07);
        CHECK(Says(tPlayer.pUnit).empty());
    }
}

TEST_CASE("quests: A4Q2 the active filter for Tyrael and Cain in both game types") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "qa4TeActive");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearTerrorsEnd(pRecord);
    auto Active = [&](int nNpc) { return A4Q2::ActiveFilter(pQuest, nNpc, tPlayer.pUnit, pRecord, nullptr); };
    pQuest->nStateFlag = 1;
    CHECK(Active(kTyrael));
    CHECK_FALSE(Active(kCain));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(Active(kTyrael));
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_FinishedInPreviousGame);
    pQuest->nStateFlag = 1;
    CHECK_FALSE(Active(kTyrael));
    // Expansion, Completed: Tyrael until Step0x09, Cain until Step0x08.
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    CHECK(Active(kTyrael));
    CHECK(Active(kCain));
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x08);
    CHECK_FALSE(Active(kTyrael));
    CHECK_FALSE(Active(kCain));
    CHECK_FALSE(Active(0x198));
    // Classic, Completed: Tyrael while Step0x07, Cain while Step0x06.
    ExpansionScope tClassic(pGame, 0);
    CHECK_FALSE(Active(kTyrael));
    CHECK_FALSE(Active(kCain));
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x07);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x06);
    CHECK(Active(kTyrael));
    CHECK(Active(kCain));
}

TEST_CASE("quests: A4Q2 entering the Chaos Sanctuary and leaving the fortress move to state 3") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 2, "qa4TeLevel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearTerrorsEnd(pRecord);
    pQuest->bIsNotIntroduction = 1;

    // From 103 at state 2: state 3, journal 1 (no broadcast), and the sync writes Step0x03 (journal 1).
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tLeave = Level(pGame, tPlayer.pUnit, 0x67, 104);
    A4Q2::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x03));
    // Completed: the 103 branch stops.
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    A4Q2::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    // Entering 108 (0x6c), introduced: state 3 from 1, journal 1 from 0 (broadcast), sync.
    ClearTerrorsEnd(pRecord);
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tChaos = Level(pGame, tPlayer.pUnit, 107, 0x6c);
    A4Q2::ChangedLevelCallback(pQuest, &tChaos);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    // Entering 108 at state 3 with journal 2: no change; the sync then writes Step0x04 (journal not 1).
    pQuest->nStateFlagPrev = 2;
    A4Q2::ChangedLevelCallback(pQuest, &tChaos);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x04));
    // Not introduced: 108 does nothing.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 1;
    A4Q2::ChangedLevelCallback(pQuest, &tChaos);
    CHECK(pQuest->nStateFlag == 1);
    // PlayerUpdateTerrorsEndState: state 2 -> Step0x02; Completed -> nothing; state 1 -> nothing.
    ClearTerrorsEnd(pRecord);
    pQuest->nStateFlag = 2;
    CHECK(A4Q2::PlayerUpdateTerrorsEndState(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x02));
    ClearTerrorsEnd(pRecord);
    pQuest->nStateFlag = 1;
    A4Q2::PlayerUpdateTerrorsEndState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    A4Q2::PlayerUpdateTerrorsEndState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x02));
    // SequenceFilter: introduced at 0 -> 1; returns true always.
    pQuest->nStateFlag = 0;
    pQuest->bIsNotIntroduction = 1;
    CHECK(A4Q2::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 3;
    CHECK(A4Q2::SequenceFilter(pQuest));
    CHECK(pQuest->nStateFlag == 3);
}

TEST_CASE("quests: A4Q2 the seals and three seal bosses start Diablo's spawn timer") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 3, "qa4TeSeals");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    D2UnitStrc * pBoss = SpawnNear(pGame, tPlayer.pUnit, kCain);
    REQUIRE(pBoss != nullptr);

    // OperateFuncDiabloSealActivateKillChaos for each seal object 392..396 (mode 0 -> 1): the seal's
    // flag; four seals and no boss kills do not start anything.
    for (int i = 0; i < 5; i++) {
        D2UnitStrc * pSeal = ObjectNear(pGame, tPlayer.pUnit, kSeal1 + i, 2 + i, -3);
        REQUIRE(pSeal != nullptr);
        CHECK(UnitGetMode(pSeal) == 0);
        D2ObjectOperateFnArg tOp = Operate(pGame, pSeal, tPlayer.pUnit, kSeal1 + i);
        CHECK(A4Q2::OperateFuncDiabloSealActivateKillChaos(&tOp) == 0);
        CHECK(UnitGetMode(pSeal) == 1);
        CHECK(pBlock->abSealActivated[i] == 1);
        // An operated seal (mode 1) is not operated again.
        pBlock->abSealActivated[i] = 0;
        A4Q2::OperateFuncDiabloSealActivateKillChaos(&tOp);
        CHECK(pBlock->abSealActivated[i] == 0);
        pBlock->abSealActivated[i] = 1;
    }
    CHECK(pBlock->bAllSealsActivated == 0);

    // KillHandlerCallback for non-Diablo units counts the seal bosses; with a seal missing the third
    // kill stops at the seal check.
    pBlock->abSealActivated[2] = 0;
    D2QuestArgStrc tKill = MakeArg(pGame, 8, tPlayer.pUnit, pBoss);
    for (int i = 0; i < 3; i++) {
        A4Q2::KillHandlerCallback(pQuest, &tKill);
    }
    CHECK(pBlock->nSealBossKillCount == 3);
    CHECK(pBlock->bAllSealsActivated == 0);
    // All five seals at the third kill: ActivateAllSealsKillChaos (flag, event 0xc to every player)
    // and QuitGameAfterDia armed with a 1-tick timeout in its spawn phase.
    pBlock->abSealActivated[2] = 1;
    pBlock->nSealBossKillCount = 2;
    tPlayer.Drain();
    A4Q2::KillHandlerCallback(pQuest, &tKill);
    CHECK(pBlock->bAllSealsActivated == 1);
    CHECK(Contains(tPlayer.Drain(), {0x89, 0x0c}));
    CHECK(pBlock->bWaitingForDiabloSpawn == 1);
    CHECK(pBlock->bDiabloSpawnStarted == 1);
    CHECK(pBlock->nDiabloKillTick == 0);
    REQUIRE(pGame->pQuestControl->pTimer != nullptr);
    CHECK(pGame->pQuestControl->pTimer->pfUpdate == A4Q2::QuitGameAfterDia);
    CHECK(pGame->pQuestControl->pTimer->dwTimeout == 1);
    CHECK(A4Q2::GetAllSealsActivated(pGame) == 1);
    // O39: a fourth kill makes the count 4, never 3 again.
    A4Q2::KillHandlerCallback(pQuest, &tKill);
    CHECK(pBlock->nSealBossKillCount == 4);

    // The same trigger from the last seal's operate (count already 3) and from the start point's init.
    D2QuestTimerStrc * pTimer = pGame->pQuestControl->pTimer;
    pBlock->bAllSealsActivated = 0;
    pBlock->bDiabloSpawnStarted = 0;
    pBlock->nSealBossKillCount = 3;
    D2UnitStrc * pSeal = ObjectNear(pGame, tPlayer.pUnit, kSeal1 + 4, -3, -3);
    REQUIRE(pSeal != nullptr);
    D2ObjectOperateFnArg tOp = Operate(pGame, pSeal, tPlayer.pUnit, kSeal1 + 4);
    A4Q2::OperateFuncDiabloSealActivateKillChaos(&tOp);
    CHECK(pBlock->bAllSealsActivated == 1);
    CHECK(pBlock->bDiabloSpawnStarted == 1);
    CHECK(pGame->pQuestControl->pTimer != pTimer);
    pTimer = pGame->pQuestControl->pTimer;

    // InitFuncDiabloStartPoint: records the start point object; with all seals and 3 kills it starts
    // the spawn when it has not started; once Diablo spawned it does nothing.
    D2UnitStrc * pStart = ObjectNear(pGame, tPlayer.pUnit, kSeal1, -4, 2);
    REQUIRE(pStart != nullptr);
    D2ObjectInitFnArg tInit = Init(pGame, pStart);
    pBlock->bAllSealsActivated = 0;
    pBlock->bDiabloSpawnStarted = 0;
    A4Q2::InitFuncDiabloStartPoint(&tInit);
    CHECK(pBlock->bWaitingForSealSpawn == 1);
    CHECK(pBlock->nSealObjectGUID == (int)UnitGetId(pStart));
    CHECK(pBlock->bAllSealsActivated == 1);
    CHECK(pGame->pQuestControl->pTimer != pTimer);
    pTimer = pGame->pQuestControl->pTimer;
    // Started already: no new timer.
    pBlock->bAllSealsActivated = 0;
    A4Q2::InitFuncDiabloStartPoint(&tInit);
    CHECK(pGame->pQuestControl->pTimer == pTimer);
    // A seal missing or a kill count other than 3: only the start point is recorded.
    pBlock->nSealBossKillCount = 2;
    pBlock->bAllSealsActivated = 0;
    A4Q2::InitFuncDiabloStartPoint(&tInit);
    CHECK(pBlock->bAllSealsActivated == 0);
    pBlock->abSealActivated[0] = 0;
    A4Q2::InitFuncDiabloStartPoint(&tInit);
    CHECK(pBlock->bAllSealsActivated == 0);
    pBlock->bDiabloSpawned = 1;
    pBlock->bWaitingForSealSpawn = 0;
    A4Q2::InitFuncDiabloStartPoint(&tInit);
    CHECK(pBlock->bWaitingForSealSpawn == 0);
    A4Q2::InitFuncSeal(&tInit);
    CHECK(pBlock->bWaitingForSealSpawn == 0);

    // QuitGameAfterDia in the spawn phase: counts ticks; at the 10th with a start point Diablo spawns
    // there (SpawnDiablo: resurrect+init flags, bDiabloSpawned) and the timer is done.
    pBlock->bDiabloSpawned = 0;
    pBlock->bWaitingForDiabloSpawn = 1;
    pBlock->bWaitingForSealSpawn = 1;
    pBlock->bDiabloSpawnStarted = 1;
    pBlock->nDiabloKillTick = 0;
    for (int i = 1; i < 10; i++) {
        CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 0);
        CHECK(pBlock->nDiabloKillTick == i);
    }
    CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 1);
    CHECK(pBlock->bWaitingForDiabloSpawn == 0);
    CHECK(pBlock->bDiabloSpawnStarted == 0);
    CHECK(pBlock->bDiabloSpawned == 1);
    const std::vector<D2UnitStrc *> aDiablo = tUnits.AddedOfClass(UNIT_MONSTER, kDiablo);
    REQUIRE(aDiablo.size() == 1);
    CHECK((aDiablo[0]->eUnitFlags & (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT)) == (UNITFLAG_ISRESURRECT | UNITFLAG_ISINIT));
    // O40: with a start point GUID that names no object the timer keeps polling.
    pBlock->bWaitingForDiabloSpawn = 1;
    pBlock->nSealObjectGUID = -2;
    pBlock->nDiabloKillTick = 20;
    CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 0);
    CHECK(pBlock->nDiabloKillTick == 21);
}

TEST_CASE("quests: A4Q2 Diablo's death credits the room, locks out others and arms the end timer") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tKiller(3, 4, "qa4TeKiller");
    REQUIRE(tKiller.Ok());
    D2GamePlayersTest::TestPlayer tAway(5, "qa4TeAway");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tKiller.pGame);
    UnitScope tUnits(tKiller.pGame);
    ::SGAMEDATA * pGame = tKiller.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    D2BitBufferStrc * pRecord = tKiller.Record();
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearTerrorsEnd(pRecord);
    ClearTerrorsEnd(pAway);
    POINT tAt;
    D2Common::Units::GetCoords(tKiller.pUnit, &tAt);
    D2UnitStrc * pDiablo = A4Q2::SpawnDiablo(pGame, D2Common::Units::UnitGetRoom(tKiller.pUnit), tAt.x + 4, tAt.y + 4, pBlock);
    REQUIRE(pDiablo != nullptr);
    CHECK((int)UnitGetClass(pDiablo) == kDiablo);
    CHECK(pBlock->bDiabloSpawned == 1);
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x04);
    tKiller.Drain();
    tAway.Drain();

    D2QuestArgStrc tKill = MakeArg(pGame, 8, tKiller.pUnit, pDiablo);
    const DWORD dwBefore = GetTickCount();
    A4Q2::KillHandlerCallback(pQuest, &tKill);
    // The kill broadcast flag, the room, the end-timer fields and the timer.
    CHECK(pBlock->bDiabloKilledBroadcast == 1);
    CHECK(A4Q2::IsDiabloSpawned(pGame) == 1);
    CHECK((D2RoomStrc *)pBlock->pDiabloRoom == D2Common::Units::UnitGetRoom(pDiablo));
    CHECK(pBlock->bDiabloKilled == 1);
    CHECK(pBlock->bNeedLeaveServer == 1);
    CHECK(pBlock->bDiabloDeathNotified == 1);
    CHECK(pBlock->bSaveFileSent == 0);
    CHECK(pBlock->bDiabloSpawnStarted == 1);
    CHECK((DWORD)pBlock->nDiabloKillTick - dwBefore < 10000u);
    REQUIRE(pGame->pQuestControl->pTimer != nullptr);
    CHECK(pGame->pQuestControl->pTimer->pfUpdate == A4Q2::QuitGameAfterDia);
    // Journal 0xd; the killer in Diablo's room completes it (SetTerrorsEndCompleted: JustCompleted +
    // Completed, steps cleared; expansion: no Step0x06/07); one completion counted; 0x5d alert 2.
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x04));
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x06));
    CHECK(pBlock->nPlayerCompletionCount == 1);
    CHECK(Contains(tKiller.Drain(), {0x5d, 0x17, 0x02}));
    // The Act I player: CannotComplete and a 0x5d with status 0xc.
    CHECK(Has(pAway, QUEST_TerrorsEnd, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK_FALSE(Has(pAway, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    CHECK(Contains(tAway.Drain(), {0x5d, 0x17, 0x00, 0x0c}));

    // Without a killer: no timer, and the room credit still runs.
    D2QuestTimerStrc * pTimer = pGame->pQuestControl->pTimer;
    ClearTerrorsEnd(pRecord);
    pBlock->bDiabloSpawnStarted = 0;
    D2QuestArgStrc tNoKiller = MakeArg(pGame, 8, nullptr, pDiablo);
    A4Q2::KillHandlerCallback(pQuest, &tNoKiller);
    CHECK(pGame->pQuestControl->pTimer == pTimer);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    // Not introduced with a killer: the end timer only.
    pQuest->bIsNotIntroduction = 0;
    ClearTerrorsEnd(pRecord);
    A4Q2::KillHandlerCallback(pQuest, &tKill);
    CHECK(pGame->pQuestControl->pTimer != pTimer);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
}

TEST_CASE("quests: A4Q2 the end timer saves, re-enters and leaves at 75, 90 and 95 seconds") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4TeTimer");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    // Neither spawning nor killed: done.
    CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 1);
    // Killed just now: wait (0).
    pBlock->bDiabloKilled = 1;
    pBlock->nDiabloKillTick = (int)GetTickCount();
    CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 0);
    CHECK(pBlock->bSaveFileSent == 0);
    // Past 75 s: the save push latch (SendSaveFileToClient), still waiting.
    pBlock->nDiabloKillTick = (int)(GetTickCount() - 80000);
    CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 0);
    CHECK(pBlock->bSaveFileSent == 1);
    // Past 90 s with the death notice pending: cleared (expansion: no re-entry pass); waiting.
    pBlock->bDiabloDeathNotified = 1;
    pBlock->nDiabloKillTick = (int)(GetTickCount() - 91000);
    CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 0);
    CHECK(pBlock->bDiabloDeathNotified == 0);
    // Classic past 90 s: PlayerEnterGame runs for every player (cutscene latch, start point player).
    {
        ExpansionScope tClassic(pGame, 0);
        pBlock->bDiabloDeathNotified = 1;
        D2Common::Units::GetPlayerData(tPlayer.pUnit)->bCutscenePending = 0;
        CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 0);
        CHECK(pBlock->bDiabloDeathNotified == 0);
        CHECK(D2Common::Units::GetPlayerData(tPlayer.pUnit)->bCutscenePending == 1);
        CHECK(pBlock->pPlayerUnit == tPlayer.pUnit);
    }
    // Past 95 s with the leave latch (expansion): all latches cleared and done, no LeaveServer.
    pBlock->bNeedLeaveServer = 1;
    pBlock->bDiabloSpawnStarted = 1;
    pBlock->nDiabloKillTick = (int)(GetTickCount() - 100000);
    CHECK(A4Q2::QuitGameAfterDia(pGame, pQuest) == 1);
    CHECK(pBlock->bDiabloKilled == 0);
    CHECK(pBlock->bNeedLeaveServer == 0);
    CHECK(pBlock->bDiabloSpawnStarted == 0);
}

TEST_CASE("quests: A4Q2 per-player completion, notify and the enter-game packets") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 5, "qa4TePlayer");
    REQUIRE(tPlayer.Ok());
    ActPlayer tMate(3, 6, "qa4TeMate");
    REQUIRE(tMate.Ok());
    D2GamePlayersTest::TestPlayer tAway(0, "qa4TeFar");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2BitBufferStrc * pMate = tMate.Record();
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearTerrorsEnd(pRecord);
    ClearTerrorsEnd(pMate);
    ClearTerrorsEnd(pAway);
    pBlock->nPlayerCompletionCount = 0;

    // PartyMemberSetCompleted: Act I -> nothing; Act IV -> completed, counted.
    A4Q2::PartyMemberSetCompleted(pGame, tAway.pUnit, nullptr);
    CHECK_FALSE(Has(pAway, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    A4Q2::PartyMemberSetCompleted(pGame, tMate.pUnit, nullptr);
    CHECK(Has(pMate, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    CHECK(Has(pMate, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted));
    CHECK(pBlock->nPlayerCompletionCount == 1);
    A4Q2::PartyMemberSetCompleted(pGame, tMate.pUnit, nullptr);
    CHECK(pBlock->nPlayerCompletionCount == 1);
    // Classic: SetTerrorsEndCompleted also sets Step0x06 and Step0x07 (and client status 4).
    {
        ExpansionScope tClassic(pGame, 0);
        A4Q2::PartyMemberSetCompleted(pGame, tPlayer.pUnit, nullptr);
        CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
        CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x06));
        CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x07));
        CHECK(pBlock->nPlayerCompletionCount == 2);
        // IsClassicGameCompleted: classic and Diablo's kill broadcast -> 1 (the classic victory); not
        // yet broadcast -> 0.
        pBlock->bDiabloKilledBroadcast = 1;
        CHECK(A4Q3::IsClassicGameCompleted(pGame) == 1);
        pBlock->bDiabloKilledBroadcast = 0;
        CHECK(A4Q3::IsClassicGameCompleted(pGame) == 0);
    }
    // Expansion: always 0.
    pBlock->bDiabloKilledBroadcast = 1;
    CHECK(A4Q3::IsClassicGameCompleted(pGame) == 0);
    pBlock->bDiabloKilledBroadcast = 0;
    ClearTerrorsEnd(pRecord);

    // PropagateCompletionToParty: the mate (JustCompleted) spreads it to the player in Act IV.
    REQUIRE(MakeParty(pGame, tPlayer.pUnit, tMate.pUnit));
    CHECK(A4Q2::PropagateCompletionToParty(pGame, tMate.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    ClearTerrorsEnd(pRecord);

    // PlayerCheckNearDiablo: the player's own room as Diablo's -> completed; a far room -> nothing.
    pBlock->pDiabloRoom = (uint8_t *)D2Common::Units::UnitGetRoom(tAway.pUnit);
    A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    pBlock->pDiabloRoom = (uint8_t *)D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_RewardAwaits);
    A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    Unset(pRecord, QUEST_TerrorsEnd, QUESTSTATE_RewardAwaits);
    A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    // PartyMemberSetCannotComplete skips Completed records.
    A4Q2::PartyMemberSetCannotComplete(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_CannotCompleteQuestInGame));

    // PlayerNotifyCompleted: finished earlier, not Just/Cannot -> nothing; else 0x5d for 0x17.
    ClearTerrorsEnd(pRecord);
    tPlayer.Drain();
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    A4Q2::PlayerNotifyCompleted(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Contains(tPlayer.Drain(), {0x5d, 0x17}));
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    A4Q2::PlayerNotifyCompleted(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x17}));
    ClearTerrorsEnd(pRecord);
    A4Q2::PlayerNotifyCompleted(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x17}));
    // PlayerCheckCompletionSendState: nothing without JustCompleted.
    A4Q2::PlayerCheckCompletionSendState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Contains(tPlayer.Drain(), {0x5d, 0x17, 0x02}));

    // PlayerEnterGame: not JustCompleted -> the 0x50 quest-special packet with type 0x17; JustCompleted ->
    // back to the fortress town (InitLevel, same act) and 0x5d alert 1.
    D2Common::Units::GetPlayerData(tPlayer.pUnit)->bCutscenePending = 0;
    CHECK(A4Q2::PlayerEnterGame(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(D2Common::Units::GetPlayerData(tPlayer.pUnit)->bCutscenePending == 1);
    CHECK(pBlock->pPlayerUnit == tPlayer.pUnit);
    CHECK(Contains(tPlayer.Drain(), {0x50, 0x17, 0x00}));
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    A4Q2::PlayerEnterGame(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x17, 0x01}));
    CHECK(tPlayer.Act() == 3);

    // EnableHarrogathWaypoint: the Harrogath waypoint (Levels.txt 109) turns on.
    int16_t nWp = 0;
    REQUIRE(D2Common::Waypoints::FindWaypointIdByLevelId(LEVEL_Harrogath, &nWp));
    D2WaypointStrc * pWp = D2Common::Units::GetPlayerData(tPlayer.pUnit)->pWaypoint[pGame->nDifficulty];
    A4Q2::EnableHarrogathWaypoint(pGame, tPlayer.pUnit);
    CHECK(D2Common::Waypoints::CheckWaypoint(pWp, (uint16_t)nWp) != 0);

    // PlayerJoinedGameCallback / PlayerStartedGameCallback: a stale Step0x09 without AbleGoToAct5 is
    // cleared; kept when Act V is open.
    D2QuestArgStrc tJoin = MakeArg(pGame, 0xe, tPlayer.pUnit, nullptr);
    ClearTerrorsEnd(pRecord);
    Unset(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09);
    A4Q2::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09));
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09);
    Set(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed);
    A4Q2::PlayerJoinedGameCallback(pQuest, &tJoin);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09));
    {
        ExpansionScope tClassic(pGame, 0);
        Unset(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed);
        A4Q2::PlayerJoinedGameCallback(pQuest, &tJoin);
        CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09));
    }
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    A4Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x09));
    // Steps: 4 -> (3, journal 2); 3 -> (3, 1); 2 -> (2, 1); Completed/FinishedPrev -> untouched.
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x04);
    A4Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    ClearTerrorsEnd(pRecord);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x03);
    A4Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    ClearTerrorsEnd(pRecord);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Step0x02);
    A4Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    pQuest->nStateFlag = 0;
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_FinishedInPreviousGame);
    A4Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    A4Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
    ClearTerrorsEnd(pRecord);
    A4Q2::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 0);
}

TEST_CASE("quests: A4Q2 the seal glows record the boss points and the seal bosses spawn there") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 2, "qa4TeGlow");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    memset(pBlock, 0, sizeof(*pBlock));
    POINT tAt;
    D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);

    // A4Q2Seals.cpp: glow 1 (seal 392) stores the seal's coords + (-0xc, -0x34) as the Infector point,
    // glow 2 (394) + (-0x27, +0x21) as De Seis', glow 3 (396) + (+0x20, +0x10) as the Vizier's; each
    // places the 0x83 marker there when the point is free and then operates the seal.
    struct Glow {
        BOOL(__fastcall * fp)(D2ObjectOperateFnArg *);
        int nClass;
        int nDx;
        int nDy;
        POINT * pPoint;
        int nSeal;
    };
    const Glow aGlow[3] = {
        {Q::OperateFuncA4Q2DiabloSealCreateGlow1, 0x188, -0xc, -0x34, &pBlock->sInfectorCoords, 0},
        {Q::OperateFuncA4Q2DiabloSealCreateGlow2, 0x18a, -0x27, 0x21, &pBlock->sSeisCoords, 2},
        {Q::OperateFuncA4Q2DiabloSealCreateGlow3, 0x18c, 0x20, 0x10, &pBlock->sVisierCoords, 4},
    };
    int nPlaced = 0;
    for (const Glow & g : aGlow) {
        // The seal one step off so that its boss point lands beside the player, inside loaded rooms.
        D2UnitStrc * pSeal = ObjectNear(pGame, tPlayer.pUnit, g.nClass, -g.nDx + 2, -g.nDy + 2);
        if (!pSeal) {
            continue;
        }
        POINT tSeal;
        D2Common::Units::GetCoords(pSeal, &tSeal);
        const size_t nMarkers = tUnits.AddedOfClass(UNIT_OBJECT, 0x83).size();
        D2ObjectOperateFnArg tOp = Operate(pGame, pSeal, tPlayer.pUnit, g.nClass);
        CHECK(g.fp(&tOp) == 0);
        if (tUnits.AddedOfClass(UNIT_OBJECT, 0x83).size() == nMarkers + 1) {
            // The marker went in: the seal was then operated (mode 1, its flag).
            nPlaced++;
            CHECK(UnitGetMode(pSeal) == 1);
            CHECK(pBlock->abSealActivated[g.nSeal] == 1);
        } else {
            // No free spot: the point is still the seal's coords + the offset.
            CHECK(g.pPoint->x == tSeal.x + g.nDx);
            CHECK(g.pPoint->y == tSeal.y + g.nDy);
        }
        // An operated seal (mode 1) does nothing.
        const POINT tKeep = *g.pPoint;
        D2Common::Units::ChangeAnimMode(pSeal, 1);
        g.pPoint->x = -1;
        g.fp(&tOp);
        CHECK(g.pPoint->x == -1);
        *g.pPoint = tKeep;
    }
    CHECK(nPlaced >= 1);
    D2Common::DUNGEON::Dungeon::ToggleHasPortalFlagRoom(D2Common::Units::UnitGetRoom(tPlayer.pUnit), 1);

    // A4Q3.cpp SpawnSealBoss: a unit standing on a boss point spawns that point's superunique; any
    // other spot spawns nothing.
    D2UnitStrc * pMarker = ObjectNear(pGame, tPlayer.pUnit, 0x83, 3, 0);
    REQUIRE(pMarker != nullptr);
    POINT tMarker;
    D2Common::Units::GetCoords(pMarker, &tMarker);
    pBlock->sInfectorCoords = {tMarker.x + 50, tMarker.y};
    pBlock->sSeisCoords = {tMarker.x + 50, tMarker.y};
    pBlock->sVisierCoords = {tMarker.x + 50, tMarker.y};
    // Each spawn in its own unit scope, so that the boss and its minions are gone before the next. A
    // spawn that finds no room for the boss queues the marker's event 7 ten frames on instead (the
    // retry arm), so either outcome means the point matched; 0 means it did not.
    auto Spawned = [&]() -> size_t {
        UnitScope tInner(pGame);
        D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pMarker, 7, 0);
        A4Q3::SpawnSealBoss(pGame, pMarker);
        const size_t n = tInner.Added(UNIT_MONSTER).size();
        const uint32_t nRetry = D2Game::GAME::Event::GetTimerFrame(pGame, pMarker, 7);
        D2Game::GAME::Event::RemoveUnitTimersByType(pGame, pMarker, 7, 0);
        if (n == 0 && nRetry == pGame->dwGameFrame + 10) {
            return 1;
        }
        return n;
    };
    CHECK(Spawned() == 0);
    pBlock->sInfectorCoords = tMarker;
    CHECK(Spawned() > 0);
    pBlock->sInfectorCoords = {tMarker.x + 50, tMarker.y};
    pBlock->sSeisCoords = tMarker;
    CHECK(Spawned() > 0);
    pBlock->sSeisCoords = {tMarker.x + 50, tMarker.y};
    pBlock->sVisierCoords = tMarker;
    CHECK(Spawned() > 0);
    // De Seis' x with another y falls to the Vizier's point (the original's repeated arm).
    pBlock->sSeisCoords = {tMarker.x, tMarker.y + 50};
    CHECK(Spawned() > 0);
    // De Seis' x, another y, and not the Vizier's point: nothing.
    pBlock->sSeisCoords = {tMarker.x, tMarker.y + 50};
    pBlock->sVisierCoords = {tMarker.x + 50, tMarker.y};
    CHECK(Spawned() == 0);

    // InitFuncLastLastPortal: first init mode 1 and the stored mode 2; later inits mode 2.
    D2UnitStrc * pPortal = ObjectNear(pGame, tPlayer.pUnit, kLastPortal, -4, 0);
    REQUIRE(pPortal != nullptr);
    D2ObjectInitFnArg tInit = Init(pGame, pPortal);
    pBlock->nLastPortalObjectMode = 0;
    A4Q3::InitFuncLastLastPortal(&tInit);
    CHECK(UnitGetMode(pPortal) == 1);
    CHECK(pBlock->nLastPortalObjectMode == 2);
    A4Q3::InitFuncLastLastPortal(&tInit);
    CHECK(UnitGetMode(pPortal) == 2);
}

TEST_CASE("quests: A4Q2 the fortress gate to Harrogath stays shut until Diablo is dead") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 2, "qa4TeGate");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearTerrorsEnd(pRecord);
    Unset(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed);
    D2ObjectOperateFnArg tOp = Operate(pGame, nullptr, tPlayer.pUnit, kLastPortal);
    // Terror's End not done: the locked sound only, no Act V grant.
    CHECK(A4Q2::OperateFuncPandemoniumFortressGate(&tOp) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed));
    // Done (JustCompleted) but the operator stands in Act V: nothing.
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    CHECK(A4Q2::OperateFuncPandemoniumFortressGate(&tOp) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed));
    // Classic game: the gate does nothing.
    ExpansionScope tClassic(pGame, 0);
    CHECK(A4Q2::OperateFuncPandemoniumFortressGate(&tOp) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed));
}
