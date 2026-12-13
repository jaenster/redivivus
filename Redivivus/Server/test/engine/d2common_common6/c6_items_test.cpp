// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item code (Items/Items.cpp), what the d2common_items* files leave out: NPC prices past
// 0xffff for automagic, magic, rare, unique and set items and a quest repair, the stat-cost
// encodings with a value shift and a skill-event layer, the save format of an ear-flagged item in
// the full layout, and hand-made streams of older save versions (the 0x48..0x56 affix offsets, the
// 0x5c monster-type class-skill layers, the 8-bit armor durability before 0x60 and a repeated
// strength). Expected values come from the decompiled formulas over the loaded tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2BitBufferStrc.h"
#include "Source/D2Common/D2MagicAffixTxt.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/Fog/BitBuffer.h"
#include "Redivivus/Server/test/engine/d2common/d2common_items.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace c6items {

namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;
namespace ItemTbls = D2Common::DATATBLS::ItemTbls;
namespace MonTbls = D2Common::DATATBLS::MonsterTbls;

void Stat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    SE::SetUnitStat(pUnit, eStat, nValue, nLayer);
}

// The item's affix list (state none, flag 0x40), where prices and the loader put the mods.
D2StatListExStrc * ModList(D2UnitStrc * pItem) {
    D2StatListExStrc * p = SE::GetStatListByStateOrFlagsIfNotExists(pItem, STATE_none, 0x40);
    if (!p) {
        p = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0x40, 0, UNIT_ITEM, 1);
        SE::AttachStatListToUnit(pItem, p, 1);
    }
    return p;
}

void Mod(D2UnitStrc * pItem, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    SE::SetStatValue(ModList(pItem), eStat, nValue, nLayer);
}

int ModOf(D2UnitStrc * pItem, eD2UnitStat eStat, uint16_t nLayer = 0) {
    D2StatListExStrc * p = SE::GetStatListByStateOrFlagsIfNotExists(pItem, STATE_none, 0x40);
    return p ? SE::GetBaseStatValue(p, eStat, nLayer) : -12345;
}

const D2ItemStatCostTxt * StatCost(eD2UnitStat eStat) {
    const D2ItemStatCostTxt * p = D2Common::DATATBLS::ItemStats::ItemStatCostGetLine(eStat);
    REQUIRE(p != nullptr);
    return p;
}

struct Quests {
    uint8_t aBytes[128];
    D2BitBufferStrc tBuf;
    Quests() {
        memset(aBytes, 0, sizeof(aBytes));
        memset(&tBuf, 0, sizeof(tBuf));
        tBuf.pBuffer = aBytes;
        tBuf.nBitsInBuffer = 8 * (uint32_t)sizeof(aBytes);
    }
};

const int kCharsi = 154;   // monstats.txt Charsi, the npc column of npc.txt
const int kTypeSell = 0;
const int kTypeRepair = 3;

const D2NpcTxt * Charsi() {
    const D2NpcTxt * p = MonTbls::NpcGetLine(kCharsi);
    REQUIRE(p != nullptr);
    return p;
}

// CalcTransactionCost's multiply (0062efb0): past 0xffff it divides by 1024 first.
int32_t Scale(int32_t nMult, int32_t nPrice) {
    return nPrice > 0xffff && nMult ? nPrice / 1024 * nMult : nMult * nPrice / 1024;
}

// One affix row's cost: add plus multiply times the price over 1024, dividing first past 0xffff.
int32_t AffixCost(int32_t nAdd, int32_t nMult, int32_t nPrice) {
    return nPrice > 0xffff && nMult ? nAdd + nMult * (nPrice / 1024) : nAdd + nMult * nPrice / 1024;
}

int AffixIndex(const D2MagicAffixTxt * pRow) {
    return (int)(pRow - ItemTbls::MagicAffixesGetTableInfo()->pTable) + 1;
}

// The first row in [pFrom, pTo) with a multiply.
const D2MagicAffixTxt * FirstWithMultiply(const D2MagicAffixTxt * pFrom, const D2MagicAffixTxt * pTo) {
    for (const D2MagicAffixTxt * p = pFrom; p < pTo; ++p) {
        if (p->multiply) {
            return p;
        }
    }
    return nullptr;
}

// A Templar Coat (armor.txt xlt, cost 111395) at its maximum defense: its price is its cost, past
// 0xffff, so every multiply divides first.
D2UnitStrc * NewCoat(eD2ItemQuality eQuality) {
    D2UnitStrc * p = D2cNewItemOfCode("xlt", eQuality);
    Stat(p, UNITSTAT_armorclass, D2cItemTxt("xlt")->dwMaxAc);
    D2cItemFlag(p, ITEMFLAG_IDENTIFIED);
    return p;
}

int32_t Sell(D2UnitStrc * pPlayer, D2UnitStrc * pItem, Quests & q) {
    return CItems::CalcTransactionCost(pPlayer, pItem, 0, &q.tBuf, kCharsi, kTypeSell);
}

// A bit writer for hand-made save streams.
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

// The header of a stored item up to its quality bits and the variant flag.
void Header(Writer & w, uint32_t nFlags, const char * szCode, uint32_t nLevel, uint32_t nQuality) {
    w.Put(0x4d4a, 16);
    w.Put(nFlags, 32);
    w.Put(1, 10);         // item version
    w.Put(0, 3);          // stored
    w.Put(0, 4);          // body location
    w.Put(0, 4);          // x
    w.Put(0, 4);          // y
    w.Put(1, 3);          // page + 1
    w.Put(D2cItemCode(szCode), 32);
    w.Put(0, 3);          // socketed items
    w.Put(0x1234, 32);    // seed
    w.Put(nLevel, 7);
    w.Put(nQuality, 4);
    w.Put(0, 1);          // no variant graphic
}

// Reads a stream of this version into a new item of the class its header names; *pnError gets
// LoadFromSaveData's error flag.
D2UnitStrc * Load(Writer & w, uint32_t nVersion, int32_t * pnRead, int * pnError) {
    D2UnitDataItemDetailsStrc tDetails;
    memset(&tDetails, 0, sizeof(tDetails));
    REQUIRE(CItems::ITEMSReadInfoFromStreamVersioned(w.a, (size_t)w.Size(), TRUE, &tDetails, (int32_t)nVersion) == 1);
    D2UnitStrc * pItem = D2cNewItemOfClass((int32_t)tDetails.classId);
    *pnError = -1;
    *pnRead = CItems::LoadFromSaveData(pItem, w.a, (size_t)w.Size(), 1, nullptr, nVersion, pnError);
    return pItem;
}

}  // namespace c6items

using namespace c6items;

TEST_CASE("d2common: c6 items automagic, magic and rare prices past 0xffff divide before each multiply") {
    ENGINE_TEST_REQUIRE_DATA();
    // CalcTransactionCost (0062efb0): each affix adds add + multiply * (price / 1024) once the
    // price passes 0xffff; automagic is the first term, magic adds its prefix and suffix, rare and
    // crafted every prefix and suffix slot. The sum is then scaled by npc.txt's sellmult.
    D2MagicAffixTableStrc * pTable = ItemTbls::MagicAffixesGetTableInfo();
    // No 1.14d suffix has a multiply; the first suffix row adds its flat cost.
    const D2MagicAffixTxt * pSuffix = pTable->pSuffixStart;
    const D2MagicAffixTxt * pPrefix = FirstWithMultiply(pTable->pPrefixStart, pTable->pAutoMagicStart);
    // No automagic row has one either; the automagic id is looked up in the whole table, so a
    // prefix row stands in for it.
    const D2MagicAffixTxt * pAuto = pPrefix;
    REQUIRE(pSuffix != nullptr);
    REQUIRE(pPrefix != nullptr);
    REQUIRE(pAuto != nullptr);
    const int nBase = D2cItemTxt("xlt")->dwCost;
    REQUIRE(nBase > 0xffff);
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    D2UnitStrc * pPlayer = D2cNewUnit(UNIT_PLAYER, 0);
    Stat(pPlayer, UNITSTAT_level, 10);

    // Superior with an automagic row: only that row (no stat bonuses, so no stat costs).
    D2UnitStrc * pSuperior = NewCoat(QUALITY_SUPERIOR);
    CItems::SetAutoMagic(pSuperior, (int16_t)AffixIndex(pAuto));
    CHECK(Sell(pPlayer, pSuperior, q) == Scale(pNpc->sellMult, nBase + AffixCost(pAuto->add, pAuto->multiply, nBase)));
    D2cFreeItem(pSuperior);

    D2UnitStrc * pMagic = NewCoat(QUALITY_MAGIC);
    CItems::SetMagixPrefix(pMagic, (int16_t)AffixIndex(pPrefix), 0);
    CItems::SetMagicSuffix(pMagic, (int16_t)AffixIndex(pSuffix), 0);
    const int nMagicMods = AffixCost(pPrefix->add, pPrefix->multiply, nBase) + AffixCost(pSuffix->add, pSuffix->multiply, nBase);
    CHECK(Sell(pPlayer, pMagic, q) == Scale(pNpc->sellMult, nBase + nMagicMods));
    D2cFreeItem(pMagic);

    // Rare: prefix in slot 1, suffix in slot 2; the empty slots (id 0) have no row.
    D2UnitStrc * pRare = NewCoat(QUALITY_RARE);
    CItems::SetMagixPrefix(pRare, (int16_t)AffixIndex(pPrefix), 1);
    CItems::SetMagicSuffix(pRare, (int16_t)AffixIndex(pSuffix), 2);
    CHECK(Sell(pPlayer, pRare, q) == Scale(pNpc->sellMult, nBase + nMagicMods));
    D2cFreeItem(pRare);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: c6 items unique and set prices past 0xffff use the row's cost columns") {
    ENGINE_TEST_REQUIRE_DATA();
    // Unique: uniqueitems.txt costadd + costmult * (price / 1024); set: setitems.txt the same.
    const int nBase = D2cItemTxt("xlt")->dwCost;
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    D2UnitStrc * pPlayer = D2cNewUnit(UNIT_PLAYER, 0);
    Stat(pPlayer, UNITSTAT_level, 10);

    int nUnique = -1;
    for (int i = 0; i < D2cTables()->nTxtUniqueItemsSize; ++i) {
        const D2UniqueItemsTxt * p = ItemTbls::InvGetUniqueItemsTxtLine(i);
        if (p && p->costMult) {
            nUnique = i;
            break;
        }
    }
    REQUIRE(nUnique >= 0);
    const D2UniqueItemsTxt * pU = ItemTbls::InvGetUniqueItemsTxtLine(nUnique);
    D2UnitStrc * pUnique = NewCoat(QUALITY_UNIQUE);
    CItems::SetItemDataFileIndex(pUnique, (DWORD)nUnique);
    CHECK(Sell(pPlayer, pUnique, q) == Scale(pNpc->sellMult, nBase + AffixCost(pU->costAdd, pU->costMult, nBase)));
    D2cFreeItem(pUnique);

    int nSet = -1;
    for (int i = 0; i < D2cTables()->nTxtSetItemsSize; ++i) {
        const D2SetItemsTxt * p = ItemTbls::GetSetItemsLine(i);
        if (p && p->costMult) {
            nSet = i;
            break;
        }
    }
    REQUIRE(nSet >= 0);
    const D2SetItemsTxt * pS = ItemTbls::GetSetItemsLine(nSet);
    D2UnitStrc * pSetItem = NewCoat(QUALITY_SET);
    CItems::SetItemDataFileIndex(pSetItem, (DWORD)nSet);
    CHECK(Sell(pPlayer, pSetItem, q) == Scale(pNpc->sellMult, nBase + AffixCost(pS->costAdd, pS->costMult, nBase)));
    D2cFreeItem(pSetItem);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: c6 items a large repair takes the quest repair multiply after dividing") {
    ENGINE_TEST_REQUIRE_DATA();
    // Repair at no durability is the whole price (cost * defense / maxac, here six times the
    // cost); repmult, then the completed quest's questrepmult, each divide by 1024 first past
    // 0xffff.
    const D2NpcTxt * pNpc = Charsi();
    REQUIRE(pNpc->questflag[0] != 0);
    REQUIRE(pNpc->questrepmult[0] != 0);
    const int nBase = D2cItemTxt("xlt")->dwCost * 6;
    const int nRepair = Scale(pNpc->repMult, nBase);
    REQUIRE(nRepair > 0xffff);
    Quests q;
    D2Common::QuestRecord::SetQuestState(&q.tBuf, (eD2Quests)pNpc->questflag[0], QUESTSTATE_Completed);
    D2UnitStrc * pPlayer = D2cNewUnit(UNIT_PLAYER, 0);
    Stat(pPlayer, UNITSTAT_level, 10);
    D2UnitStrc * pCoat = NewCoat(QUALITY_NORMAL);
    Stat(pCoat, UNITSTAT_armorclass, D2cItemTxt("xlt")->dwMaxAc * 6);
    Stat(pCoat, UNITSTAT_maxdurability, 100);
    Stat(pCoat, UNITSTAT_durability, 0);
    REQUIRE(CItems::CanBeRepaired(pCoat) == 1u);
    CHECK(CItems::CalcTransactionCost(pPlayer, pCoat, 0, &q.tBuf, kCharsi, kTypeRepair) ==
          Scale(pNpc->questrepmult[0], nRepair));
    D2cFreeItem(pCoat);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: c6 items stat costs shift a value and take a skill event's level") {
    ENGINE_TEST_REQUIRE_DATA();
    // AddStatCostsToPrices (00171d23): a stat with a valshift adds its value shifted down; an
    // encode-2 stat (skill on an event) costs by its layer's skill level with the skill's columns.
    int nShifted = -1;
    for (int i = 0; i < D2cTables()->nTxtItemStatCostSize; ++i) {
        const D2ItemStatCostTxt * p = D2cTables()->pTxtItemStatCost + i;
        if (p->valshift > 0 && p->encode == 0 && p->multiply) {
            nShifted = i;
            break;
        }
    }
    REQUIRE(nShifted >= 0);
    const D2ItemStatCostTxt * pShift = StatCost((eD2UnitStat)nShifted);
    D2UnitStrc * pAxe = D2cNewItemOfCode("hax");
    Mod(pAxe, (eD2UnitStat)nShifted, 10 << pShift->valshift);
    int nSell = 1000;
    int nBuy = 1000;
    int nRepair = 1000;
    CItems::AddStatCostsToPrices(pAxe, &nSell, &nBuy, &nRepair, 1);
    CHECK(nSell == 1000 + pShift->multiply * 1000 * 10 / 1024 + pShift->add);
    CHECK(nBuy == 1000 + 1000 * pShift->multiply * 10 / 1024 + pShift->add);
    CHECK(nRepair == 1000 + 1000 * pShift->multiply * 10 / 1024 + pShift->add);
    D2cFreeItem(pAxe);

    REQUIRE(StatCost(UNITSTAT_item_skillonattack)->encode == 2);
    const int nBits = D2cTables()->nChargedSkillLevelBits;
    const D2SkillsTxt * pNova = D2cTables()->pTxtSkills + 44;   // Frost Nova
    D2UnitStrc * pSword = D2cNewItemOfCode("hax");
    Mod(pSword, UNITSTAT_item_skillonattack, 10, (uint16_t)((44 << nBits) | 5));
    nSell = 1000;
    nBuy = 1000;
    nRepair = 1000;
    CItems::AddStatCostsToPrices(pSword, &nSell, &nBuy, &nRepair, 1);
    CHECK(nSell == 1000 + pNova->costmult * 1000 * 5 / 1024 + pNova->costadd);
    CHECK(nBuy == 1000 + 1000 * pNova->costmult * 5 / 4096 + pNova->costadd);
    D2cFreeItem(pSword);
}

TEST_CASE("d2common: c6 items an ear-flagged item saves its owner in the full layout and reads back") {
    ENGINE_TEST_REQUIRE_DATA();
    // SerializeComplexItem writes an ear's class (3 bits), level (7) and 7-bit name characters for
    // a non-compact item with the body-part flag; DeserializeFromBitBuffer reads them back.
    D2UnitStrc * pAxe = D2cNewItemOfCode("hax");
    REQUIRE(D2cItemTxt("hax")->bCompactSave == 0);
    D2cItemFlag(pAxe, ITEMFLAG_IDENTIFIED);
    D2cItemFlag(pAxe, ITEMFLAG_BODYPART);
    CItems::SetItemDataFileIndex(pAxe, 5);
    CItems::SetItemDataEarLevel(pAxe, 77);
    strcpy(CItems::GetItemDataPlayerName(pAxe), "Gheed");
    D2StatListExStrc * const kSaveForm = reinterpret_cast<D2StatListExStrc *>(static_cast<uintptr_t>(1));
    uint8_t a[0x200];
    memset(a, 0, sizeof(a));
    const int32_t n = CItems::SerializeItem(pAxe, a, sizeof(a), kSaveForm, FALSE, FALSE);
    REQUIRE(n > 0);

    D2UnitStrc * pCopy = D2cNewItemOfCode("hax");
    int nError = -1;
    const int32_t nRead = CItems::LoadFromSaveData(pCopy, a, (size_t)n, 1, nullptr, 0x60, &nError);
    CHECK(nError == 0);
    CHECK(nRead == n);
    CHECK(CItems::CheckItemFlag(pCopy, ITEMFLAG_BODYPART, 0, (char *)"") != 0);
    CHECK(CItems::GetItemDataFileIndex(pCopy) == 5);
    CHECK(CItems::GetItemDataEarLevel(pCopy) == 77);
    CHECK(strcmp(CItems::GetItemDataPlayerName(pCopy), "Gheed") == 0);
    uint8_t b[0x200];
    memset(b, 0, sizeof(b));
    CHECK(CItems::SerializeItem(pCopy, b, sizeof(b), kSaveForm, FALSE, FALSE) == n);
    CHECK(memcmp(a, b, sizeof(a)) == 0);
    D2cFreeItem(pCopy);
    D2cFreeItem(pAxe);
}

TEST_CASE("d2common: c6 items 0x48..0x56 streams move the prefix id by each version's offset") {
    ENGINE_TEST_REQUIRE_DATA();
    // DeserializeFromBitBuffer (001768b4): a stored prefix id gains the prefix table offset less
    // 0x295 (0x48..0x52), 0x2a2 (0x53, 0x54) or 0x2a3 (0x55..0x57); before 0x57 there is no realm
    // flag. Version 0x48 also reads a charged skill in 29 bits (<= 0x49).
    D2MagicAffixTableStrc * pAffixes = ItemTbls::MagicAffixesGetTableInfo();
    const int nPrefixOffset = (int)(pAffixes->pPrefixStart - pAffixes->pTable);
    const struct {
        uint32_t nVersion;
        int nDelta;
    } aCases[] = {{0x48, 0x295}, {0x49, 0x295}, {0x53, 0x2a2}, {0x54, 0x2a2}, {0x55, 0x2a3}, {0x56, 0x2a3}};
    for (int i = 0; i < (int)_countof(aCases); ++i) {
        CAPTURE(aCases[i].nVersion);
        Writer w;
        Header(w, ITEMFLAG_IDENTIFIED, "hax", 12, QUALITY_MAGIC);
        w.Put(0, 1);          // no automagic
        w.Put(0x300, 11);     // prefix
        w.Put(6, 11);         // suffix
        w.Put((uint32_t)StatCost(UNITSTAT_maxdurability)->saveAdd[1], StatCost(UNITSTAT_maxdurability)->saveBits[1]);
        if (aCases[i].nVersion <= 0x49) {
            w.Put(UNITSTAT_item_charged_skill, 9);
            w.Put(42 | (5u << 9) | (7u << 14) | (15u << 22), 29);   // Static Field 5, 7 of 15
        }
        w.Put(0x1ff, 9);
        int32_t nRead = 0;
        int nError = -1;
        D2UnitStrc * pItem = Load(w, aCases[i].nVersion, &nRead, &nError);
        CHECK(nError == 0);
        CHECK(nRead == w.Size());
        CHECK(CItems::GetMagicPrefix(pItem, 0) == (uint16_t)(0x300 + nPrefixOffset - aCases[i].nDelta));
        CHECK(CItems::GetMagicSuffix(pItem, 0) == 6);
        if (aCases[i].nVersion <= 0x49) {
            const int nLevelBits = D2cTables()->nChargedSkillLevelBits;
            CHECK(ModOf(pItem, UNITSTAT_item_charged_skill, (uint16_t)((42 << nLevelBits) | 5)) == ((15 << 8) | 7));
        }
        D2cFreeItem(pItem);
    }
}

TEST_CASE("d2common: c6 items a 0x5c stream puts the monster-type stats on class-skill layers 5 and 6") {
    ENGINE_TEST_REQUIRE_DATA();
    // Before 0x5d, stat ids 179 and 180 (attack/damage vs montype) are 3-bit druid and assassin
    // class skills (item_addclassskills layers 5 and 6).
    Writer w;
    Header(w, ITEMFLAG_IDENTIFIED, "hax", 9, QUALITY_NORMAL);
    w.Put(0, 1);          // no automagic
    w.Put(0, 1);          // no realm data
    w.Put((uint32_t)StatCost(UNITSTAT_maxdurability)->saveAdd[1], StatCost(UNITSTAT_maxdurability)->saveBits[1]);
    w.Put(UNITSTAT_attack_vs_montype, 9);
    w.Put(3, 3);
    w.Put(UNITSTAT_damage_vs_montype, 9);
    w.Put(1, 3);
    w.Put(0x1ff, 9);
    int32_t nRead = 0;
    int nError = -1;
    D2UnitStrc * pItem = Load(w, 0x5c, &nRead, &nError);
    CHECK(nError == 0);
    CHECK(nRead == w.Size());
    CHECK(ModOf(pItem, UNITSTAT_item_addclassskills, 5) == 3);
    CHECK(ModOf(pItem, UNITSTAT_item_addclassskills, 6) == 1);
    CHECK(ModOf(pItem, UNITSTAT_attack_vs_montype) == 0);
    CHECK(ModOf(pItem, UNITSTAT_item_allskills) == 0);
    D2cFreeItem(pItem);
}

TEST_CASE("d2common: c6 items armor durability is 8 bits before 0x60") {
    ENGINE_TEST_REQUIRE_DATA();
    // From 0x5d the new save columns (index 0) are used, but durability stays 8 bits up to 0x5f.
    const D2ItemStatCostTxt * pAc = StatCost(UNITSTAT_armorclass);
    const D2ItemStatCostTxt * pMax = StatCost(UNITSTAT_maxdurability);
    const D2ItemStatCostTxt * pDur = StatCost(UNITSTAT_durability);
    REQUIRE(pDur->saveBits[0] != 8);
    Writer w;
    Header(w, ITEMFLAG_IDENTIFIED, "cap", 3, QUALITY_NORMAL);
    w.Put(0, 1);          // no automagic
    w.Put(0, 1);          // no realm data
    w.Put((uint32_t)(4 + pAc->saveAdd[0]), pAc->saveBits[0]);
    w.Put((uint32_t)(12 + pMax->saveAdd[0]), pMax->saveBits[0]);
    w.Put((uint32_t)(7 + pDur->saveAdd[0]), 8);
    w.Put(0x1ff, 9);
    int32_t nRead = 0;
    int nError = -1;
    D2UnitStrc * pCap = Load(w, 0x5d, &nRead, &nError);
    CHECK(nError == 0);
    CHECK(nRead == w.Size());
    CHECK(SE::GetUnitStat(pCap, UNITSTAT_armorclass, 0) == 4);
    CHECK(SE::GetUnitStat(pCap, UNITSTAT_maxdurability, 0) == 12);
    CHECK(SE::GetUnitStat(pCap, UNITSTAT_durability, 0) == 7);
    D2cFreeItem(pCap);
}

TEST_CASE("d2common: c6 items a stream with strength twice in a row is refused") {
    ENGINE_TEST_REQUIRE_DATA();
    // The stat loop stops with an error when strength follows strength (a corrupt stream).
    const D2ItemStatCostTxt * pMax = StatCost(UNITSTAT_maxdurability);
    const D2ItemStatCostTxt * pStr = StatCost(UNITSTAT_strength);
    Writer w;
    Header(w, ITEMFLAG_IDENTIFIED, "hax", 9, QUALITY_NORMAL);
    w.Put(0, 1);          // no automagic
    w.Put(0, 1);          // no realm data
    w.Put((uint32_t)pMax->saveAdd[0], pMax->saveBits[0]);
    w.Put(UNITSTAT_strength, 9);
    w.Put((uint32_t)(5 + pStr->saveAdd[0]), pStr->saveBits[0]);
    w.Put(UNITSTAT_strength, 9);
    w.Put((uint32_t)(5 + pStr->saveAdd[0]), pStr->saveBits[0]);
    w.Put(0x1ff, 9);
    int32_t nRead = 0;
    int nError = 0;
    D2UnitStrc * pItem = Load(w, 0x60, &nRead, &nError);
    CHECK(nError == 1);
    D2cFreeItem(pItem);
}

TEST_CASE("d2common: c6 items item data calls skip units that are not items") {
    // CreateDataItem (0016f7e7) and Free (0016f876) act only on items.
    D2cTestUnit * pMon = D2cMakeUnit(UNIT_MONSTER);
    CItems::CreateDataItem(nullptr, &pMon->u);
    CHECK(pMon->u.pUnitData.pUnitDataItem == nullptr);
    CItems::Free(nullptr, &pMon->u);
    CHECK(pMon->u.pUnitData.pUnitDataItem == nullptr);
    free(pMon);
}

TEST_CASE("d2common: c6 items a unique id past the table loads as no unique, a missing set item is refused") {
    ENGINE_TEST_REQUIRE_DATA();
    // DeserializeFromBitBuffer: a unique's 12-bit id at or past uniqueitems.txt's size becomes -1;
    // a set id with no setitems.txt row (from 0x5d) or no sets.txt row (before) is an error.
    REQUIRE(D2cTables()->nTxtUniqueItemsSize < 0xfff);
    const D2ItemStatCostTxt * pMax = StatCost(UNITSTAT_maxdurability);
    {
        Writer w;
        Header(w, ITEMFLAG_IDENTIFIED, "hax", 9, QUALITY_UNIQUE);
        w.Put(0, 1);          // no automagic
        w.Put(0xfff, 12);
        w.Put(0, 1);          // no realm data
        w.Put((uint32_t)pMax->saveAdd[0], pMax->saveBits[0]);
        w.Put(0x1ff, 9);
        int32_t nRead = 0;
        int nError = -1;
        D2UnitStrc * pItem = Load(w, 0x60, &nRead, &nError);
        CHECK(nError == 0);
        CHECK(nRead == w.Size());
        CHECK(CItems::GetItemDataFileIndex(pItem) == -1);
        D2cFreeItem(pItem);
    }
    const uint32_t aVersions[] = {0x60, 0x5c};
    for (int i = 0; i < (int)_countof(aVersions); ++i) {
        CAPTURE(aVersions[i]);
        REQUIRE(ItemTbls::GetSetItemsLine(0xfff) == nullptr);
        REQUIRE(ItemTbls::GetSetsLine(0xfff) == nullptr);
        Writer w;
        Header(w, ITEMFLAG_IDENTIFIED, "hax", 9, QUALITY_SET);
        w.Put(0, 1);          // no automagic
        w.Put(0xfff, 12);
        w.Put(0, 1);
        w.Put((uint32_t)pMax->saveAdd[0], pMax->saveBits[0]);
        w.Put(0, 5);
        w.Put(0x1ff, 9);
        int32_t nRead = 0;
        int nError = 0;
        D2UnitStrc * pItem = Load(w, aVersions[i], &nRead, &nError);
        CHECK(nError == 1);
        D2cFreeItem(pItem);
    }
}

TEST_CASE("d2common: c6 items a compact item reports no socketed items") {
    ENGINE_TEST_REQUIRE_DATA();
    // LoadFromSaveData (00176299): the compact path zeroes the socketed item count it is given.
    REQUIRE(D2cItemTxt("tsc")->bCompactSave != 0);
    D2UnitStrc * pScroll = D2cNewItemOfCode("tsc");
    D2cItemFlag(pScroll, ITEMFLAG_IDENTIFIED);
    D2StatListExStrc * const kSaveForm = reinterpret_cast<D2StatListExStrc *>(static_cast<uintptr_t>(1));
    uint8_t a[0x100];
    memset(a, 0, sizeof(a));
    const int32_t n = CItems::SerializeItem(pScroll, a, sizeof(a), kSaveForm, FALSE, FALSE);
    REQUIRE(n > 0);
    D2UnitStrc * pCopy = D2cNewItemOfCode("tsc");
    uint32_t nSockets = 99;
    int nError = -1;
    CHECK(CItems::LoadFromSaveData(pCopy, a, (size_t)n, 1, &nSockets, 0x60, &nError) == n);
    CHECK(nError == 0);
    CHECK(nSockets == 0u);
    CHECK(pCopy->nClassId == pScroll->nClassId);
    D2cFreeItem(pCopy);
    D2cFreeItem(pScroll);
}

TEST_CASE("d2common: c6 items a worn throwing stack short of full is restocked by repair all") {
    ENGINE_TEST_REQUIRE_DATA();
    // CalcRepairAllCost (00175623): a replenishable stack below its max stack needs repair; its
    // type-3 price is the repair of the missing count (cost * repmult / 1024 each). A stack above
    // its maximum is sold at its whole count but bought as a full stack.
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    const char * aCodes[] = {"tkf", "bkf", "tax", "bal", "jav", "pil", "ssp", "glv", "tsp", "9tk", "9ta"};
    const char * szCode = nullptr;
    for (int i = 0; i < (int)_countof(aCodes) && !szCode; ++i) {
        const D2ItemsTxt * p = D2cItemTxt(aCodes[i]);
        if (p && p->bStackable && pNpc->repMult * (int)p->dwCost / 1024 > 0 && p->dwMaxStack > 4) {
            szCode = aCodes[i];
        }
    }
    REQUIRE(szCode != nullptr);
    CAPTURE(szCode);
    D2UnitStrc * pPlayer = D2cNewUnit(UNIT_PLAYER, 0, 1, kD2cInventory);
    Stat(pPlayer, UNITSTAT_level, 10);
    Stat(pPlayer, UNITSTAT_strength, 200);
    Stat(pPlayer, UNITSTAT_dexterity, 200);
    D2UnitStrc * pKnives = D2cNewItemOfCode(szCode);
    D2cItemFlag(pKnives, ITEMFLAG_IDENTIFIED);
    REQUIRE(CItems::CanBeRepaired(pKnives) == 1u);
    const int nMax = CItems::GetMaxStack(pKnives);
    const int nCost = D2cItemTxt(szCode)->dwCost;
    Stat(pKnives, UNITSTAT_quantity, nMax - 4);
    D2cWear(pPlayer, pKnives, BODYLOC_R_ARM);
    CHECK(CItems::CalcRepairAllCost(nullptr, pPlayer, kCharsi, 0, &q.tBuf, nullptr) == pNpc->repMult * nCost / 1024 * 4);

    Stat(pKnives, UNITSTAT_quantity, nMax + 10);
    CHECK(Sell(pPlayer, pKnives, q) == pNpc->sellMult * nCost / 1024 * (nMax + 10));
    int nBuy = nMax * (pNpc->buyMult * nCost / 1024);
    if (nBuy > pNpc->maxBuy[0]) {
        nBuy = pNpc->maxBuy[0];
    }
    CHECK(CItems::CalcTransactionCost(pPlayer, pKnives, 0, &q.tBuf, kCharsi, 1) == (nBuy < 1 ? 1 : nBuy));
    D2cFreeItem(pKnives);
    D2cFreeUnit(pPlayer);
}
