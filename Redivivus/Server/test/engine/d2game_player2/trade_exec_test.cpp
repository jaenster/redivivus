// Redivivus' own code, not recovered from any Blizzard binary.
//
// The trade buttons' refusal paths and a trade that fails when both accept (sPlrTradeExecuteTrade
// and sPlrTradeResetTradeState): offered gold the payer no longer has, gold the receiver cannot hold,
// items the receiver has no room for, accepting with a cursor item, unaccepting (button 7) and a
// second accept-request. The successful trade is d2game_items/trade_test.cpp's.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Player/PlayerTrade.h"
#include "Source/D2Game/Unit/Item.h"

#include <initializer_list>
#include <string>

using namespace d2game_items;

namespace {

namespace Trade = D2Game::PLAYER::PlayerTrade;

constexpr int32_t kCancel = 2;
constexpr int32_t kAcceptRequest = 3;
constexpr int32_t kAcceptTrade = 4;
constexpr int32_t kUnaccept = 7;
constexpr int32_t kOfferGold = 8;

D2UnitDataPlayerStrc * Data(D2UnitStrc * pPlayer) {
    return D2Common::Units::GetPlayerData(pPlayer);
}

std::string Bytes(std::initializer_list<uint8_t> a) {
    return std::string(a.begin(), a.end());
}

bool Has(const std::string & s, std::initializer_list<uint8_t> a) {
    return s.find(Bytes(a)) != std::string::npos;
}

struct Deal {
    Hero tA{0, "payer"};
    Hero tB{1, "payee"};
    D2UnitStrc * A() { return tA.pPlayer; }
    D2UnitStrc * B() { return tB.pPlayer; }
    bool Ok() const { return tA.pPlayer && tB.pPlayer; }
    void Flush() {
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, A());
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, B());
    }
    void Open() {
        Flush();
        Trade::CheckIfCanStartTradeWithPlayer(Town().pGame, A(), B());
        Trade::ClickButton(Town().pGame, B(), kAcceptRequest, 0);
    }
    void Click(D2UnitStrc * pPlayer, int32_t nButton, int32_t nValue = 0) {
        Flush();
        Trade::ClickButton(Town().pGame, pPlayer, nButton, nValue);
    }
    void Drain() {
        tA.TakePackets();
        tB.TakePackets();
    }
    ~Deal() {
        if (Ok() && Trade::IsInteractingWithPlayer(Town().pGame, A(), 0)) {
            Click(A(), kCancel);
        }
    }
};

}  // namespace

// The first check of sPlrTradeExecuteTrade: a player's offer larger than the gold it now carries
// resets the trade (both states 5, both offers 0, 0x79 zeroes and 0x77 action 6 to both) and moves no
// gold: RemoveTradeItemMabye puts both players back as their trade copies saved them when the
// trade opened, gold included.
TEST_CASE("d2game player: a trade whose payer lost the offered gold is reset on accept") {
    ITEMS_TEST_REQUIRE_TOWN();
    Deal t;
    REQUIRE(t.Ok());
    SetStat(t.A(), UNITSTAT_level, 30);
    SetStat(t.B(), UNITSTAT_level, 30);
    SetStat(t.A(), UNITSTAT_gold, 1000);
    t.Open();
    t.Click(t.A(), kOfferGold, 600);
    REQUIRE(Data(t.A())->pTradeCopyInventory != nullptr);
    REQUIRE(Data(t.A())->pTradeCopyInventory->nGoldOffered == 600);
    SetStat(t.A(), UNITSTAT_gold, 100);
    t.Drain();
    t.Click(t.A(), kAcceptTrade);
    t.Click(t.B(), kAcceptTrade);
    CHECK(Data(t.A())->dwTradeState == 5);
    CHECK(Data(t.B())->dwTradeState == 5);
    CHECK(Data(t.A())->pTradeCopyInventory->nGoldOffered == 0);
    CHECK(Stat(t.A(), UNITSTAT_gold) == 1000);
    CHECK(Stat(t.B(), UNITSTAT_gold) == 0);
    const std::string sA = t.tA.TakePackets();
    CHECK(Has(sA, {0x79, 0, 0, 0, 0, 0}));
    CHECK(Has(sA, {0x79, 1, 0, 0, 0, 0}));
    CHECK(Has(sA, {0x77, 6}));
    CHECK(Has(t.tB.TakePackets(), {0x77, 6}));
}

// The second check: the receiver's gold plus the offer over its pack limit (level x 10000) resets the
// trade, the receiver hears 0x77 action 9 and the payer action 10; both are back at their gold of
// the trade's start.
TEST_CASE("d2game player: a trade the receiver cannot hold the gold of is reset on accept") {
    ITEMS_TEST_REQUIRE_TOWN();
    Deal t;
    REQUIRE(t.Ok());
    SetStat(t.A(), UNITSTAT_level, 30);
    SetStat(t.B(), UNITSTAT_level, 1);
    SetStat(t.A(), UNITSTAT_gold, 1000);
    t.Open();
    t.Click(t.A(), kOfferGold, 500);
    REQUIRE(Data(t.A())->pTradeCopyInventory->nGoldOffered == 500);
    // Level 1: limit 10000.
    SetStat(t.B(), UNITSTAT_gold, 9800);
    t.Drain();
    t.Click(t.A(), kAcceptTrade);
    t.Click(t.B(), kAcceptTrade);
    CHECK(Data(t.A())->dwTradeState == 5);
    CHECK(Stat(t.A(), UNITSTAT_gold) == 1000);
    CHECK(Stat(t.B(), UNITSTAT_gold) == 0);
    CHECK(Has(t.tB.TakePackets(), {0x77, 9}));
    CHECK(Has(t.tA.TakePackets(), {0x77, 10}));
}

// CanItemsBeTraded fails when the receiver's grid has no room for the offered item: offers go to 0,
// the full side hears 0x77 action 9 and the other 10, the trade resets, and cancelling it gives A
// its armor back (restored from the trade copy, so as a new unit).
TEST_CASE("d2game player: a trade the receiver has no room for is reset on accept") {
    ITEMS_TEST_REQUIRE_TOWN();
    Deal t;
    REQUIRE(t.Ok());
    // A 10 x 4 pack of 1 x 1 rings.
    for (int i = 0; i < 40; i++) {
        REQUIRE(GiveItem(t.B(), "rin", 0, 0, true, QUALITY_MAGIC) != nullptr);
    }
    D2UnitStrc * pArmor = GiveItem(t.A(), "qui", 0, 0);
    REQUIRE(pArmor != nullptr);
    t.Open();
    uint32_t nResult = 0;
    IMode::TakeItemToCursor(Town().pGame, t.A(), UnitGetId(pArmor), &nResult, 1, 0, nullptr, 0);
    REQUIRE(ToGrid(t.A(), pArmor, 0, 0, false, INVPAGE_TRADEGRID2));
    t.Drain();
    t.Click(t.A(), kAcceptTrade);
    t.Click(t.B(), kAcceptTrade);
    CHECK(Data(t.A())->dwTradeState == 5);
    CHECK(Data(t.B())->dwTradeState == 5);
    CHECK(Has(t.tB.TakePackets(), {0x77, 9}));
    CHECK(Has(t.tA.TakePackets(), {0x77, 10}));
    t.Click(t.A(), kCancel);
    CHECK(CountItems(t.A(), ClassIdOf("qui")) == 1);
    CHECK(CountItems(t.B(), ClassIdOf("qui")) == 0);
    CHECK(CountItems(t.B(), ClassIdOf("rin")) == 40);
}

// Button 4 needs state 3 and an empty cursor, else it answers 0x77 action 6 and changes nothing;
// button 7 takes an accept back (4 -> 3) and sends action 6 to both.
TEST_CASE("d2game player: accepting with a cursor item is refused and button 7 unaccepts") {
    ITEMS_TEST_REQUIRE_TOWN();
    Deal t;
    REQUIRE(t.Ok());
    D2UnitStrc * pRing = GiveItem(t.A(), "rin", 0, 0, true, QUALITY_MAGIC);
    REQUIRE(pRing != nullptr);
    t.Open();
    REQUIRE(Data(t.A())->dwTradeState == 3);
    uint32_t nResult = 0;
    IMode::TakeItemToCursor(Town().pGame, t.A(), UnitGetId(pRing), &nResult, 1, 0, nullptr, 0);
    REQUIRE(Inv::INVENTORYGetHandItem(InvOf(t.A())) == pRing);
    t.Drain();
    t.Click(t.A(), kAcceptTrade);
    CHECK(Data(t.A())->dwTradeState == 3);
    CHECK(t.tA.TakePackets() == Bytes({0x77, 6}));
    REQUIRE(ToGrid(t.A(), pRing, 0, 0, true, INVPAGE_INVENTORY));
    t.Click(t.A(), kAcceptTrade);
    CHECK(Data(t.A())->dwTradeState == 4);
    // B is told A accepted (action 5).
    CHECK(Has(t.tB.TakePackets(), {0x77, 5}));
    t.Drain();
    t.Click(t.A(), kUnaccept);
    CHECK(Data(t.A())->dwTradeState == 3);
    CHECK(Has(t.tA.TakePackets(), {0x77, 6}));
    CHECK(Has(t.tB.TakePackets(), {0x77, 6}));
    // Not in state 3.
    Data(t.A())->dwTradeState = 7;
    t.Click(t.A(), kAcceptTrade);
    CHECK(Data(t.A())->dwTradeState == 7);
    Data(t.A())->dwTradeState = 3;
}

// Button 3 is only valid for the asked player (state 2, the asker 1); in an open trade it cancels the
// trade with action 12 (PlrTradeCancelTradeAndCleanup).
TEST_CASE("d2game player: a second accept-request cancels an open trade") {
    ITEMS_TEST_REQUIRE_TOWN();
    Deal t;
    REQUIRE(t.Ok());
    t.Open();
    REQUIRE(Data(t.B())->pTradeCopyInventory != nullptr);
    t.Drain();
    t.Click(t.B(), kAcceptRequest);
    CHECK(Trade::IsInteractingWithPlayer(Town().pGame, t.A(), 0) == 0);
    CHECK(Trade::IsInteractingWithPlayer(Town().pGame, t.B(), 0) == 0);
    CHECK(Has(t.tB.TakePackets(), {0x77, 12}));
}
