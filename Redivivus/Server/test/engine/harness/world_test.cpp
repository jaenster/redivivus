// Redivivus' own code, not recovered from any Blizzard binary.
//
// The world helpers of engine_world.h: a test player moved out of town and back, the rooms around
// it, a populated room for the monster spawner, room population with the town waypoint, and the
// Battle.net opt-out, each checked to leave the shared game as it found it.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Drlg/D2DrlgRoomCoordsStrc.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Server.data.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Headers/D2UnitAccess.h"

#include <stdexcept>
#include <vector>

using D2GamePlayersTest::TestPlayer;

namespace harness_world {

// levels.txt: Rogue Encampment is Id 1 and Cold Plains Id 3, both Act 0; Lut Gholein is Id 40, Act 1.
// The cases go to the Cold Plains: d2common_dungeon_test expects the rooms around the Cold Plains's
// entry not to be loaded yet.
constexpr int32_t kRogueEncampment = 1;
constexpr int32_t kColdPlains = 3;
constexpr int32_t kLutGholein = 40;

POINT Coords(D2UnitStrc * pUnit) {
    POINT t;
    D2Common::Units::GetCoords(pUnit, &t);
    return t;
}

// Whether pUnit is on pRoom's unit list. DrlgRoomIsUnitInRoom reads the first entry before testing
// it, so it cannot be asked about an empty room.
bool InRoomList(D2RoomStrc * pRoom, D2UnitStrc * pUnit) {
    for (D2UnitStrc * p = pRoom->pUnitList; p; p = p->pRoomNext) {
        if (p == pUnit) {
            return true;
        }
    }
    return false;
}

// A 0x07 map reveal (SendMapReveal: opcode, tile x, tile y, level; 6 bytes) for this room.
bool HasMapReveal(const std::vector<uint8_t> & aStream, D2RoomStrc * pRoom, int32_t eLevel) {
    D2DrlgRoomCoordsStrc tCoords;
    D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tCoords);
    for (size_t i = 0; i + 6 <= aStream.size(); i++) {
        if (aStream[i] == 0x07 && D2GamePlayersTest::ReadU16(&aStream[i + 1]) == (uint16_t)tCoords.sTileRect.left &&
            D2GamePlayersTest::ReadU16(&aStream[i + 3]) == (uint16_t)tCoords.sTileRect.top && aStream[i + 5] == (uint8_t)eLevel) {
            return true;
        }
    }
    return false;
}

}  // namespace harness_world

using namespace harness_world;

TEST_CASE("harness: WildernessScope takes a test player to the Cold Plains and back to its town tile") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "hwild1");
    REQUIRE(tPlayer.Ok());
    D2RoomStrc * pHome = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    const POINT tHome = Coords(tPlayer.pUnit);
    const uint32_t nFlagsEx = (uint32_t)tPlayer.pUnit->eUnitFlagsEx;
    REQUIRE(EngineTest::PlayerLevel(tPlayer.pUnit) == kRogueEncampment);
    tPlayer.Drain();
    D2RoomStrc * pWild = nullptr;
    {
        EngineTest::WildernessScope tScope(tPlayer, kColdPlains);
        REQUIRE(tScope.Ok());
        pWild = tScope.Room();
        CHECK(EngineTest::PlayerLevel(tPlayer.pUnit) == kColdPlains);
        CHECK(tPlayer.pClient->pRoom == pWild);
        CHECK(InRoomList(pWild, tPlayer.pUnit));
        CHECK_FALSE(InRoomList(pHome, tPlayer.pUnit));
        // RelocateUnit (SUnit.cpp line 0xc3c) tells the client of the room it landed in.
        CHECK(HasMapReveal(tPlayer.Drain(), pWild, kColdPlains));
    }
    CHECK(EngineTest::PlayerLevel(tPlayer.pUnit) == kRogueEncampment);
    CHECK(D2Common::Units::UnitGetRoom(tPlayer.pUnit) == pHome);
    CHECK(tPlayer.pClient->pRoom == pHome);
    CHECK(Coords(tPlayer.pUnit).x == tHome.x);
    CHECK(Coords(tPlayer.pUnit).y == tHome.y);
    CHECK(InRoomList(pHome, tPlayer.pUnit));
    CHECK_FALSE(InRoomList(pWild, tPlayer.pUnit));
    CHECK((uint32_t)tPlayer.pUnit->eUnitFlagsEx == nFlagsEx);
}

TEST_CASE("harness: WildernessScope activates the rooms out to a merc's follow and target range") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "hwild2");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tScope(tPlayer, kColdPlains, EngineTest::kSpawnAtWaypoint);
    REQUIRE(tScope.Ok());
    // ThinkHireable (0x005e52d0): the merc runs after its owner past 24 subtiles and looks for targets
    // within 0x19. Every subtile that far from the player, in all eight directions, has a room.
    static const int32_t kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static const int32_t kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    for (int i = 0; i < 8; i++) {
        CHECK(EngineTest::RoomLoadedAt(tScope.Room(), tScope.X() + kDx[i] * 25, tScope.Y() + kDy[i] * 25));
    }
}

TEST_CASE("harness: WildernessScope leaves the player in town for a level of another act") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "hwild3");
    REQUIRE(tPlayer.Ok());
    D2RoomStrc * pHome = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    const POINT tHome = Coords(tPlayer.pUnit);
    {
        // InitLevel hands another act to WarpToAct, which waits on the client.
        EngineTest::WildernessScope tScope(tPlayer, kLutGholein);
        CHECK_FALSE(tScope.Ok());
        CHECK(D2Common::Units::UnitGetRoom(tPlayer.pUnit) == pHome);
    }
    CHECK(D2Common::Units::UnitGetRoom(tPlayer.pUnit) == pHome);
    CHECK(Coords(tPlayer.pUnit).x == tHome.x);
    CHECK(Coords(tPlayer.pUnit).y == tHome.y);
}

TEST_CASE("harness: PopulatedRoom gives a room spawn code 3 rolls a Cold Plains boss in") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    // A town has no populated level: GetLevelIdFromPopulatedRoomEx (0x0066bb20) gives LEVEL_None.
    CHECK(EngineTest::PopulatedRoom(pGame, kRogueEncampment, nullptr, nullptr) == nullptr);
    int32_t nX = 0;
    int32_t nY = 0;
    D2RoomStrc * pRoom = EngineTest::PopulatedRoom(pGame, kColdPlains, &nX, &nY);
    REQUIRE(pRoom != nullptr);
    CHECK((int32_t)D2Common::DUNGEON::Dungeon::GetLevelIdFromPopulatedRoom(pRoom) == kColdPlains);
    CHECK(D2Common::Collision::DungeonFindRoomGame(pRoom, nX, nY) == pRoom);
    // InitRoomEx built the room with its near list, each of which touches it.
    for (uint32_t i = 0; i < pRoom->nRoomListCount; i++) {
        CHECK(D2Common::DUNGEON::Dungeon::DoRoomsTouchOrOverlap(pRoom, pRoom->ppRoomList[i]) == 1);
    }
    D2MonsterRegionStrc * pRegion = EngineTest::MonsterRegion(pGame, kColdPlains);
    REQUIRE(pRegion != nullptr);
    CHECK((int32_t)pRegion->eLevelId == kColdPlains);
    CHECK(pRegion->nCounter > 0);

    // SpawnMonster codes past monstats and superuniques: code 3 rolls through
    // MonRegionRollRandomMonsterType (0x005bde80), which on normal difficulty picks from the level's
    // levels.txt umon list.
    const std::set<std::pair<int32_t, uint32_t>> tBefore = EngineTest::GameUnits(pGame);
    const int32_t nCode = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize + D2Common::DATATBLS::MonsterTbls::GetSuperUniquesTxtCount() + 3;
    D2UnitStrc * pBoss = D2Game::Monsters::Spawn::SpawnMonster(pGame, pRoom, nCode, nX, nY, 1);
    REQUIRE(pBoss != nullptr);
    D2LevelsTxt * pLevels = D2Common::DATATBLS::LvlTbls::LevelsGetLine((eD2LevelId)kColdPlains);
    REQUIRE(pLevels->nValidUMonCount > 0);
    bool bListed = false;
    for (int i = 0; i < pLevels->nValidUMonCount; i++) {
        bListed = bListed || pLevels->umon[i] == (int16_t)pBoss->nClassId;
    }
    CHECK(bListed);
    EngineTest::FreeUnitsExcept(pGame, tBefore);
    CHECK(EngineTest::GameUnits(pGame) == tBefore);
}

TEST_CASE("harness: PopulateScope puts the town waypoint beside the waypoint spawn and takes it away") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "hwild4");
    REQUIRE(tPlayer.Ok());
    const std::set<std::pair<int32_t, uint32_t>> tBefore = EngineTest::GameUnits(tPlayer.pGame);
    D2RoomStrc * pRoom = nullptr;
    {
        EngineTest::WildernessScope tScope(tPlayer, kRogueEncampment, EngineTest::kSpawnAtWaypoint);
        REQUIRE(tScope.Ok());
        pRoom = tScope.Room();
        REQUIRE((pRoom->eFlags & 1) == 0);
        EngineTest::PopulateScope tPopulate(tPlayer.pGame, pRoom);
        CHECK(tPopulate.Populated() > 0);
        CHECK((pRoom->eFlags & 1) == 1);
        D2UnitStrc * pWaypoint = EngineTest::FindObjectNear(pRoom, EngineTest::kOperateFnWaypoint);
        REQUIRE(pWaypoint != nullptr);
        // objects.txt: the waypoint's OperateFn is 23, the slot of OperateFuncActivateWaypoint in
        // OBJECTSOPERATEFN, which TakeWaypoint (0x00584f60) requires.
        CHECK(D2Common::Units::GetObjectTxtRecordFromObject(pWaypoint)->OperateFn == 23);
    }
    CHECK(EngineTest::GameUnits(tPlayer.pGame) == tBefore);
    CHECK((pRoom->eFlags & 1) == 0);
    CHECK(EngineTest::PlayerLevel(tPlayer.pUnit) == kRogueEncampment);
}

TEST_CASE("harness: NoBattleNetScope runs as an open server and hands the realm table back on a throw") {
    ENGINE_TEST_REQUIRE_DATA();
    D2BattleNetEventCallbackTable * pRealm = BattleNetServerService;
    const BOOL bIsBnet = IsBattleNetServer;
    {
        EngineTest::NoBattleNetScope tScope;
        // InitAsBnetServer (0x0052c0e0) with no table clears both; IsValidChecks (0x0052c690) then
        // skips fpFindPlayerToken.
        CHECK(BattleNetServerService == nullptr);
        CHECK(IsBattleNetServer == 0);
    }
    CHECK(BattleNetServerService == pRealm);
    CHECK(IsBattleNetServer == bIsBnet);
    try {
        EngineTest::NoBattleNetScope tScope;
        throw std::runtime_error("a failed REQUIRE");
    } catch (const std::runtime_error &) {
    }
    CHECK(BattleNetServerService == pRealm);
    CHECK(IsBattleNetServer == bIsBnet);
}
