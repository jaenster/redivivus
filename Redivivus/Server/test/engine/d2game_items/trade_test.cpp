// Redivivus' own code, not recovered from any Blizzard binary.
//
// Player-to-player trade on the server (D2Game PlayerTrade): the request, the accept, offering
// items and gold, both players accepting, and cancelling. Expected values are the trade's
// conservation rules: an item changes owner, gold moves from one pack to the other and is capped at
// the receiver's level x 10000 pack limit (D2Common GetInventoryGoldLimit).
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Player/PlayerTrade.h"
#include "Source/D2Game/Unit/Item.h"

using namespace d2game_items;

namespace {

namespace Trade = D2Game::PLAYER::PlayerTrade;

// The trade buttons of the 0x4f click-button message (PlrTrade ClickButton's switch).
constexpr int32_t kCancel = 2;
constexpr int32_t kAcceptRequest = 3;
constexpr int32_t kAcceptTrade = 4;
constexpr int32_t kOfferGold = 8;

D2UnitDataPlayerStrc * Data(D2UnitStrc * pPlayer) {
    return D2Common::Units::GetPlayerData(pPlayer);
}

// The server flushes item updates to the client each tick; the trade buttons wait for that.
void Flush(D2UnitStrc * pPlayer) {
    D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, pPlayer);
}

struct Pair {
    Hero tA{0, "seller"};
    Hero tB{1, "buyer"};
    D2UnitStrc * A() { return tA.pPlayer; }
    D2UnitStrc * B() { return tB.pPlayer; }
    // A asks B to trade (the 0x13 interact-with-player handler's server half), B accepts.
    void Open() {
        Flush(A());
        Flush(B());
        Trade::CheckIfCanStartTradeWithPlayer(Town().pGame, A(), B());
        Trade::ClickButton(Town().pGame, B(), kAcceptRequest, 0);
    }
    // A puts its own item into the trade window (pack -> cursor -> trade grid).
    bool Offer(D2UnitStrc * pItem) {
        uint32_t nResult = 0;
        IMode::TakeItemToCursor(Town().pGame, A(), UnitGetId(pItem), &nResult, 1, 0, nullptr, 0);
        return ToGrid(A(), pItem, 0, 0, false, INVPAGE_TRADEGRID2);
    }
    void BothAccept() {
        Flush(A());
        Flush(B());
        Trade::ClickButton(Town().pGame, A(), kAcceptTrade, 0);
        Trade::ClickButton(Town().pGame, B(), kAcceptTrade, 0);
    }
};

bool Owns(D2UnitStrc * pPlayer, D2UnitStrc * pItem) {
    for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(pPlayer)); p; p = Inv::GetNextItem(p)) {
        if (p == pItem) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("d2game items: a trade request links both players and the accept opens the window") {
    ITEMS_TEST_REQUIRE_TOWN();
    Pair tPair;
    Flush(tPair.A());
    Flush(tPair.B());
    Trade::CheckIfCanStartTradeWithPlayer(Town().pGame, tPair.A(), tPair.B());
    // The asker waits in state 1, the asked in state 2, each interacting with the other.
    CHECK(Data(tPair.A())->dwTradeState == 1);
    CHECK(Data(tPair.B())->dwTradeState == 2);
    eD2UnitType eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    REQUIRE(SUnit::GetInteractInfo(tPair.A(), &eType, &nGuid));
    CHECK(eType == UNIT_PLAYER);
    CHECK(nGuid == UnitGetId(tPair.B()));
    REQUIRE(SUnit::GetInteractInfo(tPair.B(), &eType, &nGuid));
    CHECK(nGuid == UnitGetId(tPair.A()));
    // The asked side (state 2) accepts; both move to the open window, state 3.
    Trade::ClickButton(Town().pGame, tPair.B(), kAcceptRequest, 0);
    CHECK(Data(tPair.A())->dwTradeState == 3);
    CHECK(Data(tPair.B())->dwTradeState == 3);
    CHECK(Data(tPair.A())->pTradeCopyInventory != nullptr);
    CHECK(Data(tPair.B())->pTradeCopyInventory != nullptr);
}

TEST_CASE("d2game items: an accepted trade moves the offered item and gold across") {
    ITEMS_TEST_REQUIRE_TOWN();
    Pair tPair;
    SetStat(tPair.A(), UNITSTAT_level, 20);
    SetStat(tPair.B(), UNITSTAT_level, 20);
    SetStat(tPair.A(), UNITSTAT_gold, 1000);
    SetStat(tPair.B(), UNITSTAT_gold, 2000);
    D2UnitStrc * pCap = GiveItem(tPair.A(), "cap", 0, 0);
    REQUIRE(pCap != nullptr);
    tPair.Open();
    REQUIRE(tPair.Offer(pCap));
    CHECK(CItems::GetContainingInventoryPage(pCap) == INVPAGE_TRADEGRID2);
    Trade::ClickButton(Town().pGame, tPair.B(), kOfferGold, 500);
    // One side accepting changes nothing yet.
    Flush(tPair.A());
    Flush(tPair.B());
    Trade::ClickButton(Town().pGame, tPair.A(), kAcceptTrade, 0);
    CHECK(Data(tPair.A())->dwTradeState == 4);
    CHECK(Stat(tPair.B(), UNITSTAT_gold) == 2000);
    CHECK(Owns(tPair.A(), pCap));
    Trade::ClickButton(Town().pGame, tPair.B(), kAcceptTrade, 0);
    // Gold is conserved: 500 left B and reached A.
    CHECK(Stat(tPair.A(), UNITSTAT_gold) == 1500);
    CHECK(Stat(tPair.B(), UNITSTAT_gold) == 1500);
    CHECK(CountItems(tPair.A(), ClassIdOf("cap")) == 0);
    CHECK(CountItems(tPair.B(), ClassIdOf("cap")) == 1);
}

TEST_CASE("d2game items: gold offered in a trade is capped at the receiver's pack limit") {
    ITEMS_TEST_REQUIRE_TOWN();
    Pair tPair;
    // A at level 1 carries at most 1 x 10000.
    SetStat(tPair.A(), UNITSTAT_level, 1);
    SetStat(tPair.B(), UNITSTAT_level, 30);
    SetStat(tPair.A(), UNITSTAT_gold, 9000);
    SetStat(tPair.B(), UNITSTAT_gold, 50000);
    tPair.Open();
    Trade::ClickButton(Town().pGame, tPair.B(), kOfferGold, 5000);
    REQUIRE(Data(tPair.B())->pTradeCopyInventory != nullptr);
    CHECK(Data(tPair.B())->pTradeCopyInventory->nGoldOffered == 1000);
    tPair.BothAccept();
    CHECK(Stat(tPair.A(), UNITSTAT_gold) == 10000);
    CHECK(Stat(tPair.B(), UNITSTAT_gold) == 49000);
}

TEST_CASE("d2game items: offering more gold than carried cancels the trade") {
    ITEMS_TEST_REQUIRE_TOWN();
    Pair tPair;
    SetStat(tPair.B(), UNITSTAT_level, 30);
    SetStat(tPair.B(), UNITSTAT_gold, 100);
    tPair.Open();
    Trade::ClickButton(Town().pGame, tPair.B(), kOfferGold, 101);
    CHECK(Data(tPair.A())->dwTradeState != 3);
    CHECK(Data(tPair.B())->dwTradeState != 3);
    CHECK(Stat(tPair.B(), UNITSTAT_gold) == 100);
}

TEST_CASE("d2game items: cancelling a trade returns the offered item to its owner") {
    ITEMS_TEST_REQUIRE_TOWN();
    Pair tPair;
    SetStat(tPair.B(), UNITSTAT_level, 30);
    SetStat(tPair.B(), UNITSTAT_gold, 3000);
    D2UnitStrc * pCap = GiveItem(tPair.A(), "cap", 0, 0);
    REQUIRE(pCap != nullptr);
    tPair.Open();
    REQUIRE(tPair.Offer(pCap));
    Trade::ClickButton(Town().pGame, tPair.B(), kOfferGold, 700);
    Flush(tPair.A());
    Flush(tPair.B());
    Trade::ClickButton(Town().pGame, tPair.A(), kCancel, 0);
    CHECK(Data(tPair.A())->dwTradeState != 3);
    CHECK(Data(tPair.B())->dwTradeState != 3);
    CHECK(Stat(tPair.B(), UNITSTAT_gold) == 3000);
    CHECK(CountItems(tPair.A(), ClassIdOf("cap")) == 1);
    CHECK(CountItems(tPair.B(), ClassIdOf("cap")) == 0);
    for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(tPair.A())); p; p = Inv::GetNextItem(p)) {
        CHECK(CItems::GetContainingInventoryPage(p) == INVPAGE_INVENTORY);
    }
    eD2UnitType eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    CHECK_FALSE(SUnit::GetInteractInfo(tPair.A(), &eType, &nGuid));
    CHECK_FALSE(SUnit::GetInteractInfo(tPair.B(), &eType, &nGuid));
}

TEST_CASE("d2game items: declining a trade request clears both interactions") {
    ITEMS_TEST_REQUIRE_TOWN();
    Pair tPair;
    Flush(tPair.A());
    Flush(tPair.B());
    Trade::CheckIfCanStartTradeWithPlayer(Town().pGame, tPair.A(), tPair.B());
    Trade::ClickButton(Town().pGame, tPair.B(), kCancel, 0);
    CHECK(Data(tPair.A())->dwTradeState != 1);
    CHECK(Data(tPair.B())->dwTradeState != 2);
    eD2UnitType eType = NUM_UNITTYPE;
    uint32_t nGuid = 0;
    CHECK_FALSE(SUnit::GetInteractInfo(tPair.A(), &eType, &nGuid));
    CHECK_FALSE(SUnit::GetInteractInfo(tPair.B(), &eType, &nGuid));
}
