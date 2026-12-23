// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's item modifiers (Items/ItemMods.cpp), what the d2common_itemmods files leave out: a
// charged skill found and recharged through a socketed child, skill levels from a negative
// level column steeper than the level span, and the maximizing add on a typed item. Rows are
// 1.13c/1.14d properties.txt, skills.txt and items.txt.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Items/ItemMods.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_items.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace c6itemmods {

namespace IM = D2Common::ITEMS::ItemMods;
namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;
namespace Inv = D2Common::INVENTORY::Inventory;

const uint32_t kModFlags = 0x40;
const int kTeleport = 54;   // skills.txt: reqlevel 18
const int kClassic = 0;
const int kExpansion = 101;

// An item of this code, version and level 30, seed 1, with a root stat list.
D2UnitStrc * NewItem(const char * szCode, int nVersion = kExpansion) {
    D2UnitStrc * p = D2cNewItemOfCode(szCode);
    CItems::SetItemDataItemVersion(p, (int16_t)nVersion);
    CItems::SetItemDataItemLevel(p, 30);
    p->pUnitData.pUnitDataItem->sSeed.nSeedLow = 1;
    p->pUnitData.pUnitDataItem->sSeed.nSeedHigh = 0;
    return p;
}

D2StatListExStrc * ModList(D2UnitStrc * pItem) {
    D2StatListExStrc * p = SE::GetStatListByStateOrFlagsIfNotExists(pItem, STATE_none, kModFlags);
    if (!p) {
        p = (D2StatListExStrc *)SE::AllocStatList(nullptr, kModFlags, 0, UNIT_ITEM, 1);
        SE::AttachStatListToUnit(pItem, p, 1);
    }
    return p;
}

int32_t Mod(D2UnitStrc * pUnit, eD2UnitStat eStat, uint32_t nLayer = 0) {
    D2StatListExStrc * pList = SE::GetStatListByStateOrFlagsIfNotExists(pUnit, STATE_none, kModFlags);
    return pList ? SE::GetBaseStatValue(pList, eStat, nLayer) : 0;
}

int32_t Root(D2UnitStrc * pUnit, eD2UnitStat eStat) {
    return SE::GetBaseStatValue(pUnit->pStatsEx, eStat, 0);
}

D2SetsTxtFStrc Prop(int nCode, int nParam, int nMin, int nMax) {
    D2SetsTxtFStrc p;
    p.fcode = nCode;
    p.fparam = nParam;
    p.nModMin = nMin;
    p.nModMax = nMax;
    return p;
}

void Apply(D2UnitStrc * pItem, D2SetsTxtFStrc p) {
    IM::ApplyPropertyToUnitStatsExpansion(0, nullptr, pItem, nullptr, 0, 0, &p, 0, kModFlags, nullptr);
}

}  // namespace c6itemmods

using namespace c6itemmods;

TEST_CASE("d2common: c6 itemmods a socketed item's charged skill is found and recharged through its parent") {
    ENGINE_TEST_REQUIRE_DATA();
    // FindChargedSkill (0016abb2) and SetChargedSkillCharges (0016acfd): when the item's own lists
    // lack the key they walk the items in its inventory (its sockets) and recurse.
    const int nBits = D2cTables()->nChargedSkillLevelBits;
    const uint16_t nKey = (uint16_t)((kTeleport << nBits) | 3);
    D2UnitStrc * pParent = NewItem("hax");
    D2UnitStrc * pChild = NewItem("hax");
    SE::SetStatValue(ModList(pChild), UNITSTAT_item_charged_skill, (20 << 8) | 5, nKey);
    ModList(pParent);
    REQUIRE(Inv::CreatePlayerInventory(nullptr, pParent) != nullptr);
    REQUIRE(Inv::PutItemInInventory(pParent->pInventory, pChild, 1) == 1);

    int32_t nCharges = -1;
    D2StatListExStrc * pList = nullptr;
    CHECK(IM::FindChargedSkill(pParent, kTeleport, 3, &nCharges, &pList) == 1);
    CHECK(nCharges == 5);
    CHECK(pList == SE::GetStatListByStateOrFlagsIfNotExists(pChild, STATE_none, kModFlags));
    // Another level: neither the parent nor the child has it.
    CHECK(IM::FindChargedSkill(pParent, kTeleport, 4, &nCharges, &pList) == 0);
    CHECK(nCharges == 0);
    CHECK(pList == nullptr);

    CHECK(IM::SetChargedSkillCharges(pParent, kTeleport, 3, 9) == 1);
    CHECK(Mod(pChild, UNITSTAT_item_charged_skill, nKey) == ((20 << 8) | 9));
    CHECK(Mod(pParent, UNITSTAT_item_charged_skill, nKey) == 0);
    CHECK(IM::SetChargedSkillCharges(pParent, kTeleport + 1, 3, 9) == 0);

    D2cFreeItem(pChild);
    D2cFreeItem(pParent);
}

TEST_CASE("d2common: c6 itemmods a negative level steeper than the level span gives a level per item level") {
    ENGINE_TEST_REQUIRE_DATA();
    // A negative level column is the item levels per skill level: -((99 - reqlevel) / level),
    // raised to at least 1. Teleport (reqlevel 18) at -200: 81 / -200 = 0, so 1, and the skill
    // level is (30 - 18) / 1 = 12. PropertyFuncCharges (0016f106), AddSkillCharges (0016cfae,
    // properties.txt 243 charged) and AddSkillOnEvent (0016ccfb, 127 hit-skill) all do this.
    const int nBits = D2cTables()->nChargedSkillLevelBits;
    D2UnitStrc * pClassic = NewItem("hax", kClassic);
    D2SetsTxtFStrc p = Prop(243, kTeleport, 5, -200);
    CHECK(IM::PropertyFuncCharges(0, nullptr, pClassic, &p, UNITSTAT_item_charged_skill, 0, 0, kModFlags, nullptr) == 1);
    CHECK((Mod(pClassic, UNITSTAT_item_charged_skill, (uint32_t)((kTeleport << nBits) + 12)) >> 8) == 5);
    D2cFreeItem(pClassic);

    D2UnitStrc * pCharged = NewItem("hax");
    Apply(pCharged, Prop(243, kTeleport, 5, -200));
    CHECK((Mod(pCharged, UNITSTAT_item_charged_skill, (uint32_t)((kTeleport << nBits) + 12)) >> 8) == 5);
    D2cFreeItem(pCharged);

    D2UnitStrc * pEvent = NewItem("hax");
    Apply(pEvent, Prop(127, kTeleport, 10, -200));
    CHECK(Mod(pEvent, UNITSTAT_item_skillonhit, (uint32_t)((kTeleport << 6) + 12)) == 10);
    D2cFreeItem(pEvent);
}

TEST_CASE("d2common: c6 itemmods a preserved roll of zero is rolled and maximizes an enhanced item") {
    ENGINE_TEST_REQUIRE_DATA();
    // AddStatPreserveRolledValueEnhancedIfItem (0016c37a): for an item and type 1 it first raises
    // the base (sMaximizeStatForEnhanced: armor to maxac + 1, a weapon's minimum damage to the
    // items.txt values of both hands), and a zero roll is rolled from min..max.
    D2UnitStrc * pCap = NewItem("cap");
    D2SetsTxtFStrc p = Prop(16, 0, 30, 30);
    CHECK(IM::AddStatPreserveRolledValueEnhancedIfItem(1, nullptr, pCap, &p, 0, UNITSTAT_item_armor_percent, 0, 0, 0,
                                                       kModFlags, nullptr) != 0u);
    CHECK(Root(pCap, UNITSTAT_armorclass) == D2cItemTxt("cap")->dwMaxAc + 1);
    CHECK(Mod(pCap, UNITSTAT_item_armor_percent) == 30);
    D2cFreeItem(pCap);

    // Two-handed sword: min damage 2, two-handed 8 (items.txt 2hs).
    D2UnitStrc * pSword = NewItem("2hs");
    p = Prop(18, 0, 15, 15);
    IM::AddStatPreserveRolledValueEnhancedIfItem(1, nullptr, pSword, &p, 0, UNITSTAT_item_mindamage_percent, 0, 0, 0,
                                                 kModFlags, nullptr);
    CHECK(Root(pSword, UNITSTAT_mindamage) == D2cItemTxt("2hs")->nMinDam);
    CHECK(Root(pSword, UNITSTAT_secondary_mindamage) == D2cItemTxt("2hs")->n2HandMinDam);
    CHECK(D2cItemTxt("2hs")->n2HandMinDam != 0);
    CHECK(Mod(pSword, UNITSTAT_item_mindamage_percent) == 15);
    D2cFreeItem(pSword);
}

TEST_CASE("d2common: c6 itemmods expansion enhanced damage too small for a two-hander adds one to both maxima") {
    ENGINE_TEST_REQUIRE_DATA();
    // PropertyFuncEnhancedDamage (0016dde1): when the percent of the larger max damage rounds to
    // nothing (2hs: 17 * 5 / 100 = 0), max damage gets +1 and, with two-handed damage, so does
    // the secondary maximum.
    D2UnitStrc * pSword = NewItem("2hs");
    D2SetsTxtFStrc p = Prop(29, 0, 5, 5);
    IM::PropertyFuncEnhancedDamage(0, nullptr, pSword, &p, (eD2UnitStat)-1, 0, 0, kModFlags, nullptr);
    CHECK(Mod(pSword, UNITSTAT_item_maxdamage_percent) == 0);
    CHECK(Mod(pSword, UNITSTAT_maxdamage) == 1);
    CHECK(Mod(pSword, UNITSTAT_secondary_maxdamage) == 1);
    D2cFreeItem(pSword);
}

TEST_CASE("d2common: c6 itemmods property adders refuse a missing property or an item without an items.txt row") {
    ENGINE_TEST_REQUIRE_DATA();
    // Each Add* handler (the func column of properties.txt) returns 0 without a property; the
    // damage handlers also return 0 when the item's class has no items.txt row; the socket,
    // charge and ethereal handlers when the target is not an item.
    D2UnitStrc * pAxe = NewItem("hax");
    CHECK(IM::AddMinDamage(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddMaxDamage(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatSimple(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddSkillTabBonus(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatFixedOrRolledMaxDamageAware(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatWithLayerFromParam7(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddStatLayerFromParam4Lo(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::ApplyEthereal(0, nullptr, pAxe, nullptr, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    CHECK(Mod(pAxe, UNITSTAT_mindamage) == 0);
    CHECK(Mod(pAxe, UNITSTAT_maxdamage) == 0);

    D2cTestUnit * pMon = D2cMakeUnit(UNIT_MONSTER);
    D2SetsTxtFStrc p = Prop(194, 0, 2, 2);   // properties.txt sock
    CHECK(IM::SetSockets(0, nullptr, &pMon->u, &p, 0, 0, 0, 0, 0, kModFlags, nullptr) == 0u);
    p = Prop(243, kTeleport, 5, 3);
    CHECK(IM::AddSkillCharges(0, nullptr, &pMon->u, &p, 0, UNITSTAT_item_charged_skill, 0, 0, 0, kModFlags, nullptr) == 0u);
    free(pMon);

    // A class past items.txt: no row to take the base damage from.
    D2cTestItem * pOdd = D2cMakeItem(100000, 77);
    p = Prop(21, 0, 3, 3);
    CHECK(IM::AddMinDamage(0, nullptr, &pOdd->u, &p, 0, UNITSTAT_mindamage, 0, 3, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddMaxDamage(0, nullptr, &pOdd->u, &p, 0, UNITSTAT_maxdamage, 0, 3, 0, kModFlags, nullptr) == 0u);
    CHECK(IM::AddEnhancedDamage(0, nullptr, &pOdd->u, &p, 0, 0, 0, 30, 0, kModFlags, nullptr) == 0u);
    CHECK(pOdd->u.pStatsEx == nullptr);
    free(pOdd);
    D2cFreeItem(pAxe);
}

TEST_CASE("d2common: c6 itemmods a charge record without a maximum is not recharged") {
    ENGINE_TEST_REQUIRE_DATA();
    // SetChargedSkillCharges (0016acfd): a record whose max charges (bits 8..15) are 0 is left as is.
    const int nBits = D2cTables()->nChargedSkillLevelBits;
    const uint16_t nKey = (uint16_t)((kTeleport << nBits) | 3);
    D2UnitStrc * pAxe = NewItem("hax");
    SE::SetStatValue(ModList(pAxe), UNITSTAT_item_charged_skill, 5, nKey);
    CHECK(IM::SetChargedSkillCharges(pAxe, kTeleport, 3, 2) == 0);
    CHECK(Mod(pAxe, UNITSTAT_item_charged_skill, nKey) == 5);
    D2cFreeItem(pAxe);
}

TEST_CASE("d2common: c6 itemmods set bonuses and runeword rolls skip items without their rows") {
    ENGINE_TEST_REQUIRE_DATA();
    // ApplySetBonuses (0016b81f) stops when a set item's file index has no setitems.txt row;
    // RollRunewordMostlikely (0016b692) returns 0 for an item that forms no runeword.
    D2UnitStrc * pSet = D2cNewItemOfCode("hax", QUALITY_SET);
    CItems::SetItemDataFileIndex(pSet, 0xfff);
    REQUIRE(D2Common::DATATBLS::ItemTbls::GetSetItemsLine(0xfff) == nullptr);
    D2UnitStrc * pOwner = D2cNewUnit(UNIT_PLAYER, 0);
    IM::ApplySetBonuses(pOwner, pSet, 1);
    CHECK(SE::GetStatListByStateOrFlagsIfNotExists(pSet, STATE_none, kModFlags) == nullptr);
    D2cFreeUnit(pOwner);
    D2cFreeItem(pSet);

    D2UnitStrc * pAxe = NewItem("hax");
    CHECK(CItems::CalcRunewordByItem(pAxe) == nullptr);
    CHECK(IM::RollRunewordMostlikely(pAxe, nullptr, 0) == 0);
    D2cFreeItem(pAxe);
}
