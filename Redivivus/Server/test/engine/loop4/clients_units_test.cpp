// Redivivus' own code, not recovered from any Blizzard binary.
//
// Client and unit paths a joined player reaches (D2Game Game/Clients.cpp, Unit/SUnit.cpp): the arena
// dead flag, the movement broadcast that drops a moving unit as a target, the appearance wrappers,
// the class change that rebuilds a client's player in place, the stairs, RelocateUnitToRoom for a
// player and a ground item, and an active charm freed with its owner.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Items/Items/Drop.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"

#include <string.h>

#include <vector>

using D2GamePlayersTest::TestPlayer;

namespace loop4_clients {

namespace Clients = D2Game::GAME::Clients;
namespace SUnit = D2Game::UNIT::SUnit;
namespace Dungeon = D2Common::DUNGEON::Dungeon;

int X(D2UnitStrc * p) {
    return D2Common::Units::GetXPosFromDynamicPathUnit(p);
}

int Y(D2UnitStrc * p) {
    return D2Common::Units::GetYPosFromDynamicPathUnit(p);
}

// The level of the room the unit stands in (the client's own room follows on its next update).
int UnitLevel(D2UnitStrc * p) {
    return (int)Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(p));
}

// The first unit of eType in pRoom or a room adjacent to it (rooms joined by a warp tile are adjacent
// across levels), other than pNot, in level eLevel when that is not -1.
D2UnitStrc * NearUnit(D2RoomStrc * pRoom, int eType, D2UnitStrc * pNot = nullptr, int eLevel = -1) {
    D2RoomStrc ** ppRooms = nullptr;
    int nRooms = 0;
    Dungeon::DrlgRoomGetAdjacentRoomsList(pRoom, &ppRooms, &nRooms);
    for (int i = 0; i < nRooms; i++) {
        for (D2UnitStrc * p = ppRooms[i]->pUnitList; p; p = p->pRoomNext) {
            if ((int)UnitGetType(p) == eType && p != pNot &&
                (eLevel < 0 || (int)Dungeon::DrlgRoomGetLevelIdFromRoom(ppRooms[i]) == eLevel)) {
                return p;
            }
        }
    }
    return nullptr;
}

}  // namespace loop4_clients

using namespace loop4_clients;

TEST_CASE("loop4 clients: the arena dead flag is client flag 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "l4arena1");
    REQUIRE(tPlayer.Ok());
    // ArenaSetClientDead (1.14d 0x9f7 halts on null): set ORs 4 into fClientFlags (sending the score
    // first when it was clear), clear masks it off; ArenaIsClientDead reads bit 2.
    const int nFlags = tPlayer.pClient->fClientFlags;
    CHECK(Clients::ArenaIsClientDead(tPlayer.pClient) == 0u);
    Clients::ArenaSetClientDead(tPlayer.pClient, 1);
    CHECK((tPlayer.pClient->fClientFlags & 4) == 4);
    CHECK(Clients::ArenaIsClientDead(tPlayer.pClient) == 1u);
    // Already set: stays set.
    Clients::ArenaSetClientDead(tPlayer.pClient, 1);
    CHECK(Clients::ArenaIsClientDead(tPlayer.pClient) == 1u);
    Clients::ArenaSetClientDead(tPlayer.pClient, 0);
    CHECK(Clients::ArenaIsClientDead(tPlayer.pClient) == 0u);
    CHECK(tPlayer.pClient->fClientFlags == (nFlags & ~4));
    tPlayer.pClient->fClientFlags = nFlags;
}

TEST_CASE("loop4 clients: a moving unit stops being the target of the players and monsters around it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "l4moveA");
    REQUIRE(tA.Ok());
    TestPlayer tB(2, "l4moveB", tA);
    REQUIRE(tB.Ok());
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tA.pUnit);
    REQUIRE(pRoom != nullptr);
    // A monster beside the players (monstats.txt 0, skeleton1), freed at the end of the case.
    D2UnitStrc * pNpc = D2Game::Monsters::Spawn::SpawnMonster(tA.pGame, pRoom, 0, X(tA.pUnit) + 2, Y(tA.pUnit) + 2, 1);
    REQUIRE(pNpc != nullptr);
    D2Common::Units::SetTargetUnitForDynamicUnit(tA.pUnit, tB.pUnit);
    D2Common::Units::SetTargetUnitForDynamicUnit(pNpc, tB.pUnit);
    REQUIRE(SUnit::GetTargetEx(tA.pGame, tA.pUnit) == tB.pUnit);
    REQUIRE(SUnit::GetTargetEx(tA.pGame, pNpc) == tB.pUnit);
    // Another unit moving leaves both targets alone (ClearTargetIfMatch compares the target).
    D2Game::GAME::Clients::BroadcastMovementToAdjacentRooms(tA.pGame, pRoom, tA.pUnit);
    CHECK(SUnit::GetTargetEx(tA.pGame, pNpc) == tB.pUnit);
    // BroadcastMovementToAdjacentRooms: every unit of every room adjacent to pRoom whose target is the
    // moving unit loses it (Player::ClearTargetIfMatch, Monster::ClearTargetIfMatch).
    D2Game::GAME::Clients::BroadcastMovementToAdjacentRooms(tA.pGame, pRoom, tB.pUnit);
    CHECK(SUnit::GetTargetEx(tA.pGame, tA.pUnit) == nullptr);
    CHECK(SUnit::GetTargetEx(tA.pGame, pNpc) == nullptr);
    SUnit::FreeServerUnit(tA.pGame, pNpc);
}

TEST_CASE("loop4 clients: the appearance wrappers fill one of SaveCharAppearance's two arrays each") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(5, "l4look1");
    REQUIRE(tPlayer.Ok());
    // AppearenceItems sets the 16-byte buffer to 0xff and passes it as SaveCharAppearance's first
    // array, AppearenceItems2 as its second.
    char aFirst[16];
    char aSecond[16];
    memset(aFirst, 0xff, sizeof(aFirst));
    memset(aSecond, 0xff, sizeof(aSecond));
    D2Common::INVENTORY::Inventory::SaveCharAppearance(tPlayer.pUnit, aFirst, aSecond);
    uint32_t aOut[4];
    memset(aOut, 0, sizeof(aOut));
    Clients::AppearenceItems(tPlayer.pClient, tPlayer.pUnit, aOut, sizeof(aOut));
    CHECK(memcmp(aOut, aFirst, 16) == 0);
    memset(aOut, 0, sizeof(aOut));
    Clients::AppearenceItems2(tPlayer.pClient, tPlayer.pUnit, aOut, sizeof(aOut));
    CHECK(memcmp(aOut, aSecond, 16) == 0);
}

TEST_CASE("loop4 clients: ClientJoinGame2 rebuilds the client's player as the given class in place") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "l4class1");
    REQUIRE(tPlayer.Ok());
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    const int nX = X(tPlayer.pUnit);
    const int nY = Y(tPlayer.pUnit);
    tPlayer.Drain();
    // ClientJoinGame2 (and ClientJoinGame): the old unit is freed (its collision stays: out first),
    // a new character of the class is made (LoadCharacterAndSendGameData, not from a save: 0x0B
    // handshake) and placed on the old spot (PlacePlayerInRoom: 0x15 reassign at x, y).
    D2GamePlayersTest::ClearUnitCollision(tPlayer.pUnit);
    Clients::ClientJoinGame2(tPlayer.pGame, tPlayer.pClient, 3);
    tPlayer.pUnit = Clients::ClientGetControlUnit(tPlayer.pClient, 0);
    REQUIRE(tPlayer.pUnit != nullptr);
    CHECK(tPlayer.pUnit->nClassId == 3u);
    CHECK(D2Common::Units::UnitGetRoom(tPlayer.pUnit) == pRoom);
    CHECK(X(tPlayer.pUnit) == nX);
    CHECK(Y(tPlayer.pUnit) == nY);
    std::vector<uint8_t> aStream = tPlayer.Drain();
    std::vector<uint8_t> a0b = D2GamePlayersTest::FindFramedPacket(aStream, 0x0b, 6);
    REQUIRE(a0b.size() == 6);
    CHECK(a0b[1] == UNIT_PLAYER);
    CHECK(D2GamePlayersTest::ReadU32(&a0b[2]) == UnitGetId(tPlayer.pUnit));
    std::vector<uint8_t> a15 = D2GamePlayersTest::FindFramedPacket(aStream, 0x15, 11);
    REQUIRE(a15.size() == 11);
    CHECK(D2GamePlayersTest::ReadU32(&a15[2]) == UnitGetId(tPlayer.pUnit));
    CHECK(D2GamePlayersTest::ReadU16(&a15[6]) == (uint16_t)nX);
    CHECK(D2GamePlayersTest::ReadU16(&a15[8]) == (uint16_t)nY);
    // ClientJoinGame takes the class as an int and also clears the loading flag (bit 0).
    D2GamePlayersTest::ClearUnitCollision(tPlayer.pUnit);
    Clients::ClientJoinGame(tPlayer.pClient, 6);
    tPlayer.pUnit = Clients::ClientGetControlUnit(tPlayer.pClient, 0);
    REQUIRE(tPlayer.pUnit != nullptr);
    CHECK(tPlayer.pUnit->nClassId == 6u);
    CHECK(tPlayer.pClient->nClass == 6);
    CHECK((tPlayer.pClient->fClientFlags & 1) == 0);
    CHECK(tPlayer.pClient->pRoom == pRoom);
    CHECK(X(tPlayer.pUnit) == nX);
    CHECK(Y(tPlayer.pUnit) == nY);
    tPlayer.Drain();
    // Both left a delete queued on the room (AllocDrlgDelete), which the next frame frees.
    Clients::FreePendingDrlgDeletes(tPlayer.pGame);
}

TEST_CASE("loop4 clients: CollectNearbyUnitPositions lists the players nearest first") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "l4nearA");
    REQUIRE(tA.Ok());
    TestPlayer tB(2, "l4nearB", tA);
    REQUIRE(tB.Ok());
    // Only players are listed (sAddUnitToProximitySortedList), sorted by |dx| + |dy| from the client's
    // player, as 9-byte records: type, GUID, x, y. The client's own player is at distance 0, so it
    // heads the list whatever the limit; nCount is rewritten by the serialiser.
    for (uint32_t nLimit = 1; nLimit <= 4; nLimit++) {
        CAPTURE(nLimit);
        tA.pClient->nPacketBuffer.nCount = 0x55;
        Clients::CollectNearbyUnitPositions(tA.pClient, nLimit);
        const uint32_t nCount = tA.pClient->nPacketBuffer.nCount;
        CHECK(nCount >= 1);
        CHECK(nCount <= nLimit);
        const uint8_t nType = tA.pClient->nPacketBuffer.aEntries[0].nUnitType;
        const uint32_t nGuid = tA.pClient->nPacketBuffer.aEntries[0].nUnitGUID;
        const uint16_t nX = tA.pClient->nPacketBuffer.aEntries[0].nX;
        const uint16_t nY = tA.pClient->nPacketBuffer.aEntries[0].nY;
        CHECK(nType == UNIT_PLAYER);
        CHECK(nGuid == UnitGetId(tA.pUnit));
        CHECK(nX == (uint16_t)X(tA.pUnit));
        CHECK(nY == (uint16_t)Y(tA.pUnit));
    }
}

TEST_CASE("loop4 units: the stairs up from the Cave take a player to the Cold Plains") {
    ENGINE_TEST_REQUIRE_DATA();
    // levels.txt 9 Cave Level 1, below 3 Cold Plains; a player entering the Cave stands at its exit up.
    constexpr int32_t kCave1 = 9;
    constexpr int32_t kColdPlains = 3;
    EngineTest::WorldPlayer tPlayer(1, "l4stairs1", kCave1);
    REQUIRE(tPlayer.Ok());
    REQUIRE(EngineTest::PlayerLevel(tPlayer.Unit()) == kCave1);
    // The staircase is a preset unit of the room: populated for the case (freed before the player
    // goes home).
    EngineTest::PopulateScope tPopulate(tPlayer.Game(), tPlayer.Room());
    D2UnitStrc * pWarp = NearUnit(tPlayer.Room(), UNIT_WARP, nullptr, kCave1);
    REQUIRE(pWarp != nullptr);
    // The staircase on the Cave side; the populated rooms include the Cold Plains room the warp tile
    // joins it to, so the staircase there is already spawned.
    REQUIRE(UnitLevel(tPlayer.Unit()) == kCave1);
    tPlayer.Player().Drain();
    // TakeStairs: the matching staircase on the other side (TakeStairsInternal), a free spot by it,
    // RelocateUnit there, the walk off the stairs and a 0x0D to the client (message type 1).
    SUnit::TakeStairs(tPlayer.Game(), tPlayer.Unit(), pWarp);
    CHECK(UnitLevel(tPlayer.Unit()) == kColdPlains);
    const std::vector<uint8_t> a0d = D2GamePlayersTest::FindFramedPacket(tPlayer.Player().Drain(), 0x0d, 13);
    REQUIRE(a0d.size() == 13);
    CHECK(a0d[1] == UNIT_PLAYER);
    CHECK(D2GamePlayersTest::ReadU32(&a0d[2]) == UnitGetId(tPlayer.Unit()));
    CHECK(a0d[6] == 1);
}

TEST_CASE("loop4 units: RelocateUnitToRoom moves a player and a ground item to the given spot") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "l4reloc1");
    REQUIRE(tPlayer.Ok());
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    const int nX = X(tPlayer.pUnit);
    const int nY = Y(tPlayer.pUnit);
    // The player case: a new dynamic path at (x, y) in the room, then the walk there. The unit comes
    // off its room first, as SaveOrFreeUnit leaves a unit RoomInit relocates.
    D2GamePlayersTest::ClearUnitCollision(tPlayer.pUnit);
    D2Common::Unit::DrlgRoomClearUnitRoomLink(tPlayer.pUnit);
    SUnit::RelocateUnitToRoom(tPlayer.pGame, tPlayer.pUnit, pRoom, nX + 2, nY);
    CHECK(X(tPlayer.pUnit) == nX + 2);
    CHECK(Y(tPlayer.pUnit) == nY);
    CHECK(D2Common::Units::UnitGetRoom(tPlayer.pUnit) == pRoom);
    CHECK(tPlayer.pUnit->nAct == 0);
    // A ground item: a static path at the spot, back in the room, its despawn frame recalculated
    // (CalcDespawnTimer).
    D2UnitStrc * pItem = d2game_items::GroundItem("hp1");
    REQUIRE(pItem != nullptr);
    D2RoomStrc * pItemRoom = D2Common::Units::UnitGetRoom(pItem);
    REQUIRE(pItemRoom != nullptr);
    D2Common::Units::RemoveCollisionVector(pItem);
    D2Common::Unit::DrlgRoomClearUnitRoomLink(pItem);
    pItem->pUnitData.pUnitDataItem->nActionStamp = 0;
    const int nIx = pItem->pPath.pStaticPath->nPosX;
    const int nIy = pItem->pPath.pStaticPath->nPosY;
    SUnit::RelocateUnitToRoom(tPlayer.pGame, pItem, pItemRoom, nIx + 1, nIy);
    CHECK(D2Common::Units::UnitGetRoom(pItem) == pItemRoom);
    CHECK(pItem->pPath.pStaticPath->nPosX == nIx + 1);
    CHECK(pItem->pUnitData.pUnitDataItem->nActionStamp ==
          D2Game::ITEMS::Items::Drop::CalcDespawnTimer(tPlayer.pGame, pItem));
    d2game_items::FreeGround(pItem);
}

TEST_CASE("loop4 units: an active charm is freed with the player that carries it") {
    ENGINE_TEST_REQUIRE_DATA();
    uint32_t nCharm = 0;
    ::SGAMEDATA * pGame = nullptr;
    {
        TestPlayer tPlayer(4, "l4charm1");
        REQUIRE(tPlayer.Ok());
        pGame = tPlayer.pGame;
        // A magic small charm (cm1) in the inventory grid whose requirements the player meets is an
        // active charm (IsActiveCharm: a charm, page INVPAGE_INVENTORY, CheckEquipRequirements).
        D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_level, 90, 0);
        D2UnitStrc * pCharm = d2game_items::GiveItem(tPlayer.pUnit, "cm1", 0, 0, true, QUALITY_MAGIC);
        REQUIRE(pCharm != nullptr);
        CHECK(D2Common::ITEMS::Items::IsActiveCharm(pCharm, tPlayer.pUnit) != 0);
        nCharm = UnitGetId(pCharm);
        EngineTest::SettleItemCommands(tPlayer.pGame, tPlayer.pUnit);
    }
    // FreeInventoryItems takes every item out (the active charm through the inventory check) and
    // frees it.
    CHECK(SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nCharm) == nullptr);
}
