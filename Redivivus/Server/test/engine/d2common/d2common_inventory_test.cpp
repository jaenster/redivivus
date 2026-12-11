// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's inventory (Inventory/Inventory.cpp; cases of redivivus_engine_test): the item list,
// cursor, corpse and update lists on inventories built with CreatePlayerInventory, and, with the
// tables, grid placement, body locations and the belt for items built here by hand (a unit, its
// item data and a static path; the class id comes from items.txt by code).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Inv = D2Common::INVENTORY::Inventory;

namespace {

// items.txt codes (1.13c/1.14d) and their inventory sizes (invwidth x invheight).
const uint32_t kRing = 0x206e6972;     // "rin ", 1x1
const uint32_t kHealing1 = 0x20317068; // "hp1 ", 1x1, a potion
const uint32_t kCap = 0x20706163;      // "cap ", 2x2
const uint32_t kQuilted = 0x20697571;  // "qui ", 2x3
const uint32_t kHandAxe = 0x20786168;  // "hax ", 1x3
const uint32_t kCube = 0x20786f62;     // "box ", the Horadric Cube, 2x2

struct TestItem {
    D2UnitStrc u;
    D2UnitDataItemStrc data;
    D2StaticPathStrc path;
};

TestItem * MakeItem(int32_t nClassId, int32_t nGuid) {
    TestItem * t = (TestItem *)calloc(1, sizeof(TestItem));
    t->u.eUnitType = UNIT_ITEM;
    t->u.nClassId = nClassId;
    t->u.nUnitGUID = nGuid;
    t->u.pUnitData.pUnitDataItem = &t->data;
    t->u.pPath.pStaticPath = &t->path;
    t->data.nPlayerGUID = 12345;
    return t;
}

TestItem * MakeItemByCode(uint32_t nCode, int32_t nGuid) {
    return MakeItem(D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode), nGuid);
}

D2UnitStrc * MakePlayer(int32_t nClass, int32_t nGuid) {
    D2UnitStrc * p = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    p->eUnitType = UNIT_PLAYER;
    p->nClassId = nClass;
    p->nUnitGUID = nGuid;
    return p;
}

D2ItemInventoryNodeStrc & Node(TestItem * t) {
    return t->data.sInvNode;
}

}  // namespace

TEST_CASE("d2common: a new inventory is signed, empty and tied to its owner") {
    D2UnitStrc * pl = MakePlayer(0, 77);
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, pl);
    REQUIRE(inv != nullptr);
    CHECK(inv->nSignatureMagic == 0x1020304);
    CHECK(inv->pOwner == pl);
    CHECK(pl->pInventory == inv);
    CHECK(Inv::GetOwnerGUID(inv) == 77);
    CHECK(Inv::GetFirstItem(inv) == nullptr);
    CHECK(Inv::GetLastItem(inv) == nullptr);
    CHECK(Inv::ItemItemsInItem(inv) == 0);
    CHECK(Inv::INVENTORYGetHandItem(inv) == nullptr);
    CHECK(Inv::GetCorpseCount(inv) == 0);
    Inv::SetOwnerGUID(inv, 5);
    CHECK(Inv::GetOwnerGUID(inv) == 5);

    // A wrong signature makes every accessor refuse.
    inv->nSignatureMagic = 0;
    CHECK(Inv::GetOwnerGUID(inv) == -1);
    Inv::SetOwnerGUID(inv, 9);
    CHECK(inv->nOwnerGUID == 5);
    CHECK(Inv::GetFirstItem(inv) == nullptr);
    CHECK(Inv::ItemItemsInItem(inv) == 0);
    Inv::FreeInventory(inv);   // refused too
    CHECK(pl->pInventory == inv);
    inv->nSignatureMagic = 0x1020304;

    Inv::FreeInventory(inv);
    CHECK(pl->pInventory == nullptr);
    CHECK(Inv::GetOwnerGUID(nullptr) == -1);
    Inv::FreeInventory(nullptr);

    D2InventoryStrc * loose = Inv::CreatePlayerInventory(nullptr, nullptr);
    REQUIRE(loose != nullptr);
    CHECK(loose->pOwner == nullptr);
    CHECK(loose->nOwnerGUID == 0);
    Inv::FreeInventory(loose);
    free(pl);
}

TEST_CASE("d2common: corpses are kept in order and only non-players are counted") {
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    Inv::AddCorpse(inv, 10, 0x11, UNIT_PLAYER);
    Inv::AddCorpse(inv, 20, 0x22, UNIT_MONSTER);
    Inv::AddCorpse(inv, 30, 0x33, UNIT_MONSTER);
    CHECK(Inv::GetCorpseCount(inv) == 2);
    D2CorpseStrc * c = Inv::GetCorpse(inv);
    REQUIRE(c != nullptr);
    CHECK(Inv::RoomCorpseGetGUID(c) == 10);
    CHECK(Inv::CorpseGetMercClassId(c) == 0x11);
    CHECK(Inv::CorpseGetData(c) == UNIT_PLAYER);
    c = Inv::GetNextCorpse(c);
    CHECK(Inv::RoomCorpseGetGUID(c) == 20);
    CHECK(Inv::CorpseGetData(c) == UNIT_MONSTER);
    c = Inv::GetNextCorpse(c);
    CHECK(Inv::RoomCorpseGetGUID(c) == 30);
    CHECK(Inv::GetNextCorpse(c) == nullptr);
    CHECK(Inv::GetNextCorpse(nullptr) == nullptr);
    CHECK(Inv::RoomCorpseGetGUID(nullptr) == 0);
    CHECK(Inv::CorpseGetMercClassId(nullptr) == 0);
    CHECK(Inv::CorpseGetData(nullptr) == UNIT_PLAYER);

    // GUID and type must both match.
    CHECK(Inv::RemoveCorpse(inv, 20, UNIT_PLAYER) == 0);
    CHECK(Inv::RemoveCorpse(inv, 99, UNIT_MONSTER) == 0);
    CHECK(Inv::RemoveCorpse(inv, 30, UNIT_MONSTER) == 1);   // the tail
    CHECK(inv->pCorpseLast != nullptr);
    CHECK(Inv::RoomCorpseGetGUID(inv->pCorpseLast) == 20);
    CHECK(Inv::GetCorpseCount(inv) == 1);
    CHECK(Inv::RemoveCorpse(inv, 10, UNIT_PLAYER) == 1);    // the head: the count stays
    CHECK(Inv::GetCorpseCount(inv) == 1);
    CHECK(Inv::RoomCorpseGetGUID(Inv::GetCorpse(inv)) == 20);
    CHECK(Inv::RemoveCorpse(inv, 20, UNIT_MONSTER) == 1);
    CHECK(Inv::GetCorpse(inv) == nullptr);
    CHECK(inv->pCorpseLast == nullptr);
    CHECK(Inv::GetCorpseCount(inv) == 0);

    // FreeNotifications drops the list (and, like the original, leaves the count alone).
    Inv::AddCorpse(inv, 1, 0, UNIT_MONSTER);
    Inv::AddCorpse(inv, 2, 0, UNIT_MONSTER);
    Inv::FreeNotifications(inv);
    CHECK(Inv::GetCorpse(inv) == nullptr);
    CHECK(Inv::GetCorpseCount(inv) == 2);
    CHECK(Inv::RemoveCorpse(nullptr, 1, UNIT_MONSTER) == 0);
    CHECK(Inv::GetCorpse(nullptr) == nullptr);
    CHECK(Inv::GetCorpseCount(nullptr) == 0);
    Inv::AddCorpse(inv, 3, 0, UNIT_PLAYER);
    Inv::FreeInventory(inv);   // frees the corpse left
}

TEST_CASE("d2common: the update list holds each item GUID once, in order") {
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * a = MakeItem(0, 101);
    TestItem * b = MakeItem(0, 202);
    CHECK(Inv::GetUpdates(inv) == nullptr);
    Inv::UpsertToUpdateList(inv, &a->u);
    Inv::UpsertToUpdateList(inv, &b->u);
    Inv::UpsertToUpdateList(inv, &a->u);
    CHECK(Inv::IsInToBeUpdatedList(inv, 101) == 1);
    CHECK(Inv::IsInToBeUpdatedList(inv, 202) == 1);
    CHECK(Inv::IsInToBeUpdatedList(inv, 303) == 0);
    D2InventoryToBeUpdatedStrc * u = Inv::GetUpdates(inv);
    REQUIRE(u != nullptr);
    CHECK(Inv::GetUpdatesUUid(u) == 101);
    u = Inv::GetNextUpdate(u);
    CHECK(Inv::GetUpdatesUUid(u) == 202);
    CHECK(Inv::GetNextUpdate(u) == nullptr);
    CHECK(Inv::GetNextUpdate(nullptr) == nullptr);
    CHECK(Inv::GetUpdatesUUid(nullptr) == 0);

    // Only items go in.
    D2UnitStrc * pl = MakePlayer(0, 303);
    Inv::UpsertToUpdateList(inv, pl);
    CHECK(Inv::IsInToBeUpdatedList(inv, 303) == 0);

    Inv::FreeUpdatesFromInventory(inv);
    CHECK(Inv::GetUpdates(inv) == nullptr);
    CHECK(Inv::IsInToBeUpdatedList(inv, 101) == 0);
    Inv::UpsertToUpdateList(inv, &b->u);
    CHECK(Inv::GetUpdatesUUid(Inv::GetUpdates(inv)) == 202);
    CHECK(Inv::GetUpdates(nullptr) == nullptr);
    CHECK(Inv::IsInToBeUpdatedList(nullptr, 202) == 0);
    Inv::FreeInventory(inv);   // frees the update left
    free(a);
    free(b);
    free(pl);
}

TEST_CASE("d2common: the cursor item belongs to the inventory until it is let go") {
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    D2InventoryStrc * other = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * it = MakeItem(0, 55);
    CHECK(Inv::CheckDoItemBelongToInventory(inv, &it->u) == 0);
    Inv::SetCursorItem(inv, &it->u);
    CHECK(Inv::INVENTORYGetHandItem(inv) == &it->u);
    CHECK(Node(it).pInventory == inv);
    CHECK(Inv::CheckDoItemBelongToInventory(inv, &it->u) == 1);
    CHECK(Inv::CheckDoItemBelongToInventory(other, &it->u) == 0);
    CHECK(Inv::IsItemOwnedBy(inv, &it->u) == &it->u);
    CHECK(Inv::IsItemOwnedBy(other, &it->u) == nullptr);
    CHECK(Inv::RemoveItem(other, &it->u) == nullptr);
    CHECK(Inv::ItemItemsInItem(inv) == 0);   // the cursor is not in the item list

    // Clearing the cursor takes the item out and forgets its owner.
    Inv::SetCursorItem(inv, nullptr);
    CHECK(Inv::INVENTORYGetHandItem(inv) == nullptr);
    CHECK(Node(it).pInventory == nullptr);
    CHECK(it->data.nPlayerGUID == -1);
    CHECK(Inv::CheckDoItemBelongToInventory(inv, &it->u) == 0);

    // A non-item is ignored.
    D2UnitStrc * pl = MakePlayer(0, 1);
    Inv::SetCursorItem(inv, pl);
    CHECK(Inv::INVENTORYGetHandItem(inv) == nullptr);
    CHECK(Inv::CheckDoItemBelongToInventory(inv, pl) == 0);
    CHECK(Inv::CheckDoItemBelongToInventory(nullptr, &it->u) == 0);
    Inv::SetCursorItem(inv, &it->u);
    Inv::FreeInventory(inv);   // frees with the cursor item still held
    CHECK(Node(it).pInventory == nullptr);
    Inv::FreeInventory(other);
    free(it);
    free(pl);
}

TEST_CASE("d2common: the primary weapon GUID follows SetOrClearCursorItem") {
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * a = MakeItem(0, 31);
    TestItem * b = MakeItem(0, 32);
    Inv::SetOrClearCursorItem(inv, &a->u, TRUE);
    CHECK(inv->dwPrimaryWeaponGUID == 31);
    Inv::SetOrClearCursorItem(inv, &b->u, FALSE);   // not the primary: unchanged
    CHECK(inv->dwPrimaryWeaponGUID == 31);
    Inv::SetOrClearCursorItem(inv, &a->u, FALSE);
    CHECK(inv->dwPrimaryWeaponGUID == -1);
    CHECK(Inv::GetEquipedWeapon(inv) == nullptr);
    CHECK(Inv::GetPrimaryWeapon(inv) == nullptr);
    Inv::FreeInventory(inv);
    free(a);
    free(b);
}

// PutItemInInventory only lists items in an item's own inventory (sockets): x is the slot number.
TEST_CASE("d2common: items put into an item's inventory are chained in order") {
    TestItem * host = MakeItem(0, 1);
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, &host->u);
    TestItem * r1 = MakeItem(0, 2);
    TestItem * r2 = MakeItem(0, 3);
    TestItem * r3 = MakeItem(0, 4);
    CHECK(Inv::PutItemInInventory(inv, &r1->u, 0) == 1);
    CHECK(Inv::PutItemInInventory(inv, &r2->u, 0) == 1);
    CHECK(Inv::PutItemInInventory(inv, &r3->u, 0) == 1);
    CHECK(Inv::ItemItemsInItem(inv) == 3);
    CHECK(Inv::GetFirstItem(inv) == &r1->u);
    CHECK(Inv::GetLastItem(inv) == &r3->u);
    CHECK(Inv::GetNextItem(&r1->u) == &r2->u);
    CHECK(Inv::GetNextItem(&r2->u) == &r3->u);
    CHECK(Inv::GetNextItem(&r3->u) == nullptr);
    CHECK(r1->path.nPosX == 0);
    CHECK(r2->path.nPosX == 1);
    CHECK(r3->path.nPosX == 2);
    CHECK(Node(r2).eInventoryGridType == INVENTORY_GRID_TYPE_INVENTORY);
    CHECK(Inv::ItemGetItemDataD2InventoryGridType(&r2->u) == INVENTORY_GRID_TYPE_INVENTORY);
    CHECK(r2->data.nPlayerGUID == -1);

    // Taking the middle one out relinks the list.
    CHECK(Inv::RemoveItem(inv, &r2->u) == &r2->u);
    CHECK(Inv::ItemItemsInItem(inv) == 2);
    CHECK(Inv::GetNextItem(&r1->u) == &r3->u);
    CHECK(Node(r2).pInventory == nullptr);
    CHECK(Node(r2).eInventoryGridType == INVENTORY_GRID_TYPE_NONE);
    CHECK(Inv::RemoveItem(inv, &r2->u) == nullptr);

    // Putting an item listed elsewhere moves it.
    D2InventoryStrc * inv2 = Inv::CreatePlayerInventory(nullptr, &r2->u);
    CHECK(Inv::PutItemInInventory(inv2, &r3->u, 0) == 1);
    CHECK(Inv::ItemItemsInItem(inv) == 1);
    CHECK(Inv::GetLastItem(inv) == &r1->u);
    CHECK(Inv::CheckDoItemBelongToInventory(inv2, &r3->u) == 1);

    // A player's or an ownerless inventory takes nothing this way, yet answers 1.
    D2UnitStrc * pl = MakePlayer(0, 9);
    D2InventoryStrc * plInv = Inv::CreatePlayerInventory(nullptr, pl);
    CHECK(Inv::PutItemInInventory(plInv, &r2->u, 0) == 1);
    CHECK(Inv::ItemItemsInItem(plInv) == 0);
    D2InventoryStrc * loose = Inv::CreatePlayerInventory(nullptr, nullptr);
    CHECK(Inv::PutItemInInventory(loose, &r2->u, 0) == 1);
    CHECK(Inv::ItemItemsInItem(loose) == 0);
    CHECK(Inv::PutItemInInventory(inv, pl, 0) == 0);
    CHECK(Inv::PutItemInInventory(nullptr, &r2->u, 0) == 0);

    // FreeRecursiveInventorysWithChilds empties the list and clears the cursor and weapon.
    inv->dwPrimaryWeaponGUID = 2;
    CHECK(Inv::FreeRecursiveInventorysWithChilds(inv) == 1);
    CHECK(Inv::GetFirstItem(inv) == nullptr);
    CHECK(Inv::ItemItemsInItem(inv) == 0);
    CHECK(inv->dwPrimaryWeaponGUID == -1);
    CHECK(Inv::FreeRecursiveInventorysWithChilds(nullptr) == 0);

    Inv::RemoveAllItems(inv2);
    CHECK(Inv::GetFirstItem(inv2) == nullptr);
    Inv::FreeInventory(inv);
    Inv::FreeInventory(inv2);
    Inv::FreeInventory(plInv);
    Inv::FreeInventory(loose);
    free(host);
    free(r1);
    free(r2);
    free(r3);
    free(pl);
}

TEST_CASE("d2common: small item helpers on inventories") {
    TestItem * it = MakeItem(0, 66);
    D2UnitStrc * pl = MakePlayer(0, 1);
    CHECK(Inv::IsUnitItem(&it->u) == 1);
    CHECK(Inv::IsUnitItem(pl) == 0);
    CHECK(Inv::IsUnitItem(nullptr) == 0);
    CHECK(Inv::ItemGetGUID(&it->u) == 66);
    CHECK(Inv::ItemGetGUID(pl) == 0);
    CHECK(Inv::ItemGetGUID(nullptr) == 0);
    CHECK(Inv::GetCarriedItem(&it->u) == &it->u);
    CHECK(Inv::GetCarriedItem(pl) == nullptr);
    CHECK(Inv::GetNextItem(pl) == nullptr);
    CHECK(Inv::ItemGetItemDataD2InventoryGridType(pl) == 0);

    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    it->path.nPosX = 6;
    CHECK(Inv::IsItemLocationValid(inv, &it->u) == 6);
    CHECK(Inv::GetItemXPosition(inv, &it->u) == 6);
    it->path.nPosX = 11;   // the swap slots (x 11 and 12) are not body locations
    CHECK(Inv::IsItemLocationValid(inv, &it->u) == 0);
    CHECK(Inv::GetItemXPosition(inv, &it->u) == 11);
    CHECK(Inv::IsItemLocationValid(inv, pl) == 0);
    CHECK(Inv::GetItemByGridOffset(inv, 13) == nullptr);
    CHECK(Inv::GetItemByGridOffset(inv, 4) == nullptr);   // allocates the empty body grid
    CHECK(inv->nGridCount == 1);
    CHECK(inv->pGrids[0].bWidth == 13);
    CHECK(inv->pGrids[0].bHeight == 1);
    CHECK(Inv::GetItemInBeltSlot(inv, 3) == nullptr);   // and the 16-slot belt grid
    CHECK(inv->pGrids[1].bWidth == 16);
    CHECK(inv->pGrids[1].bHeight == 1);
    CHECK(Inv::GetItemInBeltSlot(inv, 16) == nullptr);
    CHECK(Inv::GetWeaponHandedness(pl, inv) == -1);
    CHECK(Inv::GetItemAtBodyLoc(inv, &it->u, 13) == 0);
    Inv::FreeInventory(inv);
    free(it);
    free(pl);
}

// Inventory.txt row 0 (Amazon) gives the player backpack: gridx 10, gridy 4.
TEST_CASE("d2common: a player's backpack places items by neighbour score") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = MakePlayer(0, 500);
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, pl);
    TestItem * r1 = MakeItemByCode(kRing, 1);
    TestItem * r2 = MakeItemByCode(kRing, 2);
    TestItem * cap = MakeItemByCode(kCap, 3);

    int nX = -1;
    int nY = -1;
    // Height 1, player: scanned from the right column and bottom row; the first best score (2,
    // two grid edges) is the bottom-right corner (9,3).
    CHECK(Inv::FindItemGridPosition(inv, &r1->u, 0, &nX, &nY, 0) == 1);
    CHECK(nX == 9);
    CHECK(nY == 3);
    REQUIRE(Inv::AutoPlaceItemInGrid(inv, &r1->u, 0, 0, 0, nullptr, 0) == 1);
    CHECK(inv->nGridCount == 3);
    CHECK(inv->pGrids[2].bWidth == 10);
    CHECK(inv->pGrids[2].bHeight == 4);
    CHECK(inv->pGrids[2].pGridCells[9 + 3 * 10] == &r1->u);
    CHECK(r1->path.nPosX == 9);
    CHECK(r1->path.nPosY == 3);
    CHECK(Node(r1).eInventoryGrid == INVENTORY_GRID_INVENTORY + 1);
    CHECK(Node(r1).eInventoryGridType == INVENTORY_GRID_TYPE_INVENTORY);
    CHECK(r1->data.nPlayerGUID == 500);
    CHECK(Inv::ItemItemsInItem(inv) == 1);
    CHECK(inv->pGrids[2].pFirstItem == &r1->u);

    // The second ring scores 2 at (9,2) too (edge and the ring below), found first.
    REQUIRE(Inv::AutoPlaceItemInGrid(inv, &r2->u, 0, 0, 0, nullptr, 0) == 1);
    CHECK(r2->path.nPosX == 9);
    CHECK(r2->path.nPosY == 2);

    // 2x2, player: rows from the top; (0,0) scores 4 but (8,0) scores 5 (right and top edges and
    // the ring at (9,2) under it).
    REQUIRE(Inv::AutoPlaceItemInGrid(inv, &cap->u, 0, 0, 0, nullptr, 0) == 1);
    CHECK(cap->path.nPosX == 8);
    CHECK(cap->path.nPosY == 0);
    CHECK(inv->pGrids[2].pGridCells[9 + 1 * 10] == &cap->u);
    CHECK(Inv::ItemItemsInItem(inv) == 3);

    // Removing a page item clears all its cells.
    CHECK(Inv::RemoveItem(inv, &cap->u) == &cap->u);
    for (int i = 0; i < 40; ++i) {
        CHECK(inv->pGrids[2].pGridCells[i] != &cap->u);
    }
    CHECK(Inv::ItemItemsInItem(inv) == 2);
    Inv::FreeInventory(inv);
    CHECK(Node(r1).pInventory == nullptr);
    free(r1);
    free(r2);
    free(cap);
    free(pl);
}

TEST_CASE("d2common: an ownerless grid takes the first free slot until it is full") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * ring = MakeItemByCode(kRing, 1);
    TestItem * axe = MakeItemByCode(kHandAxe, 2);
    int nX = -1;
    int nY = -1;
    // Height 1: from the right column, top down: (9,0).
    CHECK(Inv::FindItemGridPosition(inv, &ring->u, 0, &nX, &nY, 0) == 1);
    CHECK(nX == 9);
    CHECK(nY == 0);
    // Taller items: from the left column, top down: (0,0).
    CHECK(Inv::FindItemGridPosition(inv, &axe->u, 0, &nX, &nY, 0) == 1);
    CHECK(nX == 0);
    CHECK(nY == 0);
    CHECK(Node(ring).pInventory == nullptr);   // finding places nothing

    // Ten caps (2x2) fill the 10x4 page column by column.
    TestItem * aCaps[10];
    for (int i = 0; i < 10; ++i) {
        aCaps[i] = MakeItemByCode(kCap, 10 + i);
        REQUIRE(Inv::AutoPlaceItemInGrid(inv, &aCaps[i]->u, 0, 0, 0, nullptr, 0) == 1);
        CHECK(aCaps[i]->path.nPosX == (i / 2) * 2);
        CHECK(aCaps[i]->path.nPosY == (i % 2) * 2);
        CHECK(aCaps[i]->data.nPlayerGUID == -1);
    }
    CHECK(Inv::FindItemGridPosition(inv, &ring->u, 0, &nX, &nY, 0) == 0);
    CHECK(Inv::AutoPlaceItemInGrid(inv, &ring->u, 0, 0, 0, nullptr, 0) == 0);
    CHECK(Inv::ItemItemsInItem(inv) == 10);
    CHECK(Inv::FindItemGridPosition(inv, nullptr, 0, &nX, &nY, 0) == 0);
    Inv::FreeInventory(inv);
    for (int i = 0; i < 10; ++i) {
        free(aCaps[i]);
    }
    free(ring);
    free(axe);
}

TEST_CASE("d2common: placing at coordinates checks bounds and overlap") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * cap = MakeItemByCode(kCap, 1);
    TestItem * cap2 = MakeItemByCode(kCap, 2);
    TestItem * quilt = MakeItemByCode(kQuilted, 3);
    TestItem * cube = MakeItemByCode(kCube, 4);

    CHECK(Inv::PlaceItemAtCoords(inv, &cap->u, 9, 3, 0, 0, 0) == 0);    // past the edge
    CHECK(Inv::PlaceItemAtCoords(inv, &cap->u, -1, 0, 0, 0, 0) == 0);
    REQUIRE(Inv::PlaceItemAtCoords(inv, &cap->u, 3, 1, 0, 0, 0) == 1);
    CHECK(Inv::PlaceItemAtCoords(inv, &cap2->u, 4, 2, 0, 0, 0) == 0);   // overlaps (4,2)
    CHECK(Node(cap2).pInventory == nullptr);

    int nX = -1;
    int nY = -1;
    CHECK(Inv::GetUnitAndXAndY(inv, 4, 2, &nX, &nY, 0, 0) == &cap->u);
    CHECK(nX == 3);
    CHECK(nY == 1);
    CHECK(Inv::GetUnitAndXAndY(inv, 0, 0, &nX, &nY, 0, 0) == nullptr);
    CHECK(Inv::GetUnitAndXAndY(inv, -1, 0, &nX, &nY, 0, 0) == nullptr);

    // A 2x3 quilt at (2,0) covers x 2..3, y 0..2: it meets the cap.
    D2UnitStrc * pHit = nullptr;
    int nHits = -1;
    CHECK(Inv::CheckGridCollisions(inv, &quilt->u, 2, 0, 0, &pHit, &nHits, 0) == 0);
    CHECK(pHit == &cap->u);
    CHECK(nHits == 1);
    pHit = nullptr;
    CHECK(Inv::CheckGridCollisions(inv, &quilt->u, 6, 0, 0, &pHit, &nHits, 0) == 1);
    CHECK(nHits == 0);
    CHECK(Inv::CheckGridCollisions(inv, &quilt->u, 9, 0, 0, &pHit, &nHits, 0) == 0);   // off the side
    CHECK(Inv::CheckGridCollisions(inv, &quilt->u, 0, 0, 0, &pHit, &nHits, 0xff) == 0);

    // Occupancy: one item under the box can be swapped, two cannot.
    pHit = nullptr;
    CHECK(Inv::CheckGridOccupancy(inv, &quilt->u, 2, 0, 0, &pHit, 0, 0) == 1);
    CHECK(pHit == &cap->u);
    REQUIRE(Inv::PlaceItemAtCoords(inv, &cap2->u, 1, 0, 0, 0, 0) == 1);
    CHECK(Inv::CheckGridOccupancy(inv, &quilt->u, 2, 0, 0, &pHit, 0, 0) == 0);
    CHECK(pHit == nullptr);
    CHECK(Inv::CheckGridOccupancy(inv, &quilt->u, 9, 0, 0, &pHit, 0, 0) == 0);

    // With the box check, the Horadric Cube under the item refuses the swap.
    REQUIRE(Inv::PlaceItemAtCoords(inv, &cube->u, 7, 2, 0, 0, 0) == 1);
    CHECK(Inv::CheckGridOccupancy(inv, &quilt->u, 7, 1, 0, &pHit, 0, 0) == 1);
    CHECK(Inv::CheckGridOccupancy(inv, &quilt->u, 7, 1, 0, &pHit, 0, 1) == 0);
    Inv::FreeInventory(inv);
    free(cap);
    free(cap2);
    free(quilt);
    free(cube);
}

// Body locations are cells 0..12 of grid 0 (BodyLocs.txt order: 1 head ... 10 gloves; 11 and 12
// are the swapped weapon slots).
TEST_CASE("d2common: body-location slots take one item each and mark swap slots") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * ring = MakeItemByCode(kRing, 1);
    TestItem * ring2 = MakeItemByCode(kRing, 2);
    TestItem * axe = MakeItemByCode(kHandAxe, 3);
    REQUIRE(Inv::GetItemAtBodyLoc(inv, &ring->u, 6) == 1);
    CHECK(Inv::GetItemByGridOffset(inv, 6) == &ring->u);
    CHECK(Node(ring).eInventoryGrid == INVENTORY_GRID_BODYLOC + 1);
    CHECK(Node(ring).eInventoryGridType == INVENTORY_GRID_TYPE_BODYLOC);
    CHECK(ring->path.nPosX == 6);
    CHECK(Inv::GetItemAtBodyLoc(inv, &ring2->u, 6) == 0);   // taken
    REQUIRE(Inv::GetItemAtBodyLoc(inv, &axe->u, 11) == 1);
    CHECK(Node(axe).eInventoryGridType == INVENTORY_GRID_TYPE_SWAPPED);
    CHECK(inv->pGrids[0].pFirstItem == &ring->u);
    CHECK(Inv::RemoveItem(inv, &ring->u) == &ring->u);
    CHECK(Inv::GetItemByGridOffset(inv, 6) == nullptr);
    CHECK(Inv::GetItemAtBodyLoc(inv, &ring2->u, 6) == 1);
    Inv::FreeInventory(inv);
    free(ring);
    free(ring2);
    free(axe);
}

// Without a belt the belt has one row of four slots (belts.txt row 2), and potions auto-belt.
TEST_CASE("d2common: potions go into the belt's free slots") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * aPots[5];
    for (int i = 0; i < 5; ++i) {
        aPots[i] = MakeItemByCode(kHealing1, i + 1);
    }
    TestItem * cap = MakeItemByCode(kCap, 9);
    CHECK(Inv::CanPlaceItemInBelt(inv, &cap->u, 0) == 0);   // not beltable
    REQUIRE(Inv::CanPlaceItemInBelt(inv, &aPots[0]->u, 0) == 1);
    CHECK(Inv::GetItemInBeltSlot(inv, 0) == &aPots[0]->u);
    CHECK(Node(aPots[0]).eInventoryGridType == INVENTORY_GRID_TYPE_BELT);
    CHECK(Inv::CanPlaceItemInBelt(inv, &aPots[1]->u, 0) == 0);  // slot taken
    CHECK(Inv::CanPlaceItemInBelt(inv, &aPots[1]->u, 16) == 0);
    CHECK(Inv::CanAutoBeltItem(inv, &aPots[1]->u) == 1);       // same potion in the front row
    CHECK(Inv::CanAutoBeltItem(inv, &cap->u) == 0);

    int nSlot = -1;
    // Its column has no second row, so the next free front slot.
    CHECK(Inv::FindBeltSlotForPotion(inv, &aPots[1]->u, &nSlot) == 1);
    CHECK(nSlot == 1);
    CHECK(Inv::PlacePotionInBelt(inv, &aPots[1]->u) == 1);
    CHECK(Inv::PlacePotionInBelt(inv, &aPots[2]->u) == 1);
    CHECK(Inv::PlacePotionInBelt(inv, &aPots[3]->u) == 1);
    CHECK(Inv::GetItemInBeltSlot(inv, 3) == &aPots[3]->u);
    CHECK(Inv::PlacePotionInBelt(inv, &aPots[4]->u) == 0);   // full
    CHECK(Inv::FindBeltSlotForPotion(inv, &cap->u, &nSlot) == 0);

    D2UnitStrc * pOut = nullptr;
    CHECK(Inv::CheckBeltSlotAndGetItem(inv, &aPots[4]->u, 2, &pOut) == 1);
    CHECK(pOut == &aPots[2]->u);
    CHECK(Inv::CheckBeltSlotAndGetItem(inv, &cap->u, 2, &pOut) == 0);
    Inv::FreeInventory(inv);
    for (int i = 0; i < 5; ++i) {
        free(aPots[i]);
    }
    free(cap);
}
