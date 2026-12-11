// Redivivus' own code, not recovered from any Blizzard binary.
//
// Player-to-player trade (PlayerTrade.cpp) driven by the packets two fixture players send: 0x13
// interact with a player opens the request (CheckIfCanStartTradeWithPlayer), 0x4F buttons accept,
// offer gold, accept the trade or cancel (ClickButton, 1.14d mac at PlrTrade.cpp 0xb31 onward).
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Player/PlayerTrade.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <algorithm>

using namespace D2GamePlayersTest;

namespace {

namespace StatsEx = D2Common::Stats::StatsEx;

int32_t SendBytes(TestPlayer & tPlayer, const std::vector<uint8_t> & aBytes) {
    std::vector<char> aPacket(aBytes.begin(), aBytes.end());
    aPacket.resize(aBytes.size() + 8, 0);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(
        tPlayer.pGame, tPlayer.pUnit, aPacket.data(), (uint32_t)aBytes.size());
}

// 0x13 [op][unit type:u32][guid:u32]
int32_t Interact(TestPlayer & tPlayer, const TestPlayer & tOther) {
    const uint32_t n = UnitGetId(tOther.pUnit);
    return SendBytes(tPlayer, {0x13, 0, 0, 0, 0, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)});
}

// 0x4F [op][button:u16][param:u32]; ReceiveClickButton swaps the param's words, so the value the
// trade code sees (the gold) is sent with its words swapped.
int32_t Button(TestPlayer & tPlayer, uint16_t nButton, uint32_t nValue = 0) {
    const uint32_t nWire = (nValue << 16) | (nValue >> 16);
    return SendBytes(tPlayer, {0x4f, (uint8_t)nButton, (uint8_t)(nButton >> 8), (uint8_t)nWire, (uint8_t)(nWire >> 8),
                               (uint8_t)(nWire >> 16), (uint8_t)(nWire >> 24)});
}

int32_t TradeState(const TestPlayer & tPlayer) {
    return D2Common::Units::GetPlayerData(tPlayer.pUnit)->dwTradeState;
}

int32_t Gold(const TestPlayer & tPlayer) {
    return StatsEx::GetUnitStat(tPlayer.pUnit, UNITSTAT_gold, 0);
}

// Where the trade-request packet 0x77 [op][action] with nAction sits in a stream, or -1.
int64_t FindTradeAction(const std::vector<uint8_t> & aStream, uint8_t nAction) {
    for (size_t i = 0; i + 1 < aStream.size(); i++) {
        if (aStream[i] == 0x77 && aStream[i + 1] == nAction) {
            return (int64_t)i;
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("d2game players: a trade moves the offered gold when both accept") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "TradeA");
    REQUIRE(tA.Ok());
    TestPlayer tB(4, "TradeB", tA);
    REQUIRE(tB.Ok());
    StatsEx::SetUnitStat(tA.pUnit, UNITSTAT_gold, 500, 0);
    StatsEx::SetUnitStat(tB.pUnit, UNITSTAT_gold, 0, 0);
    tA.Drain();
    tB.Drain();
    // A asks B: A trade state 1, B 2; each client gets 0x77 (A action 0, B action 1).
    CHECK(Interact(tA, tB) == 0);
    CHECK(TradeState(tA) == 1);
    CHECK(TradeState(tB) == 2);
    CHECK(FindTradeAction(tA.Drain(), 0) >= 0);
    CHECK(FindTradeAction(tB.Drain(), 1) >= 0);
    // B accepts the request (button 3): both trade screens open, state 3, 0x77 action 6 to both, and
    // each gets the other's name in 0x78.
    CHECK(Button(tB, 3) == 0);
    CHECK(TradeState(tA) == 3);
    CHECK(TradeState(tB) == 3);
    const std::vector<uint8_t> aToA = tA.Drain();
    CHECK(FindTradeAction(aToA, 6) >= 0);
    std::vector<uint8_t> aName = {0x78, 'T', 'r', 'a', 'd', 'e', 'B'};
    CHECK(std::search(aToA.begin(), aToA.end(), aName.begin(), aName.end()) != aToA.end());
    tB.Drain();
    // A offers 120 gold (button 8): B is told 0x79 [op][0][amount], A [op][1][amount].
    CHECK(Button(tA, 8, 120) == 0);
    const std::vector<uint8_t> aGoldToB = {0x79, 0x00, 120, 0, 0, 0};
    const std::vector<uint8_t> aGoldToA = {0x79, 0x01, 120, 0, 0, 0};
    const std::vector<uint8_t> aB = tB.Drain();
    const std::vector<uint8_t> aA = tA.Drain();
    CHECK(std::search(aB.begin(), aB.end(), aGoldToB.begin(), aGoldToB.end()) != aB.end());
    CHECK(std::search(aA.begin(), aA.end(), aGoldToA.begin(), aGoldToA.end()) != aA.end());
    // A accepts (button 4): state 4, B hears action 5. B accepts: the trade runs and the gold moves.
    CHECK(Button(tA, 4) == 0);
    CHECK(TradeState(tA) == 4);
    CHECK(FindTradeAction(tB.Drain(), 5) >= 0);
    CHECK(Button(tB, 4) == 0);
    CHECK(Gold(tA) == 380);
    CHECK(Gold(tB) == 120);
    // sPlrTradeExecuteTrade leaves both in state 9, which the trade tick clears.
    CHECK(TradeState(tA) == 9);
    CHECK(TradeState(tB) == 9);
    StatsEx::SetUnitStat(tA.pUnit, UNITSTAT_gold, 0, 0);
    StatsEx::SetUnitStat(tB.pUnit, UNITSTAT_gold, 0, 0);
}

TEST_CASE("d2game players: a cancelled trade moves nothing and frees both players") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "CancelTA");
    REQUIRE(tA.Ok());
    TestPlayer tB(4, "CancelTB", tA);
    REQUIRE(tB.Ok());
    StatsEx::SetUnitStat(tA.pUnit, UNITSTAT_gold, 300, 0);
    CHECK(Interact(tA, tB) == 0);
    CHECK(Button(tB, 3) == 0);
    CHECK(Button(tA, 8, 200) == 0);
    // Offering more than carried cancels (button 8, PlrTradeCancelTradeAndCleanup with state 9 for
    // both, which the trade tick clears).
    CHECK(Button(tA, 8, 1000) == 0);
    CHECK(TradeState(tA) == 9);
    CHECK(TradeState(tB) == 9);
    CHECK(Gold(tA) == 300);
    CHECK(Gold(tB) == 0);
    // While the old trade winds down (state 9, GetPlayerTradeTickOrBusy) a new request is ignored.
    CHECK(Interact(tA, tB) == 0);
    CHECK(TradeState(tA) == 9);
    StatsEx::SetUnitStat(tA.pUnit, UNITSTAT_gold, 0, 0);
}

TEST_CASE("d2game players: buttons without a trade partner answer 0x77 action 12") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(1, "LoneTrade");
    REQUIRE(tA.Ok());
    tA.Drain();
    // ClickButton with no interact info: 0x77 action 0xc, ok.
    CHECK(Button(tA, 3) == 0);
    CHECK(tA.Drain() == std::vector<uint8_t>({0x77, 0x0c}));
    // A player farther than 0x32 or missing: interact refuses with bad target.
    CHECK(SendBytes(tA, {0x13, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0x7f}) == 1);
    // A unit type of 6 or more is bad data.
    CHECK(SendBytes(tA, {0x13, 6, 0, 0, 0, 0, 0, 0, 0}) == 2);
}
