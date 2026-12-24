// Redivivus' own code, not recovered from any Blizzard binary.
//
// FrameScope (engine_world.h): server frames of the shared game as the game tick runs them, the
// passes they reach (client update, pending DRLG deletes, idle room freeing and the inactive-unit
// respawn, the unused ground items) and the shared game put back afterwards.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/SCLIENT.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/ROOM.h"
#include "Source/D2Common/DRLG_ROOM.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Drlg/ACT.h"
#include "Source/D2Common/Drlg/D2DrlgRoomCoordsStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Game/Unit/SUnitInactive.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Source/D2Headers/D2OriginalModes.h"

#include <string.h>

#include <vector>

using D2GamePlayersTest::TestPlayer;

namespace harness_frames {

namespace Dungeon = D2Common::DUNGEON::Dungeon;

// levels.txt Ids 9 to 16, Act I's caves, holes, pits and the underground passage: populated levels
// few cases go to. The case takes the first whose PopulatedRoom no case left active.
constexpr int32_t kFirstCave = 9;
constexpr int32_t kLastCave = 16;

std::vector<uint8_t> SeedBytes(::SGAMEDATA * pGame) {
    return std::vector<uint8_t>((const uint8_t *)&pGame->pGameSeed, (const uint8_t *)&pGame->pGameSeed + sizeof(pGame->pGameSeed));
}

// The inactive-unit node SaveOrFreeUnit filed for the room starting at (nX, nY), keyed by the room's
// subtile origin (sFindAndRemoveInactiveUnitsByRoom).
D2InactiveUnitListStrc * InactiveNode(::SGAMEDATA * pGame, int nAct, int32_t nX, int32_t nY) {
    for (D2InactiveUnitListStrc * p = pGame->pInactiveUnitList[nAct]; p; p = p->pNext) {
        if (p->nX == nX && p->nY == nY) {
            return p;
        }
    }
    return nullptr;
}

int32_t MonstersOfClassIn(ROOM * pRoom, int32_t nClass) {
    int32_t n = 0;
    for (UNIT * p = pRoom->pUnitList; p; p = p->ptRoomNext) {
        n += UnitGetType(p) == UNIT_MONSTER && (int32_t)p->nClassId == nClass;
    }
    return n;
}

}  // namespace harness_frames

using namespace harness_frames;

TEST_CASE("harness: FrameScope runs frames off dwGameFrame and gives the game seed and units back") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    const std::set<std::pair<int32_t, uint32_t>> tBefore = EngineTest::GameUnits(pGame);
    const std::vector<uint8_t> aSeed = SeedBytes(pGame);
    const uint32_t nFrame = pGame->dwGameFrame;
    {
        EngineTest::FrameScope tFrames(pGame);
        REQUIRE(tFrames.Ok());
        // ServerGameLoop's first statement: dwGameFrame++.
        tFrames.Run(3);
        CHECK(pGame->dwGameFrame == nFrame + 3);
        // SrvProcessAllGames with the fixed stats tick.
        CHECK(pGame->dwStatsTick == 0x400u);
        const int32_t nRan = tFrames.RunUntilPeriod(12);
        CHECK(nRan >= 1);
        CHECK(nRan <= 12);
        CHECK(pGame->dwGameFrame % 12 == 0);
        CHECK(pGame->dwGameFrame == nFrame + 3 + (uint32_t)nRan);
    }
    CHECK(EngineTest::GameUnits(pGame) == tBefore);
    CHECK(SeedBytes(pGame) == aSeed);
}

TEST_CASE("harness: FrameScope reaches sUpdateClients, which finishes an act change") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "hframe1");
    REQUIRE(tPlayer.Ok());
    REQUIRE(tPlayer.pClient->ConnectionState == 4);
    EngineTest::FrameScope tFrames(tPlayer.pGame);
    // sUpdateClients case 5 (changing act): once every room near the client is active it sends the
    // state command 4 and puts the client back in state 4. The town rooms around the player are.
    D2Game::GAME::Clients::SetConnectionState(tPlayer.pClient, 5);
    tPlayer.Drain();
    tFrames.Run(1);
    CHECK(tPlayer.pClient->ConnectionState == 4);
    // The client is still in the game after many frames: CheckClientTimeouts saw it as alive.
    tFrames.Run(30);
    CHECK(tPlayer.pClient->ConnectionState == 4);
    CHECK(D2Game::UNIT::SUnit::UnitGetClientDebug(tPlayer.pUnit, (char *)__FILE__, __LINE__) == tPlayer.pClient);
}

TEST_CASE("harness: FrameScope reaches FreePendingDrlgDeletes") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    ROOM * pRoom = d2game_items::Town().pRoom;
    REQUIRE(pRoom != nullptr);
    EngineTest::FrameScope tFrames(pGame);
    // AllocDrlgDelete queues a delete on the room and flags the act; FreePendingDrlgDeletes frees
    // every room's list of a flagged act and clears the flag, each frame.
    Dungeon::AllocDrlgDelete(pRoom, UNIT_ITEM, 0x7fff1234u);
    CHECK(pRoom->pDrlgDelete != nullptr);
    CHECK(pRoom->pDrlgAct->bDrlgDeleteIsSet != 0);
    tFrames.Run(1);
    CHECK(pRoom->pDrlgDelete == nullptr);
    CHECK(pRoom->pDrlgAct->bDrlgDeleteIsSet == 0);
}

TEST_CASE("harness: FrameScope reaches FreeIdleRooms and the inactive-unit respawn of the room") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    const std::set<std::pair<int32_t, uint32_t>> tBefore = EngineTest::GameUnits(pGame);
    D2InactiveUnitListStrc * aLists[5];
    memcpy(aLists, pGame->pInactiveUnitList, sizeof(aLists));
    {
        EngineTest::FrameScope tFrames(pGame);
        int32_t nX = 0;
        int32_t nY = 0;
        // Activated after the scope began, with no player near: the frames may free it.
        ROOM * pRoom = nullptr;
        int32_t eLevel = kFirstCave;
        for (; eLevel <= kLastCave && !pRoom; eLevel++) {
            pRoom = EngineTest::PopulatedRoom(pGame, eLevel, &nX, &nY);
            if (pRoom && tFrames.Pinned(pRoom)) {
                pRoom = nullptr;
            }
        }
        eLevel--;
        REQUIRE(pRoom != nullptr);
        ACT * pAct = pRoom->pDrlgAct;
        D2DrlgRoomCoordsStrc tCoords;
        Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
        // The first frame's sInitNewRooms populates it (bit 0) since InitRoomEx set bRoomDirty.
        tFrames.Run(1);
        CHECK((pRoom->eFlags & 1) == 1);
        // A Fallen (monstats 19, Act I) the room will hold when it goes idle.
        constexpr int32_t kFallen = 19;
        UNIT * pMonster = D2Game::Monsters::Spawn::SpawnMonster(pGame, pRoom, kFallen, nX, nY, MMODE_NEUTRAL);
        REQUIRE(pMonster != nullptr);
        const uint32_t nGuid = UnitGetId(pMonster);
        const int32_t nFallen = MonstersOfClassIn(pRoom, kFallen);
        REQUIRE(nFallen >= 1);
        // FreeIdleRooms runs every 12th frame; each call adds one to the room's idle count (no client
        // in it) and frees the room once the count passes 10: off the act's list, its units saved
        // (SaveOrFreeUnit) to the act's inactive list under the room's origin.
        int32_t nIdleBefore = -1;
        for (int i = 0; i < 16 && tFrames.RoomActive(pAct, pRoom); i++) {
            nIdleBefore = pRoom->nIdleTicks;
            tFrames.RunUntilPeriod(12);
        }
        CHECK(nIdleBefore == 10);
        CHECK_FALSE(tFrames.RoomActive(pAct, pRoom));
        CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, nGuid) == nullptr);
        const int nAct = (int)D2Common::Drlg::DrlgGetActNum((eD2LevelId)eLevel);
        REQUIRE(InactiveNode(pGame, nAct, (int32_t)tCoords.nBackCornerGameX, (int32_t)tCoords.nBackCornerGameY) != nullptr);
        // Activated again, the next frame's sInitNewRooms runs RoomInit on the new ROOM, which
        // takes the node off the list and respawns what it held. The level's rooms may be gone by now
        // (FreeInactiveLevelData, every 11th frame, once no room of it is active): PopulatedRoom lays
        // the level out again from its seed, which gives the same room at the same origin.
        ROOM * pAgain = EngineTest::PopulatedRoom(pGame, eLevel, nullptr, nullptr);
        REQUIRE(pAgain != nullptr);
        D2DrlgRoomCoordsStrc tAgain;
        Dungeon::DrlgRoomGetRoomCoordinates(pAgain, &tAgain);
        REQUIRE(tAgain.nBackCornerGameX == tCoords.nBackCornerGameX);
        REQUIRE(tAgain.nBackCornerGameY == tCoords.nBackCornerGameY);
        CHECK(InactiveNode(pGame, nAct, (int32_t)tCoords.nBackCornerGameX, (int32_t)tCoords.nBackCornerGameY) != nullptr);
        tFrames.Run(1);
        CHECK(InactiveNode(pGame, nAct, (int32_t)tCoords.nBackCornerGameX, (int32_t)tCoords.nBackCornerGameY) == nullptr);
        CHECK(MonstersOfClassIn(pAgain, kFallen) >= nFallen);
    }
    CHECK(EngineTest::GameUnits(pGame) == tBefore);
    CHECK(memcmp(aLists, pGame->pInactiveUnitList, sizeof(aLists)) == 0);
}

TEST_CASE("harness: FrameScope reaches the 1500-frame pass that frees expired ground items") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    EngineTest::FrameScope tFrames(pGame);
    UNIT * pItem = d2game_items::GroundItem("hp1");
    REQUIRE(pItem != nullptr);
    const uint32_t nGuid = UnitGetId(pItem);
    // Drop::FreeUnusedItems frees a ground item whose nActionStamp is set and not after
    // dwGameFrame; sFreeUnusedItemsPeriodic runs it when dwGameFrame % 1500 == 0.
    pItem->uTypeData.pUnitDataItem->nActionStamp = (int32_t)pGame->dwGameFrame + 1;
    tFrames.RunUntilPeriod(1500);
    CHECK(pGame->dwGameFrame % 1500 == 0);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid) == nullptr);
}
