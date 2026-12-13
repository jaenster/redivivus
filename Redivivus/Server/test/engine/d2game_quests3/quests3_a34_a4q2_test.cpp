// Redivivus' own code, not recovered from any Blizzard binary.
//
// A4Q2 Terror's End branches the Act IV quest cases leave out: the fortress gate's Act V grant, the
// credit for players beside Diablo's room, the Chaos Sanctuary sweep when the last seal boss dies,
// the seal start point and seal-boss spawn guards, Tyrael's deactivate with no portal pending, and
// gossip with no npc. Expected values are the branches of the 1.14d functions (A4Q2.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Source/D2Common/Waypoints.h"
#include "Source/D2Game/D2ObjectInitFnArg.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Quests/A4Q2.h"
#include "Source/D2Game/Quests/A4Q3.h"

#include <algorithm>

using namespace quests3;

namespace {

namespace A4Q2 = D2Game::Quests::QUESTS::A4Q2;
namespace A4Q3 = D2Game::Quests::QUESTS::A4Q3;
using d2game_quests_a4::ActPlayer;
using d2game_quests_a4::UnitScope;

constexpr int kLastPortal = 0x236;  // objects.txt 566, the red portal to Harrogath
constexpr int kDiablo = 0xf3;
constexpr int kTyrael = 0x16f;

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

bool HasBytes(const std::vector<uint8_t> & a, const std::vector<uint8_t> & b) {
    return std::search(a.begin(), a.end(), b.begin(), b.end()) != a.end();
}

}  // namespace

TEST_CASE("quests: A4Q2 the fortress gate grants Act V once Diablo is dead and sends the cinematic") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "q3a34Gate");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tPlayer.Act() == 3);
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearTerrorsEnd(pRecord);
    Unset(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed);
    Unset(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed);
    tPlayer.Drain();

    D2ObjectOperateFnArg tOp = Operate(pGame, nullptr, tPlayer.pUnit, kLastPortal);
    CHECK(A4Q2::OperateFuncPandemoniumFortressGate(&tOp) == 0);
    // a4q2.cpp:0x55a block: AbleGoToAct5 Completed + JustCompleted, bCutscenePending, 0x5D (0x17, 2), 0x61 5
    CHECK(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_JustCompleted));
    CHECK(D2Common::Units::GetPlayerData(tPlayer.pUnit)->bCutscenePending == 1);
    const std::vector<uint8_t> aStream = tPlayer.Drain();
    CHECK(HasBytes(aStream, {0x5d, 0x17, 0x02}));
    CHECK(HasBytes(aStream, {0x61, 0x05}));
    // EnableHarrogathWaypoint
    int16_t nWaypoint = 0;
    REQUIRE(D2Common::Waypoints::FindWaypointIdByLevelId(LEVEL_Harrogath, &nWaypoint));
    D2WaypointStrc * pWaypoint = D2Common::Units::GetPlayerData(tPlayer.pUnit)->pWaypoint[pGame->nDifficulty];
    CHECK(D2Common::Waypoints::CheckWaypoint(pWaypoint, (uint16_t)nWaypoint) != 0);
    D2Game::GAME::Clients::SetConnectionState(tPlayer.pClient, 4);
}

TEST_CASE("quests: A4Q2 the fortress gate skips the grant for a player who already has Act V") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "q3a34Gate2");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tPlayer.Act() == 3);
    QuestScope tScope(tPlayer.pGame);
    D2BitBufferStrc * pRecord = tPlayer.Record();
    ClearTerrorsEnd(pRecord);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    Set(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_Completed);
    Unset(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_JustCompleted);
    D2Common::Units::GetPlayerData(tPlayer.pUnit)->bCutscenePending = 0;
    tPlayer.Drain();

    D2ObjectOperateFnArg tOp = Operate(tPlayer.pGame, nullptr, tPlayer.pUnit, kLastPortal);
    CHECK(A4Q2::OperateFuncPandemoniumFortressGate(&tOp) == 0);
    // AbleGoToAct5 Completed already: the grant block (JustCompleted, 0x61) is skipped
    CHECK_FALSE(Has(pRecord, QUEST_AbleGoToAct5, QUESTSTATE_JustCompleted));
    CHECK(D2Common::Units::GetPlayerData(tPlayer.pUnit)->bCutscenePending == 0);
    CHECK_FALSE(HasBytes(tPlayer.Drain(), {0x61, 0x05}));
    D2Game::GAME::Clients::SetConnectionState(tPlayer.pClient, 4);
}

TEST_CASE("quests: A4Q2 Diablo's kill credits a player in his room or the next one only") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "q3a34Near");
    REQUIRE(tPlayer.Ok());
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    REQUIRE(pQuest);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    D2BitBufferStrc * pRecord = tPlayer.Record();
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    REQUIRE(pRoom);

    // Diablo died in an unrelated room: no credit
    ClearTerrorsEnd(pRecord);
    pBlock->pDiabloRoom = (uint8_t *)pBlock;
    CHECK(A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));

    // an adjacent room: SetTerrorsEndCompleted (JustCompleted + Completed, count + 1)
    D2RoomStrc ** ppAdjacent = nullptr;
    int nAdjacent = 0;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetAdjacentRoomsList(pRoom, &ppAdjacent, &nAdjacent);
    D2RoomStrc * pOther = nullptr;
    for (int i = 0; i < nAdjacent; i++) {
        if (ppAdjacent[i] != pRoom) {
            pOther = ppAdjacent[i];
        }
    }
    REQUIRE(pOther);
    pBlock->pDiabloRoom = (uint8_t *)pOther;
    pBlock->nPlayerCompletionCount = 0;
    CHECK(A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted));
    CHECK(pBlock->nPlayerCompletionCount == 1);

    // the room itself, but the reward still awaits: nothing
    ClearTerrorsEnd(pRecord);
    Set(pRecord, QUEST_TerrorsEnd, QUESTSTATE_RewardAwaits);
    pBlock->pDiabloRoom = (uint8_t *)pRoom;
    CHECK(A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    CHECK(pBlock->nPlayerCompletionCount == 1);

    // the room itself, quest open: credited
    ClearTerrorsEnd(pRecord);
    CHECK(A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_Completed));
    CHECK(pBlock->nPlayerCompletionCount == 2);

    // Completed on entry: the first test returns before any room is looked at
    Unset(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    CHECK(A4Q2::PlayerCheckNearDiablo(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted));
    CHECK(pBlock->nPlayerCompletionCount == 2);

    // PartyMemberSetCompleted: Completed already -> untouched
    Unset(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted);
    A4Q2::PartyMemberSetCompleted(pGame, tPlayer.pUnit, pGame);
    CHECK_FALSE(Has(pRecord, QUEST_TerrorsEnd, QUESTSTATE_JustCompleted));
    CHECK(pBlock->nPlayerCompletionCount == 2);
}

TEST_CASE("quests: A4Q2 the third seal boss with all seals open kills the evil monsters of the Sanctuary") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "q3a34Chaos");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    EngineTest::WildernessScope tWild(pGame, tPlayer.pUnit, LEVEL_ChaosSanctuary);
    REQUIRE(tWild.Ok());
    QuestScope tScope(pGame);
    UnitScope tUnits(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    REQUIRE(pQuest);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;

    D2UnitStrc * pBoss = d2game_quests_a4::SpawnNear(pGame, tPlayer.pUnit, MonsterUnitSkeleton1, 3, 3);
    D2UnitStrc * pMinion = d2game_quests_a4::SpawnNear(pGame, tPlayer.pUnit, MonsterUnitFallen, -3, 3);
    D2UnitStrc * pDiablo = d2game_quests_a4::SpawnNear(pGame, tPlayer.pUnit, kDiablo, 4, -4);
    REQUIRE((pBoss && pMinion && pDiablo));
    REQUIRE(d2game_quests_a1::LevelOf(pMinion) == LEVEL_ChaosSanctuary);

    for (int i = 0; i < 5; i++) {
        pBlock->abSealActivated[i] = 1;
    }
    pBlock->nSealBossKillCount = 2;
    pBlock->bAllSealsActivated = 0;
    pBlock->bDiabloSpawnStarted = 1;  // keeps the spawn timer out
    D2QuestArgStrc tArg = MakeArg(pGame, 8, tPlayer.pUnit, pBoss);
    A4Q2::KillHandlerCallback(pQuest, &tArg);
    CHECK(pBlock->nSealBossKillCount == 3);
    CHECK(pBlock->bAllSealsActivated == 1);
    // ActivateAllSealsKillChaos: living evil monsters of level 108 die, Diablo (0xf3) is spared
    CHECK(UnitIsDead(pMinion));
    CHECK_FALSE(UnitIsDead(pDiablo));
    // a later third kill: ActivateAllSealsKillChaos returns at once (bAllSealsActivated already set)
    pBlock->nSealBossKillCount = 2;
    D2UnitStrc * pLate = d2game_quests_a4::SpawnNear(pGame, tPlayer.pUnit, MonsterUnitFallen, -4, -4);
    REQUIRE(pLate);
    A4Q2::KillHandlerCallback(pQuest, &tArg);
    CHECK(pBlock->nSealBossKillCount == 3);
    CHECK_FALSE(UnitIsDead(pLate));
    for (D2UnitStrc * p : tUnits.Added(UNIT_MONSTER)) {
        if (UnitIsDead(p)) {
            D2GamePlayersTest::ClearUnitCollision(p);
        }
    }
}

TEST_CASE("quests: A4Q2 the Diablo start point and the seal bosses refuse what does not match") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(3, 1, "q3a34Start");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    UnitScope tUnits(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    REQUIRE(pQuest);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;

    D2ObjectInitFnArg tInit;
    memset(&tInit, 0, sizeof(tInit));
    tInit.pGame = pGame;
    // Diablo already spawned: nothing recorded
    pBlock->bDiabloSpawned = 1;
    pBlock->bWaitingForSealSpawn = 0;
    A4Q2::InitFuncDiabloStartPoint(&tInit);
    CHECK(pBlock->bWaitingForSealSpawn == 0);
    // no object: GUID -1, then the first closed seal stops it
    pBlock->bDiabloSpawned = 0;
    pBlock->abSealActivated[0] = 0;
    pBlock->bAllSealsActivated = 0;
    A4Q2::InitFuncDiabloStartPoint(&tInit);
    CHECK(pBlock->bWaitingForSealSpawn == 1);
    CHECK(pBlock->nSealObjectGUID == -1);
    CHECK(pBlock->bAllSealsActivated == 0);

    // SpawnSealBoss from a unit standing on none of the three boss points: no boss
    D2UnitStrc * pMarker = d2game_quests_a4::ObjectNear(pGame, tPlayer.pUnit, 0x182, 2, 2);
    REQUIRE(pMarker);
    POINT tAt;
    D2Common::Units::GetCoords(pMarker, &tAt);
    pBlock->sInfectorCoords.x = tAt.x + 50;
    pBlock->sSeisCoords.x = tAt.x + 51;
    pBlock->sVisierCoords.x = tAt.x + 52;
    const size_t nBefore = tUnits.Added(UNIT_MONSTER).size();
    A4Q3::SpawnSealBoss(pGame, pMarker);
    CHECK(tUnits.Added(UNIT_MONSTER).size() == nBefore);
    CHECK(TimerFrame(pGame, pMarker, 7) == 0);
}

TEST_CASE("quests: A4Q2 Tyrael's deactivate keeps the block when no expansion portal is pending") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Tyr");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    QuestScope tScope(pGame);
    D2QuestDataStrc * pQuest = Quest(pGame, QUESTINT_TerrorsEnd);
    REQUIRE(pQuest);
    D2QuestDataA4Q2Strc * pBlock = pQuest->pQuestSpecificData.pA4Q2;
    ScopedNpc tTyrael(tPlayer, kTyrael);
    REQUIRE(tTyrael.Get());

    pBlock->bTyraelTalked = 1;
    pBlock->bExpansionPortalCheck = 0;
    pBlock->nSealBossKillCount = 2;
    pQuest->nStateFlagPrev = 5;
    D2QuestArgStrc tArg = MakeArg(pGame, 2, tPlayer.pUnit, tTyrael.Get());
    A4Q2::NpcDeactivateCallback(pQuest, &tArg);
    // bTyraelTalked: journal back to 1 and the flag cleared; no portal check -> no memset
    CHECK(pQuest->nStateFlagPrev == 1);
    CHECK(pBlock->bTyraelTalked == 0);
    CHECK(pBlock->nSealBossKillCount == 2);

    // CheckIzualProximity: a unit 5 or more apart leaves the flag alone, a close one sets it
    D2QuestDataA4Q1Strc tA4Q1;
    memset(&tA4Q1, 0, sizeof(tA4Q1));
    tA4Q1.pIzualUnit = tTyrael.Get();
    D2UnitStrc * pFar = MonsterBeside(tPlayer, MonsterUnitSkeleton1, 12, 12);
    REQUIRE(pFar);
    REQUIRE(D2Common::Collision::GetCollisionDistance(pFar, tTyrael.Get()) >= 5);
    A4Q2::CheckIzualProximity(pGame, pFar, &tA4Q1);
    CHECK(tA4Q1.bCloseToIzual == 0);
    A4Q2::CheckIzualProximity(pGame, tTyrael.Get(), &tA4Q1);
    CHECK(tA4Q1.bCloseToIzual == 1);
    {
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pFar);
        if (pRoom) {
            D2Common::DUNGEON::Dungeon::AllocDrlgDelete(pRoom, UNIT_MONSTER, pFar->nUnitGUID);
        }
        D2Game::UNIT::SUnit::FreeServerUnit(pGame, pFar);
    }

    // gossip with no npc: class -1 matches no row of the table
    pQuest->nStateFlag = 1;
    CHECK(Gossip(A4Q2::NpcActivateCallback, pQuest, tPlayer, nullptr).empty());
}
