// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item save format (Items/Items.cpp): SerializeItem writes an item, ExtractItemDetails
// and LoadFromSaveData read it back into a fresh item, and writing that one again must give the
// same bytes. Covers the complex form (every quality, runewords, personalized and realm items, set
// bonus lists, the paired and skill stats), the compact form (ears, gold, quest items), items on
// the ground, crude items, socketed children and hand-made streams of older save versions. Items
// are units built here with D2Common's own CreateDataItem; no game is used.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2BitBufferStrc.h"
#include "Source/D2Common/D2MagicAffixTxt.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/Fog/BitBuffer.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace ItemTbls = D2Common::DATATBLS::ItemTbls;

namespace {

// The save version 1.14d writes and reads (D2Game's ITEMSCreateEx passes 0x60).
const uint32_t kVersion = 0x60;
// SerializeItem's pStatListEx: any non-null value means "save form" (the 0x4d4a header, the seed).
D2StatListExStrc * const kSaveForm = reinterpret_cast<D2StatListExStrc *>(static_cast<uintptr_t>(1));

uint32_t Code(const char * sz) {
    uint32_t n = 0x20202020;
    for (int i = 0; i < 4 && sz[i]; ++i) {
        n &= ~(0xffu << (8 * i));
        n |= (uint32_t)(uint8_t)sz[i] << (8 * i);
    }
    return n;
}

int32_t ClassOf(const char * sz) {
    return ItemTbls::ItemsConvertItemCodeToItemClassId(Code(sz));
}

const D2ItemsTxt * Txt(const char * sz) {
    return ItemTbls::ItemsGetLine((uint32_t)ClassOf(sz));
}

D2DataTableTxtStrc * Tables() {
    return CItems::sgptDataTable;
}

// An item with item data and a root stat list, as every game item has.
D2UnitStrc * NewItemOfClass(int32_t nClass, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    REQUIRE(nClass >= 0);
    D2cTestUnit * t = D2cMakeUnit(UNIT_ITEM, nClass, 1);
    CItems::CreateDataItem(nullptr, &t->u);
    CItems::SetItemQuality(&t->u, eQuality);
    SE::AllocStatListEx(&t->u, 0, nullptr, nullptr);
    return &t->u;
}

D2UnitStrc * NewItem(const char * szCode, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    return NewItemOfClass(ClassOf(szCode), eQuality);
}

void FreeItem(D2UnitStrc * pItem) {
    if (pItem->pInventory) {
        Inv::FreeInventory(pItem->pInventory);
        pItem->pInventory = nullptr;
    }
    SE::FreeStatListMemory(pItem);
    CItems::Free(nullptr, pItem);
    free(D2cTestUnitOf(pItem));
}

void Flag(D2UnitStrc * pItem, eD2ItemFlag eFlag, bool bSet = true) {
    CItems::EditItemDataItemFlag(pItem, eFlag, bSet ? TRUE : FALSE);
}

int Base(D2UnitStrc * pItem, eD2UnitStat eStat, uint16_t nLayer = 0) {
    return SE::GetUnitStat(pItem, eStat, nLayer);
}

// The item's list of a state (STATE_none: its affix list), made as DeserializeFromBitBuffer makes it.
D2StatListExStrc * List(D2UnitStrc * pItem, eD2States eState = STATE_none, uint32_t nFlags = 0x40) {
    D2StatListExStrc * p = SE::GetStatListByStateOrFlagsIfNotExists(pItem, eState, nFlags & ~0x2000u);
    if (p && eState != STATE_none) {
        return p;
    }
    if (p && eState == STATE_none) {
        return p;
    }
    p = (D2StatListExStrc *)SE::AllocStatList(nullptr, (int32_t)nFlags, 0, UNIT_ITEM, 1);
    SE::AttachStatListToUnit(pItem, p, 1);
    SE::SetState(p, eState);
    return p;
}

void Mod(D2UnitStrc * pItem, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    SE::SetStatValue(List(pItem), eStat, nValue, nLayer);
}

int ModOf(D2UnitStrc * pItem, eD2UnitStat eStat, uint16_t nLayer = 0, eD2States eState = STATE_none,
          uint32_t nFlags = 0x40) {
    D2StatListExStrc * p = eState == STATE_none ? SE::GetStatListByStateOrFlagsIfNotExists(pItem, eState, nFlags)
                                                : SE::GetStatList(pItem, eState, nFlags);
    return p ? SE::GetBaseStatValue(p, eStat, nLayer) : -12345;
}

// A save buffer and what SerializeItem wrote into it.
struct Blob {
    uint8_t a[0x400];
    int32_t n;
    Blob() : n(0) {
        memset(a, 0, sizeof(a));
    }
};

void Save(D2UnitStrc * pItem, Blob & b, BOOL bAllItems = FALSE, BOOL bCrude = FALSE) {
    memset(b.a, 0, sizeof(b.a));
    b.n = CItems::SerializeItem(pItem, b.a, sizeof(b.a), kSaveForm, bAllItems, bCrude);
    REQUIRE(b.n > 0);
}

// Reads one item back the way D2Game's ITEMSCreateEx does: its details first (for the class), then
// the item into a new unit of that class. *pnBytes gets what LoadFromSaveData consumed.
D2UnitStrc * Load(uint8_t * pBytes, int32_t nSize, int32_t * pnBytes = nullptr, uint32_t * pnSockets = nullptr,
                  uint32_t nVersion = kVersion) {
    D2UnitDataItemDetailsStrc tDetails;
    memset(&tDetails, 0, sizeof(tDetails));
    REQUIRE(CItems::ITEMSReadInfoFromStreamVersioned(pBytes, (size_t)nSize, TRUE, &tDetails, (int32_t)nVersion) == 1);
    const int32_t nClass = (int32_t)tDetails.classId;
    D2UnitStrc * pItem = NewItemOfClass(nClass);
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)tDetails.nAnimMode;
    int nError = -1;
    const int32_t n = CItems::LoadFromSaveData(pItem, pBytes, (size_t)nSize, 1, pnSockets, nVersion, &nError);
    CHECK(nError == 0);
    if (pnBytes) {
        *pnBytes = n;
    }
    return pItem;
}

// Writes pItem, reads it back, writes the copy: both writes must be the same bytes, and the read
// consumes all of them. Returns the copy (free it).
D2UnitStrc * RoundTrip(D2UnitStrc * pItem, Blob & b) {
    Save(pItem, b);
    int32_t nRead = 0;
    D2UnitStrc * pCopy = Load(b.a, b.n, &nRead);
    CHECK(nRead == b.n);
    Blob b2;
    Save(pCopy, b2);
    CHECK(b2.n == b.n);
    CHECK(memcmp(b.a, b2.a, sizeof(b.a)) == 0);
    return pCopy;
}

// The first items.txt row matching a predicate, or -1.
template <typename F>
int32_t FindItem(F f) {
    for (uint32_t i = 0;; ++i) {
        const D2ItemsTxt * p = ItemTbls::ItemsGetLine(i);
        if (!p) {
            return -1;
        }
        if (f(*p)) {
            return (int32_t)i;
        }
    }
}

// A bit writer for hand-made streams.
struct Writer {
    uint8_t a[0x100];
    D2BitBufferStrc t;
    Writer() {
        memset(a, 0, sizeof(a));
        Fog::BitBuffer::InitBitBuffer(&t, a, (uint32_t)sizeof(a));
    }
    void Put(uint32_t nValue, int nBits) {
        Fog::BitBuffer::WriteValueToBitBuffer(&t, (int32_t)nValue, nBits);
    }
    int32_t Size() {
        return Fog::BitBuffer::GetNextPositon(&t);
    }
};


const D2ItemStatCostTxt * StatCost(eD2UnitStat eStat) {
    const D2ItemStatCostTxt * p = D2Common::DATATBLS::ItemStats::ItemStatCostGetLine(eStat);
    REQUIRE(p != nullptr);
    return p;
}

// The header of a hand-made save stream: magic, flags, then the item fields up to the quality, for
// a stored item of this code (no sockets, seed 0x1234, no variant graphic).
void OldHeader(Writer & w, uint32_t nFlags, const char * szCode, uint32_t nLevel, uint32_t nQuality) {
    w.Put(0x4d4a, 16);
    w.Put(nFlags, 32);
    w.Put(1, 10);         // item version
    w.Put(0, 3);          // stored
    w.Put(0, 4);          // body location
    w.Put(0, 4);          // x
    w.Put(0, 4);          // y
    w.Put(1, 3);          // page + 1
    w.Put(Code(szCode), 32);
    w.Put(0, 3);          // socketed items
    w.Put(0x1234, 32);    // seed
    w.Put(nLevel, 7);
    w.Put(nQuality, 4);
    w.Put(0, 1);          // no variant graphic
}

// One stat in the pre-1.10 layout (index 1 of the save columns).
void OldStat(Writer & w, eD2UnitStat eStat, int32_t nValue) {
    const D2ItemStatCostTxt * p = StatCost(eStat);
    w.Put((uint32_t)(nValue + p->saveAdd[1]), p->saveBits[1]);
}


// One stat the way sDeserializeSingleStat (0017b1c1) reads it before 1.10: its param width is
// saveAdd[nStatIndex + 2], for index 1 the dword at 0x28 after Save Param Bits (unused_28), then
// nBits of value + nAdd.
void OldSingle(Writer & w, eD2UnitStat eStat, int32_t nValue, int nBits, int32_t nAdd) {
    const D2ItemStatCostTxt * p = StatCost(eStat);
    w.Put(eStat, 9);
    if (p->unused_28 > 0) {
        w.Put(0, p->unused_28);
    }
    w.Put((uint32_t)(nValue + nAdd), nBits);
}

}  // namespace

TEST_CASE("d2common: a magic weapon with paired damage and skill stats survives a save and load") {
    ENGINE_TEST_REQUIRE_DATA();
    // weapons.txt hax: type axe (a weapon), mindam 3, maxdam 6, no 2-hand or missile damage.
    D2UnitStrc * pAxe = NewItem("hax", QUALITY_MAGIC);
    Flag(pAxe, ITEMFLAG_IDENTIFIED);
    CItems::SetItemDataItemVersion(pAxe, 101);
    CItems::SetItemDataItemLevel(pAxe, 30);
    pAxe->nInitSeed = 0x01234567;
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nPrefixOffset = (int)(pAffixes->pPrefixStart - pAffixes->pTable);
    CItems::SetMagixPrefix(pAxe, (int16_t)(nPrefixOffset + 5), 0);
    CItems::SetMagicSuffix(pAxe, 7, 0);
    SE::SetUnitStat(pAxe, UNITSTAT_maxdurability, 28, 0);
    SE::SetUnitStat(pAxe, UNITSTAT_durability, 20, 0);
    Mod(pAxe, UNITSTAT_strength, 5);
    Mod(pAxe, UNITSTAT_vitality, 4);
    Mod(pAxe, UNITSTAT_energy, 3);
    Mod(pAxe, UNITSTAT_item_maxdamage_percent, 40);
    Mod(pAxe, UNITSTAT_item_mindamage_percent, 40);
    Mod(pAxe, UNITSTAT_firemindam, 2);
    Mod(pAxe, UNITSTAT_firemaxdam, 9);
    Mod(pAxe, UNITSTAT_magicmindam, 1);
    Mod(pAxe, UNITSTAT_magicmaxdam, 4);
    Mod(pAxe, UNITSTAT_coldmindam, 3);
    Mod(pAxe, UNITSTAT_coldmaxdam, 7);
    Mod(pAxe, UNITSTAT_coldlength, 50);
    Mod(pAxe, UNITSTAT_poisonmindam, 64);
    Mod(pAxe, UNITSTAT_poisonmaxdam, 128);
    Mod(pAxe, UNITSTAT_poisonlength, 75);
    Mod(pAxe, UNITSTAT_item_freeze, 2);
    Mod(pAxe, UNITSTAT_item_addclassskills, 1, 4);              // +1 to Barbarian skills
    Mod(pAxe, UNITSTAT_item_addexperience, 5);
    Mod(pAxe, UNITSTAT_item_healafterkill, 3);
    Mod(pAxe, UNITSTAT_item_reducedprices, 10);
    Mod(pAxe, UNITSTAT_attack_vs_montype, 20, 7);
    Mod(pAxe, UNITSTAT_damage_vs_montype, 25, 7);
    Mod(pAxe, UNITSTAT_item_addskill_tab, 2, 33);
    Mod(pAxe, UNITSTAT_item_elemskill, 1, 1);
    Mod(pAxe, UNITSTAT_item_singleskill, 2, 36);                // +2 Fire Bolt (skills.txt 36)
    Mod(pAxe, UNITSTAT_item_skillonattack, 5, (uint16_t)((36 << 6) | 3));
    Mod(pAxe, UNITSTAT_item_skillonhit, 10, (uint16_t)((44 << 6) | 2));
    Mod(pAxe, UNITSTAT_item_skillongethit, 15, (uint16_t)((48 << 6) | 4));
    Mod(pAxe, UNITSTAT_item_charged_skill, (20 << 8) | 13, (uint16_t)((54 << 6) | 6));
    Mod(pAxe, UNITSTAT_hpregen, 3);
    Mod(pAxe, UNITSTAT_item_goldbonus, 25);

    Blob b;
    D2UnitStrc * pCopy = RoundTrip(pAxe, b);
    CHECK(CItems::GetItemQuality(pCopy) == QUALITY_MAGIC);
    CHECK(CItems::GetItemDataItemLevel(pCopy) == 30);
    CHECK(CItems::GetItemDataItemVersion(pCopy) == 101);
    CHECK(pCopy->nInitSeed == 0x01234567u);
    CHECK(CItems::GetMagicPrefix(pCopy, 0) == nPrefixOffset + 5);   // stored without the offset
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 7);
    CHECK(Base(pCopy, UNITSTAT_maxdurability) == 28);
    CHECK(Base(pCopy, UNITSTAT_durability) == 20);
    // The weapon's base damage and speed come from its weapons.txt row, not the stream.
    const D2ItemsTxt * pTxt = Txt("hax");
    CHECK(Base(pCopy, UNITSTAT_mindamage) == pTxt->nMinDam);
    CHECK(Base(pCopy, UNITSTAT_maxdamage) == pTxt->nMaxDam);
    CHECK(Base(pCopy, UNITSTAT_attackrate) == -(int)pTxt->dwSpeed);
    CHECK(ModOf(pCopy, UNITSTAT_strength) == 5);
    CHECK(ModOf(pCopy, UNITSTAT_vitality) == 4);
    CHECK(ModOf(pCopy, UNITSTAT_energy) == 3);
    CHECK(ModOf(pCopy, UNITSTAT_item_maxdamage_percent) == 40);
    CHECK(ModOf(pCopy, UNITSTAT_item_mindamage_percent) == 40);
    CHECK(ModOf(pCopy, UNITSTAT_firemaxdam) == 9);
    CHECK(ModOf(pCopy, UNITSTAT_magicmaxdam) == 4);
    CHECK(ModOf(pCopy, UNITSTAT_coldlength) == 50);
    CHECK(ModOf(pCopy, UNITSTAT_poisonmaxdam) == 128);
    CHECK(ModOf(pCopy, UNITSTAT_poisonlength) == 75);
    CHECK(ModOf(pCopy, UNITSTAT_poison_count) == 1);   // the reader counts the poison mod
    CHECK(ModOf(pCopy, UNITSTAT_item_addclassskills, 4) == 1);
    CHECK(ModOf(pCopy, UNITSTAT_attack_vs_montype, 7) == 20);
    CHECK(ModOf(pCopy, UNITSTAT_item_singleskill, 36) == 2);
    CHECK(ModOf(pCopy, UNITSTAT_item_skillonhit, (uint16_t)((44 << 6) | 2)) == 10);
    CHECK(ModOf(pCopy, UNITSTAT_item_charged_skill, (uint16_t)((54 << 6) | 6)) == ((20 << 8) | 13));
    CHECK(ModOf(pCopy, UNITSTAT_item_goldbonus) == 25);
    FreeItem(pCopy);
    FreeItem(pAxe);
}

TEST_CASE("d2common: a personalized rare shield keeps its names, affixes, realm data and armor") {
    ENGINE_TEST_REQUIRE_DATA();
    // armor.txt buc (Buckler): type shie, an armor; its block and speed columns are set on load.
    D2UnitStrc * pShield = NewItem("buc", QUALITY_RARE);
    Flag(pShield, ITEMFLAG_IDENTIFIED);
    Flag(pShield, ITEMFLAG_PLAYERNAME);
    char szName[] = "Gheed";
    CItems::SetPlayerName(pShield, szName);
    CItems::SetUnknown1(pShield, 0x11223344, 0x55667788);
    CItems::SetRarePrefix(pShield, 12);
    CItems::SetRareSuffix(pShield, 34);
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nPrefixOffset = (int)(pAffixes->pPrefixStart - pAffixes->pTable);
    CItems::SetMagixPrefix(pShield, (int16_t)(nPrefixOffset + 3), 0);
    CItems::SetMagicSuffix(pShield, 9, 0);
    CItems::SetMagicSuffix(pShield, 11, 2);     // slot 1 empty, slot 2 a suffix only
    SE::SetUnitStat(pShield, UNITSTAT_armorclass, 5, 0);
    SE::SetUnitStat(pShield, UNITSTAT_maxdurability, 12, 0);
    SE::SetUnitStat(pShield, UNITSTAT_durability, 12, 0);
    Mod(pShield, UNITSTAT_fireresist, 15);

    Blob b;
    D2UnitStrc * pCopy = RoundTrip(pShield, b);
    CHECK(CItems::GetItemQuality(pCopy) == QUALITY_RARE);
    CHECK(CItems::GetRarePrefix(pCopy) == 12);
    CHECK(CItems::GetRareSuffix(pCopy) == 34);
    CHECK(CItems::GetMagicPrefix(pCopy, 0) == nPrefixOffset + 3);
    CHECK(CItems::GetMagicPrefix(pCopy, 1) == 0);
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 9);
    CHECK(CItems::GetMagicSuffix(pCopy, 1) == 0);
    CHECK(CItems::GetMagicSuffix(pCopy, 2) == 11);
    REQUIRE(CItems::GetItemDataPlayerName(pCopy) != nullptr);
    CHECK(strcmp(CItems::GetItemDataPlayerName(pCopy), "Gheed") == 0);
    int n0 = 0;
    int n1 = 0;
    CItems::GetUnknown1(pCopy, &n0, &n1);
    CHECK(n0 == 0x11223344);
    CHECK(n1 == 0x55667788);
    const D2ItemsTxt * pTxt = Txt("buc");
    CHECK(Base(pCopy, UNITSTAT_armorclass) == 5);
    CHECK(Base(pCopy, UNITSTAT_toblock) == pTxt->bBlock);
    CHECK(Base(pCopy, UNITSTAT_velocitypercent) == -(int)pTxt->dwSpeed);
    CHECK(Base(pCopy, UNITSTAT_maxdurability) == 12);
    CHECK(ModOf(pCopy, UNITSTAT_fireresist) == 15);
    FreeItem(pCopy);

    // Crafted takes the rare layout; tampered only the two name ids.
    CItems::SetItemQuality(pShield, QUALITY_CRAFTED);
    pCopy = RoundTrip(pShield, b);
    CHECK(CItems::GetItemQuality(pCopy) == QUALITY_CRAFTED);
    CHECK(CItems::GetMagicSuffix(pCopy, 2) == 11);
    FreeItem(pCopy);
    CItems::SetItemQuality(pShield, QUALITY_TAMPERED);
    pCopy = RoundTrip(pShield, b);
    CHECK(CItems::GetItemQuality(pCopy) == QUALITY_TAMPERED);
    CHECK(CItems::GetRarePrefix(pCopy) == 12);
    CHECK(CItems::GetRareSuffix(pCopy) == 34);
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 0);
    FreeItem(pCopy);
    FreeItem(pShield);
}

TEST_CASE("d2common: unique, set, superior and low quality items keep their file index") {
    ENGINE_TEST_REQUIRE_DATA();
    Blob b;
    // A unique: the 12-bit uniqueitems.txt row.
    D2UnitStrc * pUnique = NewItem("hax", QUALITY_UNIQUE);
    Flag(pUnique, ITEMFLAG_IDENTIFIED);
    CItems::SetItemDataFileIndex(pUnique, 3);
    D2UnitStrc * pCopy = RoundTrip(pUnique, b);
    CHECK(CItems::GetItemQuality(pCopy) == QUALITY_UNIQUE);
    CHECK(CItems::GetItemDataFileIndex(pCopy) == 3);
    FreeItem(pCopy);
    FreeItem(pUnique);

    // A set item with two of its five set-bonus lists (inactive lists of states itemset1..5): a
    // 5-bit mask, then one stat list per set bit.
    const D2SetItemsTxt * pSetItem = Tables()->pTxtSetItems;
    D2UnitStrc * pSet = NewItemOfClass(ItemTbls::ItemsConvertItemCodeToItemClassId(pSetItem->dwItemCode), QUALITY_SET);
    Flag(pSet, ITEMFLAG_IDENTIFIED);
    CItems::SetItemDataFileIndex(pSet, 0);
    D2StatListExStrc * pBonus1 = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0x2040, 0, UNIT_ITEM, 1);
    SE::AttachStatListToUnit(pSet, pBonus1, 1);
    SE::SetState(pBonus1, STATE_itemset1);
    SE::SetStatValue(pBonus1, UNITSTAT_strength, 7, 0);
    D2StatListExStrc * pBonus3 = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0x2040, 0, UNIT_ITEM, 1);
    SE::AttachStatListToUnit(pSet, pBonus3, 1);
    SE::SetState(pBonus3, STATE_itemset3);
    SE::SetStatValue(pBonus3, UNITSTAT_dexterity, 9, 0);
    Mod(pSet, UNITSTAT_energy, 2);
    pCopy = RoundTrip(pSet, b);
    CHECK(CItems::GetItemQuality(pCopy) == QUALITY_SET);
    CHECK(CItems::GetItemDataFileIndex(pCopy) == 0);
    CHECK(ModOf(pCopy, UNITSTAT_energy) == 2);
    CHECK(ModOf(pCopy, UNITSTAT_strength, 0, STATE_itemset1, 0x2040) == 7);
    CHECK(ModOf(pCopy, UNITSTAT_dexterity, 0, STATE_itemset3, 0x2040) == 9);
    CHECK(SE::GetStatList(pCopy, STATE_itemset2, 0x2040) == nullptr);
    FreeItem(pCopy);
    FreeItem(pSet);

    // Superior and low quality: a 3-bit file index (the qualityitems / lowqualityitems row).
    D2UnitStrc * pSup = NewItem("hax", QUALITY_SUPERIOR);
    CItems::SetItemDataFileIndex(pSup, 5);
    pCopy = RoundTrip(pSup, b);
    CHECK(CItems::GetItemDataFileIndex(pCopy) == 5);
    FreeItem(pCopy);
    FreeItem(pSup);
}

TEST_CASE("d2common: loading a low quality or ethereal weapon scales its base damage") {
    ENGINE_TEST_REQUIRE_DATA();
    // DeserializeFromBitBuffer (001768b4): low quality is 3/4 of the weapons.txt damage (at least
    // 1 min, 2 max); ethereal is 3/2 of it. weapons.txt 2hs (Two-Handed Sword) has one- and
    // two-handed damage; jav (Javelin) has missile damage.
    Blob b;
    const D2ItemsTxt * p2hs = Txt("2hs");
    D2UnitStrc * pLow = NewItem("2hs", QUALITY_LOW);
    D2UnitStrc * pCopy = RoundTrip(pLow, b);
    CHECK(Base(pCopy, UNITSTAT_mindamage) == (p2hs->nMinDam * 3 / 4 < 1 ? 1 : p2hs->nMinDam * 3 / 4));
    CHECK(Base(pCopy, UNITSTAT_maxdamage) == (p2hs->nMaxDam * 3 / 4 < 2 ? 2 : p2hs->nMaxDam * 3 / 4));
    CHECK(Base(pCopy, UNITSTAT_secondary_mindamage) == p2hs->n2HandMinDam * 3 / 4);
    CHECK(Base(pCopy, UNITSTAT_secondary_maxdamage) == p2hs->n2HandMaxDam * 3 / 4);
    FreeItem(pCopy);

    // An enhanced-damage mod restores the weapons.txt damage before the percent applies.
    Flag(pLow, ITEMFLAG_IDENTIFIED);
    Mod(pLow, UNITSTAT_item_maxdamage_percent, 30);
    Mod(pLow, UNITSTAT_item_mindamage_percent, 30);
    pCopy = RoundTrip(pLow, b);
    CHECK(Base(pCopy, UNITSTAT_mindamage) == p2hs->nMinDam);
    CHECK(Base(pCopy, UNITSTAT_maxdamage) == p2hs->nMaxDam);
    CHECK(Base(pCopy, UNITSTAT_secondary_mindamage) == p2hs->n2HandMinDam);
    CHECK(Base(pCopy, UNITSTAT_secondary_maxdamage) == p2hs->n2HandMaxDam);
    FreeItem(pCopy);
    FreeItem(pLow);

    const D2ItemsTxt * pJavTxt = Txt("jav");
    REQUIRE(pJavTxt->nMaxMisDam != 0);
    D2UnitStrc * pJav = NewItem("jav", QUALITY_LOW);
    SE::SetUnitStat(pJav, UNITSTAT_quantity, 40, 0);
    pCopy = RoundTrip(pJav, b);
    CHECK(Base(pCopy, UNITSTAT_quantity) == 40);
    CHECK(Base(pCopy, UNITSTAT_item_throw_mindamage) == (pJavTxt->nMinMisDam * 3 / 4 < 1 ? 1 : pJavTxt->nMinMisDam * 3 / 4));
    CHECK(Base(pCopy, UNITSTAT_item_throw_maxdamage) == (pJavTxt->nMaxMisDam * 3 / 4 < 2 ? 2 : pJavTxt->nMaxMisDam * 3 / 4));
    FreeItem(pCopy);
    // A low quality javelin with enhanced damage gets its missile damage back too.
    Flag(pJav, ITEMFLAG_IDENTIFIED);
    Mod(pJav, UNITSTAT_item_maxdamage_percent, 20);
    Mod(pJav, UNITSTAT_item_mindamage_percent, 20);
    pCopy = RoundTrip(pJav, b);
    CHECK(Base(pCopy, UNITSTAT_item_throw_mindamage) == pJavTxt->nMinMisDam);
    CHECK(Base(pCopy, UNITSTAT_item_throw_maxdamage) == pJavTxt->nMaxMisDam);
    FreeItem(pCopy);
    // Normal quality: the plain missile damage.
    CItems::SetItemQuality(pJav, QUALITY_NORMAL);
    pCopy = RoundTrip(pJav, b);
    CHECK(Base(pCopy, UNITSTAT_item_throw_mindamage) == pJavTxt->nMinMisDam);
    CHECK(Base(pCopy, UNITSTAT_item_throw_maxdamage) == pJavTxt->nMaxMisDam);
    FreeItem(pCopy);
    FreeItem(pJav);

    // Ethereal: half as much again.
    D2UnitStrc * pEth = NewItem("2hs");
    Flag(pEth, ITEMFLAG_ETHEREAL);
    pCopy = RoundTrip(pEth, b);
    CHECK(Base(pCopy, UNITSTAT_mindamage) == p2hs->nMinDam * 3 / 2);
    CHECK(Base(pCopy, UNITSTAT_maxdamage) == p2hs->nMaxDam * 3 / 2);
    CHECK(Base(pCopy, UNITSTAT_secondary_maxdamage) == p2hs->n2HandMaxDam * 3 / 2);
    CHECK(CItems::GetItemDataD2ItemFlagIsEthereal(pCopy) != 0u);
    FreeItem(pCopy);
    FreeItem(pEth);
}

TEST_CASE("d2common: a normal charm saves one affix and a bad quality saves as normal without stats") {
    ENGINE_TEST_REQUIRE_DATA();
    Blob b;
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nPrefixOffset = (int)(pAffixes->pPrefixStart - pAffixes->pTable);
    // A normal-quality charm writes a 1-bit "prefix" flag and one 11-bit affix.
    D2UnitStrc * pCharm = NewItem("cm1");
    Flag(pCharm, ITEMFLAG_IDENTIFIED);
    CItems::SetMagixPrefix(pCharm, (int16_t)(nPrefixOffset + 2), 0);
    D2UnitStrc * pCopy = RoundTrip(pCharm, b);
    CHECK(CItems::GetMagicPrefix(pCopy, 0) == nPrefixOffset + 2);
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 0);
    FreeItem(pCopy);
    CItems::SetMagixPrefix(pCharm, 0, 0);
    CItems::SetMagicSuffix(pCharm, 6, 0);
    pCopy = RoundTrip(pCharm, b);
    CHECK(CItems::GetMagicPrefix(pCopy, 0) == 0);
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 6);
    FreeItem(pCopy);
    FreeItem(pCharm);

    // Quality 0 is none of the known ones. SerializeComplexItem (0017963c) has already written the
    // 0 when it resets the item to normal, and then leaves its stat list out (only the end marker).
    // The reader refuses quality 0 (DeserializeFromBitBuffer's default case).
    D2UnitStrc * pOdd = NewItem("hax", QUALITY_INVALID);
    Mod(pOdd, UNITSTAT_strength, 5);
    Save(pOdd, b);
    CHECK(CItems::GetItemQuality(pOdd) == QUALITY_NORMAL);
    Blob bNormal;
    Save(pOdd, bNormal);        // now normal: the strength mod is written
    CHECK(bNormal.n > b.n);
    D2UnitStrc * pBad = NewItem("hax");
    int nError = 0;
    CHECK(CItems::LoadFromSaveData(pBad, b.a, (size_t)b.n, 1, nullptr, kVersion, &nError) == b.n);
    CHECK(nError == 1);
    CHECK(CItems::GetItemQuality(pBad) == QUALITY_INVALID);
    FreeItem(pBad);
    FreeItem(pOdd);
}

TEST_CASE("d2common: a runeword saves its socketed runes after it and its runeword stat list") {
    ENGINE_TEST_REQUIRE_DATA();
    // runes.txt Steel: Tir El (r03 r01) in an axe. With bAllItems the socketed runes follow the
    // axe, each from a byte boundary; the axe stores 2 as its count of socketed items.
    D2UnitStrc * pAxe = NewItem("hax");
    Flag(pAxe, ITEMFLAG_IDENTIFIED);
    Flag(pAxe, ITEMFLAG_SOCKETED);
    Flag(pAxe, ITEMFLAG_RUNEWORD);
    SE::SetUnitStat(pAxe, UNITSTAT_item_numsockets, 2, 0);
    D2UnitStrc * pTir = NewItem("r03");
    D2UnitStrc * pEl = NewItem("r01");
    REQUIRE(Inv::CreatePlayerInventory(nullptr, pAxe) != nullptr);
    REQUIRE(Inv::PutItemInInventory(pAxe->pInventory, pTir, 1) == 1);
    REQUIRE(Inv::PutItemInInventory(pAxe->pInventory, pEl, 1) == 1);
    const D2RuneTableStrc * pSteel = CItems::CalcRunewordByItem(pAxe);
    REQUIRE(pSteel != nullptr);
    const uint16_t wName = pSteel->wNameStr;
    D2StatListExStrc * pRw = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0x40, 0, UNIT_ITEM, 1);
    SE::AttachStatListToUnit(pAxe, pRw, 1);
    SE::SetState(pRw, STATE_runeword);
    SE::SetStatValue(pRw, UNITSTAT_item_fasterattackrate, 25, 0);

    Blob b;
    Save(pAxe, b, TRUE);
    Blob bAlone;
    Save(pAxe, bAlone, FALSE);
    CHECK(b.n > bAlone.n);   // the runes follow

    uint32_t nSockets = 99;
    int32_t nRead = 0;
    D2UnitStrc * pCopy = Load(b.a, b.n, &nRead, &nSockets);
    CHECK(nRead == bAlone.n);
    CHECK(nSockets == 2u);
    CHECK(CItems::GetMagicPrefix(pCopy, 0) == wName);   // the runeword's name string
    CHECK(Base(pCopy, UNITSTAT_item_numsockets) == 2);
    CHECK(ModOf(pCopy, UNITSTAT_item_fasterattackrate, 0, STATE_runeword, 0x40) == 25);
    // The two runes, each read from where the last ended.
    int32_t nAt = nRead;
    int32_t n1 = 0;
    D2UnitStrc * pRune1 = Load(b.a + nAt, b.n - nAt, &n1);
    nAt += n1;
    int32_t n2 = 0;
    D2UnitStrc * pRune2 = Load(b.a + nAt, b.n - nAt, &n2);
    CHECK(nAt + n2 == b.n);
    CHECK(pRune1->nClassId == ClassOf("r03"));
    CHECK(pRune2->nClassId == ClassOf("r01"));
    // Socketed again, the copy writes the same bytes.
    REQUIRE(Inv::CreatePlayerInventory(nullptr, pCopy) != nullptr);
    REQUIRE(Inv::PutItemInInventory(pCopy->pInventory, pRune1, 1) == 1);
    REQUIRE(Inv::PutItemInInventory(pCopy->pInventory, pRune2, 1) == 1);
    Blob b2;
    Save(pCopy, b2, TRUE);
    CHECK(b2.n == b.n);
    CHECK(memcmp(b.a, b2.a, sizeof(b.a)) == 0);

    FreeItem(pRune2);
    FreeItem(pRune1);
    FreeItem(pCopy);
    FreeItem(pEl);
    FreeItem(pTir);
    FreeItem(pAxe);
}

TEST_CASE("d2common: compact items save an ear's owner, gold and a scroll's kind") {
    ENGINE_TEST_REQUIRE_DATA();
    Blob b;
    // misc.txt ear: compact. An ear stores its owner's class (3 bits), level (7) and name, no code.
    D2UnitStrc * pEar = NewItem("ear");
    REQUIRE(Txt("ear")->bCompactSave != 0);
    Flag(pEar, ITEMFLAG_BODYPART);
    Flag(pEar, ITEMFLAG_IDENTIFIED);
    CItems::SetItemDataFileIndex(pEar, 4);
    CItems::SetItemDataEarLevel(pEar, 87);
    char szName[] = "Natalya";
    CItems::SetPlayerName(pEar, szName);
    D2UnitDataItemDetailsStrc tDetails;
    Save(pEar, b);
    memset(&tDetails, 0, sizeof(tDetails));
    CItems::ExtractItemDetails(b.a, (size_t)b.n, TRUE, &tDetails);
    const uint32_t nEarClass = tDetails.classId;
    const uint32_t nEarFlags = (uint32_t)tDetails.flags;
    CHECK(nEarClass == (uint32_t)ClassOf("ear"));
    CHECK((nEarFlags & (uint32_t)ITEMFLAG_COMPACT) != 0u);
    CHECK((nEarFlags & (uint32_t)ITEMFLAG_SAVED) != 0u);   // the writer marks every item saved
    D2UnitStrc * pCopy = RoundTrip(pEar, b);
    CHECK(CItems::GetItemDataFileIndex(pCopy) == 4);
    CHECK(CItems::GetItemDataEarLevel(pCopy) == 87);
    CHECK(strcmp(CItems::GetItemDataPlayerName(pCopy), "Natalya") == 0);
    FreeItem(pCopy);
    FreeItem(pEar);

    // misc.txt gld: 12 bits up to 4095, then a flag and 32 bits.
    D2UnitStrc * pGold = NewItem("gld");
    SE::SetUnitStat(pGold, UNITSTAT_gold, 4095, 0);
    Blob bSmall;
    pCopy = RoundTrip(pGold, bSmall);
    CHECK(Base(pCopy, UNITSTAT_gold) == 4095);
    FreeItem(pCopy);
    SE::SetUnitStat(pGold, UNITSTAT_gold, 250000, 0);
    pCopy = RoundTrip(pGold, b);
    CHECK(Base(pCopy, UNITSTAT_gold) == 250000);
    CHECK(b.n > bSmall.n);
    FreeItem(pCopy);
    FreeItem(pGold);

    // misc.txt tsc / isc: a loaded compact scroll gets its kind (0 town portal, 1 identify) as
    // its first suffix (sDeserializeItemHeader).
    D2UnitStrc * pTsc = NewItem("tsc");
    pCopy = RoundTrip(pTsc, b);
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 0);
    FreeItem(pCopy);
    FreeItem(pTsc);
    D2UnitStrc * pIsc = NewItem("isc");
    pCopy = RoundTrip(pIsc, b);
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 1);
    FreeItem(pCopy);
    FreeItem(pIsc);
}

TEST_CASE("d2common: a compact item keeps its realm data and quest difficulty") {
    ENGINE_TEST_REQUIRE_DATA();
    Blob b;
    D2UnitStrc * pGem = NewItem("gcv");   // misc.txt Chipped Amethyst: compact
    REQUIRE(Txt("gcv")->bCompactSave != 0);
    CItems::SetUnknown1(pGem, 7, 9);
    D2UnitStrc * pCopy = RoundTrip(pGem, b);
    int n0 = 0;
    int n1 = 0;
    CItems::GetUnknown1(pCopy, &n0, &n1);
    CHECK(n0 == 7);
    CHECK(n1 == 9);
    FreeItem(pCopy);
    FreeItem(pGem);

    // A quest item with questdiffcheck stores the difficulty it was found in.
    const int32_t nQuest = FindItem([](const D2ItemsTxt & t) { return t.bQuest && t.bQuestDiffCheck && t.bCompactSave; });
    REQUIRE(nQuest >= 0);
    D2UnitStrc * pQuest = NewItemOfClass(nQuest);
    SE::SetUnitStat(pQuest, UNITSTAT_questitemdifficulty, 2, 0);
    pCopy = RoundTrip(pQuest, b);
    CHECK(SE::StatsGetCurrentStat(pCopy, UNITSTAT_questitemdifficulty, 0) == 2);
    FreeItem(pCopy);
    FreeItem(pQuest);
}

TEST_CASE("d2common: an item on the ground saves its 16-bit world position") {
    ENGINE_TEST_REQUIRE_DATA();
    Blob b;
    D2UnitDataItemDetailsStrc tDetails;
    const char * aCodes[2] = {"hax", "gcv"};   // complex and compact
    for (int i = 0; i < (int)_countof(aCodes); ++i) {
        CAPTURE(aCodes[i]);
        D2UnitStrc * pItem = NewItem(aCodes[i]);
        pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)3;   // itemmodes.txt: on ground
        D2cTestUnitOf(pItem)->stat.nPosX = 5123;
        D2cTestUnitOf(pItem)->stat.nPosY = 4001;
        Save(pItem, b);
        memset(&tDetails, 0, sizeof(tDetails));
        CItems::ExtractItemDetails(b.a, (size_t)b.n, TRUE, &tDetails);
        const int nMode = tDetails.nAnimMode;
        const int nX = tDetails.x;
        const int nY = tDetails.y;
        CHECK(nMode == 3);
        CHECK(nX == 5123);
        CHECK(nY == 4001);
        D2UnitStrc * pCopy = RoundTrip(pItem, b);
        const int nCopyX = D2cTestUnitOf(pCopy)->stat.nPosX;
        const int nCopyY = D2cTestUnitOf(pCopy)->stat.nPosY;
        CHECK(nCopyX == 5123);
        CHECK(nCopyY == 4001);
        FreeItem(pCopy);
        FreeItem(pItem);
    }

    // Stored: body location, cell and page (+1) instead.
    D2UnitStrc * pItem = NewItem("hax");
    CItems::SetBodyLoc(pItem, BODYLOC_R_ARM);
    D2cTestUnitOf(pItem)->stat.nPosX = 3;
    D2cTestUnitOf(pItem)->stat.nPosY = 2;
    CItems::SetItemDataPage(pItem, INVPAGE_CUBE);
    Save(pItem, b);
    memset(&tDetails, 0, sizeof(tDetails));
    CItems::ExtractItemDetails(b.a, (size_t)b.n, TRUE, &tDetails);
    const int nLoc = tDetails.nBodyLoc;
    const int nX = tDetails.x;
    const int nY = tDetails.y;
    const int nPage = tDetails.nInvPage;
    CHECK(nLoc == BODYLOC_R_ARM);
    CHECK(nX == 3);
    CHECK(nY == 2);
    CHECK(nPage == INVPAGE_CUBE);
    D2UnitStrc * pCopy = RoundTrip(pItem, b);
    CHECK(CItems::GetBodyLocation(pCopy) == BODYLOC_R_ARM);
    CHECK(CItems::GetContainingInventoryPage(pCopy) == INVPAGE_CUBE);
    FreeItem(pCopy);
    FreeItem(pItem);
}

TEST_CASE("d2common: a crude item saves only its normal-grade code and loads as low quality") {
    ENGINE_TEST_REQUIRE_DATA();
    // armor.txt xap (War Hat): normcode cap. The crude form drops ethereal and marks itself crude.
    D2UnitStrc * pHat = NewItem("xap", QUALITY_MAGIC);
    Flag(pHat, ITEMFLAG_ETHEREAL);
    CItems::SetItemDataItemLevel(pHat, 40);
    Blob b;
    Save(pHat, b, FALSE, TRUE);
    D2UnitDataItemDetailsStrc tDetails;
    memset(&tDetails, 0, sizeof(tDetails));
    CItems::ExtractItemDetails(b.a, (size_t)b.n, TRUE, &tDetails);
    const uint32_t nFlags = (uint32_t)tDetails.flags;
    const uint32_t nClass = tDetails.classId;
    CHECK((nFlags & (uint32_t)ITEMFLAG_CRUDE) != 0u);
    CHECK((nFlags & (uint32_t)ITEMFLAG_ETHEREAL) == 0u);
    CHECK(nClass == (uint32_t)ClassOf("cap"));
    int32_t nRead = 0;
    D2UnitStrc * pCopy = Load(b.a, b.n, &nRead);
    CHECK(nRead == b.n);
    CHECK(pCopy->nClassId == ClassOf("cap"));
    CHECK(CItems::GetItemQuality(pCopy) == QUALITY_LOW);
    CHECK(CItems::GetItemDataItemLevel(pCopy) == 1);
    CHECK(CItems::CheckItemFlag(pCopy, ITEMFLAG_CRUDE, 0, nullptr) == 0);   // the loader strips it
    FreeItem(pCopy);
    FreeItem(pHat);
}

TEST_CASE("d2common: a stream without the item header is refused") {
    ENGINE_TEST_REQUIRE_DATA();
    uint8_t aBytes[16];
    memset(aBytes, 0, sizeof(aBytes));
    aBytes[0] = 0x4a;
    aBytes[1] = 0x4e;   // "JN", not "JM"
    D2UnitDataItemDetailsStrc tDetails;
    memset(&tDetails, 0, sizeof(tDetails));
    CHECK(CItems::ITEMSReadInfoFromStreamVersioned(aBytes, sizeof(aBytes), TRUE, &tDetails, (int32_t)kVersion) == 0);
    D2UnitStrc * pItem = NewItem("hax");
    int nError = 0;
    CHECK(CItems::LoadFromSaveData(pItem, aBytes, sizeof(aBytes), 1, nullptr, kVersion, &nError) == 0);
    CHECK(nError == 1);
    FreeItem(pItem);
}

TEST_CASE("d2common: a version 0x5c stream maps the old class-skill and skill stats") {
    ENGINE_TEST_REQUIRE_DATA();
    // DeserializeFromBitBuffer (001768b4) for a save older than 0x5d: stat ids 83..87 are the five
    // class-skill layers (0, 3, 2, 1, 4), 126 a 4-bit element skill, 107 a 14-bit skill and level,
    // 195..201 21-bit skill/level/chance, 204 a 30-bit charge, 188 a 10-bit skill tab. Five equal
    // class-skill layers become +all skills.
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nPrefixOffset = (int)(pAffixes->pPrefixStart - pAffixes->pTable);
    const int nAutoOffset = (int)(pAffixes->pAutoMagicStart - pAffixes->pTable);
    const uint32_t nOld = 0x5c;
    Writer w;
    OldHeader(w, ITEMFLAG_IDENTIFIED, "hax", 20, QUALITY_MAGIC);
    w.Put(1, 1);
    w.Put(5, 11);         // automagic 5: past 0x59, only the table offset is added
    w.Put(4, 11);         // prefix 4
    w.Put(8, 11);         // suffix 8
    w.Put(1, 1);          // realm data: two 32-bit words before 0x5e
    w.Put(0xaabbccdd, 32);
    w.Put(0x0badf00d, 32);
    OldStat(w, UNITSTAT_maxdurability, 28);
    w.Put((uint32_t)(20 + StatCost(UNITSTAT_durability)->saveAdd[1]), 8);   // 8 bits before 0x60
    const eD2UnitStat aClassStats[5] = {UNITSTAT_item_addclassskills, UNITSTAT_unsentparam1,
                                        UNITSTAT_item_addexperience, UNITSTAT_item_healafterkill,
                                        UNITSTAT_item_reducedprices};
    for (int i = 0; i < (int)_countof(aClassStats); ++i) {
        w.Put(aClassStats[i], 9);
        w.Put(2, 3);
    }
    w.Put(UNITSTAT_item_elemskill, 9);
    w.Put(3, 4);
    w.Put(UNITSTAT_item_singleskill, 9);
    w.Put(36 | (3 << 9), 14);                       // Fire Bolt, level 3
    w.Put(UNITSTAT_item_skillondeath, 9);
    w.Put(44 | (2 << 9) | (6 << 14), 21);           // Frost Nova level 2, 6%: kept as on-attack
    w.Put(UNITSTAT_item_skillonhit, 9);
    w.Put(48 | (4 << 9) | (9 << 14), 21);
    w.Put(UNITSTAT_item_skillongethit, 9);
    w.Put(54 | (1 << 9) | (12 << 14), 21);
    w.Put(UNITSTAT_item_charged_skill, 9);
    w.Put(42 | (5u << 9) | (7u << 14) | (15u << 22), 30);   // Static Field 5, 7 of 15 charges
    w.Put(UNITSTAT_item_addskill_tab, 9);
    w.Put(4 | (9 << 5), 10);                        // class 1, tab 1, level 9 (capped at 7)
    w.Put(0x1ff, 9);
    const int32_t nSize = w.Size();

    int32_t nRead = 0;
    D2UnitStrc * pItem = Load(w.a, nSize, &nRead, nullptr, nOld);
    CHECK(nRead == nSize);
    CHECK(pItem->nClassId == ClassOf("hax"));
    CHECK(pItem->nInitSeed == 0x1234u);
    CHECK(CItems::GetItemDataItemLevel(pItem) == 20);
    CHECK(CItems::GetAutoMagic(pItem) == 5 + nAutoOffset);
    CHECK(CItems::GetMagicPrefix(pItem, 0) == 4 + nPrefixOffset);
    CHECK(CItems::GetMagicSuffix(pItem, 0) == 8);
    int n0 = 0;
    int n1 = 0;
    CItems::GetUnknown1(pItem, &n0, &n1);
    CHECK((uint32_t)n0 == 0xaabbccddu);
    CHECK((uint32_t)n1 == 0x0badf00du);
    CHECK(Base(pItem, UNITSTAT_maxdurability) == 28);
    CHECK(Base(pItem, UNITSTAT_durability) == 20);
    for (uint16_t nLayer = 0; nLayer < 7; ++nLayer) {
        CAPTURE(nLayer);
        CHECK(ModOf(pItem, UNITSTAT_item_addclassskills, nLayer) == 0);
    }
    CHECK(ModOf(pItem, UNITSTAT_item_allskills) == 2);
    CHECK(ModOf(pItem, UNITSTAT_item_elemskill, 1) == 3);
    CHECK(ModOf(pItem, UNITSTAT_item_singleskill, 36) == 3);
    CHECK(ModOf(pItem, UNITSTAT_item_skillonattack, (uint16_t)((44 << 6) | 2)) == 6);
    CHECK(ModOf(pItem, UNITSTAT_item_skillonhit, (uint16_t)((48 << 6) | 4)) == 9);
    CHECK(ModOf(pItem, UNITSTAT_item_skillongethit, (uint16_t)((54 << 6) | 1)) == 12);
    const int nLevelBits = Tables()->nChargedSkillLevelBits;
    CHECK(ModOf(pItem, UNITSTAT_item_charged_skill, (uint16_t)((42 << nLevelBits) | 5)) == ((15 << 8) | 7));
    CHECK(ModOf(pItem, UNITSTAT_item_addskill_tab, 1 + 1 * 8) == 7);
    FreeItem(pItem);
}

TEST_CASE("d2common: a version 0x5c stream keeps class skills that differ by class") {
    ENGINE_TEST_REQUIRE_DATA();
    // Not all five equal: the class layers stay and no +all skills appears. A skill level past the
    // singleskill field (saveBits of item_singleskill) is dropped.
    Writer w;
    OldHeader(w, ITEMFLAG_IDENTIFIED, "hax", 9, QUALITY_NORMAL);
    w.Put(0, 1);          // no automagic
    w.Put(0, 1);          // no realm data
    OldStat(w, UNITSTAT_maxdurability, 0);   // no durability after it
    w.Put(UNITSTAT_item_addclassskills, 9);
    w.Put(1, 3);
    w.Put(UNITSTAT_item_reducedprices, 9);   // layer 4
    w.Put(2, 3);
    w.Put(UNITSTAT_item_singleskill, 9);
    const int nMaxLevel = (1 << StatCost(UNITSTAT_item_singleskill)->saveBits[0]) - 1;
    w.Put((uint32_t)(36 | ((nMaxLevel + 1) << 9)), 14);
    w.Put(0x1ff, 9);
    const int32_t nSize = w.Size();
    int32_t nRead = 0;
    D2UnitStrc * pItem = Load(w.a, nSize, &nRead, nullptr, 0x5c);
    CHECK(nRead == nSize);
    CHECK(ModOf(pItem, UNITSTAT_item_addclassskills, 0) == 1);
    CHECK(ModOf(pItem, UNITSTAT_item_addclassskills, 4) == 2);
    CHECK(ModOf(pItem, UNITSTAT_item_allskills) == 0);
    CHECK(ModOf(pItem, UNITSTAT_item_singleskill, 36) == 0);
    CHECK(Base(pItem, UNITSTAT_maxdurability) == 0);
    FreeItem(pItem);
}

TEST_CASE("d2common: a version 0x50 stream reads the narrow pre-1.07 damage and stack fields") {
    ENGINE_TEST_REQUIRE_DATA();
    // Versions 0x48..0x52 move the prefix ids by 0x295 and drop automagic; 0x50 stacks are 8 bits;
    // fire min/max are 6/7 bits and light, cold max 7 bits (<= 0x51); poison 7/8 bits; vitality
    // and energy are followed by max life (<< 8) and max mana (<= 0x55); a freeze is 16 bits that
    // count as 1 (<= 0x59); hpregen is 5 bits less 10 (<= 0x59).
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nPrefixOffset = (int)(pAffixes->pPrefixStart - pAffixes->pTable);
    REQUIRE(Txt("jav")->bStackable);
    Writer w;
    OldHeader(w, ITEMFLAG_IDENTIFIED, "jav", 12, QUALITY_MAGIC);
    w.Put(1, 1);
    w.Put(77, 11);        // automagic: dropped before 0x59
    w.Put(0x300, 11);     // prefix
    w.Put(3, 11);         // suffix
    OldStat(w, UNITSTAT_maxdurability, 0);
    w.Put(60, 8);         // quantity
    w.Put(UNITSTAT_vitality, 9);
    OldStat(w, UNITSTAT_vitality, 6);
    OldStat(w, UNITSTAT_maxhp, 11);
    w.Put(UNITSTAT_energy, 9);
    OldStat(w, UNITSTAT_energy, 4);
    OldStat(w, UNITSTAT_maxmana, 13);
    w.Put(UNITSTAT_firemindam, 9);
    w.Put((uint32_t)(3 + StatCost(UNITSTAT_firemindam)->saveAdd[1]), 6);
    w.Put((uint32_t)(17 + StatCost(UNITSTAT_firemaxdam)->saveAdd[1]), 7);
    w.Put(UNITSTAT_lightmindam, 9);
    OldStat(w, UNITSTAT_lightmindam, 1);
    w.Put((uint32_t)(30 + StatCost(UNITSTAT_lightmaxdam)->saveAdd[1]), 7);
    w.Put(UNITSTAT_coldmindam, 9);
    OldStat(w, UNITSTAT_coldmindam, 2);
    w.Put((uint32_t)(5 + StatCost(UNITSTAT_coldmaxdam)->saveAdd[1]), 7);
    OldStat(w, UNITSTAT_coldlength, 25);
    w.Put(UNITSTAT_poisonmindam, 9);
    w.Put((uint32_t)(40 + StatCost(UNITSTAT_poisonmindam)->saveAdd[1]), 7);
    w.Put((uint32_t)(90 + StatCost(UNITSTAT_poisonmaxdam)->saveAdd[1]), 8);
    OldStat(w, UNITSTAT_poisonlength, 50);
    w.Put(UNITSTAT_item_freeze, 9);
    w.Put(0xffff, 16);
    w.Put(0x1ff, 9);
    const int32_t nSize = w.Size();

    int32_t nRead = 0;
    D2UnitStrc * pItem = Load(w.a, nSize, &nRead, nullptr, 0x50);
    CHECK(nRead == nSize);
    CHECK(CItems::GetAutoMagic(pItem) == 0);
    CHECK(CItems::GetMagicPrefix(pItem, 0) == (uint16_t)(0x300 + nPrefixOffset - 0x295));
    CHECK(CItems::GetMagicSuffix(pItem, 0) == 3);
    CHECK(Base(pItem, UNITSTAT_quantity) == 60);
    CHECK(ModOf(pItem, UNITSTAT_vitality) == 6);
    CHECK(ModOf(pItem, UNITSTAT_maxhp) == 11 << 8);
    CHECK(ModOf(pItem, UNITSTAT_energy) == 4);
    CHECK(ModOf(pItem, UNITSTAT_maxmana) == 13);
    CHECK(ModOf(pItem, UNITSTAT_firemindam) == 3);
    CHECK(ModOf(pItem, UNITSTAT_firemaxdam) == 17);
    CHECK(ModOf(pItem, UNITSTAT_lightmaxdam) == 30);
    CHECK(ModOf(pItem, UNITSTAT_coldmaxdam) == 5);
    CHECK(ModOf(pItem, UNITSTAT_coldlength) == 25);
    CHECK(ModOf(pItem, UNITSTAT_poisonmindam) == 40);
    CHECK(ModOf(pItem, UNITSTAT_poisonmaxdam) == 90);
    CHECK(ModOf(pItem, UNITSTAT_poisonlength) == 50);
    CHECK(ModOf(pItem, UNITSTAT_poison_count) == 1);
    CHECK(ModOf(pItem, UNITSTAT_item_freeze) == 1);
    FreeItem(pItem);
}

TEST_CASE("d2common: an old item header turns a nec code into neg") {
    ENGINE_TEST_REQUIRE_DATA();
    // ITEMSReadInfoFromStreamVersioned (00176113): before 0x5d the code "nec " reads as "neg ".
    Writer w;
    OldHeader(w, 0, "nec", 1, QUALITY_NORMAL);
    D2UnitDataItemDetailsStrc tDetails;
    memset(&tDetails, 0, sizeof(tDetails));
    REQUIRE(CItems::ITEMSReadInfoFromStreamVersioned(w.a, (size_t)w.Size(), TRUE, &tDetails, 0x5c) == 1);
    const int32_t nOld = (int32_t)tDetails.classId;
    CHECK(nOld == ClassOf("neg"));
    memset(&tDetails, 0, sizeof(tDetails));
    REQUIRE(CItems::ITEMSReadInfoFromStreamVersioned(w.a, (size_t)w.Size(), TRUE, &tDetails, 0x60) == 1);
    const int32_t nNew = (int32_t)tDetails.classId;
    CHECK(nNew == ClassOf("nec"));
    CHECK(nOld >= 0);
    CHECK(nOld != nNew);
}

TEST_CASE("d2common: a version 0x57 rare stream adds one to its affix ids and remaps old stats") {
    ENGINE_TEST_REQUIRE_DATA();
    // Before 0x5a the rare affix ids are stored one low and automagic is dropped (<= 0x58);
    // 0x55..0x57 move prefixes by 0x2a3. sDeserializeSingleStat: secondary damage 5/6 bits,
    // hpregen 5 bits less 10, gold and magic find 8/7 bits less 20, cast rate 6 bits (<= 0x57);
    // before 0x5d ids 92/93, 97/98, 99/100, 101/102 and 103/104 were the faster-* rates.
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nPrefixOffset = (int)(pAffixes->pPrefixStart - pAffixes->pTable);
    Writer w;
    OldHeader(w, ITEMFLAG_IDENTIFIED, "hax", 30, QUALITY_RARE);
    w.Put(1, 1);
    w.Put(9, 11);         // automagic: dropped
    w.Put(21, 8);         // rare prefix
    w.Put(43, 8);         // rare suffix
    w.Put(1, 1);
    w.Put(0x300, 11);     // prefix slot 0
    w.Put(1, 1);
    w.Put(5, 11);         // suffix slot 0
    w.Put(0, 1);
    w.Put(0, 1);          // slot 1 empty
    w.Put(0, 1);
    w.Put(1, 1);
    w.Put(12, 11);        // slot 2 suffix only
    w.Put(0, 1);          // no realm data
    OldStat(w, UNITSTAT_maxdurability, 30);
    w.Put((uint32_t)(25 + StatCost(UNITSTAT_durability)->saveAdd[1]), 8);
    OldSingle(w, UNITSTAT_secondary_mindamage, 3, 5, StatCost(UNITSTAT_secondary_mindamage)->saveAdd[1]);
    OldSingle(w, UNITSTAT_secondary_maxdamage, 9, 6, StatCost(UNITSTAT_secondary_maxdamage)->saveAdd[1]);
    OldSingle(w, UNITSTAT_hpregen, 4, 5, 10);
    OldSingle(w, UNITSTAT_item_goldbonus, 50, 8, 20);
    OldSingle(w, UNITSTAT_item_magicbonus, 15, 7, 20);
    OldSingle(w, UNITSTAT_item_fastercastrate, 20, 6, StatCost(UNITSTAT_item_fastercastrate)->saveAdd[1]);
    const eD2UnitStat aOld[4] = {UNITSTAT_item_levelreq, UNITSTAT_item_nonclassskill, UNITSTAT_state,
                                 UNITSTAT_skill_bypass_undead};
    const eD2UnitStat aNew[4] = {UNITSTAT_item_fasterattackrate, UNITSTAT_item_fastermovevelocity,
                                 UNITSTAT_item_fastergethitrate, UNITSTAT_item_fasterblockrate};
    for (int i = 0; i < (int)_countof(aOld); ++i) {
        const D2ItemStatCostTxt * p = StatCost(aOld[i]);
        REQUIRE(p->saveBits[1] > 3);
        OldSingle(w, aOld[i], 5 + i, p->saveBits[1], p->saveAdd[1]);
    }
    w.Put(0x1ff, 9);
    const int32_t nSize = w.Size();

    int32_t nRead = 0;
    D2UnitStrc * pItem = Load(w.a, nSize, &nRead, nullptr, 0x57);
    CHECK(nRead == nSize);
    CHECK(CItems::GetItemQuality(pItem) == QUALITY_RARE);
    CHECK(CItems::GetAutoMagic(pItem) == 0);
    CHECK(CItems::GetRarePrefix(pItem) == 21);
    CHECK(CItems::GetRareSuffix(pItem) == 43);
    CHECK(CItems::GetMagicPrefix(pItem, 0) == (uint16_t)(0x300 + 1 + nPrefixOffset - 0x2a3));
    CHECK(CItems::GetMagicSuffix(pItem, 0) == 6);
    CHECK(CItems::GetMagicPrefix(pItem, 1) == 0);
    CHECK(CItems::GetMagicSuffix(pItem, 2) == 13);
    CHECK(Base(pItem, UNITSTAT_durability) == 25);
    CHECK(ModOf(pItem, UNITSTAT_secondary_mindamage) == 3 << StatCost(UNITSTAT_secondary_mindamage)->valshift);
    CHECK(ModOf(pItem, UNITSTAT_secondary_maxdamage) == 9 << StatCost(UNITSTAT_secondary_maxdamage)->valshift);
    CHECK(ModOf(pItem, UNITSTAT_hpregen) == 4 << StatCost(UNITSTAT_hpregen)->valshift);
    CHECK(ModOf(pItem, UNITSTAT_item_goldbonus) == 50 << StatCost(UNITSTAT_item_goldbonus)->valshift);
    CHECK(ModOf(pItem, UNITSTAT_item_magicbonus) == 15 << StatCost(UNITSTAT_item_magicbonus)->valshift);
    CHECK(ModOf(pItem, UNITSTAT_item_fastercastrate) == 20 << StatCost(UNITSTAT_item_fastercastrate)->valshift);
    for (int i = 0; i < (int)_countof(aOld); ++i) {
        CAPTURE(i);
        CHECK(ModOf(pItem, aNew[i]) == (5 + i) << StatCost(aOld[i])->valshift);
        CHECK(ModOf(pItem, aOld[i]) == 0);
    }
    FreeItem(pItem);
}

TEST_CASE("d2common: a version 0x58 set stream finds its set item by set and code") {
    ENGINE_TEST_REQUIRE_DATA();
    // Up to 0x5c a set item stores its sets.txt row, and the reader looks the setitems.txt row up
    // among that set's items by item code; a code not in the set is an error. 0x58 moves prefixes
    // by 0x2d9 and automagic by 0x5a0 (dropped anyway); set items past 0x54 have a 5-bit list mask.
    const D2SetItemsTxt * pRow = Tables()->pTxtSetItems;
    const int nSetId = pRow->set;
    const D2SetsTxt * pSet = ItemTbls::GetSetsLine(nSetId);
    REQUIRE(pSet != nullptr);
    const int32_t nClass = ItemTbls::ItemsConvertItemCodeToItemClassId(pRow->dwItemCode);
    REQUIRE(nClass >= 0);
    const D2ItemsTxt * pTxt = ItemTbls::ItemsGetLine((uint32_t)nClass);
    char szCode[5];
    memcpy(szCode, &pTxt->dwCode, sizeof(uint32_t));
    szCode[4] = '\0';
    for (int i = 3; i > 0 && szCode[i] == ' '; --i) {
        szCode[i] = '\0';
    }
    const bool bArmor = CItems::ItemTypesCheckEquivalence((uint32_t)nClass, ITEMTYPE_AnyArmor) != 0;
    const bool bWeapon = CItems::ItemTypesCheckEquivalence((uint32_t)nClass, ITEMTYPE_Weapon) != 0;

    for (int nPass = 0; nPass < 2; ++nPass) {
        CAPTURE(nPass);
        // Pass 1 claims a set the code is not in: the first set without this item.
        int nWrongSet = -1;
        for (int s = 0; nPass == 1 && nWrongSet < 0; ++s) {
            const D2SetsTxt * p = ItemTbls::GetSetsLine(s);
            REQUIRE(p != nullptr);
            bool bHas = false;
            for (int k = 0; k < p->nTxtSetItemsCount; ++k) {
                bHas = bHas || p->pTxtSetItems[k]->dwItemCode == pRow->dwItemCode;
            }
            if (!bHas) {
                nWrongSet = s;
            }
        }
        Writer w;
        OldHeader(w, ITEMFLAG_IDENTIFIED, szCode, 40, QUALITY_SET);
        w.Put(0, 1);                                  // no automagic
        w.Put((uint32_t)(nPass ? nWrongSet : nSetId), 12);
        w.Put(0, 1);                                  // no realm data
        if (bArmor) {
            OldStat(w, UNITSTAT_armorclass, 10);
        }
        if (bArmor || bWeapon) {
            OldStat(w, UNITSTAT_maxdurability, 0);
        }
        if (pTxt->bStackable) {
            w.Put(1, 9);
        }
        w.Put(0x02, 5);                               // list 1 only
        OldSingle(w, UNITSTAT_item_goldbonus, 0, 8, 20);   // a zero: nothing stored
        w.Put(0x1ff, 9);
        w.Put(UNITSTAT_strength, 9);                  // the itemset2 list
        OldStat(w, UNITSTAT_strength, 6);
        w.Put(0x1ff, 9);
        const int32_t nSize = w.Size();

        D2UnitStrc * pItem = NewItemOfClass(nClass);
        int nError = -1;
        CHECK(CItems::LoadFromSaveData(pItem, w.a, (size_t)nSize, 1, nullptr, 0x58, &nError) == nSize);
        if (nPass == 0) {
            CHECK(nError == 0);
            CHECK(CItems::GetItemDataFileIndex(pItem) == pRow->nId);
            CHECK(ModOf(pItem, UNITSTAT_strength, 0, STATE_itemset2, 0x2040) == 6);
        } else {
            CHECK(nError == 1);
        }
        FreeItem(pItem);
    }
}

TEST_CASE("d2common: a version 0x59 stream adds one to its automagic id") {
    ENGINE_TEST_REQUIRE_DATA();
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nAutoOffset = (int)(pAffixes->pAutoMagicStart - pAffixes->pTable);
    Writer w;
    OldHeader(w, ITEMFLAG_IDENTIFIED, "hax", 5, QUALITY_NORMAL);
    w.Put(1, 1);
    w.Put(6, 11);
    w.Put(0, 1);
    OldStat(w, UNITSTAT_maxdurability, 0);
    w.Put(0x1ff, 9);
    int32_t nRead = 0;
    D2UnitStrc * pItem = Load(w.a, w.Size(), &nRead, nullptr, 0x59);
    CHECK(nRead == w.Size());
    CHECK(CItems::GetAutoMagic(pItem) == 6 + 1 + nAutoOffset);
    FreeItem(pItem);
}

TEST_CASE("d2common: the full item layout also reads gold and an ear's owner") {
    ENGINE_TEST_REQUIRE_DATA();
    // Without the compact flag DeserializeFromBitBuffer reads gold (a flag, then 32 or 12 bits)
    // and an ear's class, level and name itself.
    for (int nBig = 0; nBig < 2; ++nBig) {
        CAPTURE(nBig);
        Writer w;
        w.Put(0x4d4a, 16);
        w.Put(ITEMFLAG_IDENTIFIED, 32);
        w.Put(1, 10);
        w.Put(0, 3);
        w.Put(0, 4);
        w.Put(0, 4);
        w.Put(0, 4);
        w.Put(1, 3);
        w.Put(Code("gld"), 32);
        w.Put(0, 3);
        w.Put(0x55, 32);
        w.Put(1, 7);
        w.Put(QUALITY_NORMAL, 4);
        w.Put(0, 1);
        w.Put(0, 1);          // no automagic
        w.Put(0, 1);          // no realm data
        w.Put((uint32_t)nBig, 1);
        w.Put(nBig ? 123456u : 999u, nBig ? 32 : 12);
        if (Txt("gld")->bStackable) {
            w.Put(0, 9);
        }
        w.Put(0x1ff, 9);
        int32_t nRead = 0;
        D2UnitStrc * pGold = Load(w.a, w.Size(), &nRead);
        CHECK(nRead == w.Size());
        CHECK(Base(pGold, UNITSTAT_gold) == (nBig ? 123456 : 999));
        FreeItem(pGold);
    }

    Writer w;
    w.Put(0x4d4a, 16);
    w.Put(ITEMFLAG_IDENTIFIED | ITEMFLAG_BODYPART, 32);
    w.Put(1, 10);
    w.Put(0, 3);
    w.Put(0, 4);
    w.Put(0, 4);
    w.Put(0, 4);
    w.Put(1, 3);
    w.Put(Code("ear"), 32);
    w.Put(0, 3);
    w.Put(0x55, 32);
    w.Put(1, 7);
    w.Put(QUALITY_NORMAL, 4);
    w.Put(0, 1);
    w.Put(0, 1);
    w.Put(6, 3);          // druid
    w.Put(42, 7);         // level
    const char szName[] = "Kashya";
    for (int i = 0; i < (int)sizeof(szName); ++i) {
        w.Put((uint8_t)szName[i], 7);
    }
    w.Put(0, 1);          // no realm data
    if (Txt("ear")->bStackable) {
        w.Put(0, 9);
    }
    w.Put(0x1ff, 9);
    int32_t nRead = 0;
    D2UnitStrc * pEar = Load(w.a, w.Size(), &nRead);
    CHECK(nRead == w.Size());
    CHECK(CItems::GetItemDataFileIndex(pEar) == 6);
    CHECK(CItems::GetItemDataEarLevel(pEar) == 42);
    CHECK(strcmp(CItems::GetItemDataPlayerName(pEar), "Kashya") == 0);
    FreeItem(pEar);
}

TEST_CASE("d2common: books and monster parts keep their normal-quality extras") {
    ENGINE_TEST_REQUIRE_DATA();
    // A normal book or scroll writes its 5-bit kind (first suffix); a body part that is not a
    // player's writes its 10-bit monster (file index).
    Blob b;
    REQUIRE(Txt("tbk")->bCompactSave == 0);
    D2UnitStrc * pBook = NewItem("tbk");
    CItems::SetMagicSuffix(pBook, 1, 0);
    SE::SetUnitStat(pBook, UNITSTAT_quantity, 12, 0);
    D2UnitStrc * pCopy = RoundTrip(pBook, b);
    CHECK(CItems::GetMagicSuffix(pCopy, 0) == 1);
    CHECK(Base(pCopy, UNITSTAT_quantity) == 12);
    FreeItem(pCopy);
    FreeItem(pBook);

    const int32_t nPart = FindItem([](const D2ItemsTxt & t) {
        return !t.bCompactSave && t.wType >= 0 &&
               CItems::CheckItemTypeEquivalence((eD2ItemTypes)t.wType, ITEMTYPE_BodyPart) != 0u &&
               CItems::CheckItemTypeEquivalence((eD2ItemTypes)t.wType, ITEMTYPE_PlayerBodyPart) == 0u;
    });
    REQUIRE(nPart >= 0);
    D2UnitStrc * pHeart = NewItemOfClass(nPart);
    CItems::SetItemDataFileIndex(pHeart, 300);
    pCopy = RoundTrip(pHeart, b);
    CHECK(CItems::GetItemDataFileIndex(pCopy) == 300);
    FreeItem(pCopy);
    FreeItem(pHeart);
}
