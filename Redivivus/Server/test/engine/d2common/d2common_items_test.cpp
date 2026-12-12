// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item helpers (Items/Items.cpp): the item-data getters and setters and their defaults
// for a non-item, the class life and mana bonuses, the items.txt column getters, item-type
// equivalence and the itemtypes.txt column getters, body locations, potion and stack matching,
// repair and durability, sockets, and the imbue, naming and upgrade eligibility checks. Items are
// units built here with D2Common's own CreateDataItem. Values come from weapons.txt, armor.txt,
// misc.txt, itemtypes.txt, bodylocs.txt and storepage.txt (1.13c/1.14d) and the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SeedStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;
namespace ItemTbls = D2Common::DATATBLS::ItemTbls;

namespace {

// An items.txt code as the tables key it: up to four characters, padded with spaces.
uint32_t Code(const char * sz) {
    uint32_t n = 0;
    for (int i = 0; i < 4; ++i) {
        const uint32_t c = sz[i] ? (uint8_t)sz[i] : (uint8_t)' ';
        n |= c << (8 * i);
        if (!sz[i]) {
            for (int j = i + 1; j < 4; ++j) {
                n |= (uint32_t)' ' << (8 * j);
            }
            break;
        }
    }
    return n;
}

int32_t ClassOf(const char * sz) {
    return ItemTbls::ItemsConvertItemCodeToItemClassId(Code(sz));
}

const D2ItemsTxt * Txt(const char * sz) {
    return ItemTbls::ItemsGetLine((uint32_t)ClassOf(sz));
}

// An item unit with item data; nClass < 0 leaves the class 0 (the no-data cases).
D2UnitStrc * NewItemOfClass(int32_t nClass, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    D2cTestUnit * t = D2cMakeUnit(UNIT_ITEM, nClass < 0 ? 0 : nClass, 1);
    CItems::CreateDataItem(nullptr, &t->u);
    CItems::SetItemQuality(&t->u, eQuality);
    return &t->u;
}

// The same for an items.txt code, with a root stat list as every game item has (needs the tables).
D2UnitStrc * NewItem(const char * szCode, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    const int32_t nClass = ClassOf(szCode);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pItem = NewItemOfClass(nClass, eQuality);
    SE::AllocStatListEx(pItem, 0, nullptr, nullptr);
    return pItem;
}

void FreeItem(D2UnitStrc * pItem) {
    if (pItem->pStatsEx) {
        SE::FreeStatListMemory(pItem);
    }
    CItems::Free(nullptr, pItem);
    free(D2cTestUnitOf(pItem));
}

void ItemStat(D2UnitStrc * pItem, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    if (!pItem->pStatsEx) {
        SE::AllocStatListEx(pItem, 0, nullptr, nullptr);
    }
    SE::SetUnitStat(pItem, eStat, nValue, nLayer);
}

void Flag(D2UnitStrc * pItem, eD2ItemFlag eFlag, bool bSet = true) {
    CItems::EditItemDataItemFlag(pItem, eFlag, bSet ? TRUE : FALSE);
}

// A unit of another type: item getters see "not an item".
D2UnitStrc * NewMonster() {
    return &D2cMakeUnit(UNIT_MONSTER, 0, 2)->u;
}

}  // namespace

TEST_CASE("d2common: item data setters and getters round trip on a hand-built item") {
    D2UnitStrc * pItem = NewItemOfClass(-1);
    // CreateDataItem (0016f7e7) zeroes the data and sets the owner GUID to -1.
    CHECK(CItems::GetItemDataPlayerGUID(pItem) == -1);
    CHECK(CItems::GetItemDataFileIndex(pItem) == 0);
    CHECK(CItems::GetItemQuality(pItem) == QUALITY_NORMAL);

    CItems::SetBodyLoc(pItem, BODYLOC_L_ARM);
    CHECK(CItems::GetBodyLocation(pItem) == BODYLOC_L_ARM);

    D2SeedStrc * pSeed = CItems::GetItemSeed(pItem);
    REQUIRE(pSeed == &pItem->pUnitData.pUnitDataItem->sSeed);
    CItems::ResetItemSeed(pItem);
    const uint32_t nLow = pSeed->nSeedLow;
    const uint32_t nHigh = pSeed->nSeedHigh;
    CHECK(nLow == 1);        // Seed::InitDefault: 1, 666
    CHECK(nHigh == 666);

    CItems::SetModSeed(pItem, 0x12345678);
    CHECK(CItems::GetModSeed(pItem) == 0x12345678u);

    CItems::SetItemQuality(pItem, QUALITY_RARE);
    CHECK(CItems::GetItemQuality(pItem) == QUALITY_RARE);

    for (int i = 0; i < 3; ++i) {
        CItems::SetMagixPrefix(pItem, (int16_t)(100 + i), i);
        CItems::SetMagicSuffix(pItem, (int16_t)(200 + i), i);
    }
    for (int i = 0; i < 3; ++i) {
        CHECK(CItems::GetMagicPrefix(pItem, i) == 100 + i);
        CHECK(CItems::GetMagicSuffix(pItem, i) == 200 + i);
    }
    CItems::SetAutoMagic(pItem, 77);
    CItems::SetRarePrefix(pItem, 31);
    CItems::SetRareSuffix(pItem, 42);
    CHECK(CItems::GetAutoMagic(pItem) == 77);
    CHECK(CItems::GetRarePrefix(pItem) == 31);
    CHECK(CItems::GetRareSuffix(pItem) == 42);

    // Item level is raised to at least 1 on both set and get.
    CItems::SetItemDataItemLevel(pItem, 0);
    CHECK(CItems::GetItemDataItemLevel(pItem) == 1);
    CItems::SetItemDataItemLevel(pItem, 85);
    CHECK(CItems::GetItemDataItemLevel(pItem) == 85);
    pItem->pUnitData.pUnitDataItem->nItemLevel = -4;
    CHECK(CItems::GetItemDataItemLevel(pItem) == 1);
    const int nStored = pItem->pUnitData.pUnitDataItem->nItemLevel;
    CHECK(nStored == 1);     // the getter writes the clamp back

    CItems::SetItemDataPage(pItem, INVPAGE_CUBE);
    CHECK(CItems::GetContainingInventoryPage(pItem) == INVPAGE_CUBE);
    CItems::SetItemDataExchangePage(pItem, 4);
    CHECK(CItems::GetItemDataExchangePage(pItem) == 4);
    CItems::SetItemDataPreviousPage(pItem, 2);
    CHECK(CItems::GetItemDataPreviousPage(pItem) == 2);

    char szName[] = "Wirt";
    CItems::SetPlayerName(pItem, szName);
    REQUIRE(CItems::GetItemDataPlayerName(pItem) != nullptr);
    CHECK(strcmp(CItems::GetItemDataPlayerName(pItem), "Wirt") == 0);

    CItems::SetItemDataEarLevel(pItem, 99);
    CHECK(CItems::GetItemDataEarLevel(pItem) == 99);
    CItems::SetItemDataVariant(pItem, 3);
    CHECK(CItems::GetItemDataVariant(pItem) == 3);
    CItems::SetItemDataFileIndex(pItem, 401);
    CHECK(CItems::GetItemDataFileIndex(pItem) == 401);
    CItems::SetItemDataPlayerGUID(pItem, 7);
    CHECK(CItems::GetItemDataPlayerGUID(pItem) == 7);
    CItems::SetItemDataItemVersion(pItem, 101);
    CHECK(CItems::GetItemDataItemVersion(pItem) == 101);

    int nRealm0 = -1;
    int nRealm1 = -1;
    CItems::SetUnknown1(pItem, 11, 22);
    CItems::GetUnknown1(pItem, &nRealm0, &nRealm1);
    CHECK(nRealm0 == 11);
    CHECK(nRealm1 == 22);

    // Item commands: bRemove set ORs the bits in, clear masks them out.
    CItems::EditItemDataD2ItemCmd(pItem, ITEMCMD_DELETE | ITEMCMD_BELT_ADD_ITEM, TRUE);
    CHECK(CItems::GetItemDataD2ItemCmd(pItem) == (ITEMCMD_DELETE | ITEMCMD_BELT_ADD_ITEM));
    CHECK(CItems::CheckItemDataD2ItemCmd(pItem, ITEMCMD_BELT_ADD_ITEM) == (uint32_t)ITEMCMD_BELT_ADD_ITEM);
    CItems::EditItemDataD2ItemCmd(pItem, ITEMCMD_DELETE, FALSE);
    CHECK(CItems::GetItemDataD2ItemCmd(pItem) == ITEMCMD_BELT_ADD_ITEM);
    CHECK(CItems::CheckItemDataD2ItemCmd(pItem, ITEMCMD_DELETE) == 0u);

    FreeItem(pItem);
}

TEST_CASE("d2common: item flags set, clear and read back through every flag getter") {
    D2UnitStrc * pItem = NewItemOfClass(-1);
    CHECK(CItems::GetItemDataD2ItemFlag(pItem) == 0);
    Flag(pItem, ITEMFLAG_IDENTIFIED);
    Flag(pItem, ITEMFLAG_ETHEREAL);
    CHECK(CItems::GetItemDataD2ItemFlag(pItem) == (ITEMFLAG_IDENTIFIED | ITEMFLAG_ETHEREAL));
    CHECK(CItems::CheckItemFlag(pItem, ITEMFLAG_IDENTIFIED, 0, nullptr) != 0);
    CHECK(CItems::CheckItemFlag(pItem, ITEMFLAG_BROKEN, 0, nullptr) == 0);
    CHECK(CItems::GetItemDataD2ItemFlagIsEthereal(pItem) == (uint32_t)ITEMFLAG_ETHEREAL);

    // Not broken and not disabled, until either flag is set.
    CHECK(CItems::CheckIfItemIsNotBrokenAndNotDisabled(pItem) == 1);
    Flag(pItem, ITEMFLAG_BROKEN);
    CHECK(CItems::CheckIfItemIsNotBrokenAndNotDisabled(pItem) == 0);
    Flag(pItem, ITEMFLAG_BROKEN, false);
    Flag(pItem, ITEMFLAG_DISABLED);
    CHECK(CItems::CheckIfItemIsNotBrokenAndNotDisabled(pItem) == 0);
    Flag(pItem, ITEMFLAG_DISABLED, false);
    CHECK(CItems::CheckIfItemIsNotBrokenAndNotDisabled(pItem) == 1);

    Flag(pItem, ITEMFLAG_ETHEREAL, false);
    CHECK(CItems::GetItemDataD2ItemFlagIsEthereal(pItem) == 0u);
    CHECK(CItems::GetItemDataD2ItemFlag(pItem) == ITEMFLAG_IDENTIFIED);

    // The two pure flag helpers (00170916, 00170921).
    CHECK(CItems::CheckFlag(ITEMFLAG_IDENTIFIED | ITEMFLAG_NEW, ITEMFLAG_NEW) == (uint32_t)ITEMFLAG_NEW);
    CHECK(CItems::CheckFlag(ITEMFLAG_IDENTIFIED, ITEMFLAG_NEW) == 0u);
    uint32_t nFlags = 0x10;
    CItems::SetServerSideFlag(&nFlags, 0x101, TRUE);
    CHECK(nFlags == 0x111u);
    CItems::SetServerSideFlag(&nFlags, 0x011, FALSE);
    CHECK(nFlags == 0x100u);

    FreeItem(pItem);
}

TEST_CASE("d2common: item quality magic or better means qualities 4 through 9") {
    D2UnitStrc * pItem = NewItemOfClass(-1);
    const int aExpect[11] = {0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0};
    for (int q = 0; q < (int)_countof(aExpect); ++q) {
        CItems::SetItemQuality(pItem, (eD2ItemQuality)q);
        CAPTURE(q);
        CHECK(CItems::CheckItemDataItemQualityIsMagicOrBetter(pItem) == aExpect[q]);
    }
    FreeItem(pItem);

    D2UnitStrc * pMon = NewMonster();
    CHECK(CItems::CheckItemDataItemQualityIsMagicOrBetter(pMon) == 0);
    CHECK(CItems::CheckItemDataItemQualityIsMagicOrBetter(nullptr) == 0);
    free(D2cTestUnitOf(pMon));
}

TEST_CASE("d2common: item data getters give their defaults for a non-item or a null unit") {
    D2UnitStrc * pMon = NewMonster();
    D2UnitStrc * aUnits[2] = {pMon, nullptr};
    for (int i = 0; i < (int)_countof(aUnits); ++i) {
        D2UnitStrc * p = aUnits[i];
        CAPTURE(i);
        CHECK(CItems::GetBodyLocation(p) == BODYLOC_NONE);
        CHECK(CItems::GetItemSeed(p) == nullptr);
        CHECK(CItems::GetModSeed(p) == 0u);
        CHECK(CItems::GetItemQuality(p) == QUALITY_NORMAL);
        CHECK(CItems::GetMagicPrefix(p, 0) == 0);
        CHECK(CItems::GetMagicSuffix(p, 2) == 0);
        CHECK(CItems::GetAutoMagic(p) == 0);
        CHECK(CItems::GetRarePrefix(p) == 0);
        CHECK(CItems::GetRareSuffix(p) == 0);
        CHECK(CItems::CheckItemFlag(p, ITEMFLAG_IDENTIFIED, 0, nullptr) == 0);
        CHECK(CItems::GetItemDataD2ItemFlag(p) == 0);   // ~(every flag)
        CHECK(CItems::CheckItemDataD2ItemCmd(p, ITEMCMD_DELETE) == 0u);
        CHECK(CItems::GetItemDataD2ItemCmd(p) == 0);
        CHECK(CItems::GetItemDataItemLevel(p) == 1);
        CHECK(CItems::GetContainingInventoryPage(p) == INVPAGE_None);
        CHECK(CItems::GetItemDataExchangePage(p) == 0xff);
        CHECK(CItems::GetItemDataPreviousPage(p) == 0xff);
        CHECK(CItems::GetItemDataPlayerName(p) == nullptr);
        CHECK(CItems::GetItemDataEarLevel(p) == 1);
        CHECK(CItems::GetItemDataVariant(p) == 0);
        CHECK(CItems::GetItemDataD2ItemFlagIsEthereal(p) == 0u);
        CHECK(CItems::CheckIfItemIsNotBrokenAndNotDisabled(p) == (p ? 1 : 0));
        int n0 = 5;
        int n1 = 5;
        CItems::GetUnknown1(p, &n0, &n1);
        CHECK(n0 == 0);
        CHECK(n1 == 0);
        // The setters leave a non-item alone.
        CItems::SetBodyLoc(p, BODYLOC_HEAD);
        CItems::SetItemQuality(p, QUALITY_UNIQUE);
        CItems::SetMagixPrefix(p, 1, 0);
        CItems::SetMagicSuffix(p, 1, 0);
        CItems::SetAutoMagic(p, 1);
        CItems::SetRarePrefix(p, 1);
        CItems::SetRareSuffix(p, 1);
        CItems::EditItemDataItemFlag(p, ITEMFLAG_IDENTIFIED, TRUE);
        CItems::EditItemDataD2ItemCmd(p, ITEMCMD_DELETE, TRUE);
        CItems::SetItemDataItemLevel(p, 9);
        CItems::SetItemDataPage(p, INVPAGE_CUBE);
        CItems::SetItemDataExchangePage(p, 1);
        CItems::SetItemDataPreviousPage(p, 1);
        char szName[] = "x";
        CItems::SetPlayerName(p, szName);
        CItems::SetItemDataEarLevel(p, 9);
        CItems::SetItemDataVariant(p, 9);
        CItems::SetUnknown1(p, 1, 2);
        CItems::ResetItemSeed(p);
    }
    CHECK(pMon->pUnitData.pUnitDataItem == nullptr);   // no item data appeared
    free(D2cTestUnitOf(pMon));
}

TEST_CASE("d2common: an item without item data reads as the non-item defaults") {
    D2cTestUnit * t = D2cMakeUnit(UNIT_ITEM, 0, 3);
    D2UnitStrc * p = &t->u;
    REQUIRE(p->pUnitData.pUnitDataItem == nullptr);
    CHECK(CItems::GetBodyLocation(p) == BODYLOC_NONE);
    CHECK(CItems::GetItemSeed(p) == nullptr);
    CHECK(CItems::GetItemQuality(p) == QUALITY_NORMAL);
    CHECK(CItems::GetItemDataItemLevel(p) == 1);
    CHECK(CItems::GetItemDataExchangePage(p) == 0xff);
    CHECK(CItems::GetItemDataEarLevel(p) == 1);
    CHECK(CItems::CheckItemDataItemQualityIsMagicOrBetter(p) == 0);
    int n0 = 5;
    int n1 = 5;
    CItems::GetUnknown1(p, &n0, &n1);
    CHECK(n0 == 0);
    CHECK(n1 == 0);
    CItems::SetUnknown1(p, 1, 2);
    CItems::EditItemDataItemFlag(p, ITEMFLAG_IDENTIFIED, TRUE);
    CItems::EditItemDataD2ItemCmd(p, ITEMCMD_DELETE, TRUE);
    CHECK(p->pUnitData.pUnitDataItem == nullptr);
    // Free on an item without data only unlinks it from an inventory it is not in.
    CItems::Free(nullptr, p);
    free(t);
}

TEST_CASE("d2common: class life and mana bonuses scale the value by the class's multiplier") {
    // 00175dc6 / 00175e18: Amazon, Paladin and Assassin get 1.5x life and mana; Barbarian 2x life,
    // 1x mana; Sorceress, Necromancer and Druid 1x life, 2x mana. A non-player doubles life only.
    const int aLife[7] = {15, 10, 10, 15, 20, 10, 15};
    const int aMana[7] = {15, 20, 20, 15, 10, 20, 15};
    for (int nClass = 0; nClass < (int)_countof(aLife); ++nClass) {
        D2cTestUnit * t = D2cMakeUnit(UNIT_PLAYER, nClass, 1);
        CAPTURE(nClass);
        CHECK(CItems::GetBonusLifeBasedOnClass(&t->u, 10) == aLife[nClass]);
        CHECK(CItems::GetBonusManaBasedOnClass(&t->u, 10) == aMana[nClass]);
        // The half is a shift: 7 >> 1 = 3, so 1.5x of 7 is 10.
        if (aLife[nClass] == 15) {
            CHECK(CItems::GetBonusLifeBasedOnClass(&t->u, 7) == 10);
        }
        free(t);
    }
    D2UnitStrc * pMon = NewMonster();
    CHECK(CItems::GetBonusLifeBasedOnClass(pMon, 10) == 20);
    CHECK(CItems::GetBonusManaBasedOnClass(pMon, 10) == 10);
    CHECK(CItems::GetBonusLifeBasedOnClass(nullptr, 6) == 12);
    CHECK(CItems::GetBonusManaBasedOnClass(nullptr, 6) == 6);
    free(D2cTestUnitOf(pMon));
}

TEST_CASE("d2common: items.txt column getters read the Hand Axe row") {
    ENGINE_TEST_REQUIRE_DATA();
    // weapons.txt Hand Axe: type axe, code hax, level 3, wclass/2handedwclass 1hs, component 5,
    // invwidth 1, invheight 3, missiletype 35, durwarning 7, qntwarning 0, StrBonus 100,
    // gemsockets 2, gemapplytype 0, bitfield1 3, hasinv 1, normcode hax, ubercode 9ha.
    D2UnitStrc * pAxe = NewItem("hax");
    const D2ItemsTxt * pTxt = Txt("hax");
    REQUIRE(pTxt != nullptr);
    CHECK(CItems::GetItemsTxtCode(pAxe) == Code("hax"));
    CHECK(CItems::IItemGetItemsTxtNormCode(pAxe) == (int32_t)Code("hax"));
    CHECK(CItems::GetItemsTxtAlternateGfxIfExists(pAxe) == (int32_t)Code("hax"));
    CHECK(CItems::GetType(ClassOf("hax")) == ITEMTYPE_Axe);
    CHECK(CItems::GetItemDataType(pAxe) == ITEMTYPE_Axe);
    CHECK(CItems::GetItemsTxtLevel(pAxe) == 3);
    CHECK(CItems::GetItemsTxtComponent(pAxe) == 5);
    char nW = 0;
    char nH = 0;
    CItems::GetItemsTxtWidthAndHeight(pAxe, &nW, &nH, nullptr, 0);
    CHECK(nW == 1);
    CHECK(nH == 3);
    CHECK(CItems::GetItemsTxtWClass(pAxe) == (int32_t)Code("1hs"));
    CHECK(CItems::GetItemsTxtDw2HandedWClass(pAxe) == (int32_t)Code("1hs"));
    CHECK(CItems::GetItemsTxtMissileType(pAxe) == 35u);
    CHECK(CItems::GetItemsTxtDurWarning(pAxe) == 7);
    CHECK(CItems::GetItemsTxtQntWarning(pAxe) == 0);
    CHECK(CItems::GetItemsTxtStrBonus(pAxe) == 100);
    CHECK(CItems::GetGemSockets(ClassOf("hax")) == 2);
    CHECK(CItems::GetItemsTxtGemApplyType(pAxe) == 0u);
    CHECK(CItems::GetItemsTxtHasInv(pAxe) == 1);
    CHECK(CItems::GetHavInv(ClassOf("hax")) == 1);
    CHECK(CItems::GetBitFieldAnd0x01(ClassOf("hax")) == 1u);
    CHECK(CItems::GetBitFieldAnd0x02(ClassOf("hax")) == 2u);
    CHECK(CItems::GetBitFieldAnd0x04(ClassOf("hax")) == 0u);
    CHECK(CItems::GetBitFieldAnd0x08(pAxe) == 0u);
    const uint8_t nHitClass = pTxt->bHitClass;
    CHECK(CItems::GetItemsTxtHitClass(pAxe) == nHitClass);
    CHECK(CItems::GetItemsTxtRangeAdder(pAxe) == 0);
    CHECK(CItems::IsTwoHanded(pAxe) == 0);
    CHECK(CItems::IsStackable(pAxe) == 0);
    CHECK(CItems::IsUseable(pAxe) == 0);
    CHECK(CItems::IsUnique(pAxe) == 0);
    CHECK(CItems::IsQuestItem(pAxe) == 0);
    CHECK(CItems::CheckItemsTxtTransmogrify(pAxe) == 0);

    // A getter on a non-item gives its own default.
    D2UnitStrc * pMon = NewMonster();
    CHECK(CItems::GetItemsTxtStrBonus(pMon) == 100);
    CHECK(CItems::GetItemsTxtDexBonus(pMon) == 100);
    CHECK(CItems::GetItemsTxtWClass(pMon) == 0);
    CHECK(CItems::GetItemsTxtMissileType(pMon) == 0xffffffffu);
    CHECK(CItems::GetItemsTxtRangeAdder(pMon) == 0);
    CHECK(CItems::GetItemsTxtHasInv(pMon) == 0);
    CHECK(CItems::IsTwoHanded(pMon) == 0);
    CHECK(CItems::IsStackable(pMon) == 0);
    CHECK(CItems::IsUseable(pMon) == 0);
    CHECK(CItems::HasWeaponClass(pMon, (int32_t)Code("1hs")) == 0);
    CHECK(CItems::GetItemDataType(pMon) == ITEMTYPE_None1);
    CHECK(CItems::GetHavInv((uint32_t)-1) == 0);
    CHECK(CItems::GetGemSockets((uint32_t)-1) == 0);
    free(D2cTestUnitOf(pMon));
    FreeItem(pAxe);
}

TEST_CASE("d2common: weapon class, two-handedness and normal-code lookups across weapon rows") {
    ENGINE_TEST_REQUIRE_DATA();
    // weapons.txt: 2hs wclass 1hs, 2handedwclass 2hs, 2handed 1, 1or2handed 1, rangeadder 2;
    // sst wclass stf, 2handed 1; sbw wclass bow; jav wclass 1ht;
    // ktr wclass ht1; armor.txt xap (War Hat) normcode cap.
    D2UnitStrc * p2hs = NewItem("2hs");
    CHECK(CItems::GetItemsTxtDw2HandedWClass(p2hs) == (int32_t)Code("2hs"));
    CHECK(CItems::HasWeaponClass(p2hs, (int32_t)Code("1hs")) == 1);
    CHECK(CItems::HasWeaponClass(p2hs, (int32_t)Code("2hs")) == 0);
    CHECK(CItems::ConfirmWClass(ClassOf("2hs"), (int32_t)Code("1hs")) == 1);
    CHECK(CItems::IsTwoHanded(p2hs) == 1);
    CHECK(CItems::Getb2Handed(ClassOf("hax")) == 0);
    CHECK(CItems::GetItemsTxtRangeAdder(p2hs) == 2);

    // GetWeaponAnimClass (00174b55): bow 1, 1hs 2, 1ht 3, stf 4, 2hs 5, 2ht 6, xbw 7, ht1 12.
    struct {
        const char * sz;
        int nAnim;
    } aRows[] = {{"sbw", 1}, {"hax", 2}, {"2hs", 2}, {"jav", 3}, {"sst", 4}, {"ktr", 12}};
    for (const auto & r : aRows) {
        D2UnitStrc * p = NewItem(r.sz);
        CAPTURE(r.sz);
        CHECK(CItems::GetWeaponAnimClass(p) == r.nAnim);
        FreeItem(p);
    }
    // A cap's wclass is none of the eight.
    D2UnitStrc * pCap = NewItem("cap");
    CHECK(CItems::GetWeaponAnimClass(pCap) == 0);
    FreeItem(pCap);

    // A javelin's strength and dexterity bonus columns are its own (not the default 100).
    D2UnitStrc * pJav = NewItem("jav");
    const int16_t nStrBonus = Txt("jav")->nStrBonus;
    const int16_t nDexBonus = Txt("jav")->nDexBonus;
    REQUIRE(nStrBonus != 100);
    CHECK(CItems::GetItemsTxtStrBonus(pJav) == nStrBonus);
    CHECK(CItems::GetItemsTxtDexBonus(pJav) == nDexBonus);
    FreeItem(pJav);

    D2UnitStrc * pWarHat = NewItem("xap");
    CHECK(CItems::IItemGetItemsTxtNormCode(pWarHat) == (int32_t)Code("cap"));
    FreeItem(pWarHat);
    FreeItem(p2hs);
}

TEST_CASE("d2common: stack sizes come from items.txt and item_extra_stack, capped at 511") {
    ENGINE_TEST_REQUIRE_DATA();
    // The stack columns of the loaded weapons.txt Throwing Knife row (stackable 1).
    const D2ItemsTxt * pTxt = Txt("tkf");
    REQUIRE(pTxt != nullptr);
    const int nMax = pTxt->dwMaxStack;
    const int nMin = pTxt->dwMinStack;
    const int nSpawn = pTxt->dwSpawnStack;
    REQUIRE(nMax > 1);
    REQUIRE(nMax < 400);
    D2UnitStrc * pKnife = NewItem("tkf");
    CHECK(CItems::IsStackable(pKnife) == 1);
    CHECK(CItems::ItemsGetMaxStack(ClassOf("tkf")) == nMax);
    CHECK(CItems::GetMinStack(ClassOf("tkf")) == nMin);
    CHECK(CItems::GetSpawnStack(ClassOf("tkf")) == nSpawn);
    CHECK(CItems::GetItemsTxtMinStack(pKnife) == nMin);
    CHECK(CItems::GetItemsTxtSpawnStack(pKnife) == nSpawn);
    CHECK(CItems::GetMaxStack(pKnife) == nMax);
    ItemStat(pKnife, UNITSTAT_item_extra_stack, 30);
    CHECK(CItems::GetMaxStack(pKnife) == nMax + 30);
    ItemStat(pKnife, UNITSTAT_item_extra_stack, 511 - nMax);
    CHECK(CItems::GetMaxStack(pKnife) == 511);
    ItemStat(pKnife, UNITSTAT_item_extra_stack, 1000);
    CHECK(CItems::GetMaxStack(pKnife) == 511);
    FreeItem(pKnife);

    // misc.txt gld: maxstack 5000, already past the cap.
    D2UnitStrc * pGold = NewItem("gld");
    CHECK(CItems::ItemsGetMaxStack(ClassOf("gld")) == 5000);
    CHECK(CItems::GetMaxStack(pGold) == 511);
    FreeItem(pGold);
}

TEST_CASE("d2common: quest, unique, useable and transmogrify flags of misc and quest items") {
    ENGINE_TEST_REQUIRE_DATA();
    // weapons.txt leg (Wirt's Leg): quest 1; hdm (Horadric Malus): unique 1, quest 4, type hamm;
    // misc.txt bks (Bark Scroll): type ques, quest 5; hp1 useable 1; misc.txt hrt Transmogrify 1.
    D2UnitStrc * pLeg = NewItem("leg");
    D2UnitStrc * pMalus = NewItem("hdm");
    D2UnitStrc * pScroll = NewItem("bks");
    D2UnitStrc * pPotion = NewItem("hp1");
    CHECK(CItems::IsQuestItem(pLeg) == 1);
    CHECK(CItems::IsQuestItem(pMalus) == 4);
    CHECK(CItems::IsUnique(pMalus) == 1);
    CHECK(CItems::IsUseable(pPotion) == 1);
    CHECK(CItems::CheckTransmogrify(ClassOf("hrt")) == 1);
    CHECK(CItems::CheckTransmogrify(ClassOf("hp1")) == 0);

    // IsNotQuestOrHammerType (00174845): no quest level and not type 39 (ques).
    CHECK(CItems::IsNotQuestOrHammerType(ClassOf("hax")) == 1u);
    CHECK(CItems::IsNotQuestOrHammerType(ClassOf("leg")) == 0u);
    CHECK(CItems::IsNotQuestOrHammerType(ClassOf("bks")) == 0u);
    // ... and not dropped by a monster.
    D2UnitStrc * pAxe = NewItem("hax");
    CHECK(CItems::CheckItemDataD2ItemFlagMonster(pAxe) == 1);
    Flag(pAxe, ITEMFLAG_MONSTER);
    CHECK(CItems::CheckItemDataD2ItemFlagMonster(pAxe) == 0);
    CHECK(CItems::CheckItemDataD2ItemFlagMonster(pLeg) == 0);

    FreeItem(pAxe);
    FreeItem(pPotion);
    FreeItem(pScroll);
    FreeItem(pMalus);
    FreeItem(pLeg);
}

TEST_CASE("d2common: item type equivalence follows itemtypes.txt equiv chains") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemtypes.txt: axe -> mele -> weap; tkni -> comb (+knif) -> thro/mele -> weap; helm -> armo;
    // shie -> shld -> armo; hpot -> poti -> misc; scha -> char -> misc.
    const int32_t nAxe = ClassOf("hax");
    CHECK(CItems::ItemTypesCheckEquivalence(nAxe, ITEMTYPE_Axe) == 1u);
    CHECK(CItems::ItemTypesCheckEquivalence(nAxe, ITEMTYPE_MeleeWeapon) == 1u);
    CHECK(CItems::ItemTypesCheckEquivalence(nAxe, ITEMTYPE_Weapon) == 1u);
    CHECK(CItems::ItemTypesCheckEquivalence(nAxe, ITEMTYPE_AnyArmor) == 0u);
    CHECK(CItems::ItemTypesCheckEquivalence(nAxe, ITEMTYPE_Sword) == 0u);
    CHECK(CItems::ItemTypesCheckEquivalence(nAxe, (eD2ItemTypes)-1) == 0u);
    CHECK(CItems::ItemTypesCheckEquivalence((uint32_t)-1, ITEMTYPE_Weapon) == 0u);

    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_ThrowingKnife, ITEMTYPE_Knife) == 1u);
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_ThrowingKnife, ITEMTYPE_ThrownWeapon) != 0u);
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_Knife, ITEMTYPE_ThrowingKnife) == 0u);
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_Helm, ITEMTYPE_AnyArmor) != 0u);
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_Shield, ITEMTYPE_AnyShield) != 0u);
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_HealingPotion, ITEMTYPE_Miscellaneous) != 0u);
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_SmallCharm, ITEMTYPE_Charm) != 0u);
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_Axe, (eD2ItemTypes)100000) == 0u);
    CHECK(CItems::CheckItemTypeEquivalence((eD2ItemTypes)-2, ITEMTYPE_Axe) == 0u);

    D2UnitStrc * pKnife = NewItem("tkf");
    D2UnitStrc * pCharm = NewItem("cm1");
    CHECK(CItems::ITEMSIsA(pKnife, ITEMTYPE_ThrowingKnife) == 1u);
    CHECK(CItems::ITEMSIsA(pKnife, ITEMTYPE_Weapon) == 1u);
    CHECK(CItems::ITEMSIsA(pKnife, ITEMTYPE_Gold) == 0u);
    CHECK(CItems::ITEMSIsA(pCharm, ITEMTYPE_Charm) == 1u);
    CHECK(CItems::ITEMSIsA(pCharm, ITEMTYPE_SocketFiller) == 0u);
    CHECK(CItems::ITEMSIsA(pCharm, (eD2ItemTypes)-1) == 0u);
    CHECK(CItems::ITEMSIsA(nullptr, ITEMTYPE_Charm) == 0u);
    CHECK(CItems::IsSocketable(pCharm) == 0u);
    D2UnitStrc * pRune = NewItem("r01");
    D2UnitStrc * pJewel = NewItem("jew");
    CHECK(CItems::IsSocketable(pRune) == 1u);    // rune -> sock
    CHECK(CItems::IsSocketable(pJewel) == 1u);   // jewl -> sock

    // The result is the equivalence bit itself, 1 << (type & 31): misc is 52, bit 20.
    CHECK(CItems::CheckItemTypeEquivalence(ITEMTYPE_HealingPotion, ITEMTYPE_Miscellaneous) == (1u << 20));

    // GetLine covers the type table and nothing past it.
    CHECK(CItems::GetLine(ITEMTYPE_Axe) != nullptr);
    CHECK(CItems::GetLine(-1) == nullptr);
    CHECK(CItems::GetLine(100000) == nullptr);
    FreeItem(pJewel);
    FreeItem(pRune);
    FreeItem(pCharm);
    FreeItem(pKnife);
}

TEST_CASE("d2common: itemtypes.txt column getters by item and by type") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemtypes.txt rows: tkni throwable/reload/reequip/autostack 1, storepage misc;
    // bowq quiver bow, reload 1, autostack 1, storepage misc; bow shoots bowq, storepage weap;
    // hpot beltable 1, normal 1; ring magic 1, rare 1, varinvgfx 5, storepage misc; helm armo;
    // wand staffmods nec, class empty; h2h class ass; storepage.txt armo 0, weap 1, mag 2, misc 3.
    D2UnitStrc * pKnife = NewItem("tkf");
    CHECK(CItems::GetTxtItemTypesThrowable(pKnife) == 1);
    CHECK(CItems::GetTxtItemTypesReload(pKnife) == 1u);
    CHECK(CItems::GetTxtItemTypesReequip(pKnife) == 1u);
    CHECK(CItems::GetTxtItemTypesAutostack(pKnife) == 1u);
    CHECK(CItems::GetTxtItemTypesStorepage(pKnife) == 3);
    CHECK(CItems::ItemTypesCheckIfTypeIsThrowable(ITEMTYPE_ThrowingKnife) == 1);
    CHECK(CItems::ItemTypesCheckIfTypeIsThrowable(ITEMTYPE_Axe) == 0);
    CHECK(CItems::ItemTypesCheckIfTypeIsThrowable(-1) == 0);
    CHECK(CItems::IsAutostack(ITEMTYPE_ThrowingKnife) == 1);
    CHECK(CItems::IsAutostack(ITEMTYPE_Helm) == 0);
    CHECK(CItems::IsAutostack(-1) == 0);

    D2UnitStrc * pArrows = NewItem("aqv");
    D2UnitStrc * pBow = NewItem("sbw");
    CHECK(CItems::GetTxtItemTypesQuiver(pArrows) == ITEMTYPE_Bow);
    CHECK(CItems::IsQuiver(ITEMTYPE_BowQuiver) == ITEMTYPE_Bow);
    CHECK(CItems::IsQuiver(-1) == 0);
    CHECK(CItems::GetTxtItemTypesShoots(pBow) == ITEMTYPE_BowQuiver);
    CHECK(CItems::GetAmmoTypeFromItemType(ITEMTYPE_Bow) == ITEMTYPE_BowQuiver);
    CHECK(CItems::GetAmmoTypeFromItemType(100000) == 0);
    CHECK(CItems::GetTxtItemTypesStorepage(pBow) == 1);

    D2UnitStrc * pPotion = NewItem("hp1");
    CHECK(CItems::GetTxtItemTypesBeltable(pPotion) == 1);
    CHECK(CItems::GetTxtItemTypesNormal(pPotion) == 1u);
    CHECK(CItems::GetTxtItemTypesThrowable(pPotion) == 0);

    D2UnitStrc * pRing = NewItem("rin");
    CHECK(CItems::GetTxtItemTypesMagic(pRing) == 1u);
    CHECK(CItems::GetTxtItemTypesRare(pRing) == 1u);
    CHECK(CItems::GetTxtItemTypesNormal(pRing) == 0u);
    CHECK(CItems::GetTxtItemTypesVarinvgfx(pRing) == 5);
    CHECK(CItems::GetTxtItemTypesStorepage(pRing) == 3);
    // invgfx: the index is clamped to [0, varinvgfx - 1].
    CHECK(strcmp((const char *)CItems::GetTxtItemTypesInvgfx(pRing, 0), "invrin1") == 0);
    CHECK(strcmp((const char *)CItems::GetTxtItemTypesInvgfx(pRing, 1), "invrin2") == 0);
    CHECK(CItems::GetTxtItemTypesInvgfx(pRing, 99) == CItems::GetTxtItemTypesInvgfx(pRing, 4));
    CHECK(CItems::GetTxtItemTypesInvgfx(pRing, 99) != CItems::GetTxtItemTypesInvgfx(pRing, 3));

    D2UnitStrc * pCap = NewItem("cap");
    CHECK(CItems::GetTxtItemTypesStorepage(pCap) == 0);

    D2UnitStrc * pWand = NewItem("wnd");
    D2UnitStrc * pKatar = NewItem("ktr");
    CHECK(CItems::GetTxtItemTypesStaffmods(pWand) == 2);    // nec
    CHECK(CItems::ItemTypesCheckClass(pWand) == 0);
    CHECK(CItems::ItemTypesGetClass(pWand) == CLASS_COUNT);
    CHECK(CItems::ItemTypesCheckClass(pKatar) == 1);
    CHECK(CItems::ItemTypesGetClass(pKatar) == 6);          // ass
    CHECK(CItems::CheckIfHasClass(ClassOf("ktr")) == 1);
    CHECK(CItems::CheckIfHasClass(ClassOf("hax")) == 0);

    // A non-item gets each getter's fallback.
    D2UnitStrc * pMon = NewMonster();
    CHECK(CItems::GetTxtItemTypesThrowable(pMon) == 0);
    CHECK(CItems::GetTxtItemTypesBeltable(pMon) == 0);
    CHECK(CItems::GetTxtItemTypesShoots(pMon) == 0);
    CHECK(CItems::GetTxtItemTypesQuiver(pMon) == 0);
    CHECK(CItems::GetTxtItemTypesAutostack(pMon) == 0u);
    CHECK(CItems::GetTxtItemTypesReload(pMon) == 0u);
    CHECK(CItems::GetTxtItemTypesReequip(pMon) == 0u);
    CHECK(CItems::GetTxtItemTypesStorepage(pMon) == 0xff);
    CHECK(CItems::GetTxtItemTypesVarinvgfx(pMon) == 0);
    CHECK(CItems::GetTxtItemTypesInvgfx(pMon, 0) != nullptr);
    CHECK(((const char *)CItems::GetTxtItemTypesInvgfx(pMon, 0))[0] == '\0');
    CHECK(CItems::GetTxtItemTypesRare(pMon) == 0u);
    CHECK(CItems::GetTxtItemTypesMagic(pMon) == 0u);
    CHECK(CItems::GetTxtItemTypesNormal(pMon) == 1u);
    CHECK(CItems::GetTxtItemTypesStaffmods(pMon) == CLASS_COUNT);
    CHECK(CItems::ItemTypesCheckClass(pMon) == 0);
    CHECK(CItems::ItemTypesGetClass(pMon) == CLASS_COUNT);
    free(D2cTestUnitOf(pMon));

    FreeItem(pKatar);
    FreeItem(pWand);
    FreeItem(pCap);
    FreeItem(pRing);
    FreeItem(pPotion);
    FreeItem(pBow);
    FreeItem(pArrows);
    FreeItem(pKnife);
}

TEST_CASE("d2common: body locations of an item type and the swap slots a weapon fits") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemtypes.txt + bodylocs.txt: axe rarm/larm (4/5), helm head/head (1), ring rrin/lrin (6/7),
    // amul neck (2), char none, body 1 for all but char.
    D2UnitStrc * pAxe = NewItem("hax");
    D2UnitStrc * pCap = NewItem("cap");
    D2UnitStrc * pRing = NewItem("rin");
    D2UnitStrc * pCharm = NewItem("cm1");
    eD2BodyLoc n1 = 99;
    eD2BodyLoc n2 = 99;
    CItems::GetTxtItemTypesBodyLoc1andBodyLoc2(pAxe, &n1, &n2);
    CHECK(n1 == BODYLOC_R_ARM);
    CHECK(n2 == BODYLOC_L_ARM);
    CItems::GetTxtItemTypesBodyLoc1andBodyLoc2(pRing, &n1, &n2);
    CHECK(n1 == BODYLOC_R_RING);
    CHECK(n2 == BODYLOC_L_RING);
    D2UnitStrc * pMon = NewMonster();
    CItems::GetTxtItemTypesBodyLoc1andBodyLoc2(pMon, &n1, &n2);
    CHECK(n1 == BODYLOC_NONE);
    CHECK(n2 == BODYLOC_NONE);

    CHECK(CItems::CheckBodyLocationFit(pAxe, BODYLOC_R_ARM) == 1);
    CHECK(CItems::CheckBodyLocationFit(pAxe, BODYLOC_L_ARM) == 1);
    CHECK(CItems::CheckBodyLocationFit(pAxe, BODYLOC_SWAPPED_R_ARM) == 1);   // 11/12 take arm items
    CHECK(CItems::CheckBodyLocationFit(pAxe, BODYLOC_SWAPPED_L_ARM) == 1);
    CHECK(CItems::CheckBodyLocationFit(pAxe, BODYLOC_HEAD) == 0);
    CHECK(CItems::CheckBodyLocationFit(pCap, BODYLOC_HEAD) == 1);
    CHECK(CItems::CheckBodyLocationFit(pCap, BODYLOC_SWAPPED_R_ARM) == 0);
    CHECK(CItems::CheckBodyLocationFit(pRing, BODYLOC_L_RING) == 1);
    CHECK(CItems::CheckBodyLocationFit(pMon, BODYLOC_HEAD) == 0);
    CHECK(CItems::CheckBodyLocationFit(nullptr, BODYLOC_HEAD) == 0);

    CHECK(CItems::GetRequiredBodyType(pAxe) == 1u);
    CHECK(CItems::GetRequiredBodyType(pCap) == 1u);
    CHECK(CItems::GetRequiredBodyType(pCharm) == 0u);    // no body location
    CHECK(CItems::GetRequiredBodyType(pMon) == 0u);
    free(D2cTestUnitOf(pMon));
    FreeItem(pCharm);
    FreeItem(pRing);
    FreeItem(pCap);
    FreeItem(pAxe);
}

TEST_CASE("d2common: potions of one kind match across sizes and no other kind") {
    ENGINE_TEST_REQUIRE_DATA();
    // CheckIfBothItemsAreSameTypeOfPotions (001717ec): hp1..hp5, mp1..mp5, rvs/rvl.
    D2UnitStrc * pHp1 = NewItem("hp1");
    D2UnitStrc * pHp5 = NewItem("hp5");
    D2UnitStrc * pMp3 = NewItem("mp3");
    D2UnitStrc * pMp5 = NewItem("mp5");
    D2UnitStrc * pRvs = NewItem("rvs");
    D2UnitStrc * pRvl = NewItem("rvl");
    D2UnitStrc * pVps = NewItem("vps");
    D2UnitStrc * pVps2 = NewItem("vps");
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pHp1, pHp5) == 1);
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pMp5, pMp3) == 1);
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pRvs, pRvl) == 1);
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pHp1, pMp3) == 0);
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pMp5, pRvl) == 0);
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pHp5, pVps) == 0);
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pVps, pVps2) == 1);   // same class
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(pVps, nullptr) == 0);
    CHECK(CItems::CheckIfBothItemsAreSameTypeOfPotions(nullptr, pHp1) == 0);
    FreeItem(pVps2);
    FreeItem(pVps);
    FreeItem(pRvl);
    FreeItem(pRvs);
    FreeItem(pMp5);
    FreeItem(pMp3);
    FreeItem(pHp5);
    FreeItem(pHp1);
}

TEST_CASE("d2common: stackables are equal only with the same class, quality, damage and no sockets") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pA = NewItem("tkf");
    D2UnitStrc * pB = NewItem("tkf");
    ItemStat(pA, UNITSTAT_mindamage, 2);
    ItemStat(pB, UNITSTAT_mindamage, 2);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 1);

    ItemStat(pB, UNITSTAT_item_throw_maxdamage, 9);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 0);
    ItemStat(pA, UNITSTAT_item_throw_maxdamage, 9);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 1);

    ItemStat(pA, UNITSTAT_maxdamage, 5);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 0);
    ItemStat(pA, UNITSTAT_maxdamage, 0);

    Flag(pA, ITEMFLAG_ETHEREAL);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 0);
    Flag(pA, ITEMFLAG_ETHEREAL, false);

    CItems::SetItemDataFileIndex(pA, 3);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 0);
    CItems::SetItemDataFileIndex(pA, 0);

    // A magic stack is not a socket-capable quality (sQualityCanHaveSockets: <= 3 or > 9).
    CItems::SetItemQuality(pA, QUALITY_MAGIC);
    CItems::SetItemQuality(pB, QUALITY_MAGIC);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 0);
    CItems::SetItemQuality(pB, QUALITY_NORMAL);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 0);   // quality differs
    CItems::SetItemQuality(pA, QUALITY_NORMAL);

    ItemStat(pA, UNITSTAT_item_numsockets, 1);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 0);
    ItemStat(pA, UNITSTAT_item_numsockets, 0);
    CHECK(CItems::AreStackablesEqual(pA, pB) == 1);

    // Different classes, and a non-stackable pair of one class.
    D2UnitStrc * pJav = NewItem("jav");
    D2UnitStrc * pAxe1 = NewItem("hax");
    D2UnitStrc * pAxe2 = NewItem("hax");
    CHECK(CItems::AreStackablesEqual(pA, pJav) == 0);
    CHECK(CItems::AreStackablesEqual(pAxe1, pAxe2) == 0);
    FreeItem(pAxe2);
    FreeItem(pAxe1);
    FreeItem(pJav);
    FreeItem(pB);
    FreeItem(pA);
}

TEST_CASE("d2common: durability, repair and quantity checks of an item") {
    ENGINE_TEST_REQUIRE_DATA();
    // weapons.txt hax: durability 28; sbw: nodurability 1; itemtypes axe repair 1, ring repair 0.
    D2UnitStrc * pAxe = NewItem("hax");
    ItemStat(pAxe, UNITSTAT_maxdurability, 28);
    ItemStat(pAxe, UNITSTAT_durability, 10);
    CHECK(CItems::CheckIfItemHasDurability(pAxe) == 1u);
    ItemStat(pAxe, UNITSTAT_item_indesctructible, 1);
    CHECK(CItems::CheckIfItemHasDurability(pAxe) == 0u);
    ItemStat(pAxe, UNITSTAT_item_indesctructible, 0);
    ItemStat(pAxe, UNITSTAT_maxdurability, 0);
    CHECK(CItems::CheckIfItemHasDurability(pAxe) == 0u);
    ItemStat(pAxe, UNITSTAT_maxdurability, 28);

    // CanBeRepaired (0062e660): identified, not ethereal, repairable type, durability.
    CHECK(CItems::CanBeRepaired(pAxe) == 0u);
    Flag(pAxe, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::CanBeRepaired(pAxe) == 1u);
    Flag(pAxe, ITEMFLAG_ETHEREAL);
    CHECK(CItems::CanBeRepaired(pAxe) == 0u);
    Flag(pAxe, ITEMFLAG_ETHEREAL, false);

    D2UnitStrc * pBow = NewItem("sbw");
    Flag(pBow, ITEMFLAG_IDENTIFIED);
    ItemStat(pBow, UNITSTAT_maxdurability, 20);
    CHECK(CItems::CheckIfItemHasDurability(pBow) == 0u);
    CHECK(CItems::CanBeRepaired(pBow) == 0u);

    // A ring is not a repairable type, unless its charges need refilling.
    D2UnitStrc * pRing = NewItem("rin");
    Flag(pRing, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::CanBeRepaired(pRing) == 0u);

    // Throwing knives replenish: repairable while not ethereal.
    D2UnitStrc * pKnife = NewItem("tkf");
    Flag(pKnife, ITEMFLAG_IDENTIFIED);
    ItemStat(pKnife, UNITSTAT_quantity, 10);
    CHECK(CItems::CanBeRepaired(pKnife) == 1u);

    // CheckItemQuantity (00175a1c): a quantity, else a throwable flag (which zeroes the quantity).
    CHECK(CItems::CheckItemQuantity(pKnife) == 1);
    CHECK(CItems::CheckItemQuantity(nullptr) == 0);
    ItemStat(pKnife, UNITSTAT_quantity, 0);
    CHECK(CItems::CheckItemQuantity(pKnife) == 0);   // maxstack 75 > 0
    ItemStat(pKnife, UNITSTAT_item_throwable, 1);
    CHECK(CItems::CheckItemQuantity(pKnife) == 1);
    CHECK(SE::StatsGetCurrentStat(pKnife, UNITSTAT_quantity, 0) == 0);
    // An item with no max stack passes.
    CHECK(CItems::CheckItemQuantity(pAxe) == 1);

    FreeItem(pKnife);
    FreeItem(pRing);
    FreeItem(pBow);
    FreeItem(pAxe);
}

TEST_CASE("d2common: socket counts are capped by item level, size and quality") {
    ENGINE_TEST_REQUIRE_DATA();
    // itemtypes.txt axe: maxsock1 4, maxsock25 5, maxsock40 6. weapons.txt gix (Giant Axe): 2x3,
    // gemsockets 6; hax: 1x3, gemsockets 2. GetMaxSockCount (00174179) takes maxsock1 up to item
    // level 25, maxsock25 up to 40, maxsock40 above.
    D2UnitStrc * pAxe = NewItem("gix");
    const int aLevel[5] = {1, 25, 26, 40, 41};
    const int aMax[5] = {4, 4, 5, 5, 6};
    for (int i = 0; i < (int)_countof(aLevel); ++i) {
        CItems::SetItemDataItemLevel(pAxe, aLevel[i]);
        CAPTURE(aLevel[i]);
        CHECK(CItems::GetMaxSockCount(pAxe) == aMax[i]);
    }
    D2UnitStrc * pHandAxe = NewItem("hax");
    CItems::SetItemDataItemLevel(pHandAxe, 50);
    CHECK(CItems::GetMaxSockCount(pHandAxe) == 2);   // its own gemsockets is lower

    // SetSocketCount (001743fc) clamps to [1, min(6, area, max sockets)] and marks the item.
    CItems::SetItemDataItemLevel(pAxe, 41);
    CItems::SetSocketCount(pAxe, 9);
    CHECK(CItems::GetSocketsCount(pAxe) == 6);
    CHECK(CItems::CheckItemFlag(pAxe, ITEMFLAG_SOCKETED, 0, nullptr) != 0);
    CItems::SetSocketCount(pAxe, 0);
    CHECK(CItems::GetSocketsCount(pAxe) == 1);
    CItems::SetSocketCount(pHandAxe, 5);
    CHECK(CItems::GetSocketsCount(pHandAxe) == 2);

    // RollSocketCount (001742ac): the asked count clamped by quality (magic 4, rare 2, crafted 3,
    // set/unique 1 unless the item already carries item_numsockets).
    struct {
        eD2ItemQuality eQuality;
        int nAsk;
        int nExpect;
    } aRolls[] = {
        {QUALITY_NORMAL, 5, 5}, {QUALITY_NORMAL, 0, 1}, {QUALITY_SUPERIOR, 9, 6},
        {QUALITY_MAGIC, 6, 4},  {QUALITY_RARE, 6, 2},   {QUALITY_CRAFTED, 6, 3},
        {QUALITY_TAMPERED, 6, 3}, {QUALITY_UNIQUE, 6, 1}, {QUALITY_SET, 4, 1},
    };
    for (const auto & r : aRolls) {
        D2UnitStrc * p = NewItem("gix", r.eQuality);
        CItems::SetItemDataItemLevel(p, 41);
        CAPTURE((int)r.eQuality);
        CAPTURE(r.nAsk);
        CItems::RollSocketCount(p, r.nAsk);
        CHECK(CItems::GetSocketsCount(p) == r.nExpect);
        CHECK(CItems::CheckItemFlag(p, ITEMFLAG_SOCKETED, 0, nullptr) != 0);
        FreeItem(p);
    }
    // A unique that already has a socket stat keeps that count.
    D2UnitStrc * pUnique = NewItem("gix", QUALITY_UNIQUE);
    CItems::SetItemDataItemLevel(pUnique, 41);
    ItemStat(pUnique, UNITSTAT_item_numsockets, 3);
    CItems::RollSocketCount(pUnique, 6);
    CHECK(CItems::GetSocketsCount(pUnique) == 3);
    FreeItem(pUnique);

    // A non-item is left alone.
    D2UnitStrc * pMon = NewMonster();
    CItems::RollSocketCount(pMon, 3);
    CItems::SetSocketCount(pMon, 3);
    CHECK(pMon->pStatsEx == nullptr);
    CHECK(CItems::GetMaxSockCount(pMon) == 0);
    free(D2cTestUnitOf(pMon));
    FreeItem(pHandAxe);
    FreeItem(pAxe);
}

TEST_CASE("d2common: an item can take sockets only while it has none and its type allows them") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pAxe = NewItem("gix");
    CItems::SetItemDataItemLevel(pAxe, 30);
    CHECK(CItems::CheckIfItemCanHaveSockets(pAxe) == 1);
    Flag(pAxe, ITEMFLAG_BROKEN);
    CHECK(CItems::CheckIfItemCanHaveSockets(pAxe) == 0);
    Flag(pAxe, ITEMFLAG_BROKEN, false);
    Flag(pAxe, ITEMFLAG_MONSTER);
    CHECK(CItems::CheckIfItemCanHaveSockets(pAxe) == 0);
    Flag(pAxe, ITEMFLAG_MONSTER, false);
    CItems::SetSocketCount(pAxe, 2);
    CHECK(CItems::CheckIfItemCanHaveSockets(pAxe) == 0);   // now socketed

    // A ring's type allows no sockets (itemtypes.txt ring maxsock 0), gold never.
    D2UnitStrc * pRing = NewItem("rin");
    D2UnitStrc * pGold = NewItem("gld");
    CHECK(CItems::CheckIfItemCanHaveSockets(pRing) == 0);
    CHECK(CItems::CheckIfItemCanHaveSockets(pGold) == 0);
    FreeItem(pGold);
    FreeItem(pRing);
    FreeItem(pAxe);
}

TEST_CASE("d2common: imbue, naming and upgrade eligibility of an item") {
    ENGINE_TEST_REQUIRE_DATA();
    // IsValidImbumeItem (0017533c): bitfield1 & 1 (hax 3, hp1 0), not a non-ethereal throwable,
    // no quest item but Wirt's Leg, no sockets, quality normal, superior or low.
    D2UnitStrc * pAxe = NewItem("hax");
    CHECK(CItems::IsValidImbumeItem(pAxe) == 1);
    const eD2ItemQuality aNo[6] = {QUALITY_MAGIC, QUALITY_SET, QUALITY_RARE, QUALITY_UNIQUE, QUALITY_CRAFTED, QUALITY_TAMPERED};
    for (int i = 0; i < (int)_countof(aNo); ++i) {
        CItems::SetItemQuality(pAxe, aNo[i]);
        CAPTURE((int)aNo[i]);
        CHECK(CItems::IsValidImbumeItem(pAxe) == 0);
    }
    CItems::SetItemQuality(pAxe, QUALITY_SUPERIOR);
    CHECK(CItems::IsValidImbumeItem(pAxe) == 1);
    CItems::SetItemQuality(pAxe, QUALITY_LOW);
    CHECK(CItems::IsValidImbumeItem(pAxe) == 1);
    CItems::SetItemQuality(pAxe, QUALITY_NORMAL);
    Flag(pAxe, ITEMFLAG_SOCKETED);
    CHECK(CItems::IsValidImbumeItem(pAxe) == 0);
    Flag(pAxe, ITEMFLAG_SOCKETED, false);
    Flag(pAxe, ITEMFLAG_MONSTER);
    CHECK(CItems::IsValidImbumeItem(pAxe) == 0);
    Flag(pAxe, ITEMFLAG_MONSTER, false);

    D2UnitStrc * pKnife = NewItem("tkf");
    D2UnitStrc * pPotion = NewItem("hp1");
    D2UnitStrc * pLeg = NewItem("leg");
    D2UnitStrc * pGold = NewItem("gld");
    CHECK(CItems::IsValidImbumeItem(pKnife) == 0);
    CHECK(CItems::IsValidImbumeItem(pPotion) == 0);
    CHECK(CItems::IsValidImbumeItem(pLeg) == 1);     // quest 1, but the code is leg
    CHECK(CItems::IsValidImbumeItem(pGold) == 0);

    // CheckIfItemCanBeNamed (00175463): not gold, ear, quiver, broken, already named or compact
    // saved, and items.txt Nameable (hax 1, hdm 0, hp1 compactsave 1).
    CHECK(CItems::CheckIfItemCanBeNamed(pAxe) == 1);
    Flag(pAxe, ITEMFLAG_PLAYERNAME);
    CHECK(CItems::CheckIfItemCanBeNamed(pAxe) == 0);
    Flag(pAxe, ITEMFLAG_PLAYERNAME, false);
    Flag(pAxe, ITEMFLAG_BROKEN);
    CHECK(CItems::CheckIfItemCanBeNamed(pAxe) == 0);
    Flag(pAxe, ITEMFLAG_BROKEN, false);
    D2UnitStrc * pMalus = NewItem("hdm");
    D2UnitStrc * pArrows = NewItem("aqv");
    D2UnitStrc * pEar = NewItem("ear");
    CHECK(CItems::CheckIfItemCanBeNamed(pMalus) == 0);
    CHECK(CItems::CheckIfItemCanBeNamed(pArrows) == 0);
    CHECK(CItems::CheckIfItemCanBeNamed(pEar) == 0);
    CHECK(CItems::CheckIfItemCanBeNamed(pPotion) == 0);
    CHECK(CItems::CheckIfItemCanBeNamed(pGold) == 0);

    // CheckIfUpgradeable (00170da0): a weapon or armor whose ubercode or ultracode is itself.
    // weapons.txt hax ubercode 9ha, ultracode 7ha; 9ha's ubercode is 9ha, 7ha's ultracode 7ha.
    CHECK(CItems::CheckIfUpgradeable(ClassOf("hax")) == 0u);
    CHECK(CItems::CheckIfUpgradeable(ClassOf("9ha")) == 1u);
    CHECK(CItems::CheckIfUpgradeable(ClassOf("7ha")) == 1u);
    CHECK(CItems::CheckIfUpgradeable(ClassOf("xap")) == 1u);   // armor.txt xap ubercode xap
    CHECK(CItems::CheckIfUpgradeable(ClassOf("rin")) == 0u);
    CHECK(CItems::CheckAndGetClass(pAxe) == 0u);
    D2UnitStrc * pHatchet = NewItem("9ha");
    CHECK(CItems::CheckAndGetClass(pHatchet) == 1u);
    FreeItem(pHatchet);

    FreeItem(pEar);
    FreeItem(pArrows);
    FreeItem(pMalus);
    FreeItem(pGold);
    FreeItem(pLeg);
    FreeItem(pPotion);
    FreeItem(pKnife);
    FreeItem(pAxe);
}
