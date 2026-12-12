// Redivivus' own code, not recovered from any Blizzard binary.
//
// A4Q1 The Fallen Angel (Source/D2Game/Quests/A4Q1.cpp, and the four Izual helpers that live in
// A4Q2.cpp) driven through its callbacks with players standing in the Pandemonium Fortress. Expected
// values are the branches of the 1.14d callbacks, the gossip table (D2Game.cpp A4Q1::aNpcGossipData)
// and docs/quests.md (Act IV table).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Game/Quests/A4Q1.h"
#include "Source/D2Game/Quests/A4Q2.h"

using namespace d2game_quests_a4;
using D2GamePlayersQuestTest::GameFlag;
using D2GamePlayersQuestTest::GossipStrings;
using D2GamePlayersQuestTest::MakeArg;
using D2GamePlayersQuestTest::Quest;
using D2GamePlayersQuestTest::QuestScope;

namespace {

namespace A4Q1 = D2Game::Quests::QUESTS::A4Q1;
namespace A4Q2 = D2Game::Quests::QUESTS::A4Q2;
constexpr int16_t kTyrael = 0x16f;      // tyrael2
constexpr int16_t kIzualGhost = 0x196;  // izualghost
constexpr int16_t kCain = 0xf6;         // cain4

int32_t NewSkills(D2UnitStrc * pUnit) {
    return D2Common::Stats::StatsEx::GetUnitStat(pUnit, UNITSTAT_newskills, 0);
}

void ClearFallenAngel(D2BitBufferStrc * pRecord) {
    for (int e = 0; e < 16; e++) {
        Unset(pRecord, QUEST_TheFallenAngel, (eD2QuestState)e);
    }
}

}  // namespace

TEST_CASE("quests: A4Q1 InitData wires the Fallen Angel slot") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    // A scratch slot: InitData allocates its own 0x1c block from the game pool and zeroes it.
    D2QuestDataStrc tQuest;
    memset(&tQuest, 0, sizeof(tQuest));
    tQuest.pGame = pGame;
    A4Q1::InitData(&tQuest);
    CHECK(tQuest.bIsActive == 1);
    CHECK(tQuest.nStateFlag == 1);
    CHECK(tQuest.nQuestIdReal == QUEST_TheFallenAngel);
    CHECK(tQuest.nInitNo == 4);
    CHECK(tQuest.fpStatusFilter == nullptr);
    CHECK(tQuest.fpActiveFilter == A4Q1::ActiveFilter);
    CHECK(tQuest.fpSequenceFilter == A4Q1::SequenceFilter);
    // Printed QUEST_SpokeToTyrael (24) is consumed as the internal slot 24, Hell's Forge (docs/quests.md).
    CHECK((int)tQuest.nSequenceQuestId == 24);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0] == A4Q1::NpcActivateCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[2] == A4Q1::NpcDeactivateCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[3] == A4Q1::ChangedLevelCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[8] == A4Q1::MonsterKilledCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[10] == A4Q1::PlayerLeavesGameCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0xb] == A4Q1::ScrollMessageCallback);
    CHECK(tQuest.sStateFunctions.fpQuestStateHandler[0xd] == A4Q1::PlayerStartedGameCallback);
    REQUIRE(tQuest.pQuestSpecificData.pA4Q1 != nullptr);
    CHECK(tQuest.pQuestSpecificData.pA4Q1->pIzualUnit == nullptr);
    CHECK(tQuest.pQuestSpecificData.pA4Q1->bSpawnTimerAdded == 0);
    // The table: Tyrael's accept line 0x29e in row 0, the ghost's 0x2a3 in row 3.
    CHECK(GossipStrings(&tQuest, 0, kTyrael) == std::vector<int>{0x29e});
    CHECK(GossipStrings(&tQuest, 3, kIzualGhost) == std::vector<int>{0x2a3});
}

TEST_CASE("quests: A4Q1 Tyrael's accept line moves to state 2 and the closing dialog to journal 1") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 0, "qa4FaAccept");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataA4Q1Strc * pBlock = pQuest->pQuestSpecificData.pA4Q1;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pTyrael = SpawnNear(pGame, tPlayer.pUnit, kTyrael);
    D2UnitStrc * pCain = SpawnNear(pGame, tPlayer.pUnit, kCain, -3, 3);
    REQUIRE(pTyrael != nullptr);
    REQUIRE(pCain != nullptr);
    ClearFallenAngel(pRecord);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    pQuest->nStateFlagPrev = 0;
    pBlock->bTalkedToTyrael = 0;
    tPlayer.Drain();

    // Tyrael 0x29e (a4q1.cpp:0xd3): latch, state 2, PlayerUpdateFallenAngelState records Step0x02,
    // and the gossip packet 0x27 names Tyrael.
    D2QuestArgStrc tAccept = Message(pGame, tPlayer.pUnit, pTyrael, kTyrael, 0x29e);
    A4Q1::ScrollMessageCallback(pQuest, &tAccept);
    CHECK(pBlock->bTalkedToTyrael == 1);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x02));
    CHECK(Contains(tPlayer.Drain(), TalkPacket(pTyrael)));

    // NpcDeactivateCallback: another npc changes nothing; Tyrael with the latch broadcasts journal 1,
    // clears the latch and unhooks slot 2.
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A4Q1::NpcDeactivateCallback;
    D2QuestArgStrc tOther = MakeArg(pGame, 2, tPlayer.pUnit, pCain);
    A4Q1::NpcDeactivateCallback(pQuest, &tOther);
    CHECK(pBlock->bTalkedToTyrael == 1);
    CHECK(pQuest->nStateFlagPrev == 0);
    D2QuestArgStrc tClose = MakeArg(pGame, 2, tPlayer.pUnit, pTyrael);
    A4Q1::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bTalkedToTyrael == 0);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    // Without the latch a second close does nothing.
    pQuest->nStateFlagPrev = 0;
    A4Q1::NpcDeactivateCallback(pQuest, &tClose);
    CHECK(pQuest->nStateFlagPrev == 0);

    // Other messages of Tyrael (and another npc's 0x29e) are ignored.
    pQuest->nStateFlag = 1;
    D2QuestArgStrc tNoise = Message(pGame, tPlayer.pUnit, pTyrael, kTyrael, 0x29f);
    A4Q1::ScrollMessageCallback(pQuest, &tNoise);
    D2QuestArgStrc tCainMsg = Message(pGame, tPlayer.pUnit, pCain, kCain, 0x29e);
    A4Q1::ScrollMessageCallback(pQuest, &tCainMsg);
    CHECK(pQuest->nStateFlag == 1);
}

TEST_CASE("quests: A4Q1 leaving the Pandemonium Fortress at state 2 moves to state 3") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 0, "qa4FaLevel");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataA4Q1Strc * pBlock = pQuest->pQuestSpecificData.pA4Q1;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearFallenAngel(pRecord);
    pBlock->bHasStep4 = 0;

    // Old level other than 103 (0x67): ignored.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 0;
    D2QuestArgStrc tOther = Level(pGame, tPlayer.pUnit, 104, 103);
    A4Q1::ChangedLevelCallback(pQuest, &tOther);
    CHECK(pQuest->nStateFlag == 2);
    // From 103 at state 2: the participant list drops the player, state 3, Step0x03 (no bHasStep4),
    // and with journal 0 the broadcast of journal 1.
    pQuest->sQuestGUID.nPlayerCount = 0;
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    D2QuestArgStrc tLeave = Level(pGame, tPlayer.pUnit, 0x67, 104);
    A4Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(pQuest->nStateFlag == 3);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x03));
    CHECK(pQuest->nStateFlagPrev == 1);
    // bHasStep4 makes the sync write Step0x04; a set journal state is kept.
    pQuest->nStateFlag = 2;
    pQuest->nStateFlagPrev = 2;
    pBlock->bHasStep4 = 1;
    A4Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x04));
    // Not at state 2, or already Completed: no change.
    pQuest->nStateFlag = 1;
    A4Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 1);
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed);
    A4Q1::ChangedLevelCallback(pQuest, &tLeave);
    CHECK(pQuest->nStateFlag == 2);
    // PlayerUpdateFallenAngelState does nothing for a Completed record or at other states.
    ClearFallenAngel(pRecord);
    pQuest->nStateFlag = 1;
    CHECK(A4Q1::PlayerUpdateFallenAngelState(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x02));
    pQuest->nStateFlag = 2;
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed);
    A4Q1::PlayerUpdateFallenAngelState(pGame, tPlayer.pUnit, nullptr);
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x02));
}

TEST_CASE("quests: A4Q1 Izual's death credits the killer, locks out others and arms the ghost timer") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tKiller(3, 4, "qa4FaKiller");
    REQUIRE(tKiller.Ok());
    D2GamePlayersTest::TestPlayer tAway(5, "qa4FaAway");
    REQUIRE(tAway.Ok());
    QuestScope tScope(tKiller.pGame);
    UnitScope tUnits(tKiller.pGame);
    ::SGAMEDATA * pGame = tKiller.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataA4Q1Strc * pBlock = pQuest->pQuestSpecificData.pA4Q1;
    D2BitBufferStrc * pRecord = tKiller.Record();
    D2BitBufferStrc * pAway = Q::GetQuestBitBuffer(pGame, tAway.pUnit);
    ClearFallenAngel(pRecord);
    ClearFallenAngel(pAway);
    // The dying Izual: any monster beside the killer (the callback reads only its room and coords).
    D2UnitStrc * pIzual = SpawnNear(pGame, tKiller.pUnit, kCain);
    REQUIRE(pIzual != nullptr);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x03);
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    pBlock->bSpawnTimerAdded = 0;
    pBlock->bIzualLocationSet = 0;
    tAway.Drain();

    D2QuestArgStrc tKill = MakeArg(pGame, 8, tKiller.pUnit, pIzual);
    A4Q1::MonsterKilledCallback(pQuest, &tKill);
    // a4q1.cpp:0x1ff..: slots 2 and 8 unhooked, state 4, the unit and its coords stored.
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[8] == nullptr);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pBlock->pIzualUnit == pIzual);
    CHECK(pBlock->bIzualLocationSet == 1);
    POINT tAt;
    D2Common::Units::GetCoords(pIzual, &tAt);
    CHECK(pBlock->ptIzualDeath.x == tAt.x);
    CHECK(pBlock->ptIzualDeath.y == tAt.y);
    // The killer: JustCompleted + RewardAwaits, the step bits cleared.
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x03));
    // The player in Act I town, far from the room: CannotComplete and a 0x5d for quest 0x16 with
    // filter status 0xc (SendQuestStatePacket).
    CHECK_FALSE(Has(pAway, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    CHECK(Has(pAway, QUEST_TheFallenAngel, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Contains(tAway.Drain(), {0x5d, 0x16, 0x00, 0x0c}));
    // The timer: QuestUpdateSpawnIzual after 3 ticks, armed once.
    CHECK(pBlock->bSpawnTimerAdded == 1);
    REQUIRE(pGame->pQuestControl->pTimer != nullptr);
    CHECK(pGame->pQuestControl->pTimer->pfUpdate == A4Q1::QuestUpdateSpawnIzual);
    CHECK(pGame->pQuestControl->pTimer->dwTimeout == 3);
    D2QuestTimerStrc * pTimer = pGame->pQuestControl->pTimer;
    A4Q1::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pGame->pQuestControl->pTimer == pTimer);

    // Not introduced: no credit, no location; the state still moves to 4.
    ClearFallenAngel(pRecord);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 3;
    pBlock->bIzualLocationSet = 0;
    A4Q1::MonsterKilledCallback(pQuest, &tKill);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(pBlock->bIzualLocationSet == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
}

TEST_CASE("quests: A4Q1 the ghost timer broadcasts journal 3 and spawns the Izual ghost") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 4, "qa4FaGhost");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataA4Q1Strc * pBlock = pQuest->pQuestSpecificData.pA4Q1;
    D2Common::Units::GetCoords(tPlayer.pUnit, &pBlock->ptIzualDeath);
    pBlock->ptIzualDeath.x += 2;
    pBlock->bIzualLocationSet = 1;
    pBlock->bSpawnTimerAdded = 1;
    pQuest->nStateFlag = 4;
    pQuest->nStateFlagPrev = 0;
    // a4q1 QuestUpdateSpawnIzual: state 4, journal not 4/0xd -> journal 3; the ghost 0x196 at the
    // death point in Act IV; the latches cleared; done (1).
    CHECK(A4Q1::QuestUpdateSpawnIzual(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 3);
    CHECK(pBlock->bIzualLocationSet == 0);
    CHECK(pBlock->bSpawnTimerAdded == 0);
    CHECK(tUnits.AddedOfClass(UNIT_MONSTER, kIzualGhost).size() == 1);
    // A second run: journal 4 is kept and no location is queued, so nothing spawns.
    pQuest->nStateFlagPrev = 4;
    CHECK(A4Q1::QuestUpdateSpawnIzual(pGame, pQuest) == 1);
    CHECK(pQuest->nStateFlagPrev == 4);
    CHECK(tUnits.AddedOfClass(UNIT_MONSTER, kIzualGhost).size() == 1);
}

TEST_CASE("quests: A4Q1 Tyrael's turn-in finishes the quest and grants two skill points") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 6, "qa4FaReward");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataStrc * pForge = Quest(pGame, QUESTINT_HellsForge);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pTyrael = SpawnNear(pGame, tPlayer.pUnit, kTyrael);
    REQUIRE(pTyrael != nullptr);
    ClearFallenAngel(pRecord);
    pQuest->sQuestGUID.nPlayerCount = 0;
    pQuest->nStateFlag = 4;
    pQuest->bIsNotIntroduction = 1;
    pForge->nStateFlag = 0;
    pForge->bIsNotIntroduction = 1;
    D2QuestArgStrc tReward = Message(pGame, tPlayer.pUnit, pTyrael, kTyrael, 0x2a4);

    // Without RewardAwaits: nothing.
    const int32_t nSkills = NewSkills(tPlayer.pUnit);
    A4Q1::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(NewSkills(tPlayer.pUnit) == nSkills);

    // RewardAwaits + JustCompleted at state 4: state 5, the sequence filter opens Hell's Forge (its
    // state 0 -> 1), journal 0xd, slot 2 unhooked, the game record JustCompleted; Completed, the reward
    // bit and steps cleared, +2 newskills, the player listed.
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x04);
    pQuest->sStateFunctions.fpQuestStateHandler[2] = A4Q1::NpcDeactivateCallback;
    tPlayer.Drain();
    A4Q1::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pQuest->nStateFlag == 5);
    CHECK(pForge->nStateFlag == 1);
    CHECK(pQuest->nStateFlagPrev == 0xd);
    CHECK(pQuest->sStateFunctions.fpQuestStateHandler[2] == nullptr);
    CHECK(GameFlag(pGame, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x04));
    CHECK(NewSkills(tPlayer.pUnit) == nSkills + 2);
    CHECK(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x16}));

    // RewardAwaits alone (completed in an earlier game): the record is finished, the state kept.
    ClearFallenAngel(pRecord);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits);
    pQuest->nStateFlag = 4;
    A4Q1::ScrollMessageCallback(pQuest, &tReward);
    CHECK(pQuest->nStateFlag == 4);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed));
    CHECK(NewSkills(tPlayer.pUnit) == nSkills + 4);
}

TEST_CASE("quests: A4Q1 the Izual ghost's message records step 5 and journal 4") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 6, "qa4FaSpirit");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataA4Q1Strc * pBlock = pQuest->pQuestSpecificData.pA4Q1;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearFallenAngel(pRecord);
    pBlock->bTalkedToIzualNpc = 0;
    pBlock->bIzualTalked = 0;
    pQuest->nStateFlagPrev = 3;
    D2QuestArgStrc tGhost = Message(pGame, tPlayer.pUnit, nullptr, kIzualGhost, 0x2a3);
    A4Q1::ScrollMessageCallback(pQuest, &tGhost);
    CHECK(pBlock->bTalkedToIzualNpc == 1);
    CHECK(pBlock->bIzualTalked == 1);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x05));
    CHECK(pQuest->nStateFlagPrev == 4);
    // Another ghost message: nothing.
    Unset(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x05);
    D2QuestArgStrc tNoise = Message(pGame, tPlayer.pUnit, nullptr, kIzualGhost, 0x2a4);
    A4Q1::ScrollMessageCallback(pQuest, &tNoise);
    CHECK_FALSE(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x05));
}

TEST_CASE("quests: A4Q1 gossip picks Tyrael's and the ghost's lines from the stage") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "qa4FaGossip");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2UnitStrc * pTyrael = SpawnNear(pGame, tPlayer.pUnit, kTyrael);
    D2UnitStrc * pGhost = SpawnNear(pGame, tPlayer.pUnit, kIzualGhost, -3, 3);
    REQUIRE(pTyrael != nullptr);
    REQUIRE(pGhost != nullptr);
    ClearFallenAngel(pRecord);
    pQuest->sQuestGUID.nPlayerCount = 0;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    auto Says = [&](D2UnitStrc * pNpc) { return Gossip(A4Q1::NpcActivateCallback, pQuest, pGame, tPlayer.pUnit, pNpc); };

    // The ghost before Step0x05: row 3 for 0x196 (0x2a3).
    CHECK(Says(pGhost) == std::vector<int>{0x2a3});
    // gdwQ15QuestStateMessages {-1,0,1,2,3,4}: state 1 -> row 0 (0x29e), state 2 -> row 1 (0x29f),
    // state 3 -> row 2 (0x2a1); state 0 -> -1, silent.
    CHECK(Says(pTyrael) == std::vector<int>{0x29e});
    pQuest->nStateFlag = 2;
    CHECK(Says(pTyrael) == std::vector<int>{0x29f});
    pQuest->nStateFlag = 3;
    CHECK(Says(pTyrael) == std::vector<int>{0x2a1});
    pQuest->nStateFlag = 0;
    CHECK(Says(pTyrael).empty());
    // State 4 without JustCompleted: silent; with it: row 3 (0x2a4).
    pQuest->nStateFlag = 4;
    CHECK(Says(pTyrael).empty());
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted);
    CHECK(Says(pTyrael) == std::vector<int>{0x2a4});
    // Not introduced: silent.
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlag = 1;
    CHECK(Says(pTyrael).empty());
    // The ghost after Step0x05 falls through to the stage table (row 0 has no ghost line).
    pQuest->bIsNotIntroduction = 1;
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x05);
    CHECK(Says(pGhost).empty());
    // RewardAwaits: row 3; a participant: row 4 (0x2a4); Completed: silent.
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits);
    CHECK(Says(pTyrael) == std::vector<int>{0x2a4});
    Unset(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits);
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    CHECK(Says(pTyrael) == std::vector<int>{0x2a4});
    pQuest->sQuestGUID.nPlayerCount = 0;
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed);
    CHECK(Says(pTyrael).empty());
    // PlayerLeavesGameCallback drops the player from the list.
    Q::AddPlayerToList(&pQuest->sQuestGUID, UnitGetId(tPlayer.pUnit));
    D2QuestArgStrc tLeave = MakeArg(pGame, 10, tPlayer.pUnit, nullptr);
    A4Q1::PlayerLeavesGameCallback(pQuest, &tLeave);
    CHECK_FALSE(Q::HasPlayerParticipated(pQuest, UnitGetId(tPlayer.pUnit)));
}

TEST_CASE("quests: A4Q1 filters, notify, party helpers and journal restore") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 2, "qa4FaFilter");
    REQUIRE(tPlayer.Ok());
    ActPlayer tMate(3, 3, "qa4FaMate");
    REQUIRE(tMate.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataStrc * pForge = Quest(pGame, QUESTINT_HellsForge);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2BitBufferStrc * pMate = tMate.Record();
    ClearFallenAngel(pRecord);
    ClearFallenAngel(pMate);

    // ActiveFilter: Tyrael while journal state 1 or RewardAwaits; the ghost until Step0x05; nothing
    // once Completed or before the introduction.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 1;
    CHECK(A4Q1::ActiveFilter(pQuest, kTyrael, tPlayer.pUnit, pRecord, nullptr));
    pQuest->nStateFlag = 2;
    CHECK_FALSE(A4Q1::ActiveFilter(pQuest, kTyrael, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits);
    CHECK(A4Q1::ActiveFilter(pQuest, kTyrael, tPlayer.pUnit, pRecord, nullptr));
    CHECK(A4Q1::ActiveFilter(pQuest, kIzualGhost, tPlayer.pUnit, pRecord, nullptr));
    CHECK_FALSE(A4Q1::ActiveFilter(pQuest, kCain, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x05);
    CHECK_FALSE(A4Q1::ActiveFilter(pQuest, kIzualGhost, tPlayer.pUnit, pRecord, nullptr));
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed);
    CHECK_FALSE(A4Q1::ActiveFilter(pQuest, kTyrael, tPlayer.pUnit, pRecord, nullptr));
    pQuest->bIsNotIntroduction = 0;
    ClearFallenAngel(pRecord);
    CHECK_FALSE(A4Q1::ActiveFilter(pQuest, kIzualGhost, tPlayer.pUnit, pRecord, nullptr));

    // SequenceFilter: live and unfinished -> true without chaining; finished -> Hell's Forge's filter
    // (forge introduced at state 0: bumps to 1, returns true).
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 3;
    pForge->nStateFlag = 0;
    pForge->bIsNotIntroduction = 1;
    CHECK(A4Q1::SequenceFilter(pQuest));
    CHECK(pForge->nStateFlag == 0);
    pQuest->nStateFlag = 5;
    CHECK(A4Q1::SequenceFilter(pQuest));
    CHECK(pForge->nStateFlag == 1);

    // PlayerNotifyCompleted: a record done in an earlier game, not Just/Cannot -> nothing; a fresh
    // record -> SendQuestUpdateToPlayer 0x5d for quest 0x16.
    tPlayer.Drain();
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_FinishedInPreviousGame);
    CHECK(A4Q1::PlayerNotifyCompleted(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Contains(tPlayer.Drain(), {0x5d, 0x16}));
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_CannotCompleteQuestInGame);
    A4Q1::PlayerNotifyCompleted(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x16}));
    ClearFallenAngel(pRecord);
    A4Q1::PlayerNotifyCompleted(pGame, tPlayer.pUnit, nullptr);
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x16}));

    // PartyMemberSetCompleted: a member in Act IV gets JustCompleted + RewardAwaits, steps cleared;
    // one with the reward pending is left alone.
    Set(pMate, QUEST_TheFallenAngel, QUESTSTATE_Step0x02);
    A4Q1::PartyMemberSetCompleted(pGame, tMate.pUnit, nullptr);
    CHECK(Has(pMate, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK(Has(pMate, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));
    CHECK_FALSE(Has(pMate, QUEST_TheFallenAngel, QUESTSTATE_Step0x02));
    // PartyMemberSetCannotComplete: skips a member with RewardAwaits; marks a clean one.
    A4Q1::PartyMemberSetCannotComplete(pGame, tMate.pUnit, nullptr);
    CHECK_FALSE(Has(pMate, QUEST_TheFallenAngel, QUESTSTATE_CannotCompleteQuestInGame));
    tPlayer.Drain();
    A4Q1::PartyMemberSetCannotComplete(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_CannotCompleteQuestInGame));
    CHECK(Contains(tPlayer.Drain(), {0x5d, 0x16, 0x00, 0x0c}));
    CHECK(A4Q1::PartyMemberPlayCompleteSound(pGame, tMate.pUnit, nullptr) == 0);

    // PropagateCompletionToParty: the mate (JustCompleted) in a party with the player spreads the
    // completion to the player standing in Act IV.
    ClearFallenAngel(pRecord);
    REQUIRE(MakeParty(pGame, tPlayer.pUnit, tMate.pUnit));
    CHECK(A4Q1::PropagateCompletionToParty(pGame, tMate.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted));
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_RewardAwaits));

    // PlayerStartedGameCallback: Step0x04 -> state 3, journal 2, bHasStep4; Step0x03 -> 3/1;
    // Step0x02 -> 2/1; Completed or FinishedInPreviousGame -> untouched.
    D2QuestArgStrc tStart = MakeArg(pGame, 0xd, tPlayer.pUnit, nullptr);
    ClearFallenAngel(pRecord);
    pQuest->pQuestSpecificData.pA4Q1->bHasStep4 = 0;
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x04);
    A4Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 2);
    CHECK(pQuest->pQuestSpecificData.pA4Q1->bHasStep4 == 1);
    ClearFallenAngel(pRecord);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x03);
    A4Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 3);
    CHECK(pQuest->nStateFlagPrev == 1);
    ClearFallenAngel(pRecord);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x02);
    A4Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 2);
    CHECK(pQuest->nStateFlagPrev == 1);
    pQuest->nStateFlag = 1;
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Completed);
    A4Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
    ClearFallenAngel(pRecord);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_FinishedInPreviousGame);
    Set(pRecord, QUEST_TheFallenAngel, QUESTSTATE_Step0x02);
    A4Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
    ClearFallenAngel(pRecord);
    A4Q1::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pQuest->nStateFlag == 1);
}

TEST_CASE("quests: A4Q1 the Izual helpers in A4Q2.cpp broadcast journal 2 and test proximity") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 2, "qa4FaNear");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TheFallenAngel);
    D2QuestDataA4Q1Strc * pBlock = pQuest->pQuestSpecificData.pA4Q1;

    // NotifyIzualKilledToPlayers: introduced and journal < 2 -> journal 2; at 2 it stays.
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlagPrev = 1;
    A4Q2::NotifyIzualKilledToPlayers(pGame);
    CHECK(pQuest->nStateFlagPrev == 2);
    pQuest->nStateFlagPrev = 3;
    A4Q2::NotifyIzualKilledToPlayers(pGame);
    CHECK(pQuest->nStateFlagPrev == 3);
    pQuest->bIsNotIntroduction = 0;
    pQuest->nStateFlagPrev = 0;
    A4Q2::NotifyIzualKilledToPlayers(pGame);
    CHECK(pQuest->nStateFlagPrev == 0);

    // CheckIzualNearPlayer: 0 before the ghost was spoken to; afterwards true only when no unit is
    // within collision distance 5 of Izual. A unit beside the player: the player is near it.
    D2UnitStrc * pNear = SpawnNear(pGame, tPlayer.pUnit, kCain, 1, 0);
    REQUIRE(pNear != nullptr);
    pBlock->bTalkedToIzualNpc = 0;
    CHECK(A4Q2::CheckIzualNearPlayer(pGame, pNear) == 0);
    pBlock->bTalkedToIzualNpc = 1;
    CHECK(A4Q2::CheckIzualNearPlayer(pGame, pNear) == 0);
    CHECK(pBlock->pIzualUnit == pNear);
    // CheckIzualProximity sets the near byte only below distance 5.
    pBlock->bCloseToIzual = 0;
    A4Q2::CheckIzualProximity(pGame, tPlayer.pUnit, pBlock);
    CHECK((pBlock->bCloseToIzual & 0xff) == 1);
    // PlayIzualCompleteSoundToAll runs PartyMemberPlayCompleteSound for every player: no state change.
    D2BitBufferStrc * pRecord = tPlayer.Record();
    const bool bJust = Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted);
    A4Q2::PlayIzualCompleteSoundToAll(pGame);
    CHECK(Has(pRecord, QUEST_TheFallenAngel, QUESTSTATE_JustCompleted) == bJust);
}
