// Redivivus' own code, not recovered from any Blizzard binary.
//
// RoomSeedScope and WorldPlayer (engine_world.h): the act rooms' seeds a spawn advances, put back by
// the scope and by d2common's D2cScope, and a joined player standing in the shared game's Blood Moor.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/test/engine/d2common/d2common_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Headers/D2UnitAccess.h"

#include <string.h>

#include <vector>

namespace harness_seeds {

// monstats.txt Id 5, the Zombie: an Act I monster with no minions.
constexpr int kZombie = 5;
// levels.txt Id 2, the Blood Moor: the level D2cGetWorld stands in.
constexpr int32_t kBloodMoor = 2;

std::vector<uint8_t> RoomSeed(D2RoomStrc * pRoom) {
    return std::vector<uint8_t>((const uint8_t *)&pRoom->sSeed, (const uint8_t *)&pRoom->sSeed + sizeof(pRoom->sSeed));
}

}  // namespace harness_seeds

using namespace harness_seeds;

TEST_CASE("harness: RoomSeedScope puts back the room seed a spawn advanced") {
    ENGINE_TEST_REQUIRE_DATA();
    D2cWorld * pWorld = D2cGetWorld();
    REQUIRE(pWorld != nullptr);
    D2RoomStrc * pRoom = nullptr;
    std::vector<uint8_t> aBefore;
    {
        D2cScope tScope;
        REQUIRE(D2cSpawnBase().bFound);
        pRoom = D2cRoomAt(D2cSpawnBase().nX, D2cSpawnBase().nY);
        REQUIRE(pRoom != nullptr);
        aBefore = RoomSeed(pRoom);
        {
            EngineTest::RoomSeedScope tSeeds(pWorld->pGame);
            CHECK(tSeeds.Rooms() > 0);
            // SpawnMonster rolls the monster's own seed and its stats from the room's seed.
            REQUIRE(D2cSpawnMonster(kZombie, 2, 2) != nullptr);
            CHECK(RoomSeed(pRoom) != aBefore);
        }
        CHECK(RoomSeed(pRoom) == aBefore);
        // D2cScope does the same on its own.
        REQUIRE(D2cSpawnMonster(kZombie, 4, 2) != nullptr);
        CHECK(RoomSeed(pRoom) != aBefore);
    }
    CHECK(RoomSeed(pRoom) == aBefore);
}

TEST_CASE("harness: WorldPlayer stands a joined player in the Blood Moor and takes it out again") {
    ENGINE_TEST_REQUIRE_DATA();
    D2cWorld * pWorld = D2cGetWorld();
    REQUIRE(pWorld != nullptr);
    const std::set<std::pair<int, uint32_t>> tBefore = D2cAllUnits();
    {
        D2cScope tScope;
        REQUIRE(D2cSpawnBase().bFound);
        EngineTest::WorldPlayer tPlayer(1, "hworld1");
        REQUIRE(tPlayer.Ok());
        CHECK(tPlayer.Game() == pWorld->pGame);
        CHECK(UnitGetType(tPlayer.Unit()) == UNIT_PLAYER);
        CHECK(tPlayer.Client() != nullptr);
        CHECK(EngineTest::PlayerLevel(tPlayer.Unit()) == kBloodMoor);
        // Onto the free rectangle D2cScope found: the spot is walkable, so it is kept.
        const int nX = D2cSpawnBase().nX + 2;
        const int nY = D2cSpawnBase().nY + 2;
        REQUIRE(tPlayer.MoveTo(nX, nY));
        CHECK(tPlayer.X() == nX);
        CHECK(tPlayer.Y() == nY);
        CHECK(tPlayer.Room() == D2cRoomAt(nX, nY));
        CHECK(tPlayer.Client()->pRoom == tPlayer.Room());
        // No active room that far out.
        CHECK_FALSE(tPlayer.MoveTo(nX + 100000, nY));
    }
    CHECK(D2cAllUnits() == tBefore);
}
