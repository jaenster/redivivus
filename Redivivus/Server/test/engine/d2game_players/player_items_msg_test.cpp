// Redivivus' own code, not recovered from any Blizzard binary.
//
// A fixture player (player_fixture.h) moving its starter weapon between body and cursor (0x1C, 0x1A),
// swapping weapon sets (0x60), and walking or running to a point (0x01, 0x03), through the PlayerMsg
// dispatcher.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <algorithm>

using namespace D2GamePlayersTest;

namespace {

int32_t SendItemMsg(TestPlayer & tPlayer, const std::vector<uint8_t> & aBytes) {
    std::vector<char> aPacket(aBytes.begin(), aBytes.end());
    aPacket.resize(aBytes.size() + 8, 0);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(
        tPlayer.pGame, tPlayer.pUnit, aPacket.data(), (uint32_t)aBytes.size());
}

D2UnitStrc * ItemAtBodyLoc(D2UnitStrc * pUnit, uint32_t nBodyLoc) {
    return D2Common::INVENTORY::Inventory::GetItemByGridOffset(pUnit->pInventory, nBodyLoc);
}

std::vector<uint8_t> At(uint8_t nOpcode, uint16_t nX, uint16_t nY) {
    return {nOpcode, (uint8_t)nX, (uint8_t)(nX >> 8), (uint8_t)nY, (uint8_t)(nY >> 8)};
}

}  // namespace

TEST_CASE("d2game players: the starter weapon goes to the cursor and back to the right hand") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "ItemBarb");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    // CharStats.txt: the barbarian starts with a hand axe and a buckler; body location 4 is the right
    // arm, 5 the left (BodyLocs.txt).
    D2UnitStrc * pWeapon = ItemAtBodyLoc(pUnit, 4);
    REQUIRE(pWeapon != nullptr);
    const uint32_t nWeapon = UnitGetId(pWeapon);
    CHECK(D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(pUnit->pInventory) == nullptr);
    // 0x1C [op][body loc:u16]: body location 0 and 11 or more are refused (PlrMsgCheckBodyLoc).
    CHECK(SendItemMsg(tPlayer, {0x1c, 0x00, 0x00}) != 0);
    CHECK(SendItemMsg(tPlayer, {0x1c, 0x04, 0x00}) == 0);
    CHECK(ItemAtBodyLoc(pUnit, 4) == nullptr);
    CHECK(D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(pUnit->pInventory) == pWeapon);
    // 0x1A [op][item guid][body loc:u32] for an item that is not on the cursor: refused.
    D2UnitStrc * pShield = ItemAtBodyLoc(pUnit, 5);
    REQUIRE(pShield != nullptr);
    const uint32_t nShield = UnitGetId(pShield);
    CHECK(SendItemMsg(tPlayer, {0x1a, (uint8_t)nShield, (uint8_t)(nShield >> 8), (uint8_t)(nShield >> 16), (uint8_t)(nShield >> 24), 4, 0, 0, 0}) != 0);
    // Body location 12 is past the table: bad data (IsBodyLocValidInline).
    CHECK(SendItemMsg(tPlayer, {0x1a, (uint8_t)nWeapon, (uint8_t)(nWeapon >> 8), (uint8_t)(nWeapon >> 16), (uint8_t)(nWeapon >> 24), 12, 0, 0, 0}) == 2);
    CHECK(SendItemMsg(tPlayer, {0x1a, (uint8_t)nWeapon, (uint8_t)(nWeapon >> 8), (uint8_t)(nWeapon >> 16), (uint8_t)(nWeapon >> 24), 4, 0, 0, 0}) == 0);
    CHECK(ItemAtBodyLoc(pUnit, 4) == pWeapon);
    CHECK(D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(pUnit->pInventory) == nullptr);
}

TEST_CASE("d2game players: 0x60 swaps to the empty second weapon set and back") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "SwapBarb");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pWeapon = ItemAtBodyLoc(pUnit, 4);
    REQUIRE(pWeapon != nullptr);
    CHECK(D2Game::GAME::Clients::HasWeaponSwapped(tPlayer.pClient) == 0);
    tPlayer.Drain();
    // ReceiveWeaponSwap (expansion only) runs ItemMode::WeaponSwap: the second set is empty, so the
    // right hand is empty after the swap, and the client's swap flag is set.
    CHECK(SendItemMsg(tPlayer, {0x60}) == 0);
    CHECK(D2Game::GAME::Clients::HasWeaponSwapped(tPlayer.pClient) != 0);
    CHECK(ItemAtBodyLoc(pUnit, 4) == nullptr);
    // The client is told with 0x97 (SendWeaponSwitch, one byte).
    const std::vector<uint8_t> aStream = tPlayer.Drain();
    CHECK(std::find(aStream.begin(), aStream.end(), (uint8_t)0x97) != aStream.end());
    CHECK(SendItemMsg(tPlayer, {0x60}) == 0);
    CHECK(D2Game::GAME::Clients::HasWeaponSwapped(tPlayer.pClient) == 0);
    CHECK(ItemAtBodyLoc(pUnit, 4) == pWeapon);
}

TEST_CASE("d2game players: walking and running take a point within 0x32 tiles") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "Walker");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    POINT tAt;
    D2Common::Units::GetCoords(pUnit, &tAt);
    const uint16_t nX = (uint16_t)tAt.x;
    const uint16_t nY = (uint16_t)tAt.y;
    // sCheckIfInrangeAndReassign: only a 5-byte packet, and only a point within 0x32 tiles on each
    // axis (sCheckIfCoordsAreInRange); farther is a bad target.
    CHECK(SendItemMsg(tPlayer, {0x01, 0, 0, 0}) == 3);
    CHECK(SendItemMsg(tPlayer, At(0x01, (uint16_t)(nX + 0x33), nY)) == 1);
    CHECK(SendItemMsg(tPlayer, At(0x03, nX, (uint16_t)(nY - 0x33))) == 1);
    CHECK(SendItemMsg(tPlayer, At(0x01, (uint16_t)(nX + 3), nY)) == 0);
    CHECK(SendItemMsg(tPlayer, At(0x03, nX, (uint16_t)(nY + 3))) == 0);
    // Walk/run to a unit: 9 bytes, a unit type below 6, a unit that exists.
    CHECK(SendItemMsg(tPlayer, {0x02, 0, 0, 0, 0}) == 3);
    CHECK(SendItemMsg(tPlayer, {0x04, 7, 0, 0, 0, 0, 0, 0, 0}) == 2);
}
