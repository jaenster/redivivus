// Redivivus' own code, not recovered from any Blizzard binary.
//
// The player-trade state machine between two joined players: the timer-0xd handler
// PlrTradeProcessTradeStateTick (005689d0) walked through every state it advances, the accept
// request arriving while an inventory update is pending (ClickButton 3), and an item added while a
// side has accepted (PlrTradeAddItemToTrade). The cases run no frames, so each tick is called the
// way the timer would call it and the timer it schedules is read back with GetTimerFrame.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Player/PlayerTrade.h"
#include "Source/D2Game/Unit/Item.h"

#include <initializer_list>
#include <string>

using namespace d2game_items;

namespace player3_trade {

namespace Trade = D2Game::PLAYER::PlayerTrade;
namespace Event = D2Game::GAME::Event;

constexpr int32_t kCancel = 2;
constexpr int32_t kAcceptRequest = 3;
constexpr int32_t kTradeTimer = 0xd;
constexpr uint32_t kLockFlag = 0x400000;    // eUnitFlagsEx bit the trade lock sets
constexpr uint32_t kLockFlags = 0xc00000;   // the lock bit and the refresh bit cleared on return to 3

D2UnitDataPlayerStrc * Data(D2UnitStrc * pPlayer) {
    return D2Common::Units::GetPlayerData(pPlayer);
}

bool Has(const std::string & s, std::initializer_list<uint8_t> aBytes) {
    return s.find(std::string(aBytes.begin(), aBytes.end())) != std::string::npos;
}

uint32_t Frame() {
    return Town().pGame->dwGameFrame;
}

uint32_t TimerAt(D2UnitStrc * pUnit) {
    return Event::GetTimerFrame(Town().pGame, pUnit, (eD2TimerTypeDWORD)kTradeTimer);
}

void ClearTimer(D2UnitStrc * pUnit) {
    Event::RemoveUnitTimersByType(Town().pGame, pUnit, (eD2TimerTypeDWORD)kTradeTimer, 0);
}

void Tick(D2UnitStrc * pUnit) {
    Trade::PlrTradeProcessTradeStateTick(Town().pGame, pUnit, nullptr, nullptr);
}

// Two players with clients in the town; Open() runs the request and the accept, which gives both a
// trade copy and state 3. The destructor cancels whatever is left and drops the trade timers.
struct TradePair {
    Hero tA{0, "p3tra"};
    Hero tB{1, "p3trb"};
    D2UnitStrc * A() { return tA.pPlayer; }
    D2UnitStrc * B() { return tB.pPlayer; }
    bool Ok() const { return tA.pPlayer && tB.pPlayer; }
    void Open() {
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, A());
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, B());
        Trade::CheckIfCanStartTradeWithPlayer(Town().pGame, A(), B());
        Trade::ClickButton(Town().pGame, B(), kAcceptRequest, 0);
        ClearTimer(A());
        ClearTimer(B());
    }
    void Drain() {
        tA.TakePackets();
        tB.TakePackets();
    }
    ~TradePair() {
        if (!Ok()) {
            return;
        }
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, A());
        D2Game::UNIT::ProcessInventoryUpdates(Town().pGame, B());
        if (Trade::IsInteractingWithPlayer(Town().pGame, A(), 0)) {
            Data(A())->dwTradeState = 3;
            Data(B())->dwTradeState = 3;
            Trade::ClickButton(Town().pGame, A(), kCancel, 0);
        }
        for (D2UnitStrc * p : {A(), B()}) {
            ClearTimer(p);
            Data(p)->dwTradeState = 0;
            p->eUnitFlagsEx &= ~kLockFlags;
        }
    }
};

}  // namespace player3_trade

using namespace player3_trade;

// 005689d0 returns at once for a state <= 4 (no trade, both init sides, active, accepted).
TEST_CASE("player3: the trade tick leaves states up to accepted alone") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    t.Open();
    for (uint32_t n : {0u, 1u, 2u, 3u, 4u}) {
        Data(t.A())->dwTradeState = n;
        Tick(t.A());
        CHECK(Data(t.A())->dwTradeState == n);
        CHECK(TimerAt(t.A()) == 0);
    }
}

// 7 -> 8 with the timer at frame + 1; 8 without an accept lock -> 3 and the lock bit cleared.
TEST_CASE("player3: the trade tick settles a lock without an accept lock back to active") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    t.Open();
    REQUIRE(Data(t.A())->pTradeCopyInventory != nullptr);
    Data(t.A())->pTradeCopyInventory->dwAcceptLockEndTick = 0;
    Data(t.A())->dwTradeState = 7;
    t.A()->eUnitFlagsEx |= kLockFlag;
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 8);
    CHECK(TimerAt(t.A()) == Frame() + 1);
    ClearTimer(t.A());
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 3);
    CHECK((t.A()->eUnitFlagsEx & kLockFlag) == 0);
    CHECK(TimerAt(t.A()) == 0);
}

// 8 with an accept lock end tick -> 11 and the timer at frame + 0x7d; 11 waits (timer + 0x19) while
// GetTickCount() <= the end tick (unsigned), then -> 3, end tick 0, both bits cleared, 0x77 action 0xf.
TEST_CASE("player3: the trade tick holds the accept lock until its end tick") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    t.Open();
    D2TradeRecordStrc * pCopy = Data(t.A())->pTradeCopyInventory;
    REQUIRE(pCopy != nullptr);
    pCopy->dwAcceptLockEndTick = 0xfffffff0u;
    Data(t.A())->dwTradeState = 8;
    t.A()->eUnitFlagsEx |= kLockFlags;
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 11);
    CHECK((t.A()->eUnitFlagsEx & kLockFlag) == 0);
    CHECK(TimerAt(t.A()) == Frame() + 0x7d);
    ClearTimer(t.A());
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 11);
    CHECK(TimerAt(t.A()) == Frame() + 0x19);
    ClearTimer(t.A());
    t.Drain();
    pCopy->dwAcceptLockEndTick = 1;
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 3);
    CHECK(pCopy->dwAcceptLockEndTick == 0);
    CHECK((t.A()->eUnitFlagsEx & kLockFlags) == 0);
    CHECK(Has(t.tA.TakePackets(), {0x77, 0x0f}));
}

// 5 -> 6 (+1) -> 3, 9 -> 10 (+1) -> 0, 12 -> 13 (+4) -> 0; the final step clears both lock bits.
TEST_CASE("player3: the trade tick finishes a refresh, a cancel and an abort") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    t.Open();
    struct Step {
        uint32_t nFrom, nMid, nDelay, nEnd;
    };
    for (const Step & s : {Step{5, 6, 1, 3}, Step{9, 10, 1, 0}, Step{12, 13, 4, 0}}) {
        INFO("from state " << s.nFrom);
        Data(t.A())->dwTradeState = s.nFrom;
        Tick(t.A());
        CHECK(Data(t.A())->dwTradeState == s.nMid);
        CHECK(TimerAt(t.A()) == Frame() + s.nDelay);
        ClearTimer(t.A());
        t.A()->eUnitFlagsEx |= kLockFlags;
        Tick(t.A());
        CHECK(Data(t.A())->dwTradeState == s.nEnd);
        CHECK((t.A()->eUnitFlagsEx & kLockFlags) == 0);
        CHECK(TimerAt(t.A()) == 0);
    }
}

// 14 -> 15 (+1) -> 16 (+5, lock bit cleared). In 16 a partner with a pending inventory update
// reschedules (+5); without one the trade is cancelled: this side 12, the partner 9, both copies
// freed, interaction cleared, 0x77 action 0xc to both.
TEST_CASE("player3: the trade tick's second lock waits for pending updates, then cancels") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    t.Open();
    Data(t.A())->dwTradeState = 14;
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 15);
    CHECK(TimerAt(t.A()) == Frame() + 1);
    ClearTimer(t.A());
    t.A()->eUnitFlagsEx |= kLockFlag;
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 16);
    CHECK((t.A()->eUnitFlagsEx & kLockFlag) == 0);
    CHECK(TimerAt(t.A()) == Frame() + 5);
    ClearTimer(t.A());

    // HasPendingInventoryUpdates (mac 001b58ac) is true while eUnitFlagsEx bit 22 or 23 is set: the
    // refresh bit a cancel leaves until the inventory is sent.
    t.B()->eUnitFlagsEx |= 0x800000;
    REQUIRE(D2Game::UNIT::HasPendingInventoryUpdates(Town().pGame, t.B()));
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 16);
    CHECK(TimerAt(t.A()) == Frame() + 5);
    ClearTimer(t.A());

    t.B()->eUnitFlagsEx &= ~0x800000u;
    REQUIRE_FALSE(D2Game::UNIT::HasPendingInventoryUpdates(Town().pGame, t.B()));
    t.Drain();
    Tick(t.A());
    CHECK(Data(t.A())->dwTradeState == 12);
    CHECK(Data(t.B())->dwTradeState == 9);
    CHECK(Data(t.A())->pTradeCopyInventory == nullptr);
    CHECK(Data(t.B())->pTradeCopyInventory == nullptr);
    CHECK(Trade::IsInteractingWithPlayer(Town().pGame, t.A(), 0) == 0);
    CHECK(Has(t.tA.TakePackets(), {0x77, 0x0c}));
    CHECK(Has(t.tB.TakePackets(), {0x77, 0x0c}));
}

// ClickButton 3 while an update is pending (00568060 case 3): state 7 becomes 14, 8 becomes 15,
// anything else cancels the trade with this side in 12 and the partner in 9.
TEST_CASE("player3: an accept request during a pending update defers the lock or cancels") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (uint32_t nState : {7u, 8u, 3u}) {
        INFO("state " << nState);
        TradePair t;
        REQUIRE(t.Ok());
        t.Open();
        t.A()->eUnitFlagsEx |= 0x800000;
        REQUIRE(D2Game::UNIT::HasPendingInventoryUpdates(Town().pGame, t.A()));
        Data(t.A())->dwTradeState = nState;
        CHECK(Trade::ClickButton(Town().pGame, t.A(), kAcceptRequest, 0) == SERVERSTATUS_OK);
        if (nState == 7) {
            CHECK(Data(t.A())->dwTradeState == 14);
        } else if (nState == 8) {
            CHECK(Data(t.A())->dwTradeState == 15);
        } else {
            CHECK(Data(t.A())->dwTradeState == 12);
            CHECK(Data(t.B())->dwTradeState == 9);
            CHECK(Data(t.A())->pTradeCopyInventory == nullptr);
        }
        t.A()->eUnitFlagsEx &= ~0x800000u;
    }
}

// A trade button pressed while interacting with something other than a player answers 0x77 0xd and
// BAD_PARAMS; pressed with no interaction at all it answers 0x77 0xc.
TEST_CASE("player3: a trade button without a trading partner is refused") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    D2UnitStrc * pSword = GiveItem(t.A(), "ssd", 0, 0, true);
    REQUIRE(pSword != nullptr);
    t.Drain();
    CHECK(Trade::ClickButton(Town().pGame, t.A(), 4, 0) == SERVERSTATUS_OK);
    CHECK(Has(t.tA.TakePackets(), {0x77, 0x0c}));
    D2Game::UNIT::SUnit::SetInteractInfo(t.A(), UNIT_MONSTER, 1);
    CHECK(Trade::ClickButton(Town().pGame, t.A(), 4, 0) == SERVERSTATUS_BAD_PARAMS);
    CHECK(Has(t.tA.TakePackets(), {0x77, 0x0d}));
    D2Game::UNIT::SUnit::ClearInteractInfo(t.A());
}

// PlrTradeAddItemToTrade (00568770) puts a clone of the item in the partner's
// trade grid; with a side already accepted (state 4) both gold offers are reset to 0 (0x79 x4) and
// both sides go back to 3 with 0x77 action 6.
TEST_CASE("player3: an item added after an accept resets the gold and the accepts") {
    ITEMS_TEST_REQUIRE_TOWN();
    TradePair t;
    REQUIRE(t.Ok());
    D2UnitStrc * pSword = GiveItem(t.A(), "ssd", 0, 0, true);
    REQUIRE(pSword != nullptr);
    t.Open();
    const int nBefore = CountItems(t.B());
    Data(t.B())->dwTradeState = 4;
    t.Drain();
    Trade::PlrTradeAddItemToTrade(Town().pGame, t.A(), pSword);
    CHECK(CountItems(t.B()) == nBefore + 1);
    CHECK(Data(t.A())->dwTradeState == 3);
    CHECK(Data(t.B())->dwTradeState == 3);
    const std::string sA = t.tA.TakePackets();
    CHECK(Has(sA, {0x79, 0, 0, 0, 0, 0}));
    CHECK(Has(sA, {0x79, 1, 0, 0, 0, 0}));
    CHECK(Has(sA, {0x77, 6}));
    CHECK(Has(t.tB.TakePackets(), {0x77, 6}));
}
