// Redivivus' own code, not recovered from any Blizzard binary.
//
// SUNITNPC's store helpers on a real vendor: OpenTradeScreen's identify and gamble checks, the 0x37
// gamble confirm (ReceiveGambleConfirm, CheckCanIdentify), RemoveStoreItem's two ways out,
// GetBuyableStackSize, the trade-list rolls (RollTradeListItemCode, DiscardTradeListRolls) and
// HandleResurrect's store refill.
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/Seed.h"

#include <algorithm>

using namespace D2GamePlayer2Msg;

namespace msg4_store {

namespace NPC = D2Game::UNIT::SUNITNPC;
namespace Proxy = D2Game::UNIT::sunitproxy;
namespace It = d2game_items;

std::vector<D2UnitStrc *> Stock(D2UnitStrc * pNpc) {
    std::vector<D2UnitStrc *> a;
    for (D2UnitStrc * p = Inv::GetFirstItem(pNpc->pInventory); p; p = Inv::GetNextItem(p)) {
        a.push_back(p);
    }
    return a;
}

bool Holds(D2UnitStrc * pNpc, D2UnitStrc * pItem) {
    const std::vector<D2UnitStrc *> a = Stock(pNpc);
    return std::find(a.begin(), a.end(), pItem) != a.end();
}

// A vendor with its store filled for the player (talk, then the trade menu).
struct Vendor {
    It::Npc tNpc;
    TestPlayer & tPlayer;
    Vendor(TestPlayer & t, int32_t nClass, int nMenu) : tNpc(nClass), tPlayer(t) {
        if (tNpc.pNpc) {
            tNpc.Talk(t.pUnit);
            tNpc.Menu(t.pUnit, nMenu);
        }
    }
    ~Vendor() {
        if (tNpc.pNpc) {
            tNpc.Close(tPlayer.pUnit);
        }
    }
    D2UnitStrc * Unit() const { return tNpc.pNpc; }
};

}  // namespace msg4_store

using namespace msg4_store;

TEST_CASE("msg4: a vendor's trade screen shows identified items only") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4Store1");
    REQUIRE(tPlayer.Ok());
    Vendor v(tPlayer, It::kCharsi, 1);
    REQUIRE(v.Unit() != nullptr);
    D2UnitStrc * pItem = It::NewItem("ssd", QUALITY_MAGIC);
    REQUIRE(pItem != nullptr);
    // Not gambling (the trade menu cleared bGambling): the item must carry ITEMFLAG_IDENTIFIED.
    CItems::EditItemDataItemFlag(pItem, ITEMFLAG_IDENTIFIED, 1);
    CHECK(NPC::OpenTradeScreen(tPlayer.pGame, tPlayer.pUnit, v.Unit(), pItem, 0) == 1);
    CItems::EditItemDataItemFlag(pItem, ITEMFLAG_IDENTIFIED, 0);
    CHECK(NPC::OpenTradeScreen(tPlayer.pGame, tPlayer.pUnit, v.Unit(), pItem, 0) == 0);
    It::FreeItem(pItem);
}

TEST_CASE("msg4: a gamble screen shows only the player's own gamble items") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4Store2");
    REQUIRE(tPlayer.Ok());
    StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_level, 30, 0);
    Vendor v(tPlayer, It::kGheed, 2);
    REQUIRE(v.Unit() != nullptr);
    D2InventoryStrc * pProxy = Proxy::GetPlayerProxyInventory(tPlayer.pGame, tPlayer.pUnit, v.Unit());
    REQUIRE(pProxy != nullptr);
    D2UnitStrc * pGamble = Inv::GetFirstItem(pProxy);
    REQUIRE(pGamble != nullptr);
    // Gambling: an item of the player's proxy inventory passes with index 0; any other fails, even
    // identified; index 1 skips the proxy walk and passes.
    CHECK(NPC::OpenTradeScreen(tPlayer.pGame, tPlayer.pUnit, v.Unit(), Inv::GetCarriedItem(pGamble), 0) == 1);
    D2UnitStrc * pOther = It::NewItem("ssd");
    REQUIRE(pOther != nullptr);
    CItems::EditItemDataItemFlag(pOther, ITEMFLAG_IDENTIFIED, 1);
    CHECK(NPC::OpenTradeScreen(tPlayer.pGame, tPlayer.pUnit, v.Unit(), pOther, 0) == 0);
    CHECK(NPC::OpenTradeScreen(tPlayer.pGame, tPlayer.pUnit, v.Unit(), pOther, 1) == 1);
    It::FreeItem(pOther);
}

TEST_CASE("msg4: 0x37 identifies the gambled item the player was shown and nothing else") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4Store3");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pItem = It::NewItem("rin", QUALITY_MAGIC);
    REQUIRE(pItem != nullptr);
    CItems::EditItemDataItemFlag(pItem, ITEMFLAG_IDENTIFIED, 0);
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(tPlayer.pUnit);
    const uint32_t nSaved = pData->nInteractedNPCsRelated;
    // [op][item guid]: an unknown item is bad data, a known one the player was not given bad params.
    pData->nInteractedNPCsRelated = 0;
    CHECK(Send(tPlayer, Pkt(0x37).U32(0x7fffff00)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x37).U32(UnitGetId(pItem))) == kBadParams);
    CHECK(CItems::CheckItemFlag(pItem, ITEMFLAG_IDENTIFIED, __LINE__, (char *)__FILE__) == 0);
    // The item BuyItem recorded (nInteractedNPCsRelated): CheckCanIdentify identifies it.
    pData->nInteractedNPCsRelated = UnitGetId(pItem);
    CHECK(Send(tPlayer, Pkt(0x37).U32(UnitGetId(pItem))) == kOk);
    CHECK(CItems::CheckItemFlag(pItem, ITEMFLAG_IDENTIFIED, __LINE__, (char *)__FILE__) != 0);
    // Identified already: the second confirm leaves it so.
    CHECK(Send(tPlayer, Pkt(0x37).U32(UnitGetId(pItem))) == kOk);
    CHECK(CItems::CheckItemFlag(pItem, ITEMFLAG_IDENTIFIED, __LINE__, (char *)__FILE__) != 0);
    // Wrong size: bad params.
    CHECK(Send(tPlayer, Pkt(0x37)) == kBadParams);
    pData->nInteractedNPCsRelated = nSaved;
    It::FreeItem(pItem);
}

TEST_CASE("msg4: GetBuyableStackSize finds the first store item of a class") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4Store4");
    REQUIRE(tPlayer.Ok());
    Vendor v(tPlayer, It::kCharsi, 1);
    REQUIRE(v.Unit() != nullptr);
    const std::vector<D2UnitStrc *> aStock = Stock(v.Unit());
    REQUIRE(!aStock.empty());
    D2UnitStrc * pLast = aStock.back();
    const int32_t nClass = pLast->nClassId;
    // The first of the inventory order with the class and without unit flag-ex bit 4.
    D2UnitStrc * pFirst = nullptr;
    for (D2UnitStrc * p : aStock) {
        if (p->nClassId == nClass) {
            pFirst = p;
            break;
        }
    }
    REQUIRE(pFirst != nullptr);
    const uint32_t nFlags = pFirst->eUnitFlagsEx;
    pFirst->eUnitFlagsEx &= ~0x10u;
    CHECK(NPC::GetBuyableStackSize(v.Unit(), nClass) == pFirst);
    // Flag-ex bit 4 set on it: it is skipped.
    pFirst->eUnitFlagsEx |= 0x10u;
    D2UnitStrc * pNext = NPC::GetBuyableStackSize(v.Unit(), nClass);
    CHECK(pNext != pFirst);
    CHECK((pNext == nullptr || pNext->nClassId == nClass));
    pFirst->eUnitFlagsEx = nFlags;
    // A class no store holds: none.
    CHECK(NPC::GetBuyableStackSize(v.Unit(), -2) == nullptr);
    // A unit without an inventory: none.
    D2UnitStrc * pLoose = It::NewItem("hp1");
    REQUIRE(pLoose != nullptr);
    if (pLoose->pInventory == nullptr) {
        CHECK(NPC::GetBuyableStackSize(pLoose, nClass) == nullptr);
    }
    It::FreeItem(pLoose);
}

TEST_CASE("msg4: RemoveStoreItem frees an item at once or queues its delete") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4Store5");
    REQUIRE(tPlayer.Ok());
    Vendor v(tPlayer, It::kCharsi, 1);
    REQUIRE(v.Unit() != nullptr);
    std::vector<D2UnitStrc *> aStock = Stock(v.Unit());
    REQUIRE(aStock.size() >= 2);
    // Without the queue: taken off the shelf and freed (gone from the unit table).
    D2UnitStrc * pFreed = aStock[0];
    const uint32_t nFreed = UnitGetId(pFreed);
    NPC::RemoveStoreItem(v.Unit(), pFreed, tPlayer.pGame, 0);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nFreed) == nullptr);
    CHECK(!Holds(v.Unit(), pFreed));
    // Queued: off the shelf, marked ITEMCMD_DELETE and UNITFLAGEX_ITEMINIT for the frame's
    // inventory pass, which then deletes it.
    D2UnitStrc * pQueued = aStock[1];
    const uint32_t nQueued = UnitGetId(pQueued);
    NPC::RemoveStoreItem(v.Unit(), pQueued, tPlayer.pGame, 1);
    CHECK(!Holds(v.Unit(), pQueued));
    CHECK((pQueued->eUnitFlagsEx & UNITFLAGEX_ITEMINIT) != 0);
    CHECK(CItems::CheckItemDataD2ItemCmd(pQueued, ITEMCMD_DELETE) != 0);
    EngineTest::SettleItemCommands(tPlayer.pGame, v.Unit());
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nQueued) == nullptr);
}

TEST_CASE("msg4: a trade-list roll answers a code of the vendor's list and the discard rolls answer 0") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4Store6");
    REQUIRE(tPlayer.Ok());
    Vendor v(tPlayer, It::kCharsi, 1);
    REQUIRE(v.Unit() != nullptr);
    D2GameNpcStrc * pData = v.tNpc.Data();
    REQUIRE(pData != nullptr);
    REQUIRE(pData->sTrade.bHasStore);
    D2SeedStrc tSeed;
    D2Common::Seed::SetSeed(&tSeed, 0x1357, 0x666);
    uint32_t nCode = 0;
    uint32_t nEntry = 0xabcd;
    const int nRolled = NPC::RollTradeListItemCode(tPlayer.pGame, v.Unit(), &tSeed, 0, &nCode, &nEntry);
    if (pData->sTrade.nTradeList1 && pData->sTrade.pTradeList1) {
        // Non-empty list 1: 1, a code from it, the entry value written back unchanged.
        CHECK(nRolled == 1);
        bool bInList = false;
        for (int i = 0; i < pData->sTrade.nTradeList1; i++) {
            bInList = bInList || pData->sTrade.pTradeList1[i].dwItemCode == nCode;
        }
        CHECK(bInList);
        CHECK(nEntry == 0xabcd);
    } else {
        CHECK(nRolled == 0);
        CHECK(nCode == 0);
    }
    // DiscardTradeListRolls rolls on the NPC control seed and always answers 0 (XOR EAX,EAX at
    // 00579080); the seed is put back so later vendor rolls are not moved.
    D2SeedStrc * pControl = Proxy::GetNpcControl(tPlayer.pGame);
    REQUIRE(pControl != nullptr);
    const D2SeedStrc tSaved = *pControl;
    CHECK(NPC::DiscardTradeListRolls(tPlayer.pGame, v.Unit(), tPlayer.pUnit, 0) == 0);
    *pControl = tSaved;
}

TEST_CASE("msg4: HandleResurrect leaves a vendor with an AI sub alone") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4Store7");
    REQUIRE(tPlayer.Ok());
    Vendor v(tPlayer, It::kCharsi, 1);
    REQUIRE(v.Unit() != nullptr);
    D2GameNpcStrc * pData = v.tNpc.Data();
    REQUIRE(pData != nullptr);
    const std::vector<D2UnitStrc *> aBefore = Stock(v.Unit());
    REQUIRE(!aBefore.empty());
    // OnInteractHeal stores the visited NPC's GUID (gnMonsterSpawnTotalCount), -1 without one;
    // Charsi is no healer, so the visit only names her. An unknown GUID: nothing happens.
    NPC::OnInteractHeal(tPlayer.pGame, tPlayer.pUnit, nullptr);
    NPC::HandleResurrect(tPlayer.pGame, tPlayer.pUnit);
    CHECK(Stock(v.Unit()) == aBefore);
    // Charsi talking to the player has an AI sub (HasAiSub == 1, 00579090 returns): her shelf stays.
    REQUIRE(D2Game::Monster::MonsterAI::HasAiSub(v.tNpc.Ai()) == 1);
    NPC::OnInteractHeal(tPlayer.pGame, tPlayer.pUnit, v.Unit());
    NPC::HandleResurrect(tPlayer.pGame, tPlayer.pUnit);
    CHECK(Stock(v.Unit()) == aBefore);
    NPC::OnInteractHeal(tPlayer.pGame, tPlayer.pUnit, nullptr);
}
