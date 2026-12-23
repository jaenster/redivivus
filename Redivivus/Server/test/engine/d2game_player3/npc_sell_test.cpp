// Redivivus' own code, not recovered from any Blizzard binary.
//
// SellItem (00579510) beyond the plain grid sale: an item the player does not hold (answer 0xb), a
// quest item (answer 9), a worn ring, a tome, and the items the NPC never puts on
// its own shelf afterwards (cracked, broken, ethereal, named, socketed).
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"

#include <string>
#include <vector>

using namespace d2game_items;

namespace player3_sell {

void Prepare(Hero & tHero, int32_t nGold) {
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    SetStat(tHero.pPlayer, UNITSTAT_strength, 200);
    SetStat(tHero.pPlayer, UNITSTAT_dexterity, 200);
    SetStat(tHero.pPlayer, UNITSTAT_gold, nGold);
}

// The 15-byte 0x2A answers in the stream (opcode, trade type, result, ...): the last one's result, -1 when none.
int TxnResult(const std::string & s, int * pTradeType = nullptr) {
    std::vector<uint8_t> a(s.begin(), s.end());
    int nResult = -1;
    for (const std::vector<uint8_t> & p : D2GamePlayersTest::SplitPackets(a)) {
        if (p.size() == 15 && p[0] == 0x2a) {
            nResult = p[2];
            if (pTradeType) {
                *pTradeType = p[1];
            }
        }
    }
    return nResult;
}

// Items of the class in the unit's inventory.
int Count(UNIT * pUnit, const char * szCode) {
    int n = 0;
    for (UNIT * p = Inv::GetFirstItem(InvOf(pUnit)); p; p = Inv::GetNextItem(p)) {
        n += p->nClassId == ClassIdOf(szCode) ? 1 : 0;
    }
    return n;
}

eD2ServerIncomingStatus Sell(Hero & tHero, Npc & tNpc, UNIT * pItem, eD2ItemAnimMode nMode) {
    return NPC::SellItem(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pItem), (uint16_t)nMode, 0);
}

}  // namespace player3_sell

using namespace player3_sell;

TEST_CASE("player3: selling an item not held answers 0xb, a quest item answers 9") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3sellno");
    REQUIRE(tHero.pPlayer != nullptr);
    Prepare(tHero, 100);
    // items.txt: the Scroll of Inifuss (bks) has quest = 1, so CheckItemDataD2ItemFlagMonster refuses it.
    REQUIRE(ItemsTxt("bks")->bQuest >= 1);
    UNIT * pQuest = GiveItem(tHero.pPlayer, "bks", 0, 0, true);
    REQUIRE(pQuest != nullptr);
    Npc tNpc(kAkara);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    UNIT * pLoose = GroundItem("rin");
    REQUIRE(pLoose != nullptr);
    tHero.TakePackets();
    CHECK(NPC::SellItem(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pLoose), ITEM_MODE_GROUND, 0) == SERVERSTATUS_BAD_PARAMS);
    CHECK(TxnResult(tHero.TakePackets()) == 0xb);
    FreeGround(pLoose);
    CHECK(Sell(tHero, tNpc, pQuest, ITEM_MODE_INVGRID) == SERVERSTATUS_BAD_PARAMS);
    CHECK(TxnResult(tHero.TakePackets()) == 9);
    CHECK(Count(tHero.pPlayer, "bks") == 1);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 100);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("player3: a worn ring sells off the body") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3sellbody");
    REQUIRE(tHero.pPlayer != nullptr);
    Prepare(tHero, 0);
    UNIT * pRing = WearItem(tHero.pPlayer, "rin", INVBODYLOC_LRING);
    REQUIRE(pRing != nullptr);
    Npc tNpc(kAkara);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    tHero.TakePackets();
    CHECK(Sell(tHero, tNpc, pRing, ITEM_MODE_INVBODY) == SERVERSTATUS_OK);
    int nType = -1;
    CHECK(TxnResult(tHero.TakePackets(), &nType) == 1);
    CHECK(nType == 3);
    CHECK(Inv::INVENTORYGetBodyItemByLocation(InvOf(tHero.pPlayer), INVBODYLOC_LRING) == nullptr);
    // TakeItemFromBodyLoc with bRemoveItem marks it ITEM_FLAG_REMOVED instead of putting it on the
    // cursor; the frame loop frees removed items, which these cases do not run, so it is freed here.
    CHECK(Inv::INVENTORYGetHandItem(InvOf(tHero.pPlayer)) == nullptr);
    CHECK(CItems::CheckItemFlag(pRing, ITEM_FLAG_REMOVED, __LINE__, __FILE__) != 0);
    SUnit::FreeServerUnit(Town().pGame, pRing);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) > 0);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("player3: a tome sells and its scrolls go with it") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "p3selltome");
    REQUIRE(tHero.pPlayer != nullptr);
    Prepare(tHero, 0);
    UNIT * pTome = GiveItem(tHero.pPlayer, "tbk", 0, 0, true);
    REQUIRE(pTome != nullptr);
    Npc tNpc(kAkara);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    SetStat(pTome, UNITSTAT_quantity, 5);
    const int nBefore = Count(tHero.pPlayer, "tbk");
    CHECK(Sell(tHero, tNpc, pTome, ITEM_MODE_INVGRID) == SERVERSTATUS_OK);
    CHECK(Count(tHero.pPlayer, "tbk") == nBefore - 1);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) > 0);
    tNpc.Close(tHero.pPlayer);
}

// A cracked (lowqualityitems.txt row 1), broken, ethereal or player-named item is sold but never put on
// the smith's shelf: no copy of it appears in the NPC's inventory.
TEST_CASE("player3: cracked, broken, ethereal and named items are not resold") {
    ITEMS_TEST_REQUIRE_TOWN();
    REQUIRE(_stricmp(D2Common::DATATBLS::ItemTbls::LowQualityItemsGetLine(1)->Name, "Cracked") == 0);
    for (int nKind = 0; nKind < 4; nKind++) {
        INFO("kind " << nKind);
        Hero tHero(0, "p3sellflag");
        REQUIRE(tHero.pPlayer != nullptr);
        Prepare(tHero, 0);
        UNIT * pAxe = GiveItem(tHero.pPlayer, "lax", 0, 0, true, nKind == 0 ? QUALITY_LOW : QUALITY_NORMAL);
        REQUIRE(pAxe != nullptr);
        switch (nKind) {
            case 0:
                CItems::SetItemDataFileIndex(pAxe, 1);
                break;
            case 1:
                CItems::EditItemDataItemFlag(pAxe, ITEM_FLAG_BROKEN, 1);
                break;
            case 2:
                CItems::EditItemDataItemFlag(pAxe, ITEM_FLAG_ETHEREAL, 1);
                break;
            default:
                CItems::EditItemDataItemFlag(pAxe, ITEM_FLAG_PLAYERNAME, 1);
                break;
        }
        Npc tNpc(kCharsi);
        tNpc.Talk(tHero.pPlayer);
        tNpc.Menu(tHero.pPlayer, 1);
        const int nShelf = Count(tNpc.pNpc, "lax");
        tHero.TakePackets();
        CHECK(Sell(tHero, tNpc, pAxe, ITEM_MODE_INVGRID) == SERVERSTATUS_OK);
        CHECK(TxnResult(tHero.TakePackets()) == 1);
        CHECK(Count(tHero.pPlayer, "lax") == 0);
        CHECK(Count(tNpc.pNpc, "lax") == nShelf);
        tNpc.Close(tHero.pPlayer);
    }
}
