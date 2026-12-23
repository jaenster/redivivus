// Redivivus' own code, not recovered from any Blizzard binary.
//
// The client-side helpers of engine_world.h: SystemMsgScope for ProcessClientMessageSystem,
// DisconnectClient against the test server's QServer, PickUpDuringTrade and SettleItemCommands,
// each checked to leave the realm table, the players and the shared game as they were.
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/test/engine/engine_test.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2BattleNetEventCallbackTable.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Server.data.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"

#include <string.h>

#include <stdexcept>
#include <vector>

using D2GamePlayersTest::TestPlayer;

namespace harness_clients {

void SendSystem(uint32_t nClientId, uint8_t nSubType) {
    std::vector<uint8_t> a = EngineTest::SystemMsgScope::Message(nClientId, nSubType);
    D2Game::GAME::Server::ProcessClientMessageSystem(a.data(), (int32_t)a.size());
}

int32_t SendBytes(TestPlayer & tPlayer, const std::vector<uint8_t> & aBytes) {
    std::vector<char> aPacket(aBytes.begin(), aBytes.end());
    aPacket.resize(aBytes.size() + 8, 0);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, aPacket.data(),
                                                                                   (uint32_t)aBytes.size());
}

int32_t TradeState(const TestPlayer & tPlayer) {
    return D2Common::Units::GetPlayerData(tPlayer.pUnit)->dwTradeState;
}

}  // namespace harness_clients

using namespace harness_clients;

TEST_CASE("harness: SystemMsgScope lets 0x01 and 0xFD reach the system-info source, and hands the table back") {
    ENGINE_TEST_REQUIRE_DATA();
    D2BattleNetEventCallbackTable * pRealm = BattleNetServerService;
    const BOOL bIsBnet = IsBattleNetServer;
    {
        EngineTest::SystemMsgScope tScope;
        REQUIRE(BattleNetServerService != nullptr);
        CHECK(BattleNetServerService->fpReserved2_systemMsg != nullptr);
        CHECK(BattleNetServerService->fpServerLogMessage != nullptr);
        CHECK(tScope.Calls() == 0);
        // ProcessClientMessageSystem: subtypes 0x01 and 0xFD ask fpReserved2_systemMsg for the 0xFF01
        // reply; 0xFA and 0xFC only look the client's address up; 0xFB also kills the connection.
        // Client 0x7ffffff0 is no client of the test server's QServer: the replies go nowhere.
        SendSystem(0x7ffffff0u, 0x01);
        CHECK(tScope.Calls() == 1);
        SendSystem(0x7ffffff0u, 0xfd);
        CHECK(tScope.Calls() == 2);
        SendSystem(0x7ffffff0u, 0xfa);
        SendSystem(0x7ffffff0u, 0xfc);
        SendSystem(0x7ffffff0u, 0xfb);
        CHECK(tScope.Calls() == 2);
        // Any other subtype falls through the switch.
        SendSystem(0x7ffffff0u, 0x02);
        CHECK(tScope.Calls() == 2);
    }
    CHECK(BattleNetServerService == pRealm);
    CHECK(IsBattleNetServer == bIsBnet);
    try {
        EngineTest::SystemMsgScope tScope;
        throw std::runtime_error("a failed REQUIRE");
    } catch (const std::runtime_error &) {
    }
    CHECK(BattleNetServerService == pRealm);
    std::vector<uint8_t> a = EngineTest::SystemMsgScope::Message(0x01020304u, 0xfd);
    REQUIRE(a.size() == 16);
    CHECK(a[0] == 0x04);
    CHECK(a[3] == 0x01);
    CHECK(a[5] == 0xfd);
}

TEST_CASE("harness: DisconnectClient takes a fixture player out and tells the others") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tStay(0, "hstay1");
    REQUIRE(tStay.Ok());
    TestPlayer tGone(3, "hgone1", tStay);
    REQUIRE(tGone.Ok());
    ::SGAMEDATA * pGame = tGone.pGame;
    const uint32_t nGoneId = tGone.nClientId;
    tStay.Drain();
    // The player's collision stays behind CleanUpClient (player_fixture.h): out first.
    D2GamePlayersTest::ClearUnitCollision(tGone.pUnit);
    D2Game::GAME::Server::DisconnectClient(pGame, tGone.pClient, 3);
    // CleanUpClient freed the client and its unit: the fixture must not do it again.
    tGone.pClient = nullptr;
    tGone.pUnit = nullptr;
    CHECK(D2Game::GAME::Clients::GetClientFromGmeByClientId(pGame, nGoneId) == nullptr);
    // DisconnectClient broadcasts a 0x5A event (D2SCmdSystemMsgStrc, 40 bytes): the reason as the
    // message type, colour 4, the character name at offset 8.
    const std::vector<uint8_t> aEvent = D2GamePlayersTest::FindFramedPacket(tStay.Drain(), 0x5a, 40);
    REQUIRE(aEvent.size() == 40);
    CHECK(aEvent[1] == 3);
    CHECK(aEvent[2] == 4);
    CHECK(strncmp((const char *)&aEvent[8], "hgone1", 16) == 0);
}

TEST_CASE("harness: PickUpDuringTrade puts a ground item on the cursor with a trade open") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "hcurA");
    REQUIRE(tA.Ok());
    TestPlayer tB(4, "hcurB", tA);
    REQUIRE(tB.Ok());
    // 0x13 interact with player B opens the request, B's button 3 accepts it: both in trade state 3
    // (player_trade_test.cpp).
    const uint32_t nB = UnitGetId(tB.pUnit);
    CHECK(SendBytes(tA, {0x13, 0, 0, 0, 0, (uint8_t)nB, (uint8_t)(nB >> 8), (uint8_t)(nB >> 16), (uint8_t)(nB >> 24)}) == 0);
    CHECK(SendBytes(tB, {0x4f, 3, 0, 0, 0, 0, 0}) == 0);
    REQUIRE(TradeState(tA) == 3);
    eD2UnitType eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    const BOOL bBusy = D2Game::UNIT::SUnit::GetInteractInfo(tA.pUnit, &eType, &nGuid);
    REQUIRE(bBusy);
    D2UnitStrc * pItem = d2game_items::GroundItem("hp1");
    REQUIRE(pItem != nullptr);
    // PickToCursor returns at once while GetPlayerTradeTickOrBusy is nonzero.
    CHECK_FALSE(d2game_items::PickUp(tA.pUnit, pItem));
    CHECK(UnitGetMode(pItem) == eD2ItemAnimMode_ns::Ground);
    CHECK(EngineTest::PickUpDuringTrade(tA.pGame, tA.pUnit, pItem));
    CHECK(D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(tA.pUnit->pInventory) == pItem);
    // PickToCursor sets the cursor mode (4) on the item.
    CHECK(UnitGetMode(pItem) == 4);
    CHECK(TradeState(tA) == 3);
    eD2UnitType eAfter = NUM_UNITTYPE;
    uint32_t nAfter = 0;
    CHECK(D2Game::UNIT::SUnit::GetInteractInfo(tA.pUnit, &eAfter, &nAfter) == bBusy);
    CHECK(eAfter == eType);
    CHECK(nAfter == nGuid);
    D2Common::INVENTORY::Inventory::SetCursorItem(tA.pUnit->pInventory, nullptr);
    d2game_items::FreeItem(pItem);
}

TEST_CASE("harness: SettleItemCommands clears the commands a GiveItem leaves queued") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "hsettle1");
    REQUIRE(tPlayer.Ok());
    EngineTest::SettleItemCommands(tPlayer.pGame, tPlayer.pUnit);
    D2UnitStrc * pItem = d2game_items::GiveItem(tPlayer.pUnit, "hp1", 0, 0, true);
    REQUIRE(pItem != nullptr);
    // PickToCursor set ITEMCMD_CURSOR_PICKUP_ITEM and queued the item on the update list.
    CHECK(D2Common::ITEMS::Items::CheckItemDataD2ItemCmd(pItem, ITEMCMD_CURSOR_PICKUP_ITEM) != 0);
    CHECK(D2Common::INVENTORY::Inventory::GetUpdates(tPlayer.pUnit->pInventory) != nullptr);
    EngineTest::SettleItemCommands(tPlayer.pGame, tPlayer.pUnit);
    // ClearFlagsAndCommands clears every command but ITEMCMD_DELETE (1), which the item lacks;
    // FreeUpdatesFromInventory empties the list. The item stays in the grid.
    CHECK((uint32_t)D2Common::ITEMS::Items::GetItemDataD2ItemCmd(pItem) == 0);
    CHECK(D2Common::INVENTORY::Inventory::GetUpdates(tPlayer.pUnit->pInventory) == nullptr);
    CHECK(UnitGetMode(pItem) == eD2ItemAnimMode_ns::Container);
}
