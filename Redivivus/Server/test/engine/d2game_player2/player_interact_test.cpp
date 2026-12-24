// Redivivus' own code, not recovered from any Blizzard binary.
//
// Ending and cancelling a player's interaction with a live unit (Player.cpp CancelInteraction and
// EndInteraction): the Horadric Cube, another item, and an object.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/SCLIENT.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Player/Player.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"
#include "Source/D2Headers/D2MaxPlayers.h"

#include <vector>

using namespace D2GamePlayersTest;

namespace D2GamePlayer2Interact {

namespace Player = D2Game::PLAYER::Player;
namespace SUnit = D2Game::UNIT::SUnit;

bool Interacting(UNIT * pUnit, UNIT_TYPE * peType = nullptr, uint32_t * pnGuid = nullptr) {
    UNIT_TYPE eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    const BOOL bHas = SUnit::GetInteractInfo(pUnit, &eType, &nGuid);
    if (peType) {
        *peType = eType;
    }
    if (pnGuid) {
        *pnGuid = nGuid;
    }
    return bHas != 0;
}

// No 0x62 (7 bytes) in a drained stream, which the client's size rule frames to its last byte, so a
// 0x62 byte inside another packet neither counts nor hides one past an unframed opcode.
bool NoInteractStop(const std::vector<uint8_t> & aStream) {
    size_t nFramed = 0;
    for (const std::vector<uint8_t> & a : SplitPackets(aStream)) {
        nFramed += a.size();
    }
    CHECK(nFramed == aStream.size());
    return FindFramedPacket(aStream, 0x62, 7).empty();
}

}  // namespace D2GamePlayer2Interact

using namespace D2GamePlayer2Interact;

TEST_CASE("d2game player: cancelling a Horadric Cube interaction closes it and tells the client") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(3, "TestP2Cube");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    UNIT * pCube = d2game_items::GiveItem(pUnit, "box", 0, 0, true);
    REQUIRE(pCube != nullptr);
    const uint32_t nCube = UnitGetId(pCube);
    // CancelInteraction with the cube (ItemsTxt code "box ", 0x20786f62): CubeOnCubeInteractionEnd
    // clears the interaction and 0x62 names the cube (type 4).
    SUnit::SetInteractInfo(pUnit, UNIT_ITEM, nCube);
    UNIT_TYPE eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    REQUIRE(Interacting(pUnit, &eType, &nGuid));
    CHECK(eType == UNIT_ITEM);
    CHECK(nGuid == nCube);
    CHECK(Player::GetPlayerTradeTickOrBusy(pUnit) == 1);
    tPlayer.Drain();
    Player::CancelInteraction(pGame, pUnit);
    CHECK_FALSE(Interacting(pUnit));
    const std::vector<uint8_t> aStop = FindFramedPacket(tPlayer.Drain(), 0x62, 7);
    REQUIRE(aStop.size() == 7);
    CHECK(aStop[1] == UNIT_ITEM);
    CHECK(ReadU32(&aStop[2]) == nCube);
    // EndInteraction closes it too, without a packet.
    SUnit::SetInteractInfo(pUnit, UNIT_ITEM, nCube);
    Player::EndInteraction(pGame, pUnit);
    CHECK_FALSE(Interacting(pUnit));
    CHECK(NoInteractStop(tPlayer.Drain()));
    // Any other item: both return without touching the interaction, and no 0x62 goes out.
    UNIT * pWeapon = D2Common::INVENTORY::Inventory::INVENTORYGetBodyItemByLocation(pUnit->pInventory, 4);
    REQUIRE(pWeapon != nullptr);
    SUnit::SetInteractInfo(pUnit, UNIT_ITEM, UnitGetId(pWeapon));
    Player::CancelInteraction(pGame, pUnit);
    CHECK(Interacting(pUnit));
    CHECK(NoInteractStop(tPlayer.Drain()));
    Player::EndInteraction(pGame, pUnit);
    CHECK(Interacting(pUnit));
    SUnit::ClearInteractInfo(pUnit);
}

TEST_CASE("d2game player: ending an object interaction resets the object and clears the link") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(2, "TestP2Object");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    POINT tAt;
    D2Common::Units::GetCoords(pUnit, &tAt);
    ROOM * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    // Object class 0x98: ObjmodeHandleObjectDeactivation puts it back to mode 0 (its
    // ChangeAnimMode(pObject, 0) branch for 0x98).
    UNIT * pObject = SUnit::CreateUnit(UNIT_OBJECT, 0x98, tAt.x + 2, tAt.y + 2, pGame, pRoom, 1, OBJECT_MODE_OPERATING, 0);
    REQUIRE(pObject != nullptr);
    const uint32_t nObject = UnitGetId(pObject);
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_OPERATING);
    SUnit::SetInteractInfo(pUnit, UNIT_OBJECT, nObject);
    REQUIRE(Interacting(pUnit));
    Player::EndInteraction(pGame, pUnit);
    CHECK_FALSE(Interacting(pUnit));
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    // Cancelling does the same and then sends 0x62 for the object (type 2).
    D2Common::Units::ChangeAnimMode(pObject, OBJECT_MODE_OPERATING);
    SUnit::SetInteractInfo(pUnit, UNIT_OBJECT, nObject);
    tPlayer.Drain();
    Player::CancelInteraction(pGame, pUnit);
    CHECK_FALSE(Interacting(pUnit));
    CHECK(UnitGetMode(pObject) == OBJECT_MODE_NEUTRAL);
    const std::vector<uint8_t> aStop = FindFramedPacket(tPlayer.Drain(), 0x62, 7);
    REQUIRE(aStop.size() == 7);
    CHECK(aStop[1] == UNIT_OBJECT);
    CHECK(ReadU32(&aStop[2]) == nObject);
    // The object's GUID is the player's unique id but not a town portal (class 0x3b), so
    // DestroyPortalPair leaves it alone.
    const uint32_t nSaved = Player::GetPlayerUniqueId(pUnit);
    Player::SetUniqueId(pUnit, nObject);
    Player::DestroyPortalPair(pGame, pUnit);
    CHECK(SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, nObject) == pObject);
    Player::SetUniqueId(pUnit, nSaved);
    // Freed the way DestroyPortalPair frees a portal.
    D2Common::DUNGEON::Dungeon::AllocDrlgDelete(D2Common::Units::UnitGetRoom(pObject), UNIT_OBJECT, nObject);
    SUnit::FreeServerUnit(pGame, pObject);
    CHECK(SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, nObject) == nullptr);
}

TEST_CASE("d2game player: the /players override counts only in hosted and single-player games") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2PlayersX");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    const eD2HostGameType eSaved = pGame->nGameType;
    const int32_t nReal = Player::CountPlayers(pGame);
    REQUIRE(nReal >= 1);
    REQUIRE(nReal < 8);
    // CountPlayers returns max(override, living players) for game types 1, 2 and 3 only; the
    // override takes 0..D2_MAX_PLAYERS (8) and ignores anything larger.
    Player::CommandPlayersX(D2_MAX_PLAYERS);
    Player::CommandPlayersX(D2_MAX_PLAYERS + 1);
    pGame->nGameType = SGAMETYPE_SINGLEPLAYER;
    CHECK(Player::CountPlayers(pGame) == D2_MAX_PLAYERS);
    pGame->nGameType = SGAMETYPE_LAN_HOST;
    CHECK(Player::CountPlayers(pGame) == D2_MAX_PLAYERS);
    pGame->nGameType = SGAMETYPE_OBNET_HOST;
    CHECK(Player::CountPlayers(pGame) == D2_MAX_PLAYERS);
    pGame->nGameType = SGAMETYPE_BNET_HOST;
    CHECK(Player::CountPlayers(pGame) == nReal);
    pGame->nGameType = SGAMETYPE_SINGLEPLAYER;
    Player::CommandPlayersX(0);
    CHECK(Player::CountPlayers(pGame) == nReal);
    pGame->nGameType = eSaved;
}

TEST_CASE("d2game player: ClearTargetIfMatch clears only the matching target") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "TestP2Target");
    REQUIRE(tPlayer.Ok());
    TestPlayer tOther(1, "TestP2Target2", tPlayer);
    REQUIRE(tOther.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    UNIT * pUnit = tPlayer.pUnit;
    D2Common::Units::SetTargetUnitForDynamicUnit(pUnit, tOther.pUnit);
    REQUIRE(SUnit::GetTargetEx(pGame, pUnit) == tOther.pUnit);
    Player::ClearTargetIfMatch(pGame, pUnit, pUnit);
    CHECK(SUnit::GetTargetEx(pGame, pUnit) == tOther.pUnit);
    Player::ClearTargetIfMatch(pGame, pUnit, tOther.pUnit);
    CHECK(SUnit::GetTargetEx(pGame, pUnit) == nullptr);
}
