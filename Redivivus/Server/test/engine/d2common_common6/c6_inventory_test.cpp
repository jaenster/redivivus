// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's inventory (Inventory/Inventory.cpp), the searches the earlier rounds left: the stash
// search by code over grid 2's page list, a shield worn in the right arm, the worn-stack search
// starting after a given item, and a throwing potion handing the primary weapon to the other arm.
// Items come from D2Common's own CreateDataItem; codes from items.txt (weapons/armor/misc).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2InventoryStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/d2common/d2common_items.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>

namespace c6inv {

namespace Inv = D2Common::INVENTORY::Inventory;
namespace SE = D2Common::Stats::StatsEx;

// bodylocs.txt.
const int kRightArm = 4;
const int kLeftArm = 5;

D2UnitStrc * NewPlayer(uint32_t nGuid) {
    D2UnitStrc * p = &D2cMakeUnit(UNIT_PLAYER, 0, nGuid)->u;
    Inv::CreatePlayerInventory(nullptr, p);
    return p;
}

D2ItemInventoryNodeStrc * Node(D2UnitStrc * pItem) {
    return &pItem->pUnitData.pUnitDataItem->sInvNode;
}

void SetX(D2UnitStrc * pItem, int nX) {
    pItem->pPath.pStaticPath->nPosX = nX;
}

}  // namespace c6inv

// FindItemByCodeInStash (Inventory.cpp) sizes grid 2 with the 13x1 body-location grid size (the
// matched original does), so on a fresh inventory it creates grid 2 at that size. Its search is
// the one of FindItemByCodeInMain over grid 2's page list: the first item of the code standing
// below column 11, the walk from a given item starting at that item, null at the end of the list.
// No placement routine files items into a 13x1 grid 2, so the list is linked here by hand.
TEST_CASE("d2common: c6 inv the stash search walks grid 2 for the code below column 11") {
    ENGINE_TEST_REQUIRE_DATA();
    using namespace c6inv;
    D2UnitStrc * pl = NewPlayer(1601);
    D2InventoryStrc * inv = pl->pInventory;
    CHECK(Inv::FindItemByCodeInStash(inv, D2cItemCode("rin"), nullptr) == nullptr);
    REQUIRE(inv->nGridCount >= 3);
    D2InventoryGridInfoStrc * pGrid = inv->pGrids + 2;
    int nW = pGrid->bWidth;
    int nH = pGrid->bHeight;
    CHECK(nW == 13);
    CHECK(nH == 1);
    REQUIRE(pGrid->pFirstItem == nullptr);

    D2UnitStrc * farRing = D2cNewItemOfCode("rin");
    D2UnitStrc * cap = D2cNewItemOfCode("cap");
    D2UnitStrc * ring = D2cNewItemOfCode("rin");
    D2UnitStrc * ring2 = D2cNewItemOfCode("rin");
    D2UnitStrc * loose = D2cNewItemOfCode("rin");
    SetX(farRing, 12);
    SetX(cap, 0);
    SetX(ring, 3);
    SetX(ring2, 5);
    pGrid->pFirstItem = farRing;
    Node(farRing)->pNextItemInPage = cap;
    Node(cap)->pNextItemInPage = ring;
    Node(ring)->pNextItemInPage = ring2;
    pGrid->pLastItem = ring2;

    const uint32_t kRin = D2cItemCode("rin");
    CHECK(Inv::FindItemByCodeInStash(inv, kRin, nullptr) == ring);     // the ring at x 12 is skipped
    CHECK(Inv::FindItemByCodeInStash(inv, kRin, cap) == ring);
    CHECK(Inv::FindItemByCodeInStash(inv, kRin, ring) == ring);        // starts at the given item
    CHECK(Inv::FindItemByCodeInStash(inv, kRin, ring2) == ring2);
    CHECK(Inv::FindItemByCodeInStash(inv, D2cItemCode("cap"), nullptr) == cap);
    CHECK(Inv::FindItemByCodeInStash(inv, D2cItemCode("hax"), nullptr) == nullptr);  // end of list
    CHECK(Inv::FindItemByCodeInStash(inv, kRin, loose) == nullptr);   // not in the list
    SetX(ring2, 11);
    CHECK(Inv::FindItemByCodeInStash(inv, kRin, ring2) == nullptr);   // column 11 is not below 11

    pGrid->pFirstItem = nullptr;
    pGrid->pLastItem = nullptr;
    Node(farRing)->pNextItemInPage = nullptr;
    Node(cap)->pNextItemInPage = nullptr;
    Node(ring)->pNextItemInPage = nullptr;
    D2cFreeItem(loose);
    D2cFreeItem(ring2);
    D2cFreeItem(ring);
    D2cFreeItem(cap);
    D2cFreeItem(farRing);
    D2cFreeUnit(pl);
}

// GetEquippedShield (Inventory.cpp, 1.14d mac 00169068) looks at the right arm cell (4) first and
// returns a shield found there without looking at the left arm.
TEST_CASE("d2common: c6 inv a shield in the right arm is the equipped shield") {
    ENGINE_TEST_REQUIRE_DATA();
    using namespace c6inv;
    D2UnitStrc * pl = NewPlayer(1602);
    D2UnitStrc * buckler = D2cNewItemOfCode("buc");
    D2UnitStrc * axe = D2cNewItemOfCode("hax");
    D2cWear(pl, buckler, kRightArm);
    D2cWear(pl, axe, kLeftArm);
    D2UnitStrc * pShield = nullptr;
    CHECK(Inv::GetEquippedShield(pl->pInventory, &pShield) == 1);
    CHECK(pShield == buckler);
    CHECK(Inv::GetEquippedShield(pl->pInventory, nullptr) == 1);
    D2cFreeItem(axe);
    D2cFreeItem(buckler);
    D2cFreeUnit(pl);
}

// FindEquippedItemForStack (1.14d mac 001689f5) walks the body grid's page list (wear order) from the given item: the
// items before it are passed over, a full stack is passed over, and a start item not in the list
// finds nothing. maxstack of tkf is 160 (weapons.txt).
TEST_CASE("d2common: c6 inv the worn stack search starts after the given item") {
    ENGINE_TEST_REQUIRE_DATA();
    using namespace c6inv;
    D2UnitStrc * pl = NewPlayer(1603);
    D2InventoryStrc * inv = pl->pInventory;
    D2UnitStrc * first = D2cNewItemOfCode("tkf");
    D2UnitStrc * second = D2cNewItemOfCode("tkf");
    D2UnitStrc * loose = D2cNewItemOfCode("tkf");
    D2UnitStrc * stranger = D2cNewItemOfCode("tkf");
    SE::SetUnitStat(first, UNITSTAT_quantity, 10, 0);
    SE::SetUnitStat(second, UNITSTAT_quantity, 10, 0);
    SE::SetUnitStat(loose, UNITSTAT_quantity, 10, 0);
    D2cWear(pl, first, kRightArm);
    D2cWear(pl, second, kLeftArm);
    REQUIRE(inv->pGrids[0].pFirstItem == first);

    CHECK(Inv::FindEquippedItemForStack(inv, loose, nullptr) == first);
    CHECK(Inv::FindEquippedItemForStack(inv, loose, second) == second);
    CHECK(Inv::FindEquippedItemForStack(inv, loose, stranger) == nullptr);
    SE::SetUnitStat(second, UNITSTAT_quantity, 160, 0);   // full
    CHECK(Inv::FindEquippedItemForStack(inv, loose, second) == nullptr);
    SE::SetUnitStat(first, UNITSTAT_quantity, 160, 0);
    CHECK(Inv::FindEquippedItemForStack(inv, loose, nullptr) == nullptr);

    D2cFreeItem(stranger);
    D2cFreeItem(loose);
    D2cFreeItem(second);
    D2cFreeItem(first);
    D2cFreeUnit(pl);
}

// UpdatePrimaryWeapon (1.14d mac 00169508): a weapon in an arm becomes primary when the current
// primary is a missile potion (itemtypes.txt tpot, equiv thro, so a weapon), but not when the
// current primary is an ordinary weapon. gps, Rancid Gas Potion, is a tpot (weapons.txt).
TEST_CASE("d2common: c6 inv a throwing potion gives up the primary weapon to the other arm") {
    ENGINE_TEST_REQUIRE_DATA();
    using namespace c6inv;
    D2UnitStrc * pl = NewPlayer(1604);
    D2InventoryStrc * inv = pl->pInventory;
    D2UnitStrc * potion = D2cNewItemOfCode("gps");
    D2UnitStrc * axe = D2cNewItemOfCode("hax");
    potion->nUnitGUID = 71;
    axe->nUnitGUID = 72;
    D2cWear(pl, potion, kRightArm);
    D2cWear(pl, axe, kLeftArm);

    inv->dwPrimaryWeaponGUID = -1;
    Inv::UpdatePrimaryWeapon(inv, potion);
    int32_t nPrimary = inv->dwPrimaryWeaponGUID;
    CHECK(nPrimary == 71);
    CHECK(Inv::GetEquipedWeapon(inv) == potion);
    Inv::UpdatePrimaryWeapon(inv, axe);
    nPrimary = inv->dwPrimaryWeaponGUID;
    CHECK(nPrimary == 72);

    // With the axe primary, the potion does not take it back (it is not the primary: no change).
    Inv::UpdatePrimaryWeapon(inv, potion);
    nPrimary = inv->dwPrimaryWeaponGUID;
    CHECK(nPrimary == 72);

    D2cFreeItem(axe);
    D2cFreeItem(potion);
    D2cFreeUnit(pl);
}
