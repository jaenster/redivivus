// Redivivus' own code, not recovered from any Blizzard binary.
//
// The parts of PlayerTrade around an open trade window: PlrTradeCheckAndInitiateTrade (an item
// moved while trading resets both sides to state 7 and refuses monster, quest and full-cube items),
// TradeTransferItemToCursor (the 10 s accept lock and the 0x77 action 14), CheckNoEquippedTradeItems,
// IsInteractingWithPlayer and SendEventMsg. The request, offer and accept flow is
// d2game_items/trade_test.cpp's.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Game/Player/PlayerTrade.h"
#include "Source/D2Game/Unit/Item.h"

#include <initializer_list>
#include <string>

using namespace d2game_items;

namespace {

namespace Trade = D2Game::PLAYER::PlayerTrade;

constexpr int32_t kCancel = 2;
constexpr int32_t kAcceptRequest = 3;

D2UnitDataPlayerStrc * Data(D2UnitStrc * pPlayer) {
    return D2Common::Units::GetPlayerData(pPlayer);
}

bool Has(const std::string & s, std::initializer_list<uint8_t> aBytes) {
    return s.find(std::string(aBytes.begin(), aBytes.end())) != std::string::npos;
}

struct TradePair {
    Hero tA{0, "tradera"};
    Hero tB{1, "traderb"};
    D2UnitStrc * A() { return tA.pPlayer; }
    D2UnitStrc * B() { return tB.pPlayer; }
    bool Ok() const { return tA.pPlayer && tB.pPlayer; }
    // A asks, B accepts: both get a trade copy (sInitCopyInventoryForTrade) and state 3.
    void Open() {
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, A());
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, B());
        Trade::CheckIfCanStartTradeWithPlayer(Town().pGame, A(), B());
        Trade::ClickButton(Town().pGame, B(), kAcceptRequest, 0);
    }
    void Drain() {
        tA.TakePackets();
        tB.TakePackets();
    }
    ~TradePair() {
        if (Ok() && Trade::IsInteractingWithPlayer(Town().pGame, A(), 0)) {
            D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, A());
            D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, B());
            Trade::ClickButton(Town().pGame, A(), kCancel, 0);
        }
    }
};

}  // namespace

// 0021254a: with both trade copies present, any item move sets both states to 7, schedules event
// 0xd and sends 0x77 action 6 to both; it returns 0 when the mover had already accepted (state 4).
TEST_CASE("d2game player: moving an item in an open trade resets both sides") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    D2UnitStrc * pSword = GiveItem(t.A(), "ssd", 0, 0);
    REQUIRE(pSword != nullptr);
    t.Open();
    REQUIRE(Data(t.A())->pTradeCopyInventory != nullptr);
    REQUIRE(Data(t.B())->pTradeCopyInventory != nullptr);
    t.Drain();
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pSword) == 1);
    CHECK(Data(t.A())->dwTradeState == 7);
    CHECK(Data(t.B())->dwTradeState == 7);
    CHECK((t.A()->eUnitFlagsEx & 0x400000) != 0);
    CHECK(Has(t.tA.TakePackets(), {0x77, 6}));
    CHECK(Has(t.tB.TakePackets(), {0x77, 6}));
    Data(t.A())->dwTradeState = 4;
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pSword) == 0);
    CHECK(Data(t.A())->dwTradeState == 7);
}

// A monster-flagged item, a quest item the partner already holds (HasQuestItem) and a cube that
// still has items in it (the 0x5a event message 10 first) are refused; a quest item the partner
// lacks is not.
TEST_CASE("d2game player: monster items, held quest items and a full cube cannot be traded") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    D2UnitStrc * pRing = GiveItem(t.A(), "rin", 0, 0, true, QUALITY_MAGIC);
    D2UnitStrc * pViper = GiveItem(t.A(), "vip", 0, 0, true);
    D2UnitStrc * pStaff = GiveItem(t.A(), "msf", 0, 0, true);
    D2UnitStrc * pCube = GiveItem(t.A(), "box", 0, 0, true);
    REQUIRE(pRing != nullptr);
    REQUIRE(pViper != nullptr);
    REQUIRE(pStaff != nullptr);
    REQUIRE(pCube != nullptr);
    REQUIRE(GiveItem(t.B(), "msf", 0, 0, true) != nullptr);
    REQUIRE(GiveItem(t.A(), "hp1", 0, 0, true, QUALITY_NORMAL, INVPAGE_CUBE) != nullptr);
    t.Open();
    t.Drain();
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pViper) == 1);
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pStaff) == 0);
    CItems::EditItemDataItemFlag(pRing, ITEMFLAG_MONSTER, 1);
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pRing) == 0);
    CItems::EditItemDataItemFlag(pRing, ITEMFLAG_MONSTER, 0);
    t.Drain();
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pCube) == 0);
    const std::string s = t.tA.TakePackets();
    REQUIRE(s.size() >= 2);
    CHECK((uint8_t)s[0] == 0x5a);
    CHECK((uint8_t)s[1] == 10);
}

// Without a trade the function returns dwTradeState <= 4; interacting with a non-player returns 1;
// a partner without a trade copy (asked, not yet accepted) returns 0.
TEST_CASE("d2game player: the trade item check outside an open trade") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    D2UnitStrc * pSword = GiveItem(t.A(), "ssd", 0, 0);
    REQUIRE(pSword != nullptr);
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pSword) == 1);
    Data(t.A())->dwTradeState = 5;
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pSword) == 0);
    Data(t.A())->dwTradeState = 0;
    D2Game::UNIT::SUnit::SetInteractInfo(t.A(), UNIT_ITEM, UnitGetId(pSword));
    Data(t.A())->dwTradeState = 5;
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pSword) == 1);
    Data(t.A())->dwTradeState = 0;
    D2Game::UNIT::SUnit::ClearInteractInfo(t.A());
    Trade::CheckIfCanStartTradeWithPlayer(Town().pGame, t.A(), t.B());
    REQUIRE(Trade::IsInteractingWithPlayer(Town().pGame, t.A(), 0) == 1);
    REQUIRE(Data(t.B())->pTradeCopyInventory == nullptr);
    CHECK(Trade::PlrTradeCheckAndInitiateTrade(Town().pGame, t.A(), pSword) == 0);
    Trade::ClickButton(Town().pGame, t.B(), kCancel, 0);
    CHECK(Trade::IsInteractingWithPlayer(Town().pGame, t.A(), 0) == 0);
}

// 00212264: taking an item back off the trade screen sets both accept locks to now + 10000 ms and
// sends 0x77 action 14 to both; if either had accepted (state 4) both gold offers are zeroed with
// 0x79 (0 for the own, 1 for the other's). Interacting with a non-player gets 0x77 action 12.
TEST_CASE("d2game player: taking an item off the trade screen locks the accept for ten seconds") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    t.Open();
    REQUIRE(Data(t.A())->pTradeCopyInventory != nullptr);
    t.Drain();
    const uint32_t nBefore = GetTickCount();
    Trade::TradeTransferItemToCursor(Town().pGame, t.A(), nullptr);
    const uint32_t nAfter = GetTickCount();
    for (D2UnitStrc * p : {t.A(), t.B()}) {
        const uint32_t nLock = Data(p)->pTradeCopyInventory->dwAcceptLockEndTick;
        CHECK(nLock - nBefore >= 10000u);
        CHECK(nLock - nBefore <= 10000u + (nAfter - nBefore));
    }
    CHECK(Has(t.tA.TakePackets(), {0x77, 14}));
    CHECK(Has(t.tB.TakePackets(), {0x77, 14}));
    Data(t.B())->dwTradeState = 4;
    Trade::TradeTransferItemToCursor(Town().pGame, t.A(), nullptr);
    const std::string sA = t.tA.TakePackets();
    CHECK(Has(sA, {0x79, 0, 0, 0, 0, 0}));
    CHECK(Has(sA, {0x79, 1, 0, 0, 0, 0}));
    CHECK(Has(t.tB.TakePackets(), {0x79, 1, 0, 0, 0, 0}));
    Data(t.B())->dwTradeState = 3;

    // A player busy with an item.
    Hero tC(2, "traderc");
    REQUIRE(tC.pPlayer != nullptr);
    D2UnitStrc * pSword = GiveItem(tC.pPlayer, "ssd", 0, 0);
    REQUIRE(pSword != nullptr);
    D2Game::UNIT::SUnit::SetInteractInfo(tC.pPlayer, UNIT_ITEM, UnitGetId(pSword));
    tC.TakePackets();
    Trade::TradeTransferItemToCursor(Town().pGame, tC.pPlayer, pSword);
    CHECK(tC.TakePackets() == std::string("\x77\x0c", 2));
    D2Game::UNIT::SUnit::ClearInteractInfo(tC.pPlayer);
}

// 00212834: while interacting with a player, any item whose grid type is 2 (the belt) fails the
// check; 00212898: interacting means a player interaction whose partner still exists.
TEST_CASE("d2game player: a trading player with belt items fails the trade item check") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    D2UnitStrc * pPotion = GiveItem(t.A(), "hp1", 0, 0, true);
    REQUIRE(pPotion != nullptr);
    CHECK(Trade::IsInteractingWithPlayer(Town().pGame, t.A(), 0) == 0);
    D2Game::UNIT::SUnit::SetInteractInfo(t.A(), UNIT_PLAYER, UnitGetId(t.B()));
    CHECK(Trade::IsInteractingWithPlayer(Town().pGame, t.A(), 0) == 1);
    CHECK(Trade::CheckNoEquippedTradeItems(Town().pGame, t.A()) == 1);
    uint32_t nResult = 0;
    REQUIRE(IMode::TakeItemToCursor(Town().pGame, t.A(), UnitGetId(pPotion), &nResult, 1, 0, nullptr, 0));
    BOOL bBad = 0;
    REQUIRE(D2Game::ITEMS::ItemMode::TryPlaceInBelt(Town().pGame, t.A(), UnitGetId(pPotion), 0, 1, &bBad));
    REQUIRE(UnitGetMode(pPotion) == eD2ItemAnimMode_ns::Belt);
    CHECK(Trade::CheckNoEquippedTradeItems(Town().pGame, t.A()) == 0);
    // A partner GUID that names no player.
    D2Game::UNIT::SUnit::ClearInteractInfo(t.A());
    D2Game::UNIT::SUnit::SetInteractInfo(t.A(), UNIT_PLAYER, 0x7ffffff0u);
    CHECK(Trade::IsInteractingWithPlayer(Town().pGame, t.A(), 0) == 0);
    D2Game::UNIT::SUnit::ClearInteractInfo(t.A());
    CHECK(Trade::CheckNoEquippedTradeItems(Town().pGame, t.A()) == 1);
}

// SendEventMsg builds the 40-byte 0x5a system message: type, colour 0, argument 0, the name in
// szName1 at offset 8 (empty for none).
TEST_CASE("d2game player: SendEventMsg sends a 0x5a message with the name") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "eventee");
    REQUIRE(tHero.pPlayer != nullptr);
    tHero.TakePackets();
    char szName[] = "Partner";
    Trade::SendEventMsg(tHero.pPlayer, 0x11, szName);
    std::string s = tHero.TakePackets();
    REQUIRE(s.size() == 40);
    CHECK((uint8_t)s[0] == 0x5a);
    CHECK((uint8_t)s[1] == 0x11);
    CHECK(s[2] == 0);
    CHECK(s.substr(3, 4) == std::string(4, '\0'));
    CHECK(strcmp(s.data() + 8, "Partner") == 0);
    Trade::SendEventMsg(tHero.pPlayer, 10, nullptr);
    s = tHero.TakePackets();
    REQUIRE(s.size() == 40);
    CHECK((uint8_t)s[1] == 10);
    CHECK(s[8] == 0);
}
