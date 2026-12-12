// Redivivus' own code, not recovered from any Blizzard binary.
//
// Buying and selling at a vendor through the client packets 0x32 (ReceiveNpcBuyConfirm, SUNITNPC
// BuyItem 1.14d 00577830) and 0x33 (ReceiveNpcSell, SellItem 00579510): the refusals, the arrow stack
// buy into a partial quiver (FindExistingStackInInventory), and the sells from the cursor, the body
// and the pack, with the resale copy the vendor puts on its shelf.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"

#include "Source/D2Game/Player/PlayerMsg.h"

#include <string.h>

#include <algorithm>

#include <vector>

using namespace d2game_items;

namespace npc2_trade {

// One byte stream as the tests of player_fixture.h take it.
std::vector<uint8_t> Bytes(const std::string & s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

int32_t Send(Hero & tHero, const std::vector<uint8_t> & a) {
    std::vector<char> aBytes(a.begin(), a.end());
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(Town().pGame, tHero.pPlayer, aBytes.data(),
                                                                                    (uint32_t)aBytes.size());
}

void PutU32(std::vector<uint8_t> & a, uint32_t n) {
    for (int i = 0; i < 4; i++) {
        a.push_back((uint8_t)(n >> (8 * i)));
    }
}

// 0x32 [op][npc][item][flags: bit 31 stack buy, low 16 the buy mode][cost].
std::vector<uint8_t> Buy(uint32_t nNpc, uint32_t nItem, uint32_t nMode, bool bStack) {
    std::vector<uint8_t> a(1, 0x32);
    PutU32(a, nNpc);
    PutU32(a, nItem);
    PutU32(a, (bStack ? 0x80000000u : 0) | (nMode & 0xffff));
    PutU32(a, 0);
    return a;
}

// 0x33 [op][npc][item][mode u16][pad u16][price].
std::vector<uint8_t> Sell(uint32_t nNpc, uint32_t nItem, uint32_t nMode) {
    std::vector<uint8_t> a(1, 0x33);
    PutU32(a, nNpc);
    PutU32(a, nItem);
    PutU32(a, nMode & 0xffff);
    PutU32(a, 0);
    return a;
}

// The 15-byte 0x2A answer: [0x2a][trade type][result][4 pad][unit guid][gold].
struct Txn {
    bool bFound = false;
    int nType = -1;
    int nResult = -1;
    uint32_t nGuid = 0;
    int32_t nGold = 0;
};

Txn LastTxn(Hero & tHero) {
    Txn t;
    for (const std::vector<uint8_t> & p : D2GamePlayersTest::SplitPackets(Bytes(tHero.TakePackets()))) {
        if (p.size() == 15 && p[0] == 0x2a) {
            t.bFound = true;
            t.nType = p[1];
            t.nResult = p[2];
            t.nGuid = D2GamePlayersTest::ReadU32(&p[7]);
            t.nGold = (int32_t)D2GamePlayersTest::ReadU32(&p[11]);
        }
    }
    return t;
}

// 0x2F (ReceiveNpcInteract): the client's "dialog open" after the interact, which moves the NPC's sub-AI
// for the player from state 0 to 1 (NpcStateMoveState0To1). Item moves while talking need state >= 1
// (CheckItemMovePermission -> NpcStateIsntZero).
void DialogOpen(Hero & tHero, uint32_t nNpc) {
    std::vector<uint8_t> a(1, 0x2f);
    PutU32(a, 1);
    PutU32(a, nNpc);
    Send(tHero, a);
}

// 0x19 (ReceivePickUpToCursor): a pack item to the cursor, which the trade screen allows where the
// ground pick-up (PickToCursor, refused while GetPlayerTradeTickOrBusy) does not.
bool ToCursor(Hero & tHero, D2UnitStrc * pItem) {
    std::vector<uint8_t> a(1, 0x19);
    PutU32(a, UnitGetId(pItem));
    Send(tHero, a);
    return Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == pItem;
}

D2UnitStrc * StoreItem(D2UnitStrc * pNpc, const char * szCode) {
    const int32_t nClassId = ClassIdOf(szCode);
    for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(pNpc)); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (pItem->nClassId == nClassId) {
            return pItem;
        }
    }
    return nullptr;
}

int CountClass(D2UnitStrc * pUnit, int32_t nClassId) {
    return CountItems(pUnit, nClassId);
}

void Prepare(Hero & tHero, int32_t nGold) {
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    SetStat(tHero.pPlayer, UNITSTAT_strength, 200);
    SetStat(tHero.pPlayer, UNITSTAT_dexterity, 200);
    SetStat(tHero.pPlayer, UNITSTAT_gold, nGold);
    SetStat(tHero.pPlayer, UNITSTAT_goldbank, 0);
}

// What the NPC pays for a plain item (CalcTransactionCost type 1, 1.14d 0062f81a: buyMult * cost / 1024,
// capped at maxBuy, at least 1), as d2game_items/npc_test.cpp works it out.
int32_t PlainBuyPrice(const D2NpcTxt * pNpc, const D2ItemsTxt * pItem, int nDifficulty) {
    int32_t n = pNpc->buyMult * pItem->dwCost / 1024;
    if (n > pNpc->maxBuy[nDifficulty]) {
        n = pNpc->maxBuy[nDifficulty];
    }
    return n < 1 ? 1 : n;
}

}  // namespace npc2_trade

using namespace npc2_trade;

TEST_CASE("npc2: 0x32 refuses an unknown item, a foreign item, a busy cursor and a missing gamble screen") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "npc2buy");
    Prepare(tHero, 50000);
    D2UnitStrc * pLoose = GiveItem(tHero.pPlayer, "ssd", 0, 0);
    REQUIRE(pLoose != nullptr);
    Npc tNpc(kCharsi);
    REQUIRE(tNpc.pNpc != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    // An item on the cursor, which is also an item the vendor does not hold.
    DialogOpen(tHero, tNpc.Guid());
    REQUIRE(ToCursor(tHero, pLoose));
    const uint32_t nNpc = tNpc.Guid();
    D2UnitStrc * pStock = Inv::GetFirstItem(InvOf(tNpc.pNpc));
    REQUIRE(pStock != nullptr);
    tHero.TakePackets();

    // BuyItem (00577830): no such item, result 7 with the gold (0x7e0).
    Send(tHero, Buy(nNpc, 0x7ffffff0, 0, false));
    Txn t = LastTxn(tHero);
    CHECK(t.bFound);
    CHECK(t.nResult == 7);
    CHECK(t.nGold == 50000);
    // An item the vendor does not hold (AlreadyHoldingItem fails), result 7 (0x7f7).
    Send(tHero, Buy(nNpc, UnitGetId(pLoose), 0, false));
    CHECK(LastTxn(tHero).nResult == 7);
    // A vendor item while the cursor holds something, result 7 (0x851), and nothing is paid.
    Send(tHero, Buy(nNpc, UnitGetId(pStock), 0, false));
    CHECK(LastTxn(tHero).nResult == 7);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 50000);
    CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == pLoose);
    REQUIRE(ToGrid(tHero.pPlayer, pLoose, 0, 0));
    // Gamble mode (2) with no gamble screen open for the player, result 7 (0x80b).
    Send(tHero, Buy(nNpc, UnitGetId(pStock), 2, false));
    CHECK(LastTxn(tHero).nResult == 7);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 50000);
    // Not the interacted NPC (HandleBuyConfirmation 00577f30), result 9.
    tNpc.Close(tHero.pPlayer);
    tHero.TakePackets();
    Send(tHero, Buy(nNpc, UnitGetId(pStock), 0, false));
    CHECK(LastTxn(tHero).nResult == 9);
    CHECK(CountItems(tHero.pPlayer) == 1);
}

TEST_CASE("npc2: a stack buy of arrows fills the partial quiver in the pack") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "npc2arr");
    Prepare(tHero, 50000);
    D2UnitStrc * pQuiver = GiveItem(tHero.pPlayer, "aqv", 0, 0);
    REQUIRE(pQuiver != nullptr);
    const int32_t nMax = ItemsTxt("aqv")->dwMaxStack;
    REQUIRE(nMax > 100);
    SetStat(pQuiver, UNITSTAT_quantity, 100);
    Npc tNpc(kCharsi);
    REQUIRE(tNpc.pNpc != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    D2UnitStrc * pStock = StoreItem(tNpc.pNpc, "aqv");
    REQUIRE(pStock != nullptr);
    const int32_t nClass = ClassIdOf("aqv");
    tHero.TakePackets();

    Send(tHero, Buy(tNpc.Guid(), UnitGetId(pStock), 0, true));
    const Txn t = LastTxn(tHero);
    CHECK(t.nResult == 0);
    // BuyItem's autostack branch: the space left in the quiver (max - 100) is bought one arrow at a
    // time at the price of a quantity-1 quiver, and added to it; no new quiver.
    CHECK(Stat(pQuiver, UNITSTAT_quantity) == nMax);
    CHECK(CountClass(tHero.pPlayer, nClass) == 1);
    const int32_t nPaid = 50000 - Stat(tHero.pPlayer, UNITSTAT_gold);
    CHECK(nPaid > 0);
    CHECK(nPaid % (nMax - 100) == 0);
    CHECK(t.nGold == Stat(tHero.pPlayer, UNITSTAT_gold));

    // A full quiver leaves no partial stack: the stack buy makes a new full quiver at the same
    // price per arrow (FindExistingStackInInventory returns the max stack as the space).
    // The price is charged for nMax arrows, but a quiver cannot go in the belt, so BuyItem clears the
    // stack flag before the loop and the new quiver keeps the store quiver's quantity (BuyItem
    // 00577830: InventoryCheckIfItemCanBeAutoBelted false -> bStackBuy = 0, so the quantity set in the
    // loop is skipped).
    const int32_t nPerArrow = nPaid / (nMax - 100);
    const int32_t nBefore = Stat(tHero.pPlayer, UNITSTAT_gold);
    const int32_t nStockQty = Stat(pStock, UNITSTAT_quantity);
    std::vector<uint32_t> aMine;
    for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(tHero.pPlayer)); p; p = Inv::GetNextItem(p)) {
        aMine.push_back(UnitGetId(p));
    }
    Send(tHero, Buy(tNpc.Guid(), UnitGetId(pStock), 0, true));
    CHECK(LastTxn(tHero).nResult == 0);
    CHECK(CountClass(tHero.pPlayer, nClass) == 2);
    CHECK(nBefore - Stat(tHero.pPlayer, UNITSTAT_gold) == nPerArrow * nMax);
    for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(tHero.pPlayer)); p; p = Inv::GetNextItem(p)) {
        if (std::find(aMine.begin(), aMine.end(), UnitGetId(p)) == aMine.end()) {
            CHECK(Stat(p, UNITSTAT_quantity) == nStockQty);
        }
    }
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("npc2: a sold magic weapon goes on the vendor's shelf at full durability") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "npc2sel");
    Prepare(tHero, 1000);
    D2UnitStrc * pItem = GiveItem(tHero.pPlayer, "ssd", 0, 0, false, QUALITY_MAGIC);
    REQUIRE(pItem != nullptr);
    SetStat(pItem, UNITSTAT_durability, 1);
    const uint32_t nItem = UnitGetId(pItem);
    Npc tNpc(kCharsi);
    REQUIRE(tNpc.pNpc != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    const int32_t nClass = pItem->nClassId;
    const int nShelf = CountClass(tNpc.pNpc, nClass);
    std::vector<uint32_t> aShelf;
    for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(tNpc.pNpc)); p; p = Inv::GetNextItem(p)) {
        aShelf.push_back(UnitGetId(p));
    }
    tHero.TakePackets();

    CHECK(Send(tHero, Sell(tNpc.Guid(), nItem, eD2ItemAnimMode_ns::Container)) == 0);
    const Txn t = LastTxn(tHero);
    // 0x2A result 1, trade type 3, naming the sold item, with the new gold.
    CHECK(t.nResult == 1);
    CHECK(t.nType == 3);
    CHECK(t.nGuid == nItem);
    CHECK(t.nGold == Stat(tHero.pPlayer, UNITSTAT_gold));
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) > 1000);
    CHECK(CountClass(tHero.pPlayer, nClass) == 0);
    // The resale copy: one more of the class in the vendor's inventory, repaired to its maximum.
    CHECK(CountClass(tNpc.pNpc, nClass) == nShelf + 1);
    D2UnitStrc * pResale = nullptr;
    for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(tNpc.pNpc)); p; p = Inv::GetNextItem(p)) {
        if (p->nClassId == nClass && std::find(aShelf.begin(), aShelf.end(), UnitGetId(p)) == aShelf.end()) {
            pResale = p;
        }
    }
    REQUIRE(pResale != nullptr);
    CHECK(Stat(pResale, UNITSTAT_durability) == D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pResale));
    CHECK(CItems::GetItemQuality(pResale) == QUALITY_MAGIC);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("npc2: ethereal and personalized items sell without a resale copy") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (eD2ItemFlag eFlag : {ITEMFLAG_ETHEREAL, ITEMFLAG_PLAYERNAME}) {
        INFO("flag " << (uint32_t)eFlag);
        Hero tHero(0, "npc2eth");
        Prepare(tHero, 1000);
        D2UnitStrc * pItem = GiveItem(tHero.pPlayer, "ssd", 0, 0, false, QUALITY_MAGIC);
        REQUIRE(pItem != nullptr);
        CItems::EditItemDataItemFlag(pItem, eFlag, 1);
        Npc tNpc(kCharsi);
        REQUIRE(tNpc.pNpc != nullptr);
        tNpc.Talk(tHero.pPlayer);
        tNpc.Menu(tHero.pPlayer, 1);
        const int32_t nClass = pItem->nClassId;
        const int nShelf = CountClass(tNpc.pNpc, nClass);
        tHero.TakePackets();
        CHECK(Send(tHero, Sell(tNpc.Guid(), UnitGetId(pItem), eD2ItemAnimMode_ns::Container)) == 0);
        CHECK(LastTxn(tHero).nResult == 1);
        CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) > 1000);
        CHECK(CountClass(tNpc.pNpc, nClass) == nShelf);
        tNpc.Close(tHero.pPlayer);
    }
}

TEST_CASE("npc2: selling from the cursor and from the body") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "npc2cur");
    Prepare(tHero, 100);
    D2UnitStrc * pPotion = GiveItem(tHero.pPlayer, "hp1", 0, 0);
    REQUIRE(pPotion != nullptr);
    Npc tNpc(kAkara);
    REQUIRE(tNpc.pNpc != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);

    // Mode 4, the cursor: a healing potion is paid at the plain price and leaves the cursor.
    DialogOpen(tHero, tNpc.Guid());
    REQUIRE(ToCursor(tHero, pPotion));
    const int32_t nPaid = PlainBuyPrice(tNpc.Txt(), ItemsTxt("hp1"), Town().pGame->nDifficulty);
    tHero.TakePackets();
    CHECK(Send(tHero, Sell(tNpc.Guid(), UnitGetId(pPotion), eD2ItemAnimMode_ns::Cursor)) == 0);
    CHECK(LastTxn(tHero).nResult == 1);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 100 + nPaid);
    CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == nullptr);

    // Mode 1, worn: the cap leaves its body location and is paid for.
    tNpc.Close(tHero.pPlayer);
    D2UnitStrc * pCap = WearItem(tHero.pPlayer, "cap", BODYLOC_HEAD);
    REQUIRE(pCap != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    const int32_t nGold = Stat(tHero.pPlayer, UNITSTAT_gold);
    tHero.TakePackets();
    CHECK(Send(tHero, Sell(tNpc.Guid(), UnitGetId(pCap), eD2ItemAnimMode_ns::Equipment)) == 0);
    const Txn t = LastTxn(tHero);
    CHECK(t.nResult == 1);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) > nGold);
    CHECK(CountClass(tHero.pPlayer, ClassIdOf("cap")) == 0);
    tNpc.Close(tHero.pPlayer);
}
