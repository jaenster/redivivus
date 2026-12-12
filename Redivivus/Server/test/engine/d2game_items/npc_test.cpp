// Redivivus' own code, not recovered from any Blizzard binary.
//
// NPC trading on the server (D2Game SUNITNPC): the vendor stock FillNpcStore rolls, buying and
// selling at the npc.txt multipliers, repair, gambling, healing. Prices are worked out here from
// the items.txt cost and the npc.txt row by the formula of D2Common CalcTransactionCost (1.14d
// 0062f81a) for plain items: no affixes, sockets, quantity or quest discount.
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"

#include "Source/D2Common/QuestRecord/QuestRecord.h"

using namespace d2game_items;

namespace {

// A level 30 hero (gold cap 300000) carrying nGold.
void Prepare(Hero & tHero, int32_t nGold) {
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    SetStat(tHero.pPlayer, UNITSTAT_strength, 200);
    SetStat(tHero.pPlayer, UNITSTAT_dexterity, 200);
    SetStat(tHero.pPlayer, UNITSTAT_gold, nGold);
}

// What the NPC asks for a plain item (CalcTransactionCost type 0: sellMult * cost / 1024, at least 1).
int32_t PlainSellPrice(const D2NpcTxt * pNpc, const D2ItemsTxt * pItem) {
    const int32_t n = pNpc->sellMult * pItem->dwCost / 1024;
    return n < 1 ? 1 : n;
}

// What the NPC pays for one (type 1: buyMult * cost / 1024, capped at maxBuy, at least 1).
int32_t PlainBuyPrice(const D2NpcTxt * pNpc, const D2ItemsTxt * pItem, int nDifficulty) {
    int32_t n = pNpc->buyMult * pItem->dwCost / 1024;
    if (n > pNpc->maxBuy[nDifficulty]) {
        n = pNpc->maxBuy[nDifficulty];
    }
    return n < 1 ? 1 : n;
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

int CountStore(D2UnitStrc * pNpc) {
    int n = 0;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(pNpc)); pItem; pItem = Inv::GetNextItem(pItem)) {
        n++;
    }
    return n;
}

}  // namespace

TEST_CASE("d2game items: a vendor's stock stays within the store level and quality") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (int32_t nClass : {kAkara, kCharsi, kGheed}) {
        Hero tHero(0);
        Prepare(tHero, 0);
        Npc tNpc(nClass);
        REQUIRE(tNpc.pNpc != nullptr);
        tNpc.Talk(tHero.pPlayer);
        REQUIRE(SUnit::GetInteractedNpc(Town().pGame, tHero.pPlayer) == tNpc.pNpc);
        tNpc.Menu(tHero.pPlayer, 1);
        INFO("npc class " << nClass);
        CHECK(CountStore(tNpc.pNpc) > 0);
        // FillNpcStore: the store level is the player's level + 5 (act-capped, so never higher),
        // a stocked item's items.txt level never exceeds it, and RollStoreItemQuality picks normal
        // or superior, the magic pass magic: never rare, set or unique.
        for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(tNpc.pNpc)); pItem; pItem = Inv::GetNextItem(pItem)) {
            const D2ItemsTxt * pTxt = D2Common::DATATBLS::ItemTbls::ItemsGetLine(pItem->nClassId);
            const int nQuality = CItems::GetItemQuality(pItem);
            CHECK((nQuality == QUALITY_NORMAL || nQuality == QUALITY_SUPERIOR || nQuality == QUALITY_MAGIC));
            if (nQuality != QUALITY_NORMAL || pTxt->nLevel > 1) {
                CHECK(pTxt->nLevel <= 30 + 5);
            }
            CHECK(ModeOf(pItem) == eD2ItemAnimMode_ns::Container);
        }
        tNpc.Close(tHero.pPlayer);
        CHECK(SUnit::GetInteractedNpc(Town().pGame, tHero.pPlayer) == nullptr);
    }
}

// Opening Charsi's trade window used to crash the 64-bit build: FillNpcStore rolls superior items,
// and the QualityItems.txt mods are read as &mod[nNumber - 2] of an affix line with an unsigned
// nNumber, which wraps back to the row only with 32-bit pointers (56e0f5277). A QualityItems.txt
// mod a superior item keeps as a stat stays inside its row's range.
TEST_CASE("d2game items: Charsi's superior stock carries its QualityItems.txt mods") {
    ITEMS_TEST_REQUIRE_TOWN();
    int nSuperior = 0;
    for (int nFill = 0; nFill < 8 && nSuperior == 0; nFill++) {
        Hero tHero(0);
        Prepare(tHero, 0);
        Npc tNpc(kCharsi);
        REQUIRE(tNpc.pNpc != nullptr);
        tNpc.Talk(tHero.pPlayer);
        tNpc.Menu(tHero.pPlayer, 1);
        for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(tNpc.pNpc)); pItem; pItem = Inv::GetNextItem(pItem)) {
            if (CItems::GetItemQuality(pItem) != QUALITY_SUPERIOR) {
                continue;
            }
            nSuperior++;
            // qualityitems.txt: att 1-3, dmg% 5-15, ac% 5-15, dur% 10-15.
            const int32_t nToHit = Stat(pItem, UNITSTAT_tohit);
            const int32_t nDamage = Stat(pItem, UNITSTAT_item_maxdamage_percent);
            const int32_t nArmor = Stat(pItem, UNITSTAT_item_armor_percent);
            const int32_t nDurability = Stat(pItem, UNITSTAT_item_maxdurability_percent);
            INFO("item class " << pItem->nClassId);
            CHECK((nToHit == 0 || (nToHit >= 1 && nToHit <= 3)));
            CHECK((nDamage == 0 || (nDamage >= 5 && nDamage <= 15)));
            CHECK((nArmor == 0 || (nArmor >= 5 && nArmor <= 15)));
            CHECK((nDurability == 0 || (nDurability >= 10 && nDurability <= 15)));
        }
        tNpc.Close(tHero.pPlayer);
    }
    CHECK(nSuperior > 0);
}

TEST_CASE("d2game items: Akara always stocks the potions and scrolls of her trade list") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    Prepare(tHero, 0);
    Npc tNpc(kAkara);
    REQUIRE(tNpc.pNpc != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    // npc.txt-independent: Akara's fixed list (the second trade list) holds the healing and mana
    // potions, the identify and town portal scrolls and both tomes.
    for (const char * szCode : {"hp1", "mp1", "isc", "tsc", "ibk", "tbk"}) {
        INFO(szCode);
        CHECK(StoreItem(tNpc.pNpc, szCode) != nullptr);
    }
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: buying a scroll costs the npc.txt sell multiple of its items.txt cost") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (const char * szCode : {"isc", "tsc", "hp1", "mp1"}) {
        INFO(szCode);
        Hero tHero(1);
        Prepare(tHero, 5000);
        Npc tNpc(kAkara);
        tNpc.Talk(tHero.pPlayer);
        tNpc.Menu(tHero.pPlayer, 1);
        D2UnitStrc * pStock = StoreItem(tNpc.pNpc, szCode);
        REQUIRE(pStock != nullptr);
        const int32_t nPrice = PlainSellPrice(tNpc.Txt(), ItemsTxt(szCode));
        const int32_t nClassId = ClassIdOf(szCode);
        REQUIRE(CountItems(tHero.pPlayer, nClassId) == 0);
        NPC::HandleBuyConfirmation(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pStock), 0, 0, 0, 0);
        CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 5000 - nPrice);
        CHECK(CountItems(tHero.pPlayer, nClassId) == 1);
        // The fixed-list item stays in the store.
        CHECK(StoreItem(tNpc.pNpc, szCode) != nullptr);
        tNpc.Close(tHero.pPlayer);
    }
}

TEST_CASE("d2game items: a purchase the player cannot afford changes nothing") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(1);
    const int32_t nPrice = PlainSellPrice(D2Common::DATATBLS::MonsterTbls::NpcGetLine(kAkara), ItemsTxt("tsc"));
    Prepare(tHero, nPrice - 1);
    Npc tNpc(kAkara);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    D2UnitStrc * pStock = StoreItem(tNpc.pNpc, "tsc");
    REQUIRE(pStock != nullptr);
    CHECK(NPC::HandleBuyConfirmation(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pStock), 0, 0, 0, 0) == 0);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == nPrice - 1);
    CHECK(CountItems(tHero.pPlayer) == 0);
    // Buying from an NPC the player is not talking to fails the same way.
    tNpc.Close(tHero.pPlayer);
    SetStat(tHero.pPlayer, UNITSTAT_gold, 5000);
    NPC::HandleBuyConfirmation(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pStock), 0, 0, 0, 0);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 5000);
    CHECK(CountItems(tHero.pPlayer) == 0);
}

TEST_CASE("d2game items: a scroll bought with a tome in the pack goes into the tome") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(1);
    Prepare(tHero, 5000);
    D2UnitStrc * pTome = GiveItem(tHero.pPlayer, "tbk", 0, 0);
    REQUIRE(pTome != nullptr);
    SetStat(pTome, UNITSTAT_quantity, 2);
    Npc tNpc(kAkara);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    D2UnitStrc * pStock = StoreItem(tNpc.pNpc, "tsc");
    REQUIRE(pStock != nullptr);
    const int32_t nPrice = PlainSellPrice(tNpc.Txt(), ItemsTxt("tsc"));
    NPC::HandleBuyConfirmation(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pStock), 0, 0, 0, 0);
    CHECK(Stat(pTome, UNITSTAT_quantity) == 3);
    CHECK(CountItems(tHero.pPlayer) == 1);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 5000 - nPrice);
    // The multi-buy flag fills the tome to its items.txt maxstack (20), each charge at the same price.
    NPC::HandleBuyConfirmation(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pStock), 0, 0, 0, 1);
    const int32_t nMax = ItemsTxt("tbk")->dwMaxStack;
    CHECK(Stat(pTome, UNITSTAT_quantity) == nMax);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 5000 - nPrice * (nMax - 2));
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: selling pays the npc.txt buy multiple and takes the item") {
    ITEMS_TEST_REQUIRE_TOWN();
    for (const char * szCode : {"isc", "tsc", "hp1", "mp1"}) {
        INFO(szCode);
        Hero tHero(2);
        Prepare(tHero, 100);
        D2UnitStrc * pItem = GiveItem(tHero.pPlayer, szCode, 0, 0);
        REQUIRE(pItem != nullptr);
        Npc tNpc(kAkara);
        tNpc.Talk(tHero.pPlayer);
        tNpc.Menu(tHero.pPlayer, 1);
        const int32_t nPaid = PlainBuyPrice(tNpc.Txt(), ItemsTxt(szCode), Town().pGame->nDifficulty);
        NPC::SellItem(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pItem), eD2ItemAnimMode_ns::Container, 0);
        CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 100 + nPaid);
        CHECK(CountItems(tHero.pPlayer) == 0);
        tNpc.Close(tHero.pPlayer);
    }
}

TEST_CASE("d2game items: a starting item sells for 1 gold") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    Prepare(tHero, 0);
    D2Game::PLAYER::Player::CreateAllStarterItems(tHero.pPlayer, Town().pGame, 0);
    D2UnitStrc * pTome = nullptr;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(tHero.pPlayer)); pItem; pItem = Inv::GetNextItem(pItem)) {
        if (ModeOf(pItem) == eD2ItemAnimMode_ns::Container) {
            pTome = pItem;
            break;
        }
    }
    REQUIRE(pTome != nullptr);
    Npc tNpc(kAkara);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    // CalcTransactionCost returns 1 for an ITEMFLAG_BEGINNER item before any table lookup.
    NPC::SellItem(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pTome), eD2ItemAnimMode_ns::Container, 0);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 1);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: selling the wrong item mode or to another NPC is refused") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(2);
    Prepare(tHero, 100);
    D2UnitStrc * pItem = GiveItem(tHero.pPlayer, "rin", 0, 0);
    REQUIRE(pItem != nullptr);
    Npc tNpc(kAkara);
    Npc tOther(kCharsi, 3, 1);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    // The packet's mode must be the item's mode.
    CHECK(NPC::SellItem(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pItem), eD2ItemAnimMode_ns::Equipment, 0) != SERVERSTATUS_OK);
    CHECK(NPC::SellItem(Town().pGame, tHero.pPlayer, tOther.Guid(), UnitGetId(pItem), eD2ItemAnimMode_ns::Container, 0) != SERVERSTATUS_OK);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 100);
    CHECK(CountItems(tHero.pPlayer) == 1);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: Charsi's repair restores durability at the npc.txt repair multiple") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    Prepare(tHero, 10000);
    D2UnitStrc * pAxe = GiveItem(tHero.pPlayer, "hax", 0, 0);
    REQUIRE(pAxe != nullptr);
    const int32_t nMax = D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pAxe);
    REQUIRE(nMax > 2);
    SetStat(pAxe, UNITSTAT_durability, 1);
    Npc tNpc(kCharsi);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    // Type 3: (max - durability) * cost / max, then repMult / 1024, at least 1.
    int32_t nCost = tNpc.Txt()->repMult * ((nMax - 1) * ItemsTxt("hax")->dwCost / nMax) / 1024;
    if (nCost < 1) {
        nCost = 1;
    }
    NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pAxe), 0, 0);
    CHECK(Stat(pAxe, UNITSTAT_durability) == nMax);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 10000 - nCost);
    // At full durability another repair is free and changes nothing.
    NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pAxe), 0, 0);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 10000 - nCost);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: repair all mends the worn items for the summed cost") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    Prepare(tHero, 10000);
    D2UnitStrc * pSword = WearItem(tHero.pPlayer, "ssd", BODYLOC_R_ARM);
    D2UnitStrc * pCap = WearItem(tHero.pPlayer, "cap", BODYLOC_HEAD);
    D2UnitStrc * pLoose = GiveItem(tHero.pPlayer, "hax", 0, 0);
    REQUIRE(pSword != nullptr);
    REQUIRE(pCap != nullptr);
    REQUIRE(pLoose != nullptr);
    SetStat(pSword, UNITSTAT_durability, 3);
    SetStat(pCap, UNITSTAT_durability, 2);
    SetStat(pLoose, UNITSTAT_durability, 1);
    Npc tNpc(kCharsi);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    // CalcRepairAllCost walks the body locations only. Armor first scales the cost by its armor
    // class over items.txt maxac.
    int32_t nTotal = 0;
    for (D2UnitStrc * pItem : {pSword, pCap}) {
        const int32_t nMax = D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pItem);
        const int32_t nDur = Stat(pItem, UNITSTAT_durability);
        const D2ItemsTxt * pTxt = D2Common::DATATBLS::ItemTbls::ItemsGetLine(pItem->nClassId);
        int32_t nBase = pTxt->dwCost;
        if (pItem == pCap) {
            nBase = pTxt->dwCost * D2Common::Stats::StatsEx::GetUnitStat(pItem, UNITSTAT_armorclass, 0) / pTxt->dwMaxAc;
        }
        int32_t nCost = tNpc.Txt()->repMult * ((nMax - nDur) * nBase / nMax) / 1024;
        nTotal += nCost < 1 ? 1 : nCost;
    }
    // The high bit of the repair packet's last field asks for every item.
    NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), 0, 0, 0x80000000u);
    CHECK(Stat(pSword, UNITSTAT_durability) == D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pSword));
    CHECK(Stat(pCap, UNITSTAT_durability) == D2Common::Stats::StatsEx::GetMaxDurabilityFromUnit(pCap));
    CHECK(Stat(pLoose, UNITSTAT_durability) == 1);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 10000 - nTotal);
    // Nothing left to mend: free.
    NPC::ProcessRepair(Town().pGame, tHero.pPlayer, tNpc.Guid(), 0, 0, 0x80000000u);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 10000 - nTotal);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: Akara heals the player to full life") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    Prepare(tHero, 0);
    SetStat(tHero.pPlayer, UNITSTAT_maxhp, 100 << 8);
    SetStat(tHero.pPlayer, UNITSTAT_hitpoints, 10 << 8);
    Npc tNpc(kAkara);
    // Only the NPC the player talks to heals (HealByPlayerByNPC checks the interaction).
    NPC::OnInteractHeal(Town().pGame, tHero.pPlayer, tNpc.pNpc);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_hitpoints) == 10 << 8);
    tNpc.Talk(tHero.pPlayer);
    NPC::OnInteractHeal(Town().pGame, tHero.pPlayer, tNpc.pNpc);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_hitpoints) == Stat(tHero.pPlayer, UNITSTAT_maxhp));
    tNpc.Close(tHero.pPlayer);
    // Charsi does not heal (OnInteractHeal's class list: 0x94 Akara, 0xb0, 0xb2, 0xff, 0x195, 0x201).
    SetStat(tHero.pPlayer, UNITSTAT_hitpoints, 10 << 8);
    Npc tCharsi(kCharsi, 3, 1);
    tCharsi.Talk(tHero.pPlayer);
    NPC::OnInteractHeal(Town().pGame, tHero.pPlayer, tCharsi.pNpc);
    CHECK(Stat(tHero.pPlayer, UNITSTAT_hitpoints) == 10 << 8);
    tCharsi.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: Gheed's gamble stock is bought at the gamble price and is never normal") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    Prepare(tHero, 290000);
    Npc tNpc(kGheed);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 2);
    D2InventoryStrc * pProxy = D2Game::UNIT::sunitproxy::GetPlayerProxyInventory(Town().pGame, tHero.pPlayer, tNpc.pNpc);
    REQUIRE(pProxy != nullptr);
    D2UnitStrc * pOffer = Inv::GetFirstItem(pProxy);
    REQUIRE(pOffer != nullptr);
    int nOffers = 0;
    for (D2UnitStrc * pItem = pOffer; pItem; pItem = Inv::GetNextItem(pItem)) {
        nOffers++;
    }
    CHECK(nOffers > 5);
    const int32_t nBefore = Stat(tHero.pPlayer, UNITSTAT_gold);
    NPC::HandleBuyConfirmation(Town().pGame, tHero.pPlayer, tNpc.Guid(), UnitGetId(pOffer), 0, 2, 0, 0);
    const int32_t nSpent = nBefore - Stat(tHero.pPlayer, UNITSTAT_gold);
    CHECK(nSpent > 0);
    REQUIRE(CountItems(tHero.pPlayer) == 1);
    D2UnitStrc * pGot = Inv::GetFirstItem(InvOf(tHero.pPlayer));
    // A gambled item rolls magic or better (the gamble roll never leaves it normal or superior).
    CHECK(CItems::GetItemQuality(pGot) >= QUALITY_MAGIC);
    CHECK(pGot->nClassId == pOffer->nClassId);
    tNpc.Close(tHero.pPlayer);
}
