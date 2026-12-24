// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q7 (Source/D2Game/Quests/A3Q7.cpp, internal 28): the Act III ending scripts - Natalya's spawn,
// the Guardian journal swap, the Khalim's Will bridge, the Dark Wanderer's spawn point and his red
// portals to Act IV - driven through their functions with players in the shared game. Expected
// values are the branches of the 1.14d functions (monsters 0x129 Natalya, 0x170 Dark Wanderer;
// object 0x83 portal; the 16-entry portal offset table).
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Monster/Create.h"
#include "Source/D2Game/Quests/A3Q7.h"
#include "Source/D2Headers/D2OriginalLimits.h"
#include "Source/D2Headers/D2OriginalModes.h"

#include <algorithm>

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q7 = D2Game::Quests::QUESTS::A3Q7;

D2QuestDataStrc * Wanderer(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_UnknownDuplicate1);
}

// Frees the units of the type that were not there before (what the case spawned).
int FreeNewUnits(::SGAMEDATA * pGame, UNIT_TYPE eType, const std::vector<uint32_t> & aKeep) {
    int n = 0;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(pGame, eType)) {
        if (std::find(aKeep.begin(), aKeep.end(), nGuid) == aKeep.end()) {
            FreeSpawned(pGame, D2Game::UNIT::SUnit::FindUnitFromTable(pGame, eType, nGuid));
            n++;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("quests: A3Q7 filters, InitData and the rejoin latch") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3WandInit");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Wanderer(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    BYTE nCode = 0;
    CHECK_FALSE(A3Q7::StatusFilter(pQuest, tPlayer.pUnit, pRecord, nullptr, &nCode));
    CHECK_FALSE(A3Q7::ActiveFilter(pQuest, kNatalya, tPlayer.pUnit, pRecord, nullptr));

    A3Q7::InitData(pQuest);
    CHECK(pQuest->eFilter == QUEST_SpokeToHratli);
    CHECK(pQuest->sStateFunctions.pCallback[QUESTCALLBACK_PLAYERSTARTEDGAME] == A3Q7::PlayerStartedGameCallback);
    CHECK(pQuest->pNpcMessages == nullptr);
    CHECK(pQuest->pStatusFilter == A3Q7::StatusFilter);
    CHECK(pQuest->pActiveFilter == A3Q7::ActiveFilter);
    REQUIRE(pQuest->pQuestSpecificData.pA3Q7 != nullptr);
    D2QuestDataA3Q7Strc * pBlock = pQuest->pQuestSpecificData.pA3Q7;
    CHECK(pBlock->bQuestCompleted);
    CHECK_FALSE(pBlock->bHasSpawnCoords);

    // Record 32 (QUEST_UnknownDuplicate1) not Completed: nothing; Completed: the
    // game's JustCompleted and the latch at +1 cleared.
    D2QuestArgStrc tStart = MakeArg(tPlayer.pGame, 0xd, tPlayer.pUnit, nullptr);
    A3Q7::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK(pBlock->bQuestCompleted);
    Set(pRecord, QUEST_UnknownDuplicate1, QUESTSTATE_Completed);
    A3Q7::PlayerStartedGameCallback(pQuest, &tStart);
    CHECK_FALSE(pBlock->bQuestCompleted);
    CHECK(GameFlag(tPlayer.pGame, QUEST_UnknownDuplicate1, QUESTSTATE_JustCompleted));
    ClearSlot(pRecord, QUEST_UnknownDuplicate1);
}

TEST_CASE("quests: A3Q7 Natalya spawns once until the Guardian is done") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3WandNatalya");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pGuardian = Quest(tPlayer.pGame, QUESTINT_TheGuardian);
    D2QuestDataA3Q6Strc * pBlock = pGuardian->pQuestSpecificData.pA3Q6;
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER);
    memset(pBlock, 0, sizeof(*pBlock));
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, nullptr);
    // No Natalya yet: one 0x129 spawned at the init point; state 1 and her GUID kept; no map AI.
    A3Q7::InitFuncNatalyaStart(&tInit);
    CHECK(pBlock->nDarkWandererMapAiState == 1);
    UNIT * pNatalya = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_MONSTER, pBlock->nDarkWandererGUID);
    REQUIRE(pNatalya != nullptr);
    CHECK(UnitGetClass(pNatalya) == 0x129);
    CHECK_FALSE(pBlock->bDrlgMapTaken);
    // She exists: no second one.
    A3Q7::InitFuncNatalyaStart(&tInit);
    CHECK(pBlock->nDarkWandererGUID == (int32_t)UnitGetId(pNatalya));
    CHECK(FreeNewUnits(tPlayer.pGame, UNIT_MONSTER, aMonsters) == 1);
    // The Guardian's game JustCompleted: never.
    pBlock->nDarkWandererMapAiState = 0;
    Q::SetQuestRecordState(tPlayer.pGame, QUEST_TheGuardian, QUESTSTATE_JustCompleted);
    A3Q7::InitFuncNatalyaStart(&tInit);
    CHECK(pBlock->nDarkWandererMapAiState == 0);
    CHECK(FreeNewUnits(tPlayer.pGame, UNIT_MONSTER, aMonsters) == 0);

    // InitDarkWandererMapAi (thiscall on the game): keeps the map pointer; nothing more with state 0
    // or without a map.
    A3Q7::InitDarkWandererMapAi(tPlayer.pGame, nullptr);
    CHECK(pBlock->pDrlgMap == nullptr);
    pBlock->nDarkWandererMapAiState = 1;
    pBlock->nDarkWandererGUID = (int32_t)UnitGetId(tPlayer.pUnit);
    A3Q7::InitDarkWandererMapAi(tPlayer.pGame, nullptr);
    CHECK_FALSE(pBlock->bDrlgMapTaken);
}

TEST_CASE("quests: A3Q7 the Guardian journal swap and the Khalim's Will bridge") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3WandJournal");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pGuardian = Quest(tPlayer.pGame, QUESTINT_TheGuardian);
    D2QuestDataA3Q6Strc * pBlock = pGuardian->pQuestSpecificData.pA3Q6;
    memset(pBlock, 0, sizeof(*pBlock));
    // Not introduced, or at state 6+: nothing.
    pGuardian->bInThisGame = 0;
    pGuardian->nStateFlag = 2;
    pGuardian->nStateFlagPrev = 3;
    A3Q7::NotifyGuardianStateToPlayers(tPlayer.pGame, 0);
    CHECK(pGuardian->nStateFlagPrev == 3);
    pGuardian->bInThisGame = 1;
    pGuardian->nStateFlag = 6;
    A3Q7::NotifyGuardianStateToPlayers(tPlayer.pGame, 0);
    CHECK(pGuardian->nStateFlagPrev == 3);
    // Swap out: journal kept at +0x28, journal 7 multiplayer / 6 single player.
    pGuardian->nStateFlag = 2;
    A3Q7::NotifyGuardianStateToPlayers(tPlayer.pGame, 0);
    CHECK(pBlock->nPrevStateFlagPrev == 3);
    CHECK(pGuardian->nStateFlagPrev == (tPlayer.pGame->nGameType != SGAMETYPE_SINGLEPLAYER ? 7 : 6));
    // Swap back: the kept journal.
    A3Q7::NotifyGuardianStateToPlayers(tPlayer.pGame, 1);
    CHECK(pGuardian->nStateFlagPrev == 3);

    // HandleKhalimsWillCompletion: approach and anim modes 2; the gate (+0x04) mode 1, the bridge
    // (+0x08) mode 2.
    ScopedObject tGate(tPlayer, 193, 2, 2);
    ScopedObject tBridge(tPlayer, 193, 3, 3);
    REQUIRE(tGate.Get() != nullptr);
    REQUIRE(tBridge.Get() != nullptr);
    A3Q7::HandleKhalimsWillCompletion(tPlayer.pGame, nullptr);
    CHECK(pBlock->nMephistoApproachMode == 2);
    CHECK(pBlock->nMephistoAnimMode == 2);
    CHECK(UnitGetMode(tGate.Get()) == OBJECT_MODE_NEUTRAL);
    pBlock->bBridgeObjectValid = true;
    pBlock->nBridgeObjectGUID = UnitGetId(tGate.Get());
    pBlock->bBridge2Valid = true;
    pBlock->nBridge2ObjectGUID = (int32_t)UnitGetId(tBridge.Get());
    A3Q7::HandleKhalimsWillCompletion(tPlayer.pGame, nullptr);
    CHECK(UnitGetMode(tGate.Get()) == OBJECT_MODE_OPERATING);
    CHECK(UnitGetMode(tBridge.Get()) == OBJECT_MODE_OPENED);
    // Stale GUIDs: nothing found, nothing changed.
    pBlock->nBridgeObjectGUID = 0x7ffffff0;
    pBlock->nBridge2ObjectGUID = 0x7ffffff0;
    D2Common::Units::ChangeAnimMode(tGate.Get(), OBJECT_MODE_NEUTRAL);
    A3Q7::HandleKhalimsWillCompletion(tPlayer.pGame, nullptr);
    CHECK(UnitGetMode(tGate.Get()) == OBJECT_MODE_NEUTRAL);
}

TEST_CASE("quests: A3Q7 the Dark Wanderer's spawn point and his spawn") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3WandCoords");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Wanderer(tPlayer);
    D2QuestDataA3Q7Strc * pBlock = pQuest->pQuestSpecificData.pA3Q7;
    const std::vector<uint32_t> aMonsters = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER);
    memset(pBlock, 0, sizeof(*pBlock));
    D2CoordStrc tOut = {0, 0};
    // No spawn point yet: 0.
    CHECK(A3Q7::GetDarkWandererSpawnCoords(tPlayer.pGame, nullptr, &tOut) == 0);
    // A point, no unit to test from (no collision): moved 0x14 north once, then kept.
    pBlock->bHasSpawnCoords = true;
    pBlock->tDarkWandererCoords.nX = 1000;
    pBlock->tDarkWandererCoords.nY = 2000;
    CHECK(A3Q7::GetDarkWandererSpawnCoords(tPlayer.pGame, nullptr, &tOut) == 1);
    CHECK(tOut.nX == 1000);
    CHECK(tOut.nY == 2000 - 0x14);
    CHECK(pBlock->bCoordsAdjusted);
    CHECK(pBlock->tDarkWandererCoords.nY == 2000 - 0x14);
    CHECK(A3Q7::GetDarkWandererSpawnCoords(tPlayer.pGame, nullptr, &tOut) == 1);
    CHECK(tOut.nY == 2000 - 0x14);
    // From the player toward a point far outside the docks: one of the six candidates of the asm
    // (y-20; y-11; x+2,y-11; x-2,y-11; y-8; y-3), stored back.
    const int nX = D2Common::Units::UnitGetGameX(tPlayer.pUnit) + 400;
    const int nY = D2Common::Units::UnitGetGameY(tPlayer.pUnit) + 400;
    pBlock->bCoordsAdjusted = false;
    pBlock->tDarkWandererCoords.nX = nX;
    pBlock->tDarkWandererCoords.nY = nY;
    CHECK(A3Q7::GetDarkWandererSpawnCoords(tPlayer.pGame, tPlayer.pUnit, &tOut) == 1);
    const bool bCandidate = (tOut.nX == nX && tOut.nY == nY - 20) || (tOut.nX == nX && tOut.nY == nY - 11) ||
                            (tOut.nX == nX + 2 && tOut.nY == nY - 11) || (tOut.nX == nX - 2 && tOut.nY == nY - 11) ||
                            (tOut.nX == nX && tOut.nY == nY - 8) || (tOut.nX == nX && tOut.nY == nY - 3);
    CHECK(bCandidate);
    CHECK(pBlock->tDarkWandererCoords.nX == tOut.nX);
    CHECK(pBlock->tDarkWandererCoords.nY == tOut.nY);

    // InitFuncDarkWanderer: latch clear -> only the point flag; latch set -> point x+7, a 0x170
    // spawned there, latch cleared.
    memset(pBlock, 0, sizeof(*pBlock));
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, nullptr);
    A3Q7::InitFuncDarkWanderer(&tInit);
    CHECK(pBlock->bHasSpawnCoords);
    CHECK(FreeNewUnits(tPlayer.pGame, UNIT_MONSTER, aMonsters) == 0);
    pBlock->bQuestCompleted = true;
    tInit.nX -= 7;  // so the x+7 point is the probe's free spot
    A3Q7::InitFuncDarkWanderer(&tInit);
    CHECK(pBlock->tDarkWandererCoords.nX == tInit.nX + 7);
    CHECK(pBlock->tDarkWandererCoords.nY == tInit.nY);
    std::vector<uint32_t> aNew;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_MONSTER)) {
        if (std::find(aMonsters.begin(), aMonsters.end(), nGuid) == aMonsters.end()) {
            aNew.push_back(nGuid);
        }
    }
    REQUIRE(aNew.size() == 1);
    CHECK(UnitGetClass(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_MONSTER, aNew[0])) == 0x170);
    CHECK_FALSE(pBlock->bQuestCompleted);
    FreeNewUnits(tPlayer.pGame, UNIT_MONSTER, aMonsters);
}

TEST_CASE("quests: A3Q7 the portal timer opens Act IV and spawns red portals") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "qa3WandPortal");
    TestPlayer tAway(0, "qa3WandAway");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tAway.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    D2QuestDataStrc * pQuest = Wanderer(tPlayer);
    D2QuestDataA3Q7Strc * pBlock = pQuest->pQuestSpecificData.pA3Q7;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    D2BitBufferStrc * pAway = Record(tAway);
    const std::vector<uint32_t> aObjects = D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_OBJECT);
    memset(pBlock, 0, sizeof(*pBlock));
    ScopedNpc tWanderer(tPlayer, kNatalya);
    REQUIRE(tWanderer.Get() != nullptr);
    // StartDarkWandererPortalTimer: started, his GUID kept; a second start is ignored.
    A3Q7::StartDarkWandererPortalTimer(tPlayer.pGame, tWanderer.Get());
    CHECK(pBlock->bTimerStarted);
    CHECK(pBlock->nDarkWandererGUID == (int32_t)UnitGetId(tWanderer.Get()));
    A3Q7::StartDarkWandererPortalTimer(tPlayer.pGame, tPlayer.pUnit);
    CHECK(pBlock->nDarkWandererGUID == (int32_t)UnitGetId(tWanderer.Get()));
    // The timer: every Act III player gets record 32 Completed (the one in Act I does not), portals
    // spawned, the timer flag cleared; 7 or 8 object 0x83 portals around him (start index rand & 1),
    // fewer only where no spot was found.
    CHECK(A3Q7::TimerCallbackSpawnPortals(tPlayer.pGame, pQuest) == 1);
    CHECK(Has(pRecord, QUEST_UnknownDuplicate1, QUESTSTATE_Completed));
    CHECK_FALSE(Has(pAway, QUEST_UnknownDuplicate1, QUESTSTATE_Completed));
    CHECK(pBlock->bPortalsSpawned);
    CHECK_FALSE(pBlock->bTimerStarted);
    int nPortals = 0;
    for (uint32_t nGuid : D2GamePlayersTest::UnitGuids(tPlayer.pGame, UNIT_OBJECT)) {
        if (std::find(aObjects.begin(), aObjects.end(), nGuid) == aObjects.end()) {
            UNIT * pObj = D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_OBJECT, nGuid);
            CHECK(UnitGetClass(pObj) == 0x83);
            nPortals++;
        }
    }
    CHECK(nPortals >= 1);
    CHECK(nPortals <= 8);
    CHECK(FreeNewUnits(tPlayer.pGame, UNIT_OBJECT, aObjects) == nPortals);
    // Once spawned: nothing more, and a new start is refused.
    CHECK(A3Q7::TimerCallbackSpawnPortals(tPlayer.pGame, pQuest) == 1);
    CHECK(FreeNewUnits(tPlayer.pGame, UNIT_OBJECT, aObjects) == 0);
    A3Q7::StartDarkWandererPortalTimer(tPlayer.pGame, tWanderer.Get());
    CHECK_FALSE(pBlock->bTimerStarted);
    // A completed player is left as is; the wanderer gone: the record pass only.
    pBlock->bPortalsSpawned = false;
    pBlock->nDarkWandererGUID = 0x7ffffff0;
    CHECK(A3Q7::TimerCallbackSpawnPortals(tPlayer.pGame, pQuest) == 1);
    CHECK(FreeNewUnits(tPlayer.pGame, UNIT_OBJECT, aObjects) == 0);
    ClearSlot(pRecord, QUEST_UnknownDuplicate1);
}
