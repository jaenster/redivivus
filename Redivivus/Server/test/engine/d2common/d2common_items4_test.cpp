// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item helpers, fourth part (Items/Items.cpp): item colours (affix, unique, set, gem
// and state transforms), weapon attack speed, items.txt formulas, the stat and charge parts of an
// NPC price and the CalcTransactionCost cases the earlier files leave out (ears, body parts, class
// items, staff mods, socketed items, stacks, prices past 0xffff), and the equip checks for
// socketed stats, mercenaries and books. Expected values are worked out from the decompiled
// formulas over the loaded items.txt, skills.txt, itemstatcost.txt, npc.txt and monstats.txt rows.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2BitBufferStrc.h"
#include "Source/D2Common/D2MagicAffixTxt.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2CMP/Pallete.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace ItemTbls = D2Common::DATATBLS::ItemTbls;
namespace MonTbls = D2Common::DATATBLS::MonsterTbls;

namespace {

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

void Stat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    SE::SetUnitStat(pUnit, eStat, nValue, nLayer);
}

void Flag(D2UnitStrc * pItem, eD2ItemFlag eFlag, bool bSet = true) {
    CItems::EditItemDataItemFlag(pItem, eFlag, bSet ? TRUE : FALSE);
}

// A stat in the item's affix list (state none, flag 0x40), where the price and charge code look.
void Mod(D2UnitStrc * pItem, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    D2StatListExStrc * p = SE::GetStatListByStateOrFlagsIfNotExists(pItem, STATE_none, 0x40);
    if (!p) {
        p = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0x40, 0, UNIT_ITEM, 1);
        SE::AttachStatListToUnit(pItem, p, 1);
    }
    SE::SetStatValue(p, eStat, nValue, nLayer);
}

D2UnitStrc * NewPlayer(int nClass, int nLevel, int nStr, int nDex, bool bInventory = false) {
    D2UnitStrc * p = D2cNewUnit(UNIT_PLAYER, nClass, 1, bInventory ? kD2cInventory : 0);
    Stat(p, UNITSTAT_level, nLevel);
    Stat(p, UNITSTAT_strength, nStr);
    Stat(p, UNITSTAT_dexterity, nDex);
    return p;
}

void Socket(D2UnitStrc * pItem, D2UnitStrc * pChild) {
    if (!pItem->pInventory) {
        REQUIRE(Inv::CreatePlayerInventory(nullptr, pItem) != nullptr);
    }
    REQUIRE(Inv::PutItemInInventory(pItem->pInventory, pChild, 1) == 1);
}

void Wear(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)1;   // itemmodes: equip
    REQUIRE(Inv::GetItemAtBodyLoc(pPlayer->pInventory, pItem, nLoc) == 1);
}

const D2SkillsTxt * SkillTxt(int nSkill) {
    return Tables()->pTxtSkills + nSkill;
}

const D2ItemStatCostTxt * StatCost(eD2UnitStat eStat) {
    const D2ItemStatCostTxt * p = D2Common::DATATBLS::ItemStats::ItemStatCostGetLine(eStat);
    REQUIRE(p != nullptr);
    return p;
}

int32_t Mul1024(int32_t nMult, int32_t nPrice) {
    return nMult * nPrice / 1024;
}

// CalcTransactionCost's NPC multiply: past 0xffff it divides first.
int32_t NpcMul(int32_t nMult, int32_t nPrice) {
    return nPrice > 0xffff && nMult ? nPrice / 1024 * nMult : nMult * nPrice / 1024;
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
const int kTypeSell = 0;   // CalcTransactionCost types: 0 what the NPC asks, 1 what it pays,
const int kTypeBuy = 1;    // 3 repair
const int kTypeRepair = 3;

const D2NpcTxt * Charsi() {
    const D2NpcTxt * p = MonTbls::NpcGetLine(kCharsi);
    REQUIRE(p != nullptr);
    return p;
}

int32_t Price(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nType, Quests & q, int nDifficulty = 0) {
    return CItems::CalcTransactionCost(pPlayer, pItem, nDifficulty, &q.tBuf, kCharsi, nType);
}

// CalcChargedSkillPriceModifier's cost of the missing charges of one charged skill.
int32_t ChargeCost(int nSkill, int nLevel, int nCharges, int nMax, int nMult) {
    const D2SkillsTxt * p = SkillTxt(nSkill);
    const int nTerm = nLevel + 2 * (p->reqlevel / 6) + 2;
    int nCost;
    if (nTerm * nMult > 0xffff && p->costmult) {
        nCost = nTerm * nMult / 1024 * p->costmult + p->costadd;
    } else {
        nCost = p->costmult * nTerm * nMult / 1024 + p->costadd;
    }
    return (nMax - nCharges) * nCost / nMax;
}

uint16_t ChargeLayer(int nSkill, int nLevel) {
    return (uint16_t)((nSkill << Tables()->nChargedSkillLevelBits) | nLevel);
}

// The first affix row (from pFrom up to pTo) with a transform colour.
const D2MagicAffixTxt * FindColoured(const D2MagicAffixTxt * pFrom, const D2MagicAffixTxt * pTo) {
    for (const D2MagicAffixTxt * p = pFrom; p < pTo; ++p) {
        if (p->transformcolor != 0xff) {
            return p;
        }
    }
    return nullptr;
}

int AffixIndex(const D2MagicAffixTxt * pRow) {
    return (int)(pRow - ItemTbls::MagicAffixesGetTableInfo()->pTable) + 1;
}

// sCheckItemQualityCode: the palette set in bits 5..7 and the colour below, for a set 1..8 and a
// colour under 21; 0 otherwise.
char ColourCode(int nSet, int nColour) {
    if (nSet <= 0 || nSet >= 9 || nColour < 0 || nColour >= 0x15) {
        return '\0';
    }
    return (char)(uint8_t)((nColour & 0x1f) + (nSet << 5));
}

}  // namespace

TEST_CASE("d2common: the unused item callbacks Unknown2..5 always answer no") {
    CHECK(CItems::Unknown2(nullptr, nullptr) == 0);
    CHECK(CItems::Unknown3(nullptr, nullptr) == 0);
    CHECK(CItems::Unknown4(nullptr, nullptr) == 0);
    CHECK(CItems::Unknown5(nullptr, nullptr) == 0);
}

TEST_CASE("d2common: an affix colour tints an item in its palette set") {
    ENGINE_TEST_REQUIRE_DATA();
    // GetItemColor (00174e30): magic and rare items take the first coloured suffix, then the first
    // coloured prefix, then the automagic affix; the palette is items.txt transform (character)
    // or invtrans (inventory) with the affix's transformcolor row.
    const D2ItemsTxt * pAxeTxt = Txt("hax");
    REQUIRE(pAxeTxt->bTransform > 0);
    D2MagicAffixTableStrc * pInfo = ItemTbls::MagicAffixesGetTableInfo();
    const D2MagicAffixTxt * pSuffix = FindColoured(pInfo->pSuffixStart, pInfo->pPrefixStart);
    const D2MagicAffixTxt * pPrefix = FindColoured(pInfo->pPrefixStart, pInfo->pAutoMagicStart);
    const D2MagicAffixTxt * pAuto = FindColoured(pInfo->pAutoMagicStart, pInfo->pTable + pInfo->nSize);
    REQUIRE(pSuffix != nullptr);
    REQUIRE(pPrefix != nullptr);
    const int nSuffixColour = pSuffix->transformcolor;
    const int nPrefixColour = pPrefix->transformcolor;

    D2UnitStrc * pAxe = NewItem("hax", QUALITY_MAGIC);
    char cColour = 0x7f;
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) == nullptr);   // no affix yet
    CItems::SetMagicSuffix(pAxe, (int16_t)AffixIndex(pSuffix), 1);
    CItems::SetMagixPrefix(pAxe, (int16_t)AffixIndex(pPrefix), 0);
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bTransform, nSuffixColour));
    CHECK(cColour == ColourCode(pAxeTxt->bTransform, nSuffixColour));
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 1) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bInvTrans, nSuffixColour));
    // Without the suffix, the prefix; a rare item reads them the same way.
    CItems::SetMagicSuffix(pAxe, 0, 1);
    CItems::SetItemQuality(pAxe, QUALITY_RARE);
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bTransform, nPrefixColour));
    CHECK(cColour == ColourCode(pAxeTxt->bTransform, nPrefixColour));
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 1) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bInvTrans, nPrefixColour));
    CItems::SetMagixPrefix(pAxe, 0, 0);
    // The automagic affix colours any quality.
    if (pAuto) {
        const int nAutoColour = pAuto->transformcolor;
        CItems::SetItemQuality(pAxe, QUALITY_NORMAL);
        CItems::SetAutoMagic(pAxe, (uint16_t)AffixIndex(pAuto));
        CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) ==
              D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bTransform, nAutoColour));
        CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 1) ==
              D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bInvTrans, nAutoColour));
        CItems::SetAutoMagic(pAxe, 0);
    }
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) == nullptr);
    CHECK(CItems::GetItemColor(nullptr, nullptr, &cColour, 0) == nullptr);
    FreeItem(pAxe);
}

TEST_CASE("d2common: unique and set items take their row's character and inventory transform") {
    ENGINE_TEST_REQUIRE_DATA();
    // uniqueitems.txt / setitems.txt chrtransform and invtransform; a negative one means none.
    const int nUniques = Tables()->nTxtUniqueItemsSize;
    int nUnique = -1;
    int nPlain = -1;
    for (int i = 0; i < nUniques; ++i) {
        const D2UniqueItemsTxt * p = ItemTbls::InvGetUniqueItemsTxtLine(i);
        if (!p || ClassOf("hax") < 0) {
            continue;
        }
        if (nUnique < 0 && p->chrtransform >= 0 && p->invtransform >= 0) {
            nUnique = i;
        }
        if (nPlain < 0 && p->chrtransform < 0 && p->invtransform < 0) {
            nPlain = i;
        }
    }
    REQUIRE(nUnique >= 0);
    const D2UniqueItemsTxt * pRow = ItemTbls::InvGetUniqueItemsTxtLine(nUnique);
    const int nChr = pRow->chrtransform;
    const int nInv = pRow->invtransform;
    const D2ItemsTxt * pAxeTxt = Txt("hax");
    D2UnitStrc * pAxe = NewItem("hax", QUALITY_UNIQUE);
    char cColour = 0;
    CItems::SetItemDataFileIndex(pAxe, (DWORD)nUnique);
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bTransform, nChr));
    CHECK(cColour == ColourCode(pAxeTxt->bTransform, nChr));
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 1) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bInvTrans, nInv));
    if (nPlain >= 0) {
        CItems::SetItemDataFileIndex(pAxe, (DWORD)nPlain);
        CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) == nullptr);
        CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 1) == nullptr);
    }
    CItems::SetItemDataFileIndex(pAxe, (DWORD)-1);   // no row
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) == nullptr);
    CItems::SetItemDataFileIndex(pAxe, (DWORD)nUniques);
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) == nullptr);
    FreeItem(pAxe);

    const int nSets = Tables()->nTxtSetItemsSize;
    int nSet = -1;
    int nPlainSet = -1;
    for (int i = 0; i < nSets; ++i) {
        const D2SetItemsTxt * p = ItemTbls::GetSetItemsLine(i);
        if (nSet < 0 && p->chrtransform >= 0 && p->invtransform >= 0) {
            nSet = i;
        }
        if (nPlainSet < 0 && p->chrtransform < 0 && p->invtransform < 0) {
            nPlainSet = i;
        }
    }
    REQUIRE(nSet >= 0);
    const D2SetItemsTxt * pSetRow = ItemTbls::GetSetItemsLine(nSet);
    const int nSetChr = pSetRow->chrtransform;
    const int nSetInv = pSetRow->invtransform;
    D2UnitStrc * pSetItem = NewItem("hax", QUALITY_SET);
    CItems::SetItemDataFileIndex(pSetItem, (DWORD)nSet);
    CHECK(CItems::GetItemColor(nullptr, pSetItem, &cColour, 0) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bTransform, nSetChr));
    CHECK(CItems::GetItemColor(nullptr, pSetItem, &cColour, 1) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bInvTrans, nSetInv));
    if (nPlainSet >= 0) {
        CItems::SetItemDataFileIndex(pSetItem, (DWORD)nPlainSet);
        CHECK(CItems::GetItemColor(nullptr, pSetItem, &cColour, 0) == nullptr);
        CHECK(CItems::GetItemColor(nullptr, pSetItem, &cColour, 1) == nullptr);
    }
    CItems::SetItemDataFileIndex(pSetItem, (DWORD)nSets);
    CHECK(CItems::GetItemColor(nullptr, pSetItem, &cColour, 0) == nullptr);
    FreeItem(pSetItem);
}

TEST_CASE("d2common: a gem in the first socket tints a normal item") {
    ENGINE_TEST_REQUIRE_DATA();
    // gems.txt transform of the socketed gem (items.txt gemoffset); a rune or nothing: no colour.
    const D2ItemsTxt * pAxeTxt = Txt("hax");
    D2UnitStrc * pAxe = NewItem("hax");
    Stat(pAxe, UNITSTAT_item_numsockets, 2);
    char cColour = 0;
    Flag(pAxe, ITEMFLAG_SOCKETED);
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) == nullptr);   // empty sockets
    D2UnitStrc * pRuby = NewItem("gcr");      // misc.txt Chipped Ruby
    D2GemsTxt * pGem = ItemTbls::GemsGetLine(Txt("gcr")->dwGemOffset);
    REQUIRE(pGem != nullptr);
    const int nGemColour = (uint8_t)pGem->transform;
    Socket(pAxe, pRuby);
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bTransform, nGemColour));
    CHECK(cColour == ColourCode(pAxeTxt->bTransform, nGemColour));
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 1) ==
          D2CMP::Pallete::PaletteGetItemPalette(pAxeTxt->bInvTrans, nGemColour));
    Flag(pAxe, ITEMFLAG_SOCKETED, false);    // the flag gates it
    CHECK(CItems::GetItemColor(nullptr, pAxe, &cColour, 0) == nullptr);
    FreeItem(pRuby);
    FreeItem(pAxe);

    D2UnitStrc * pSword = NewItem("hax");
    Stat(pSword, UNITSTAT_item_numsockets, 1);
    Flag(pSword, ITEMFLAG_SOCKETED);
    D2UnitStrc * pRune = NewItem("r01");
    Socket(pSword, pRune);
    CHECK(CItems::GetItemColor(nullptr, pSword, &cColour, 0) == nullptr);
    FreeItem(pRune);
    FreeItem(pSword);
}

TEST_CASE("d2common: an owner's state with an item transform overrides the item colour") {
    ENGINE_TEST_REQUIRE_DATA();
    // The states listed in the states/item-type table whose states.txt itemtype the item is: the
    // item takes the state's itemtrans row in its transform palette.
    D2UnitStrc * pAxe = NewItem("hax");
    eD2States eState = STATE_none;
    int nTrans = -1;
    for (int i = 0; i < Tables()->nStatesItemTypesDataTblSize; ++i) {
        const eD2States e = (eD2States)Tables()->pStatesItemTypesDataTbl[i];
        const D2StatesTxt * p = D2Common::DATATBLS::DataTbls::StatesGetLine(e);
        if (p && p->itemtrans < 0x15 && CItems::ITEMSIsA(pAxe, (eD2ItemTypes)p->itemtype)) {
            eState = e;
            nTrans = p->itemtrans;
            break;
        }
    }
    REQUIRE(nTrans >= 0);
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    char cColour = 0;
    CHECK(CItems::GetItemColor(pPlayer, pAxe, &cColour, 0) == nullptr);
    SE::SetUnitState(pPlayer, eState, 1);
    CHECK(CItems::GetItemColor(pPlayer, pAxe, &cColour, 0) ==
          D2CMP::Pallete::PaletteGetItemPalette(Txt("hax")->bTransform, nTrans));
    SE::SetUnitState(pPlayer, eState, 0);
    CHECK(CItems::GetItemColor(pPlayer, pAxe, &cColour, 0) == nullptr);
    D2cFreeUnit(pPlayer);
    FreeItem(pAxe);
}

TEST_CASE("d2common: weapon attack speed falls as attack rate rises") {
    ENGINE_TEST_REQUIRE_DATA();
    // CalcWeaponAttackSpeed (00175ee3): (frames << 8) / (animspeed * (100 + ias + attackrate) /
    // 100) for the player's attack-1 animation with the weapon's class. Doubling the rate halves
    // the result (floor of a floor), and a slower weapon (negative attackrate) takes longer.
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pAxe = NewItem("hax");
    const int nBase = CItems::CalcWeaponAttackSpeed(pPlayer, pAxe);
    REQUIRE(nBase > 1);
    CHECK(nBase != 45);   // 45 is the answer when the animation is missing
    Stat(pAxe, UNITSTAT_item_fasterattackrate, 100);
    CHECK(CItems::CalcWeaponAttackSpeed(pPlayer, pAxe) == nBase / 2);
    Stat(pAxe, UNITSTAT_item_fasterattackrate, 0);
    Stat(pAxe, UNITSTAT_attackrate, -50);
    const int nSlow = CItems::CalcWeaponAttackSpeed(pPlayer, pAxe);
    CHECK(nSlow / 2 == nBase);
    FreeItem(pAxe);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: the antidote potion's duration formula is thirty seconds") {
    ENGINE_TEST_REQUIRE_DATA();
    // misc.txt yps (Antidote Potion) len: its effect lasts 30 seconds, 750 frames at 25 per second.
    // Offsets outside the compiled item code give 0.
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pPotion = NewItem("yps");
    const uint32_t nOffset = (uint32_t)Txt("yps")->dwLen;
    CHECK(CItems::EvaluateItemFormula(pPlayer, pPotion, nOffset) == 750u);
    CHECK(CItems::EvaluateItemFormula(pPlayer, pPotion, (uint32_t)Tables()->nItemsCodeSize) == 0u);
    CHECK(CItems::EvaluateItemFormula(pPlayer, pPotion, 0xffffffffu) == 0u);
    FreeItem(pPotion);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: missing charges add to the price by the skill's cost columns") {
    ENGINE_TEST_REQUIRE_DATA();
    // CalcChargedSkillPriceModifier (00171b92): for each charged skill short of its maximum,
    // (max - charges) / max of (level + 2 * (reqlevel / 6) + 2) * mult / 1024 * costmult + costadd.
    D2UnitStrc * pAxe = NewItem("hax");
    CHECK(CItems::CalcChargedSkillPriceModifier(pAxe, 10000) == 0);
    Mod(pAxe, UNITSTAT_item_charged_skill, (15 << 8) | 7, ChargeLayer(42, 5));   // Static Field
    Mod(pAxe, UNITSTAT_item_charged_skill, (10 << 8) | 10, ChargeLayer(54, 3));  // full: no cost
    const int nExpect = ChargeCost(42, 5, 7, 15, 10000);
    CHECK(CItems::CalcChargedSkillPriceModifier(pAxe, 10000) == nExpect);
    CHECK(CItems::CalcChargedSkillPriceModifier(pAxe, 1) == ChargeCost(42, 5, 7, 15, 1));
    Mod(pAxe, UNITSTAT_item_charged_skill, (10 << 8) | 4, ChargeLayer(54, 3));
    CHECK(CItems::CalcChargedSkillPriceModifier(pAxe, 10000) == nExpect + ChargeCost(54, 3, 4, 10, 10000));
    FreeItem(pAxe);
}

TEST_CASE("d2common: stat costs add to the three prices by each stat's encoding") {
    ENGINE_TEST_REQUIRE_DATA();
    // AddStatCostsToPrices (00171d23): a plain stat adds multiply * price * value / 1024 + add
    // (dividing first once price * value passes 0xffff); a charged skill (encode 3) uses the
    // skill's costmult/costadd with its level, the buy price over 4096; each sum is divided by
    // nDivisor.
    const D2ItemStatCostTxt * pStr = StatCost(UNITSTAT_strength);
    const int nMul = pStr->multiply;
    const int nAdd = pStr->add;
    REQUIRE(pStr->valshift == 0);
    D2UnitStrc * pAxe = NewItem("hax");
    Mod(pAxe, UNITSTAT_strength, 5);
    int nSell = 1000;
    int nBuy = 2000;
    int nRepair = 500;
    CItems::AddStatCostsToPrices(pAxe, &nSell, &nBuy, &nRepair, 2);
    CHECK(nSell == 1000 + (nMul * 1000 * 5 / 1024 + nAdd) / 2);
    CHECK(nBuy == 2000 + (2000 * nMul * 5 / 1024 + nAdd) / 2);
    CHECK(nRepair == 500 + (500 * nMul * 5 / 1024 + nAdd) / 2);
    if (nMul) {
        nSell = 70000;
        nBuy = 80000;
        nRepair = 90000;
        CItems::AddStatCostsToPrices(pAxe, &nSell, &nBuy, &nRepair, 1);
        CHECK(nSell == 70000 + 70000 * 5 / 1024 * nMul + nAdd);
        CHECK(nBuy == 80000 + 80000 * 5 / 1024 * nMul + nAdd);
        CHECK(nRepair == 90000 + 90000 * 5 / 1024 * nMul + nAdd);
    }
    FreeItem(pAxe);

    // A charged skill: StatCost(item_charged_skill) has encode 3.
    REQUIRE(StatCost(UNITSTAT_item_charged_skill)->encode == 3);
    D2UnitStrc * pWand = NewItem("hax");
    Mod(pWand, UNITSTAT_item_charged_skill, (20 << 8) | 20, ChargeLayer(42, 6));
    const D2SkillsTxt * pSkill = SkillTxt(42);
    nSell = 1000;
    nBuy = 1000;
    nRepair = 1000;
    CItems::AddStatCostsToPrices(pWand, &nSell, &nBuy, &nRepair, 1);
    CHECK(nSell == 1000 + pSkill->costmult * 1000 * 6 / 1024 + pSkill->costadd);
    CHECK(nBuy == 1000 + 1000 * pSkill->costmult * 6 / 4096 + pSkill->costadd);
    FreeItem(pWand);

    // A by-time stat (encode 4): the average of its packed minimum and maximum, each 10 bits
    // biased by 256 (bits 2..11 and 12..21).
    int nByTime = -1;
    for (int i = 0; i < Tables()->nTxtItemStatCostSize; ++i) {
        const D2ItemStatCostTxt * p = Tables()->pTxtItemStatCost + i;
        if (p->encode == 4 && p->valshift == 0) {
            nByTime = i;
            break;
        }
    }
    REQUIRE(nByTime >= 0);
    const D2ItemStatCostTxt * pTime = StatCost((eD2UnitStat)nByTime);
    D2UnitStrc * pCap = NewItem("hax");
    Mod(pCap, (eD2UnitStat)nByTime, 1 | ((10 + 256) << 2) | ((30 + 256) << 12));
    nSell = 1000;
    nBuy = 1000;
    nRepair = 1000;
    CItems::AddStatCostsToPrices(pCap, &nSell, &nBuy, &nRepair, 1);
    CHECK(nSell == 1000 + pTime->multiply * 1000 * 20 / 1024 + pTime->add);
    FreeItem(pCap);

    // Encode 1: the stat's layer is a skill.
    int nSkillStat = -1;
    for (int i = 0; i < Tables()->nTxtItemStatCostSize; ++i) {
        const D2ItemStatCostTxt * p = Tables()->pTxtItemStatCost + i;
        if (p->encode == 1 && p->valshift == 0) {
            nSkillStat = i;
            break;
        }
    }
    if (nSkillStat >= 0) {
        D2UnitStrc * pItem = NewItem("hax");
        Mod(pItem, (eD2UnitStat)nSkillStat, 3, 36);
        nSell = 1000;
        nBuy = 1000;
        nRepair = 1000;
        CItems::AddStatCostsToPrices(pItem, &nSell, &nBuy, &nRepair, 1);
        const D2SkillsTxt * pBolt = SkillTxt(36);
        CHECK(nSell == 1000 + pBolt->costmult * 1000 * 3 / 1024 + pBolt->costadd);
        CHECK(nBuy == 1000 + 1000 * pBolt->costmult * 3 / 4096 + pBolt->costadd);
        FreeItem(pItem);
    }
}

TEST_CASE("d2common: an ear sells by its level and a body part by its monster's level") {
    ENGINE_TEST_REQUIRE_DATA();
    // CalcTransactionCost (0062efb0): an ear is earlevel * cost; a body part (type body) is cost +
    // 8 * the monster's monstats.txt level in this difficulty.
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pEar = NewItem("ear");
    Flag(pEar, ITEMFLAG_BODYPART);
    CItems::SetItemDataEarLevel(pEar, 30);
    const int nEarBase = 30 * Txt("ear")->dwCost;
    REQUIRE(nEarBase <= 0xffff);
    const int nEarSell = Mul1024(pNpc->sellMult, nEarBase);
    CHECK(Price(pPlayer, pEar, kTypeSell, q) == (nEarSell < 1 ? 1 : nEarSell));
    FreeItem(pEar);

    const int32_t nBody = ClassOf("hrt");   // misc.txt Heart
    REQUIRE(nBody >= 0);
    D2UnitStrc * pHeart = NewItemOfClass(nBody);
    REQUIRE(CItems::ITEMSIsA(pHeart, ITEMTYPE_BodyPart) != 0u);
    CItems::SetItemDataFileIndex(pHeart, 0);
    const D2MonStatsTxt * pMon = MonTbls::MonStatsGetLine(0);
    REQUIRE(pMon != nullptr);
    for (int nDiff = 0; nDiff < (int)_countof(pMon->aLevel); ++nDiff) {
        CAPTURE(nDiff);
        const int nBase = Txt("hrt")->dwCost + 8 * pMon->aLevel[nDiff];
        const int nSell = Mul1024(pNpc->sellMult, nBase);
        CHECK(Price(pPlayer, pHeart, kTypeSell, q, nDiff) == (nSell < 1 ? 1 : nSell));
    }
    FreeItem(pHeart);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: class items, socketed items and staff mods change an npc price") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    // itemtypes.txt h2h has class ass: the NPC pays a quarter.
    D2UnitStrc * pKatar = NewItem("ktr");
    const int nKatarCost = Txt("ktr")->dwCost;
    CHECK(Price(pPlayer, pKatar, kTypeBuy, q) == Mul1024(pNpc->buyMult, nKatarCost / 4));
    CHECK(Price(pPlayer, pKatar, kTypeSell, q) == Mul1024(pNpc->sellMult, nKatarCost));
    FreeItem(pKatar);

    // Socketed items add half their cost each (sAddInventoryValueToTotal).
    D2UnitStrc * pAxe = NewItem("hax");
    Stat(pAxe, UNITSTAT_item_numsockets, 2);
    D2UnitStrc * pEl = NewItem("r01");
    D2UnitStrc * pTir = NewItem("r03");
    Socket(pAxe, pEl);
    Socket(pAxe, pTir);
    const int nSocketed = Txt("hax")->dwCost + Txt("r01")->dwCost / 2 + Txt("r03")->dwCost / 2;
    REQUIRE(nSocketed <= 0xffff);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == Mul1024(pNpc->sellMult, nSocketed));
    FreeItem(pTir);
    FreeItem(pEl);
    FreeItem(pAxe);

    // A normal wand (itemtypes.txt wand staffmods nec) with +2 to a skill: (2 * 2 - 1) times the
    // skill's costadd + costmult * price / 1024 (sCalcStaffModsPriceModifier, 00173a13).
    D2UnitStrc * pWand = NewItem("wnd");
    const int nWandCost = Txt("wnd")->dwCost;
    const D2SkillsTxt * pSkill = SkillTxt(66);   // Amplify Damage
    Mod(pWand, UNITSTAT_item_singleskill, 2, 66);
    const int nWandBase = nWandCost + 3 * (pSkill->costadd + pSkill->costmult * nWandCost / 1024);
    CHECK(Price(pPlayer, pWand, kTypeSell, q) == NpcMul(pNpc->sellMult, nWandBase));
    // Magic and unidentified: no staff mods (they count only once a magic item is identified).
    CItems::SetItemQuality(pWand, QUALITY_MAGIC);
    CHECK(Price(pPlayer, pWand, kTypeSell, q) == Mul1024(pNpc->sellMult, nWandCost));
    Flag(pWand, ITEMFLAG_IDENTIFIED);
    CHECK(Price(pPlayer, pWand, kTypeSell, q) > NpcMul(pNpc->sellMult, nWandBase));   // + stat costs
    FreeItem(pWand);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: an ethereal item at no durability is worth 1 to the npc") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pAxe = NewItem("hax");
    Flag(pAxe, ITEMFLAG_ETHEREAL);
    Stat(pAxe, UNITSTAT_maxdurability, 28);
    Stat(pAxe, UNITSTAT_durability, 10);
    const int nCost = Txt("hax")->dwCost;
    CHECK(Price(pPlayer, pAxe, kTypeBuy, q) == Mul1024(pNpc->buyMult, nCost / 4));
    Stat(pAxe, UNITSTAT_durability, 0);
    CHECK(Price(pPlayer, pAxe, kTypeBuy, q) == 1);
    FreeItem(pAxe);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: a price past 0xffff divides before each multiply and caps at maxbuy") {
    ENGINE_TEST_REQUIRE_DATA();
    // Armor is priced cost * defense / maxac; a huge defense makes it large. Past 0xffff each
    // multiply is price / 1024 * mult; what the NPC pays stops at npc.txt max buy.
    const D2NpcTxt * pNpc = Charsi();
    const D2ItemsTxt * pCapTxt = Txt("cap");
    REQUIRE(pCapTxt->dwMaxAc > 0);
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pCap = NewItem("cap");
    Stat(pCap, UNITSTAT_armorclass, 30000);
    const int nBase = pCapTxt->dwCost * 30000 / pCapTxt->dwMaxAc;
    REQUIRE(nBase > 0xffff);
    const int nSell = NpcMul(pNpc->sellMult, nBase);
    CHECK(Price(pPlayer, pCap, kTypeSell, q) == nSell);
    int nBuy = nBase > 0xffff && pNpc->sellMult ? nBase / 1024 * pNpc->buyMult : Mul1024(pNpc->buyMult, nBase);
    if (nBuy > pNpc->maxBuy[0]) {
        nBuy = pNpc->maxBuy[0];
    }
    CHECK(Price(pPlayer, pCap, kTypeBuy, q) == nBuy);
    CHECK(Price(pPlayer, pCap, kTypeBuy, q) <= pNpc->maxBuy[0]);
    // A completed quest of the NPC's: its multipliers on the large prices.
    if (pNpc->questflag[0]) {
        D2Common::QuestRecord::SetQuestState(&q.tBuf, (eD2Quests)pNpc->questflag[0], QUESTSTATE_Completed);
        CHECK(Price(pPlayer, pCap, kTypeSell, q) == NpcMul(pNpc->questsellmult[0], nSell));
    }
    FreeItem(pCap);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: a stack of throwing knives is repaired by the missing count") {
    ENGINE_TEST_REQUIRE_DATA();
    // Stackable and repairable (identified tkf, replenishable): sell = cost * quantity; repair =
    // cost * (max - quantity); buy = max * cost less that repair (all after the NPC multiply).
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    // The first throwing stack whose per-item repair is at least 1 at this NPC.
    const char * aCodes[] = {"tkf", "bkf", "tax", "bal", "jav", "pil", "ssp", "glv", "tsp", "9tk", "9ta"};
    const char * szCode = nullptr;
    for (int i = 0; i < (int)_countof(aCodes) && !szCode; ++i) {
        const D2ItemsTxt * p = Txt(aCodes[i]);
        if (p && p->bStackable && Mul1024(pNpc->repMult, p->dwCost) > 0 && p->dwMaxStack > 4) {
            szCode = aCodes[i];
        }
    }
    REQUIRE(szCode != nullptr);
    CAPTURE(szCode);
    D2UnitStrc * pKnives = NewItem(szCode);
    Flag(pKnives, ITEMFLAG_IDENTIFIED);
    REQUIRE(CItems::CanBeRepaired(pKnives) == 1u);
    const int nMax = CItems::GetMaxStack(pKnives);
    REQUIRE(nMax > 4);
    const int nQty = nMax - 4;
    Stat(pKnives, UNITSTAT_quantity, nQty);
    const int nCost = Txt(szCode)->dwCost;
    const int nRepairEach = Mul1024(pNpc->repMult, nCost);
    const int nRepair = nRepairEach * 4;
    CHECK(Price(pPlayer, pKnives, kTypeSell, q) == Mul1024(pNpc->sellMult, nCost) * nQty);
    int nBuy = nMax * Mul1024(pNpc->buyMult, nCost) - nRepair;
    if (nBuy > pNpc->maxBuy[0]) {
        nBuy = pNpc->maxBuy[0];
    }
    CHECK(Price(pPlayer, pKnives, kTypeBuy, q) == (nBuy < 1 ? 1 : nBuy));
    CHECK(Price(pPlayer, pKnives, kTypeRepair, q) == (nRepair < 1 ? 1 : nRepair));
    // Self-replenishing: no repair, the NPC pays for a full stack.
    Stat(pKnives, UNITSTAT_item_replenish_quantity, 1);
    CHECK(Price(pPlayer, pKnives, kTypeRepair, q) == 1);
    Stat(pKnives, UNITSTAT_item_replenish_quantity, 0);
    // item_reducedprices takes its percent off the repair too.
    Stat(pPlayer, UNITSTAT_item_reducedprices, 25);
    CHECK(Price(pPlayer, pKnives, kTypeRepair, q) == nRepair - nRepair * 25 / 100);
    Stat(pPlayer, UNITSTAT_item_reducedprices, 0);
    FreeItem(pKnives);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: repairing an item recharges its charged skills at their cost") {
    ENGINE_TEST_REQUIRE_DATA();
    // At full durability only the charges cost: CalcChargedSkillPriceModifier(item, 10000).
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pAxe = NewItem("hax");
    Flag(pAxe, ITEMFLAG_IDENTIFIED);
    Stat(pAxe, UNITSTAT_maxdurability, 28);
    Stat(pAxe, UNITSTAT_durability, 28);
    Mod(pAxe, UNITSTAT_item_charged_skill, (15 << 8) | 7, ChargeLayer(42, 5));
    CHECK(CItems::CanBeRepaired(pAxe) == 1u);
    const int nCharges = ChargeCost(42, 5, 7, 15, 10000);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == (nCharges < 1 ? 1 : nCharges));
    // An ethereal item is never recharged by the price (and cannot be repaired at all).
    Flag(pAxe, ITEMFLAG_ETHEREAL);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == 0);
    FreeItem(pAxe);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: equip checks leave out the strength and dexterity of socketed items") {
    ENGINE_TEST_REQUIRE_DATA();
    // CheckEquipRequirements (00627ff0) with bIncludeSocketedStats: for a worn item, the player's
    // strength less what its socketed items give must still meet the requirement; dexterity the
    // same for any item.
    const D2ItemsTxt * pTxt = Txt("2hs");
    const int nReqStr = pTxt->nReqStr;
    const int nReqDex = pTxt->wReqDex;
    REQUIRE(nReqStr > 10);
    REQUIRE(nReqDex > 10);
    D2UnitStrc * pPlayer = NewPlayer(1, 50, nReqStr + 5, nReqDex + 5, true);
    D2UnitStrc * pSword = NewItem("2hs");
    Flag(pSword, ITEMFLAG_IDENTIFIED);
    Stat(pSword, UNITSTAT_item_numsockets, 1);
    D2UnitStrc * pJewel = NewItem("jew");
    Stat(pJewel, UNITSTAT_strength, 10);
    Stat(pJewel, UNITSTAT_dexterity, 10);
    Socket(pSword, pJewel);
    pJewel->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)6;   // itemmodes: socketed
    Wear(pPlayer, pSword, BODYLOC_R_ARM);
    SE::AttachStatListToUnit(pPlayer, pSword->pStatsEx, 1);   // worn: the player owns its stats
    REQUIRE(SE::SeverItemGetOwner(pSword, nullptr) == pPlayer);
    int nStr = -1;
    int nDex = -1;
    int nLvl = -1;
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, &nStr, &nDex, &nLvl) == 1);
    CHECK(nStr == 1);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 1, &nStr, &nDex, &nLvl) == 0);
    CHECK(nStr == 0);   // nReqStr + 5 - 10 < nReqStr
    CHECK(nDex == 0);
    CHECK(nLvl == 1);
    // Strength all from the jewel: nothing of the player's own.
    Stat(pJewel, UNITSTAT_strength, nReqStr + 5);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 1, &nStr, &nDex, &nLvl) == 0);
    CHECK(nStr == 0);
    Stat(pJewel, UNITSTAT_strength, 0);
    Stat(pJewel, UNITSTAT_dexterity, nReqDex + 5);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 1, &nStr, &nDex, &nLvl) == 0);
    CHECK(nStr == 1);
    CHECK(nDex == 0);
    Stat(pJewel, UNITSTAT_dexterity, 0);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 1, &nStr, &nDex, &nLvl) == 1);
    FreeItem(pJewel);
    FreeItem(pSword);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: the act 5 mercenary may wear barbarian class items, a book needs charges") {
    ENGINE_TEST_REQUIRE_DATA();
    // CheckEquipRequirements: a barbarian class item fits a monster whose base id is 560 or 561
    // (monstats.txt act5hire1/act5hire2); other class items only a player of that class. A book
    // with no quantity left fails.
    D2UnitStrc * pMerc = D2cNewUnit(UNIT_MONSTER, MonsterUnitHs1, 2);
    Stat(pMerc, UNITSTAT_level, 99);
    Stat(pMerc, UNITSTAT_strength, 500);
    Stat(pMerc, UNITSTAT_dexterity, 500);
    D2UnitStrc * pHelm = NewItem("ba1");   // armor.txt Jawbone Cap, itemtypes phlm class bar
    Flag(pHelm, ITEMFLAG_IDENTIFIED);
    REQUIRE(CItems::ItemTypesGetClass(pHelm) == CLASS_BARBARIAN);
    CHECK(CItems::CheckEquipRequirements(pHelm, pMerc, 0, nullptr, nullptr, nullptr) == 1);
    D2UnitStrc * pOrb = NewItem("ob1");    // weapons.txt Eagle Orb, class sor
    Flag(pOrb, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::CheckEquipRequirements(pOrb, pMerc, 0, nullptr, nullptr, nullptr) == 0);
    D2UnitStrc * pOther = D2cNewUnit(UNIT_MONSTER, 0, 3);   // a skeleton
    Stat(pOther, UNITSTAT_level, 99);
    Stat(pOther, UNITSTAT_strength, 500);
    Stat(pOther, UNITSTAT_dexterity, 500);
    CHECK(CItems::CheckEquipRequirements(pHelm, pOther, 0, nullptr, nullptr, nullptr) == 0);

    D2UnitStrc * pPlayer = NewPlayer(0, 10, 100, 100);
    D2UnitStrc * pBook = NewItem("tbk");
    Flag(pBook, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::CheckEquipRequirements(pBook, pPlayer, 0, nullptr, nullptr, nullptr) == 0);
    Stat(pBook, UNITSTAT_quantity, 3);
    CHECK(CItems::CheckEquipRequirements(pBook, pPlayer, 0, nullptr, nullptr, nullptr) == 1);
    FreeItem(pBook);
    D2cFreeUnit(pPlayer);
    D2cFreeUnit(pOther);
    FreeItem(pOrb);
    FreeItem(pHelm);
    D2cFreeUnit(pMerc);
}

TEST_CASE("d2common: socketed items stop an imbue and a cube item counts as unidentified") {
    ENGINE_TEST_REQUIRE_DATA();
    // IsValidImbumeItem (0017533c) rejects an item with anything socketed; quest items other than
    // Wirt's leg are rejected too.
    D2UnitStrc * pAxe = NewItem("hax");
    CHECK(CItems::IsValidImbumeItem(pAxe) == 1);
    D2UnitStrc * pRune = NewItem("r01");
    Socket(pAxe, pRune);
    CHECK(CItems::IsValidImbumeItem(pAxe) == 0);
    FreeItem(pRune);
    FreeItem(pAxe);
    D2UnitStrc * pMalus = NewItem("hdm");   // weapons.txt Horadric Malus: a quest weapon
    CHECK(CItems::IsValidImbumeItem(pMalus) == 0);
    FreeItem(pMalus);

    // PlayerGetUnidentifiedItemsCount counts unidentified items in the cube page as well.
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10, true);
    D2UnitStrc * pRing = NewItem("rin");
    REQUIRE(Inv::PlaceItemAtCoords(pPlayer->pInventory, pRing, 0, 0, 0, 0, 0) == 1);   // backpack
    CHECK(CItems::PlayerGetUnidentifiedItemsCount(pPlayer) == 1);
    CItems::SetItemDataPage(pRing, INVPAGE_CUBE);
    CHECK(CItems::PlayerGetUnidentifiedItemsCount(pPlayer) == 1);
    CItems::SetItemDataPage(pRing, INVPAGE_STASH);   // the stash is not counted
    CHECK(CItems::PlayerGetUnidentifiedItemsCount(pPlayer) == 0);
    CItems::SetItemDataPage(pRing, INVPAGE_CUBE);
    Flag(pRing, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::PlayerGetUnidentifiedItemsCount(pPlayer) == 0);
    FreeItem(pRing);
    D2cFreeUnit(pPlayer);
}
