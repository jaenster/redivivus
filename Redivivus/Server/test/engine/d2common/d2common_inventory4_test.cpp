// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's inventory, fourth round (Inventory/Inventory.cpp): every reader and writer turns away
// an inventory that is missing or whose signature is not 0x1020304. Items are units built with
// D2Common's own CreateDataItem; codes are from items.txt (1.13c/1.14d).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Inv = D2Common::INVENTORY::Inventory;
namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;

namespace {

// items.txt codes.
const uint32_t kKnife = 0x20666b74;     // "tkf "
const uint32_t kMinorHeal = 0x31706268; // "hp1 ", a 1x1 potion

const uint32_t kSignature = 0x1020304;

struct Item {
    D2UnitStrc u;
    D2StaticPathStrc path;
};

D2UnitStrc * NewItem(uint32_t nCode, int32_t nGuid) {
    Item * t = (Item *)calloc(1, sizeof(Item));
    t->u.eUnitType = UNIT_ITEM;
    t->u.nClassId = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode);
    t->u.nUnitGUID = nGuid;
    t->u.pPath.pStaticPath = &t->path;
    CItems::CreateDataItem(nullptr, &t->u);
    CItems::SetItemQuality(&t->u, QUALITY_NORMAL);
    return &t->u;
}

void FreeItem(D2UnitStrc * pItem) {
    if (pItem->pStatsEx) {
        SE::FreeStatListMemory(pItem);
    }
    CItems::Free(nullptr, pItem);
    free(pItem);
}

D2UnitStrc * NewPlayer(int32_t nClass, int32_t nGuid) {
    D2UnitStrc * p = &D2cMakeUnit(UNIT_PLAYER, nClass, (uint32_t)nGuid)->u;
    Inv::CreatePlayerInventory(nullptr, p);
    return p;
}

// The calls that check the inventory first: each gives 0 / null and touches nothing.
void CheckTurnedAway(D2InventoryStrc * pInv, D2UnitStrc * pItem, D2UnitStrc * pOwner) {
    int nX = -5;
    int nY = -5;
    D2UnitStrc * pOut = nullptr;
    int nCount = -5;
    CHECK(Inv::GetLastItem(pInv) == nullptr);
    CHECK(Inv::PutItemInInventory(pInv, pItem, 0) == 0);
    CHECK(Inv::FindItemGridPosition(pInv, pItem, 0, &nX, &nY, 0) == 0);
    CHECK(Inv::CheckGridCollisions(pInv, pItem, 0, 0, 0, &pOut, &nCount, 0) == 0);
    CHECK(Inv::CheckGridOccupancy(pInv, pItem, 0, 0, 0, &pOut, 0, 0) == 0);
    CHECK(pOut == nullptr);
    CHECK(Inv::GetUnitAndXAndY(pInv, 0, 0, &nX, &nY, 0, 0) == nullptr);
    CHECK(Inv::GetItemByGridOffset(pInv, 0) == nullptr);
    CHECK(Inv::GetEquipedWeapon(pInv) == nullptr);
    CHECK(Inv::GetPrimaryWeapon(pInv) == nullptr);
    CHECK(Inv::FindWornItemByType(pInv, 5) == nullptr);
    Inv::SetCursorItem(pInv, pItem);
    CHECK(Inv::INVENTORYGetHandItem(pInv) == nullptr);
    CHECK(Inv::FindBackpackItemForStack(pInv, pItem, nullptr) == nullptr);
    CHECK(Inv::FindEquippedItemForStack(pInv, pItem, nullptr) == nullptr);
    CHECK(Inv::FindMatchingScrollBook(pInv, pItem, nullptr) == nullptr);
    CHECK(Inv::CanAutoBeltItem(pInv, pItem) == 0);
    CHECK(Inv::FindBeltSlotForPotion(pInv, pItem, &nX) == 0);
    CHECK(Inv::GetItemInBeltSlot(pInv, 0) == nullptr);
    CHECK(Inv::CheckBeltSlotAndGetItem(pInv, pItem, 0, &pOut) == 0);
    CHECK(pOut == nullptr);
    Inv::RemoveAllItems(pInv);
    CHECK(Inv::GetUpdates(pInv) == nullptr);
    Inv::FreeUpdatesFromInventory(pInv);
    CHECK(Inv::ItemItemsInItem(pInv) == 0);
    CHECK(Inv::FindItemByType(pInv, 0, nullptr) == nullptr);
    CHECK(Inv::GetEquippedItemByType(pInv, (eD2ItemTypes)0, nullptr) == nullptr);
    CHECK(Inv::FindItemByCodeInMain(pInv, kKnife, nullptr) == nullptr);
    CHECK(Inv::FindItemByCodeInStash(pInv, kKnife, nullptr) == nullptr);
    CHECK(Inv::CountEquippedSetItems(pInv, 0) == 0);
    Inv::AddCorpse(pInv, 9, 0, UNIT_MONSTER);
    CHECK(Inv::GetCorpse(pInv) == nullptr);
    CHECK(Inv::GetCorpseCount(pInv) == 0);
    CHECK(Inv::RemoveCorpse(pInv, 9, UNIT_MONSTER) == 0);
    Inv::FreeNotifications(pInv);
    CHECK(Inv::FreeRecursiveInventorysWithChilds(pInv) == 0);
    pOut = nullptr;
    Inv::GetCurrentItemOnBodyLocation(pOwner, pInv, &pOut, 4);
    CHECK(pOut == nullptr);
}

}  // namespace

TEST_CASE("d2common: inventory calls turn away a missing or unsigned inventory") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(0, 1);
    D2UnitStrc * knife = NewItem(kKnife, 10);
    D2UnitStrc * potion = NewItem(kMinorHeal, 11);
    D2InventoryStrc * pInv = pl->pInventory;
    REQUIRE(pInv != nullptr);

    CheckTurnedAway(nullptr, knife, pl);
    CheckTurnedAway(nullptr, potion, pl);
    CHECK(Inv::AutoPlaceItemInGrid(nullptr, knife, 0, 0, 0, nullptr, 0) == 0);
    CHECK(Inv::PlaceItemAtCoords(nullptr, knife, 0, 0, 0, 0, 0) == 0);
    CHECK(Inv::RemoveItem(nullptr, knife) == nullptr);
    CHECK(Inv::RemoveItem(pInv, nullptr) == nullptr);
    CHECK(Inv::CheckDoItemBelongToInventory(pInv, nullptr) == 0);
    CHECK(Inv::GetNextItem(nullptr) == nullptr);
    CHECK(Inv::GetCarriedItem(nullptr) == nullptr);
    CHECK(Inv::ItemGetItemDataD2InventoryGridType(nullptr) == 0);

    // The real inventory with its signature taken away for the checks, then given back.
    REQUIRE(pInv->nSignatureMagic == kSignature);
    pInv->nSignatureMagic = 0;
    CheckTurnedAway(pInv, knife, pl);
    CheckTurnedAway(pInv, potion, pl);
    char aParts[16];
    char aColors[16];
    memset(aParts, 0x55, sizeof(aParts));
    memset(aColors, 0x55, sizeof(aColors));
    Inv::SaveCharAppearance(pl, aParts, aColors);
    CHECK(aParts[0] == 0x55);
    CHECK(aColors[0] == 0x55);
    pInv->nSignatureMagic = kSignature;

    // Nothing above went into it.
    CHECK(Inv::GetFirstItem(pInv) == nullptr);
    CHECK(Inv::GetCorpse(pInv) == nullptr);
    CHECK(Inv::INVENTORYGetHandItem(pInv) == nullptr);
    CHECK(Inv::CheckDoItemBelongToInventory(pInv, knife) == 0);

    FreeItem(potion);
    FreeItem(knife);
    D2cFreeUnit(pl);
}
