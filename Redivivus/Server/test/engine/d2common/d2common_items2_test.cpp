// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item helpers, second part (Items/Items.cpp): the required level of an item from its
// base, affixes, quality rows, socketed items and skill stats; the strength, dexterity, level and
// class checks to equip it; NPC prices (sell, buy, repair, gamble) worked out by hand from the
// CalcTransactionCost formula over the loaded items.txt, npc.txt, magicprefix/suffix, uniqueitems,
// setitems, books and skills rows; item colours; charges; runewords; set masks; and the player
// inventory counts. Items and players are units built here; no game is used.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2MagicAffixTxt.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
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

// An item with item data and a root stat list.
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

// Frees the item (its socket inventory too; free the socketed items first).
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

// A player of this class with a stat list (and an inventory when asked) and these stats.
D2UnitStrc * NewPlayer(int nClass, int nLevel, int nStr, int nDex, bool bInventory = false) {
    D2UnitStrc * p = D2cNewUnit(UNIT_PLAYER, nClass, 1, bInventory ? kD2cInventory : 0);
    Stat(p, UNITSTAT_level, nLevel);
    Stat(p, UNITSTAT_strength, nStr);
    Stat(p, UNITSTAT_dexterity, nDex);
    return p;
}

// Socket pChild into pItem, as D2Game's socketing does it (ItemMode.cpp): the container gets an
// inventory of its own and the child is put in it.
void Socket(D2UnitStrc * pItem, D2UnitStrc * pChild) {
    if (!pItem->pInventory) {
        REQUIRE(Inv::CreatePlayerInventory(nullptr, pItem) != nullptr);
    }
    REQUIRE(Inv::PutItemInInventory(pItem->pInventory, pChild, 1) == 1);
}

// Worn at a body location in equipment mode, as inventory3 and skills3 do it.
void Wear(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)1;   // itemmodes: equip
    REQUIRE(Inv::GetItemAtBodyLoc(pPlayer->pInventory, pItem, nLoc) == 1);
}

// The 1-based index MagicaffixesGetLine takes for a row of the combined affix table.
int AffixIndex(const D2MagicAffixTxt * pRow) {
    return (int)(pRow - ItemTbls::MagicAffixesGetTableInfo()->pTable) + 1;
}

// The first prefix row matching a predicate.
template <typename F>
const D2MagicAffixTxt * FindPrefix(F f) {
    D2MagicAffixTableStrc * pInfo = ItemTbls::MagicAffixesGetTableInfo();
    for (D2MagicAffixTxt * p = pInfo->pPrefixStart; p < pInfo->pAutoMagicStart; ++p) {
        if (f(*p)) {
            return p;
        }
    }
    return nullptr;
}

template <typename F>
const D2MagicAffixTxt * FindSuffix(F f) {
    D2MagicAffixTableStrc * pInfo = ItemTbls::MagicAffixesGetTableInfo();
    for (D2MagicAffixTxt * p = pInfo->pSuffixStart; p < pInfo->pPrefixStart; ++p) {
        if (f(*p)) {
            return p;
        }
    }
    return nullptr;
}

const D2SkillsTxt * SkillTxt(int nSkill) {
    return Tables()->pTxtSkills + nSkill;
}

// x * mult / 1024, the small-value branch of every price multiply in CalcTransactionCost.
int32_t Mul1024(int32_t nMult, int32_t nPrice) {
    return nMult * nPrice / 1024;
}

// A zeroed quest record: every quest open.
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
const int kTypeBuy = 1;    // 2 gamble, 3 repair
const int kTypeGamble = 2;
const int kTypeRepair = 3;

const D2NpcTxt * Charsi() {
    const D2NpcTxt * p = D2Common::DATATBLS::MonsterTbls::NpcGetLine(kCharsi);
    REQUIRE(p != nullptr);
    return p;
}

int32_t Price(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nType, Quests & q, int nDifficulty = 0) {
    return CItems::CalcTransactionCost(pPlayer, pItem, nDifficulty, &q.tBuf, kCharsi, nType);
}

// Counts CalcRepairAllCost's per-item callbacks.
int gnRepairCalls = 0;
void __fastcall RepairCb(::SGAMEDATA *, D2UnitStrc *, D2UnitStrc *) {
    ++gnRepairCalls;
}

}  // namespace

TEST_CASE("d2common: required level of a normal item is its levelreq plus item_levelreq") {
    ENGINE_TEST_REQUIRE_DATA();
    // CalcRequiredLevel (00170f69): a normal item takes items.txt levelreq (armor.txt War Hat 22,
    // weapons.txt Hand Axe 0) and adds the item_levelreq stat; the result is never negative.
    D2UnitStrc * pHat = NewItem("xap");
    D2UnitStrc * pAxe = NewItem("hax");
    CHECK(CItems::GetRequiredLevel(pHat, nullptr) == 22u);
    CHECK(CItems::GetRequiredLevel(pAxe, nullptr) == 0u);
    Stat(pHat, UNITSTAT_item_levelreq, 5);
    CHECK(CItems::GetRequiredLevel(pHat, nullptr) == 27u);
    Stat(pAxe, UNITSTAT_item_levelreq, -4);
    CHECK(CItems::GetRequiredLevel(pAxe, nullptr) == 0u);
    FreeItem(pAxe);
    FreeItem(pHat);
}

TEST_CASE("d2common: required level of a magic item is the highest affix levelreq") {
    ENGINE_TEST_REQUIRE_DATA();
    // magicprefix.txt Sturdy (levelreq 3) and Strong (6); magicsuffix.txt of Health (5).
    const D2MagicAffixTxt * pSturdy = FindPrefix([](const D2MagicAffixTxt & r) { return strcmp(r.name, "Sturdy") == 0; });
    const D2MagicAffixTxt * pStrong = FindPrefix([](const D2MagicAffixTxt & r) { return strcmp(r.name, "Strong") == 0; });
    const D2MagicAffixTxt * pHealth = FindSuffix([](const D2MagicAffixTxt & r) { return strcmp(r.name, "of Health") == 0; });
    REQUIRE(pSturdy != nullptr);
    REQUIRE(pStrong != nullptr);
    REQUIRE(pHealth != nullptr);
    const int nSturdy = pSturdy->levelreq;
    const int nStrong = pStrong->levelreq;
    const int nHealth = pHealth->levelreq;
    REQUIRE(nSturdy < nHealth);
    REQUIRE(nHealth < nStrong);

    D2UnitStrc * pCap = NewItem("cap", QUALITY_MAGIC);   // levelreq 0
    CItems::SetMagixPrefix(pCap, (int16_t)AffixIndex(pSturdy), 0);
    CHECK((int)CItems::GetRequiredLevel(pCap, nullptr) == nSturdy);
    CItems::SetMagicSuffix(pCap, (int16_t)AffixIndex(pHealth), 0);
    CHECK((int)CItems::GetRequiredLevel(pCap, nullptr) == nHealth);
    CItems::SetMagixPrefix(pCap, (int16_t)AffixIndex(pStrong), 0);
    CHECK((int)CItems::GetRequiredLevel(pCap, nullptr) == nStrong);
    // A magic item reads only the first prefix and suffix; a rare reads all three.
    CItems::SetMagixPrefix(pCap, 0, 0);
    CItems::SetMagicSuffix(pCap, 0, 0);
    CItems::SetMagixPrefix(pCap, (int16_t)AffixIndex(pStrong), 2);
    CHECK(CItems::GetRequiredLevel(pCap, nullptr) == 0u);
    CItems::SetItemQuality(pCap, QUALITY_RARE);
    CHECK((int)CItems::GetRequiredLevel(pCap, nullptr) == nStrong);
    // The automagic affix counts for both.
    CItems::SetMagixPrefix(pCap, 0, 2);
    CItems::SetAutoMagic(pCap, (int16_t)AffixIndex(pHealth));
    CHECK((int)CItems::GetRequiredLevel(pCap, nullptr) == nHealth);
    CItems::SetItemQuality(pCap, QUALITY_MAGIC);
    CHECK((int)CItems::GetRequiredLevel(pCap, nullptr) == nHealth);
    FreeItem(pCap);
}

TEST_CASE("d2common: a class-specific affix asks its classlevelreq only of that class") {
    ENGINE_TEST_REQUIRE_DATA();
    // AccumulateAffixLevelRequirement: class_ set and equal to the player's class takes
    // classlevelreq, anyone else (or no player) levelreq.
    D2MagicAffixTableStrc * pInfo = ItemTbls::MagicAffixesGetTableInfo();
    const D2MagicAffixTxt * pAffix = nullptr;
    for (const D2MagicAffixTxt * p = pInfo->pTable; p < pInfo->pTable + pInfo->nSize; ++p) {
        if (p->class_ < 7 && p->classlevelreq != p->levelreq) {
            pAffix = p;
            break;
        }
    }
    REQUIRE(pAffix != nullptr);
    const int nClass = pAffix->class_;
    const int nOther = (nClass + 1) % 7;
    D2UnitStrc * pOwner = NewPlayer(nClass, 1, 1, 1);
    D2UnitStrc * pStranger = NewPlayer(nOther, 1, 1, 1);
    D2UnitStrc * pItem = NewItem("hax", QUALITY_MAGIC);
    CItems::SetAutoMagic(pItem, (int16_t)AffixIndex(pAffix));   // any affix row may sit here
    CHECK((int)CItems::GetRequiredLevel(pItem, pOwner) == pAffix->classlevelreq);
    CHECK((int)CItems::GetRequiredLevel(pItem, pStranger) == pAffix->levelreq);
    CHECK((int)CItems::GetRequiredLevel(pItem, nullptr) == pAffix->levelreq);
    FreeItem(pItem);
    D2cFreeUnit(pStranger);
    D2cFreeUnit(pOwner);
}

TEST_CASE("d2common: a crafted item adds 10 plus 3 per affix, capped one below the max level") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2MagicAffixTxt * pSturdy = FindPrefix([](const D2MagicAffixTxt & r) { return strcmp(r.name, "Sturdy") == 0; });
    const D2MagicAffixTxt * pHealth = FindSuffix([](const D2MagicAffixTxt & r) { return strcmp(r.name, "of Health") == 0; });
    REQUIRE(pSturdy != nullptr);
    REQUIRE(pHealth != nullptr);
    D2UnitStrc * pItem = NewItem("hax", QUALITY_CRAFTED);
    CHECK(CItems::GetRequiredLevel(pItem, nullptr) == 10u);   // no affixes: the base 10
    CItems::SetMagixPrefix(pItem, (int16_t)AffixIndex(pSturdy), 0);
    CHECK((int)CItems::GetRequiredLevel(pItem, nullptr) == pSturdy->levelreq + 13);
    CItems::SetMagicSuffix(pItem, (int16_t)AffixIndex(pHealth), 1);
    const int nMax = pHealth->levelreq > pSturdy->levelreq ? pHealth->levelreq : pSturdy->levelreq;
    CHECK((int)CItems::GetRequiredLevel(pItem, nullptr) == nMax + 16);

    // The highest-levelreq prefix in all six slots: levelreq + 28, capped at 99 - 1 (experience.txt
    // MaxLvl 99 for an Amazon).
    const D2MagicAffixTxt * pTop = nullptr;
    FindPrefix([&](const D2MagicAffixTxt & r) {
        if (!pTop || r.levelreq > pTop->levelreq) {
            pTop = &r;
        }
        return false;
    });
    REQUIRE(pTop != nullptr);
    REQUIRE(pTop->levelreq + 28 > 98);
    for (int i = 0; i < 3; ++i) {
        CItems::SetMagixPrefix(pItem, (int16_t)AffixIndex(pTop), i);
        CItems::SetMagicSuffix(pItem, (int16_t)AffixIndex(pTop), i);
    }
    CHECK(CItems::GetRequiredLevel(pItem, nullptr) == 98u);
    FreeItem(pItem);
}

TEST_CASE("d2common: unique and set items take the lvl req of their row") {
    ENGINE_TEST_REQUIRE_DATA();
    // uniqueitems.txt row 0 (The Gnasher, a Hand Axe) and setitems.txt row 0 (Civerb's Ward).
    const D2UniqueItemsTxt * pUnique = Tables()->pTxtUniqueItems;
    const D2SetItemsTxt * pSet = Tables()->pTxtSetItems;
    REQUIRE(pUnique != nullptr);
    REQUIRE(pSet != nullptr);
    const int nUniqueReq = pUnique->lvlReq;
    const int nSetReq = pSet->lvlReq;
    REQUIRE(nUniqueReq > 0);
    REQUIRE(nSetReq > 0);

    D2UnitStrc * pGnasher = NewItemOfClass(ItemTbls::ItemsConvertItemCodeToItemClassId(pUnique->dwItemCode), QUALITY_UNIQUE);
    CItems::SetItemDataFileIndex(pGnasher, 0);
    CHECK((int)CItems::GetRequiredLevel(pGnasher, nullptr) == nUniqueReq);
    // With a classic owner and a classic (version 0) item the row is not read.
    D2UnitStrc * pClassic = NewPlayer(0, 1, 1, 1);
    const int nBase = (uint8_t)ItemTbls::ItemsGetLine(pGnasher->nClassId)->bLevelReq;
    CHECK((int)CItems::GetRequiredLevel(pGnasher, pClassic) == nBase);
    CItems::SetItemDataItemVersion(pGnasher, 1);
    CHECK((int)CItems::GetRequiredLevel(pGnasher, pClassic) == nUniqueReq);
    // A negative file index reads no row.
    CItems::SetItemDataFileIndex(pGnasher, (DWORD)-1);
    CHECK((int)CItems::GetRequiredLevel(pGnasher, nullptr) == nBase);

    D2UnitStrc * pWard = NewItemOfClass(ItemTbls::ItemsConvertItemCodeToItemClassId(pSet->dwItemCode), QUALITY_SET);
    CItems::SetItemDataFileIndex(pWard, 0);
    CHECK((int)CItems::GetRequiredLevel(pWard, nullptr) == nSetReq);
    // GetSetItemsLine / GetTxtSetItemsSetIndex read the same row for a set item only.
    CHECK(CItems::GetSetItemsLine(pWard) == pSet);
    CHECK(CItems::GetTxtSetItemsSetIndex(pWard) == pSet->setIndex);
    CItems::SetItemDataFileIndex(pWard, (DWORD)Tables()->nTxtSetItemsSize);
    CHECK(CItems::GetSetItemsLine(pWard) == nullptr);
    CHECK(CItems::GetTxtSetItemsSetIndex(pWard) == -1);
    CHECK(CItems::GetSetItemsLine(pGnasher) == nullptr);
    CHECK(CItems::GetTxtSetItemsSetIndex(pGnasher) == -1);

    FreeItem(pWard);
    D2cFreeUnit(pClassic);
    FreeItem(pGnasher);
}

TEST_CASE("d2common: required level counts socketed items and the skills an item grants") {
    ENGINE_TEST_REQUIRE_DATA();
    // misc.txt El Rune levelreq 11, Tir Rune 13 (1.13c runes); a socketed item's own requirement
    // raises its container's.
    D2UnitStrc * pAxe = NewItem("hax");
    D2UnitStrc * pEl = NewItem("r01");
    D2UnitStrc * pTir = NewItem("r03");
    Socket(pAxe, pEl);
    CHECK(CItems::GetRequiredLevel(pAxe, nullptr) == 11u);
    Socket(pAxe, pTir);
    CHECK(CItems::GetRequiredLevel(pAxe, nullptr) == 13u);

    // item_singleskill takes the skill's reqlevel; item_nonclassskill takes it for the skill's own
    // class and reqlevel + 6 for anyone else. Skill 36 (Fire Bolt) and 59 (Blizzard), Sorceress.
    const int nBolt = SkillTxt(36)->reqlevel;
    const int nBlizzard = SkillTxt(59)->reqlevel;
    const int nSorc = SkillTxt(36)->charclass;
    REQUIRE(nBlizzard > 13);
    D2UnitStrc * pWand = NewItem("wnd");
    CHECK(CItems::GetRequiredLevel(pWand, nullptr) == 0u);
    Stat(pWand, UNITSTAT_item_singleskill, 1, 59);
    CHECK((int)CItems::GetRequiredLevel(pWand, nullptr) == nBlizzard);
    Stat(pWand, UNITSTAT_item_singleskill, 0, 59);
    Stat(pWand, UNITSTAT_item_nonclassskill, 1, 36);
    D2UnitStrc * pSorc = NewPlayer(nSorc, 1, 1, 1);
    D2UnitStrc * pAma = NewPlayer(nSorc == 0 ? 1 : 0, 1, 1, 1);
    CHECK((int)CItems::GetRequiredLevel(pWand, pSorc) == nBolt);
    CHECK((int)CItems::GetRequiredLevel(pWand, pAma) == nBolt + 6);
    CHECK((int)CItems::GetRequiredLevel(pWand, nullptr) == nBolt + 6);

    D2cFreeUnit(pAma);
    D2cFreeUnit(pSorc);
    FreeItem(pWand);
    FreeItem(pTir);
    FreeItem(pEl);
    FreeItem(pAxe);
}

TEST_CASE("d2common: equip requirements check strength, dexterity, level and class") {
    ENGINE_TEST_REQUIRE_DATA();
    // CheckEquipRequirements: the loaded weapons.txt Broad Sword reqstr, the -10 an ethereal item
    // takes off, item_req_percent, a strength or dexterity of 0 failing, and the identified flag.
    const int nReqStr = Txt("bsd")->nReqStr;
    REQUIRE(nReqStr > 10);
    D2UnitStrc * pSword = NewItem("bsd");
    Flag(pSword, ITEMFLAG_IDENTIFIED);
    D2UnitStrc * pPlayer = NewPlayer(0, 30, nReqStr, 10);
    int nStr = -1;
    int nDex = -1;
    int nLvl = -1;
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, &nStr, &nDex, &nLvl) == 1);
    CHECK(nStr == 1);
    CHECK(nDex == 1);
    CHECK(nLvl == 1);
    Stat(pPlayer, UNITSTAT_strength, nReqStr - 1);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, &nStr, &nDex, &nLvl) == 0);
    CHECK(nStr == 0);
    CHECK(nDex == 1);
    Stat(pPlayer, UNITSTAT_strength, nReqStr - 10);
    Flag(pSword, ITEMFLAG_ETHEREAL);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, &nStr, nullptr, nullptr) == 1);
    CHECK(nStr == 1);
    Flag(pSword, ITEMFLAG_ETHEREAL, false);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, nullptr, nullptr, nullptr) == 0);
    // item_req_percent -100 takes the whole requirement off.
    Stat(pSword, UNITSTAT_item_req_percent, -100);
    Stat(pPlayer, UNITSTAT_strength, 1);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, nullptr, nullptr, nullptr) == 1);
    Stat(pPlayer, UNITSTAT_strength, 0);   // no strength at all never passes
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, &nStr, nullptr, nullptr) == 0);
    CHECK(nStr == 0);
    Stat(pPlayer, UNITSTAT_strength, 100);
    Stat(pPlayer, UNITSTAT_dexterity, 0);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, nullptr, &nDex, nullptr) == 0);
    CHECK(nDex == 0);
    Stat(pPlayer, UNITSTAT_dexterity, 100);
    // Unidentified: the flags pass but the item does not.
    Flag(pSword, ITEMFLAG_IDENTIFIED, false);
    CHECK(CItems::CheckEquipRequirements(pSword, pPlayer, 0, &nStr, &nDex, &nLvl) == 0);
    CHECK(nStr == 1);
    CHECK(nDex == 1);
    CHECK(nLvl == 1);
    Flag(pSword, ITEMFLAG_IDENTIFIED);

    // Level: War Hat levelreq 22.
    D2UnitStrc * pHat = NewItem("xap");
    Flag(pHat, ITEMFLAG_IDENTIFIED);
    Stat(pPlayer, UNITSTAT_level, 21);
    CHECK(CItems::CheckEquipRequirements(pHat, pPlayer, 0, nullptr, nullptr, &nLvl) == 0);
    CHECK(nLvl == 0);
    Stat(pPlayer, UNITSTAT_level, 22);
    CHECK(CItems::CheckEquipRequirements(pHat, pPlayer, 0, nullptr, nullptr, &nLvl) == 1);
    CHECK(nLvl == 1);

    // Class: a Katar (h2h, itemtypes class ass) only for an Assassin (6).
    D2UnitStrc * pKatar = NewItem("ktr");
    Flag(pKatar, ITEMFLAG_IDENTIFIED);
    D2UnitStrc * pAssassin = NewPlayer(6, 30, 100, 100);
    CHECK(CItems::CheckEquipRequirements(pKatar, pPlayer, 0, nullptr, nullptr, nullptr) == 0);
    CHECK(CItems::CheckEquipRequirements(pKatar, pAssassin, 0, nullptr, nullptr, nullptr) == 1);

    // A book needs charges: misc.txt tbk.
    D2UnitStrc * pBook = NewItem("tbk");
    Flag(pBook, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::CheckEquipRequirements(pBook, pPlayer, 0, nullptr, nullptr, nullptr) == 0);
    Stat(pBook, UNITSTAT_quantity, 5);
    CHECK(CItems::CheckEquipRequirements(pBook, pPlayer, 0, nullptr, nullptr, nullptr) == 1);

    // Not an item.
    CHECK(CItems::CheckEquipRequirements(pPlayer, pPlayer, 0, &nStr, &nDex, &nLvl) == 0);
    CHECK(nStr == 0);
    CHECK(nDex == 0);
    CHECK(nLvl == 0);

    FreeItem(pBook);
    D2cFreeUnit(pAssassin);
    FreeItem(pKatar);
    FreeItem(pHat);
    D2cFreeUnit(pPlayer);
    FreeItem(pSword);
}

TEST_CASE("d2common: an active charm is an intact charm in the backpack its owner can use") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pPlayer = NewPlayer(0, 99, 10, 10);
    D2UnitStrc * pCharm = NewItem("cm1");
    Flag(pCharm, ITEMFLAG_IDENTIFIED);
    CItems::SetItemDataPage(pCharm, INVPAGE_INVENTORY);
    CHECK(CItems::IsActiveCharm(pCharm, pPlayer) == 1u);
    CItems::SetItemDataPage(pCharm, INVPAGE_CUBE);
    CHECK(CItems::IsActiveCharm(pCharm, pPlayer) == 0u);
    CItems::SetItemDataPage(pCharm, INVPAGE_INVENTORY);
    Flag(pCharm, ITEMFLAG_DISABLED);
    CHECK(CItems::IsActiveCharm(pCharm, pPlayer) == 0u);
    Flag(pCharm, ITEMFLAG_DISABLED, false);
    Flag(pCharm, ITEMFLAG_IDENTIFIED, false);
    CHECK(CItems::IsActiveCharm(pCharm, pPlayer) == 0u);
    D2UnitStrc * pRing = NewItem("rin");
    Flag(pRing, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::IsActiveCharm(pRing, pPlayer) == 0u);
    CHECK(CItems::IsActiveCharm(nullptr, pPlayer) == 0u);
    FreeItem(pRing);
    FreeItem(pCharm);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: npc prices of a plain item follow the npc.txt multipliers") {
    ENGINE_TEST_REQUIRE_DATA();
    // CalcTransactionCost (0062efb0) for a normal, unidentified Hand Axe at Charsi: sell =
    // sellMult * cost / 1024, buy = buyMult * cost / 1024 capped at maxBuy, each at least 1.
    const D2NpcTxt * pNpc = Charsi();
    const int nCost = Txt("hax")->dwCost;
    REQUIRE(nCost > 0);
    REQUIRE(nCost < 0x10000);
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pAxe = NewItem("hax");
    const int nSell = Mul1024(pNpc->sellMult, nCost);
    const int nBuy = Mul1024(pNpc->buyMult, nCost);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == (nSell < 1 ? 1 : nSell));
    CHECK(Price(pPlayer, pAxe, kTypeBuy, q) == (nBuy < 1 ? 1 : nBuy));

    // Ethereal: a quarter of the buy price.
    Flag(pAxe, ITEMFLAG_ETHEREAL);
    CHECK(Price(pPlayer, pAxe, kTypeBuy, q) == Mul1024(pNpc->buyMult, nCost / 4));
    Flag(pAxe, ITEMFLAG_ETHEREAL, false);

    // item_reducedprices takes its percent off what the NPC asks, at most 99.
    Stat(pPlayer, UNITSTAT_item_reducedprices, 50);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == nSell - nSell * 50 / 100);
    Stat(pPlayer, UNITSTAT_item_reducedprices, 150);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == nSell - nSell * 99 / 100);
    Stat(pPlayer, UNITSTAT_item_reducedprices, 0);

    // A completed quest of the NPC's questflag column applies its multipliers too.
    if (pNpc->questflag[0]) {
        D2Common::QuestRecord::SetQuestState(&q.tBuf, (eD2Quests)pNpc->questflag[0], QUESTSTATE_Completed);
        CHECK(Price(pPlayer, pAxe, kTypeSell, q) == Mul1024(pNpc->questsellmult[0], nSell));
        CHECK(Price(pPlayer, pAxe, kTypeBuy, q) == Mul1024(pNpc->questbuymult[0], nBuy));
        D2Common::QuestRecord::UnsetQuestState(&q.tBuf, (eD2Quests)pNpc->questflag[0], QUESTSTATE_Completed);
        D2Common::QuestRecord::SetQuestState(&q.tBuf, (eD2Quests)pNpc->questflag[0], QUESTSTATE_RewardAwaits);
        CHECK(Price(pPlayer, pAxe, kTypeSell, q) == Mul1024(pNpc->questsellmult[0], nSell));
    }

    // Low quality halves the base before the NPC multiplier (identified only).
    Quests q2;
    CItems::SetItemQuality(pAxe, QUALITY_LOW);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q2) == nSell);
    Flag(pAxe, ITEMFLAG_IDENTIFIED);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q2) == Mul1024(pNpc->sellMult, nCost - nCost / 2));
    CItems::SetItemQuality(pAxe, QUALITY_NORMAL);

    // A beginner item costs 1; a non-item or no player can't be priced.
    Flag(pAxe, ITEMFLAG_BEGINNER);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q2) == 1);
    Flag(pAxe, ITEMFLAG_BEGINNER, false);
    CHECK(CItems::CalcTransactionCost(nullptr, pAxe, 0, &q2.tBuf, kCharsi, kTypeSell) == 0x7fffffff);
    CHECK(CItems::CalcTransactionCostThunk(pPlayer, pPlayer, 0, &q2.tBuf, kCharsi, kTypeSell) == 0x7fffffff);

    FreeItem(pAxe);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: repair price scales with missing durability") {
    ENGINE_TEST_REQUIRE_DATA();
    // Type 3: repair = (max - dur) * cost / max, then repMult / 1024. Not repairable: 0.
    const D2NpcTxt * pNpc = Charsi();
    const int nCost = Txt("hax")->dwCost;
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pAxe = NewItem("hax");
    Stat(pAxe, UNITSTAT_maxdurability, 28);
    Stat(pAxe, UNITSTAT_durability, 14);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == 0);   // unidentified: CanBeRepaired fails
    Flag(pAxe, ITEMFLAG_IDENTIFIED);
    const int nHalf = Mul1024(pNpc->repMult, (28 - 14) * nCost / 28);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == (nHalf < 1 ? 1 : nHalf));
    Stat(pAxe, UNITSTAT_durability, 0);
    const int nFull = Mul1024(pNpc->repMult, nCost);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == (nFull < 1 ? 1 : nFull));
    // Self-repairing: the price of the last point only, nothing once one short.
    Stat(pAxe, UNITSTAT_item_replenish_durability, 1);
    const int nRepl = Mul1024(pNpc->repMult, 27 * nCost / 28);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == (nRepl < 1 ? 1 : nRepl));
    Stat(pAxe, UNITSTAT_durability, 27);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == 1);
    Stat(pAxe, UNITSTAT_item_replenish_durability, 0);
    // Full durability: nothing to repair (the floor of 1 still applies).
    Stat(pAxe, UNITSTAT_durability, 28);
    CHECK(Price(pPlayer, pAxe, kTypeRepair, q) == 1);

    // CalcRepairAllCost (00175623) sums type-3 prices of the worn items that need it.
    D2UnitStrc * pOwner = NewPlayer(0, 10, 10, 10, true);
    Stat(pAxe, UNITSTAT_durability, 14);
    Wear(pOwner, pAxe, BODYLOC_R_ARM);
    gnRepairCalls = 0;
    CHECK(CItems::CalcRepairAllCost(nullptr, pOwner, kCharsi, 0, &q.tBuf, &RepairCb) == nHalf);
    CHECK(gnRepairCalls == 1);
    Stat(pAxe, UNITSTAT_durability, 28);
    CHECK(CItems::CalcRepairAllCost(nullptr, pOwner, kCharsi, 0, &q.tBuf, nullptr) == 0);
    CHECK(CItems::CalcRepairAllCost(nullptr, nullptr, kCharsi, 0, &q.tBuf, nullptr) == 0);
    CHECK(CItems::CalcRepairAllCost(nullptr, pPlayer, kCharsi, 0, &q.tBuf, nullptr) == 0);   // no inventory

    FreeItem(pAxe);
    D2cFreeUnit(pOwner);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: gamble price weighs the base, exceptional and elite costs by level") {
    ENGINE_TEST_REQUIRE_DATA();
    // sCalcGamblePrice for a version-1 Hand Axe: uber (Hatchet) chance 100 * (lvl - its level) / 2
    // + 1 and ultra (Tomahawk) 100 * (lvl - its level) / 4 + 1, each at least 0, out of 10000; then
    // ((2 * lvl + 1) / 3 + 20) * (base + 250 * (lvl + max(ilvl - 45, 0) - ilvl / 2) / 3) / 15 with
    // lvl at least 5. All inputs are the loaded items.txt rows.
    const D2ItemsTxt * pAxe = Txt("hax");
    const int nAxeCost = pAxe->dwCost;
    const int nAxeLevel = pAxe->nLevel;
    const int nMinStack = pAxe->dwMinStack;
    const int nMaxStack = pAxe->dwMaxStack;
    const uint32_t dwUber = (uint32_t)pAxe->dwUberCode;
    const uint32_t dwUltra = (uint32_t)pAxe->dwUltraCode;
    REQUIRE(dwUber == Code("9ha"));
    REQUIRE(dwUltra == Code("7ha"));
    const D2ItemsTxt * pUber = ItemTbls::ItemsGetLine((uint32_t)ItemTbls::ItemsConvertItemCodeToItemClassId(dwUber));
    const D2ItemsTxt * pUltra = ItemTbls::ItemsGetLine((uint32_t)ItemTbls::ItemsConvertItemCodeToItemClassId(dwUltra));
    REQUIRE(pUber != nullptr);
    REQUIRE(pUltra != nullptr);
    const int nUberLevel = pUber->nLevel;
    const int nUltraLevel = pUltra->nLevel;
    const int nUberCost = pUber->dwCost;
    const int nUltraCost = pUltra->dwCost;

    struct Expect {
        static int32_t Of(int nLvl, int nCost, int nIlvl, int nMin, int nMax, int nUbL, int nUbC, int nUlL, int nUlC) {
            int nCount = (nMax + nMin) / 2;
            if (nCount < 1) {
                nCount = 1;
            }
            int nUb = 100 * (nLvl - nUbL) / 2 + 1;
            if (nUb < 0) {
                nUb = 0;
            }
            int nUl = 100 * (nLvl - nUlL) / 4 + 1;
            if (nUl < 0) {
                nUl = 0;
            }
            const int nBase = (nUb * nUbC + nUl * nUlC + nCount * nCost * (10000 - nUl - nUb)) / 10000;
            if (nLvl <= 5) {
                nLvl = 5;
            }
            const int nOver = nIlvl - 45 < 0 ? 0 : nIlvl - 45;
            return ((2 * nLvl + 1) / 3 + 20) * (nBase + 250 * (nLvl + nOver - nIlvl / 2) / 3) / 15;
        }
    };

    Quests q;
    D2UnitStrc * pItem = NewItem("hax");
    CItems::SetItemDataItemVersion(pItem, 1);
    const int aLevels[] = {1, 5, 12, 30};
    for (int i = 0; i < (int)_countof(aLevels); ++i) {
        D2UnitStrc * pPlayer = NewPlayer(0, aLevels[i], 10, 10);
        const int32_t nWant = Expect::Of(aLevels[i], nAxeCost, nAxeLevel, nMinStack, nMaxStack, nUberLevel, nUberCost,
                                         nUltraLevel, nUltraCost);
        CHECK(Price(pPlayer, pItem, kTypeGamble, q) == nWant);
        if (i == 3) {
            // item_reducedprices takes its percent off the gamble price too.
            Stat(pPlayer, UNITSTAT_item_reducedprices, 20);
            CHECK(Price(pPlayer, pItem, kTypeGamble, q) == nWant - nWant * 20 / 100);
        }
        D2cFreeUnit(pPlayer);
    }
    // A level-1 player pays the same as a level-5 one.
    D2UnitStrc * pOne = NewPlayer(0, 1, 10, 10);
    D2UnitStrc * pFive = NewPlayer(0, 5, 10, 10);
    const int32_t nOne = Price(pOne, pItem, kTypeGamble, q);
    CHECK(nOne > 0);

    // A classic (version 0) item: the normcode row's gamble cost; a ring or amulet always its own.
    CItems::SetItemDataItemVersion(pItem, 0);
    const int nAxeGamble = pAxe->dwGambleCost;
    CHECK(Price(pOne, pItem, kTypeGamble, q) == nAxeGamble);
    D2UnitStrc * pRing = NewItem("rin");
    D2UnitStrc * pAmulet = NewItem("amu");
    CItems::SetItemDataItemVersion(pRing, 1);
    CItems::SetItemDataItemVersion(pAmulet, 1);
    const int nRingGamble = Txt("rin")->dwGambleCost;
    const int nAmuletGamble = Txt("amu")->dwGambleCost;
    CHECK(Price(pFive, pRing, kTypeGamble, q) == nRingGamble);
    CHECK(Price(pFive, pAmulet, kTypeGamble, q) == nAmuletGamble);

    FreeItem(pAmulet);
    FreeItem(pRing);
    D2cFreeUnit(pFive);
    D2cFreeUnit(pOne);
    FreeItem(pItem);
}

namespace {

// A stat list with one bonus stat attached to the item, as a magic property is.
void Bonus(D2UnitStrc * pItem, eD2UnitStat eStat, int32_t nValue, uint16_t nLayer = 0) {
    D2StatListExStrc * pList = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_ITEM, 1);
    SE::SetStatValue(pList, eStat, nValue, nLayer);
    SE::AttachStatListToUnit(pItem, pList, 1);
}

int32_t ExpectSell(const D2NpcTxt * pNpc, int32_t nPre) {
    const int32_t n = Mul1024(pNpc->sellMult, nPre);
    return n < 1 ? 1 : n;
}

int32_t ExpectBuy(const D2NpcTxt * pNpc, int32_t nPre) {
    int32_t n = Mul1024(pNpc->buyMult, nPre);
    const int32_t nMax = pNpc->maxBuy[0];
    if (n > nMax) {
        n = nMax;
    }
    return n < 1 ? 1 : n;
}

// An affix's price share: add + multiply * price / 1024.
int32_t AffixShare(const D2MagicAffixTxt * p, int32_t nPrice) {
    const int32_t nMul = p->multiply;
    const int32_t nAdd = p->add;
    return nAdd + nMul * nPrice / 1024;
}

}  // namespace

TEST_CASE("d2common: affixes and bonus stats raise the price of an identified item") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2NpcTxt * pNpc = Charsi();
    const int nCost = Txt("hax")->dwCost;
    // Two prefixes with a nonzero multiply, and magicsuffix.txt of Health.
    const D2MagicAffixTxt * pP1 = FindPrefix([](const D2MagicAffixTxt & r) { return r.multiply > 0 && r.add > 0; });
    REQUIRE(pP1 != nullptr);
    const D2MagicAffixTxt * pP2 = FindPrefix([&](const D2MagicAffixTxt & r) { return &r != pP1 && r.multiply > 0; });
    const D2MagicAffixTxt * pS1 = FindSuffix([](const D2MagicAffixTxt & r) { return strcmp(r.name, "of Health") == 0; });
    REQUIRE(pP2 != nullptr);
    REQUIRE(pS1 != nullptr);

    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);
    D2UnitStrc * pAxe = NewItem("hax", QUALITY_MAGIC);
    CItems::SetMagixPrefix(pAxe, (int16_t)AffixIndex(pP1), 0);
    CItems::SetMagicSuffix(pAxe, (int16_t)AffixIndex(pS1), 0);
    CItems::SetMagixPrefix(pAxe, (int16_t)AffixIndex(pP2), 1);   // a magic item reads slot 0 only
    // Unidentified: the plain price.
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == ExpectSell(pNpc, nCost));
    Flag(pAxe, ITEMFLAG_IDENTIFIED);
    const int32_t nMagic = nCost + AffixShare(pP1, nCost) + AffixShare(pS1, nCost);
    REQUIRE(nMagic <= 0xffff);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == ExpectSell(pNpc, nMagic));
    CHECK(Price(pPlayer, pAxe, kTypeBuy, q) == ExpectBuy(pNpc, nMagic));

    // A rare reads all three slots.
    CItems::SetItemQuality(pAxe, QUALITY_RARE);
    const int32_t nRare = nMagic + AffixShare(pP2, nCost);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == ExpectSell(pNpc, nRare));

    // AddStatCostsToPrices: a bonus stat of encode 0 adds multiply * price * value / 1024 + add
    // (itemstatcost.txt strength).
    const D2ItemStatCostTxt * pStr = Tables()->pTxtItemStatCost + UNITSTAT_strength;
    const int nStrEncode = pStr->encode;
    const int nStrShift = pStr->valshift;
    const int32_t nStrMul = pStr->multiply;
    const int32_t nStrAdd = pStr->add;
    REQUIRE(nStrEncode == 0);
    REQUIRE(nStrShift == 0);
    Bonus(pAxe, UNITSTAT_strength, 5);
    const int32_t nStat = nStrMul * nCost * 5 / 1024 + nStrAdd;
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == ExpectSell(pNpc, nRare + nStat));
    CItems::SetItemQuality(pAxe, QUALITY_MAGIC);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == ExpectSell(pNpc, nMagic + nStat));
    // Superior: the stat cost only.
    CItems::SetItemQuality(pAxe, QUALITY_SUPERIOR);
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == ExpectSell(pNpc, nCost + nStat));
    // An automagic affix counts for any quality.
    CItems::SetAutoMagic(pAxe, (int16_t)AffixIndex(pS1));
    CHECK(Price(pPlayer, pAxe, kTypeSell, q) == ExpectSell(pNpc, nCost + nStat + AffixShare(pS1, nCost)));

    FreeItem(pAxe);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: unique and set prices take their row's cost mult and add") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2NpcTxt * pNpc = Charsi();
    const D2UniqueItemsTxt * pUnique = Tables()->pTxtUniqueItems;
    const D2SetItemsTxt * pSet = Tables()->pTxtSetItems;
    const int32_t nUMul = pUnique->costMult;
    const int32_t nUAdd = pUnique->costAdd;
    const int32_t nSMul = pSet->costMult;
    const int32_t nSAdd = pSet->costAdd;
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);

    D2UnitStrc * pGnasher = NewItemOfClass(ItemTbls::ItemsConvertItemCodeToItemClassId(pUnique->dwItemCode), QUALITY_UNIQUE);
    const int nUCost = ItemTbls::ItemsGetLine(pGnasher->nClassId)->dwCost;
    CItems::SetItemDataFileIndex(pGnasher, 0);
    Flag(pGnasher, ITEMFLAG_IDENTIFIED);
    const int32_t nU = nUCost + nUAdd + nUMul * nUCost / 1024;
    REQUIRE(nU <= 0xffff);
    CHECK(Price(pPlayer, pGnasher, kTypeSell, q) == ExpectSell(pNpc, nU));
    // Ethereal: the buy price is a quarter.
    Flag(pGnasher, ITEMFLAG_ETHEREAL);
    CHECK(Price(pPlayer, pGnasher, kTypeBuy, q) == ExpectBuy(pNpc, nU / 4));

    // Armor is priced by its defence: cost * armorclass / maxac. At maxac, the plain cost.
    D2UnitStrc * pWard = NewItemOfClass(ItemTbls::ItemsConvertItemCodeToItemClassId(pSet->dwItemCode), QUALITY_SET);
    const D2ItemsTxt * pWardTxt = ItemTbls::ItemsGetLine(pWard->nClassId);
    const int nWCost = pWardTxt->dwCost;
    const int nMaxAc = pWardTxt->dwMaxAc;
    REQUIRE(nMaxAc > 1);
    CItems::SetItemDataFileIndex(pWard, 0);
    Flag(pWard, ITEMFLAG_IDENTIFIED);
    Stat(pWard, UNITSTAT_armorclass, nMaxAc);
    const int32_t nS = nWCost + nSAdd + nSMul * nWCost / 1024;
    REQUIRE(nS <= 0xffff);
    CHECK(Price(pPlayer, pWard, kTypeSell, q) == ExpectSell(pNpc, nS));
    Stat(pWard, UNITSTAT_armorclass, nMaxAc / 2);
    const int32_t nHalf = nWCost * (nMaxAc / 2) / nMaxAc;
    CHECK(Price(pPlayer, pWard, kTypeSell, q) == ExpectSell(pNpc, nHalf + nSAdd + nSMul * nHalf / 1024));

    FreeItem(pWard);
    FreeItem(pGnasher);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: books, quivers and stacks are priced by their charges and quantity") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2NpcTxt * pNpc = Charsi();
    Quests q;
    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10);

    // A book: books.txt costpercharge * quantity + cost (its row is the book's suffix slot 0),
    // not multiplied by the quantity again.
    const D2BooksTxt * pBooks = ItemTbls::BooksGetLine(0);
    REQUIRE(pBooks != nullptr);
    const int nPerCharge = pBooks->costpercharge;
    const int nBookCost = Txt("tbk")->dwCost;
    D2UnitStrc * pBook = NewItem("tbk");
    Stat(pBook, UNITSTAT_quantity, 5);
    CHECK(Price(pPlayer, pBook, kTypeSell, q) == ExpectSell(pNpc, nPerCharge * 5 + nBookCost));

    // A quiver: cost * quantity / 1024.
    const int nQuiverCost = Txt("aqv")->dwCost;
    D2UnitStrc * pQuiver = NewItem("aqv");
    Stat(pQuiver, UNITSTAT_quantity, 350);
    const int32_t nQ = nQuiverCost * 350 / 1024;
    CHECK(Price(pPlayer, pQuiver, kTypeSell, q) == ExpectSell(pNpc, nQ));

    // Throwing knives: the unit price times the quantity.
    const int nKnifeCost = Txt("tkf")->dwCost;
    D2UnitStrc * pKnives = NewItem("tkf");
    Stat(pKnives, UNITSTAT_quantity, 20);
    CHECK(Price(pPlayer, pKnives, kTypeSell, q) == Mul1024(pNpc->sellMult, nKnifeCost) * 20);

    FreeItem(pKnives);
    FreeItem(pQuiver);
    FreeItem(pBook);
    D2cFreeUnit(pPlayer);
}

TEST_CASE("d2common: the spell icon of a book comes from books.txt, of anything else items.txt") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pBook = NewItem("tbk");
    const int nIcon0 = (uint8_t)ItemTbls::BooksGetLine(0)->spellicon;
    const int nIcon1 = (uint8_t)ItemTbls::BooksGetLine(1)->spellicon;
    REQUIRE(nIcon0 != nIcon1);
    CHECK(CItems::GetSpellIcon(pBook) == nIcon0);
    CItems::SetMagicSuffix(pBook, 1, 0);
    CHECK(CItems::GetSpellIcon(pBook) == nIcon1);
    CItems::SetMagicSuffix(pBook, 100, 0);   // no books.txt row
    CHECK(CItems::GetSpellIcon(pBook) == -1);
    D2UnitStrc * pPotion = NewItem("hp1");
    const int nPotionIcon = (uint8_t)Txt("hp1")->bSpellIcon;
    CHECK(CItems::GetSpellIcon(pPotion) == nPotionIcon);
    FreeItem(pPotion);
    FreeItem(pBook);
}

TEST_CASE("d2common: a runeword is found from the runes socketed in order") {
    ENGINE_TEST_REQUIRE_DATA();
    // runes.txt Steel: Tir El (misc.txt r03 r01) in a sword, axe or mace.
    D2RunesTxtTableStrc * pTable = ItemTbls::GetRuneTableSize();
    REQUIRE(pTable != nullptr);
    const D2RuneTableStrc * pSteel = nullptr;
    for (int i = 0; i < pTable->nSize; ++i) {
        const D2RuneTableStrc * pRow = (const D2RuneTableStrc *)&pTable->pTable[i];
        if (strcmp(pRow->szRuneName, "Steel") == 0) {
            pSteel = pRow;
        }
    }
    REQUIRE(pSteel != nullptr);
    const int nRune1 = pSteel->rune1;
    const int nRune2 = pSteel->rune2;
    REQUIRE(nRune1 == ClassOf("r03"));
    REQUIRE(nRune2 == ClassOf("r01"));

    D2UnitStrc * pAxe = NewItem("hax");
    Stat(pAxe, UNITSTAT_item_numsockets, 2);
    CHECK(CItems::CalcRunewordByItem(pAxe) == nullptr);   // nothing socketed
    D2UnitStrc * pTir = NewItem("r03");   // Tir
    D2UnitStrc * pEl = NewItem("r01");   // El
    Socket(pAxe, pTir);
    CHECK(CItems::CalcRunewordByItem(pAxe) == nullptr);   // one of two
    Socket(pAxe, pEl);
    CHECK(CItems::CalcRunewordByItem(pAxe) == (const D2RuneTableStrc *)pSteel);
    Stat(pAxe, UNITSTAT_item_numsockets, 3);   // a socket left open
    CHECK(CItems::CalcRunewordByItem(pAxe) == nullptr);
    Stat(pAxe, UNITSTAT_item_numsockets, 2);
    CItems::SetItemQuality(pAxe, QUALITY_MAGIC);
    CHECK(CItems::CalcRunewordByItem(pAxe) == nullptr);

    // The same runes in a bow (not a sword, axe or mace): no Steel.
    D2UnitStrc * pBow = NewItem("sbw");
    Stat(pBow, UNITSTAT_item_numsockets, 2);
    D2UnitStrc * pTir2 = NewItem("r03");
    D2UnitStrc * pEl2 = NewItem("r01");
    Socket(pBow, pTir2);
    Socket(pBow, pEl2);
    CHECK(CItems::CalcRunewordByItem(pBow) != (const D2RuneTableStrc *)pSteel);
    CHECK(CItems::CalcRunewordByItem(nullptr) == nullptr);

    FreeItem(pEl2);
    FreeItem(pTir2);
    FreeItem(pBow);
    FreeItem(pEl);
    FreeItem(pTir);
    FreeItem(pAxe);
}

TEST_CASE("d2common: the set mask has a bit per worn item of the same set") {
    ENGINE_TEST_REQUIRE_DATA();
    // Two rows of setitems.txt in one set (Civerb's Vestments starts the file).
    const D2SetItemsTxt * pFirst = Tables()->pTxtSetItems;
    const int nCount = Tables()->nTxtSetItemsSize;
    int nOther = -1;
    for (int i = 1; i < nCount; ++i) {
        if (pFirst[i].set == pFirst[0].set) {
            nOther = i;
            break;
        }
    }
    REQUIRE(nOther > 0);
    const int nBit0 = pFirst[0].setIndex;
    const int nBit1 = pFirst[nOther].setIndex;
    REQUIRE(nBit0 != nBit1);

    D2UnitStrc * pPlayer = NewPlayer(0, 10, 10, 10, true);
    D2UnitStrc * pA = NewItemOfClass(ItemTbls::ItemsConvertItemCodeToItemClassId(pFirst[0].dwItemCode), QUALITY_SET);
    D2UnitStrc * pB = NewItemOfClass(ItemTbls::ItemsConvertItemCodeToItemClassId(pFirst[nOther].dwItemCode), QUALITY_SET);
    CItems::SetItemDataFileIndex(pA, 0);
    CItems::SetItemDataFileIndex(pB, (DWORD)nOther);
    CHECK(CItems::GetEquippedSetItemsMask(pPlayer, pA, 1) == 0u);   // nothing worn yet
    Wear(pPlayer, pA, BODYLOC_L_ARM);
    Wear(pPlayer, pB, BODYLOC_R_ARM);
    CHECK(CItems::GetEquippedSetItemsMask(pPlayer, pA, 1) == ((1u << nBit0) | (1u << nBit1)));
    CHECK(CItems::GetEquippedSetItemsMask(pPlayer, pA, 0) == (1u << nBit1));
    Flag(pB, ITEMFLAG_BROKEN);
    CHECK(CItems::GetEquippedSetItemsMask(pPlayer, pA, 1) == (1u << nBit0));
    Flag(pB, ITEMFLAG_BROKEN, false);
    Flag(pB, ITEMFLAG_DISABLED);
    CHECK(CItems::GetEquippedSetItemsMask(pPlayer, pA, 1) == (1u << nBit0));
    Flag(pB, ITEMFLAG_DISABLED, false);
    // Not a set item, no inventory, or no unit: 0.
    CItems::SetItemQuality(pB, QUALITY_UNIQUE);
    CHECK(CItems::GetEquippedSetItemsMask(pPlayer, pB, 1) == 0u);
    CHECK(CItems::GetEquippedSetItemsMask(pPlayer, pA, 1) == (1u << nBit0));
    D2UnitStrc * pBare = NewPlayer(0, 10, 10, 10);
    CHECK(CItems::GetEquippedSetItemsMask(pBare, pA, 1) == 0u);
    CHECK(CItems::GetEquippedSetItemsMask(nullptr, pA, 1) == 0u);

    // PlayerGetUnidentifiedItemsCount: worn items count unless identified.
    CHECK(CItems::PlayerGetUnidentifiedItemsCount(pPlayer) == 2);
    Flag(pA, ITEMFLAG_IDENTIFIED);
    CHECK(CItems::PlayerGetUnidentifiedItemsCount(pPlayer) == 1);
    CHECK(CItems::PlayerGetUnidentifiedItemsCount(pBare) == 0);

    D2cFreeUnit(pBare);
    FreeItem(pB);
    FreeItem(pA);
    D2cFreeUnit(pPlayer);
}
