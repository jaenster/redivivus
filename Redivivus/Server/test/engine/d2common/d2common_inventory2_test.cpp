// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's inventory, second round (Inventory/Inventory.cpp; cases of redivivus_engine_test):
// the equipped weapon, primary weapon, shield and armor getters, handedness, the primary weapon
// swap on equip and removal, finding worn items by type and code, and counting worn set items,
// on inventories built with CreatePlayerInventory and items built here by hand (a unit, its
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

// items.txt codes (1.13c/1.14d).
const uint32_t kRing = 0x206e6972;     // "rin "
const uint32_t kCap = 0x20706163;      // "cap ", a helm
const uint32_t kQuilted = 0x20697571;  // "qui ", body armor
const uint32_t kHandAxe = 0x20786168;  // "hax ", a one-handed axe
const uint32_t kTwoHander = 0x20736832; // "2hs ", Two-Handed Sword, 2handed 1
const uint32_t kBuckler = 0x20637562;  // "buc ", a shield

// Body locations (bodylocs.txt): head 1, torso 3, right arm 4, left arm 5, rings 6 and 7;
// 11 and 12 are the swap arms.
const int kHead = 1;
const int kTorso = 3;
const int kRightArm = 4;
const int kLeftArm = 5;
const int kRightRing = 6;
const int kLeftRing = 7;
const int kSwapRight = 11;

struct TestItem {
    D2UnitStrc u;
    D2UnitDataItemStrc data;
    D2StaticPathStrc path;
};

TestItem * MakeItemByCode(uint32_t nCode, int32_t nGuid) {
    TestItem * t = (TestItem *)calloc(1, sizeof(TestItem));
    t->u.eUnitType = UNIT_ITEM;
    t->u.nClassId = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode);
    t->u.nUnitGUID = nGuid;
    t->u.pUnitData.pUnitDataItem = &t->data;
    t->u.pPath.pStaticPath = &t->path;
    t->data.nPlayerGUID = 12345;
    return t;
}

// Equip at a body location, also recording it in the item data as the game does.
void Equip(D2InventoryStrc * inv, TestItem * t, int nLoc) {
    t->data.eBodyLoc = (eD2BodyLoc)nLoc;
    REQUIRE(Inv::GetItemAtBodyLoc(inv, &t->u, nLoc) == 1);
}

D2UnitStrc * MakePlayer(int32_t nClass) {
    D2UnitStrc * p = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    p->eUnitType = UNIT_PLAYER;
    p->nClassId = nClass;
    return p;
}

}  // namespace

// An axe in the right hand and a buckler in the left: the weapon is only "equipped" once its
// GUID is the primary weapon GUID; the shield is found in either hand.
TEST_CASE("d2common: the equipped weapon and shield are read from the arms") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * axe = MakeItemByCode(kHandAxe, 1);
    TestItem * buckler = MakeItemByCode(kBuckler, 2);

    D2UnitStrc * pShield = &axe->u;
    CHECK(Inv::GetEquippedShield(inv, &pShield) == 0);
    CHECK(pShield == nullptr);
    D2UnitStrc * pWeapon = &axe->u;
    int nLoc = -1;
    BOOL bPrimary = 7;
    CHECK(Inv::GetEquippedWeaponInfo(inv, &pWeapon, &nLoc, &bPrimary) == 0);
    CHECK(pWeapon == nullptr);
    CHECK(bPrimary == 0);

    Equip(inv, axe, kRightArm);
    Equip(inv, buckler, kLeftArm);
    CHECK(Inv::GetEquippedShield(inv, &pShield) == 1);
    CHECK(pShield == &buckler->u);
    CHECK(Inv::GetEquippedShield(inv, nullptr) == 1);
    CHECK(Inv::GetEquippedWeaponInfo(inv, &pWeapon, &nLoc, &bPrimary) == 1);
    CHECK(pWeapon == &axe->u);
    CHECK(nLoc == kRightArm);
    CHECK(bPrimary == 0);

    inv->dwPrimaryWeaponGUID = -1;
    CHECK(Inv::GetEquipedWeapon(inv) == nullptr);
    inv->dwPrimaryWeaponGUID = 2;   // the buckler: not a weapon
    CHECK(Inv::GetEquipedWeapon(inv) == nullptr);
    inv->dwPrimaryWeaponGUID = 1;
    CHECK(Inv::GetEquipedWeapon(inv) == &axe->u);
    CHECK(Inv::GetEquippedWeaponInfo(inv, &pWeapon, &nLoc, &bPrimary) == 1);
    CHECK(bPrimary == 1);
    // GetPrimaryWeapon returns the weapon in the other hand: there is none.
    CHECK(Inv::GetPrimaryWeapon(inv) == nullptr);

    // A broken shield (ITEMFLAG_BROKEN 0x100) is no shield; a broken weapon is no weapon.
    buckler->data.dwItemFlags = (eD2ItemFlag)0x100;
    CHECK(Inv::GetEquippedShield(inv, &pShield) == 0);
    axe->data.dwItemFlags = (eD2ItemFlag)0x4000;   // ITEMFLAG_DISABLED
    CHECK(Inv::GetEquippedWeaponInfo(inv, &pWeapon, &nLoc, &bPrimary) == 0);
    CHECK(pWeapon == nullptr);

    CHECK(Inv::GetEquippedShield(nullptr, &pShield) == 0);
    CHECK(Inv::GetEquippedWeaponInfo(nullptr, &pWeapon, &nLoc, &bPrimary) == 0);
    Inv::FreeInventory(inv);
    free(axe);
    free(buckler);
}

// Two axes: GetPrimaryWeapon returns the hand that is NOT the primary GUID.
TEST_CASE("d2common: with two weapons the primary weapon getter returns the other hand") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * right = MakeItemByCode(kHandAxe, 10);
    TestItem * left = MakeItemByCode(kHandAxe, 11);
    Equip(inv, right, kRightArm);
    Equip(inv, left, kLeftArm);
    inv->dwPrimaryWeaponGUID = 10;
    CHECK(Inv::GetPrimaryWeapon(inv) == &left->u);
    CHECK(Inv::GetEquipedWeapon(inv) == &right->u);
    inv->dwPrimaryWeaponGUID = 11;
    CHECK(Inv::GetPrimaryWeapon(inv) == &right->u);
    CHECK(Inv::GetEquipedWeapon(inv) == &left->u);
    inv->dwPrimaryWeaponGUID = 99;
    CHECK(Inv::GetPrimaryWeapon(inv) == nullptr);
    CHECK(Inv::GetEquipedWeapon(inv) == nullptr);

    // Removing the primary weapon hands the role to the other arm.
    inv->dwPrimaryWeaponGUID = 10;
    Inv::SwapPrimaryWeaponOnRemoval(inv, &right->u);
    CHECK(inv->dwPrimaryWeaponGUID == 11);
    // ...unless the other arm's weapon is broken: the GUID is only cleared.
    left->data.dwItemFlags = (eD2ItemFlag)0x100;
    inv->dwPrimaryWeaponGUID = 10;
    Inv::SwapPrimaryWeaponOnRemoval(inv, &right->u);
    CHECK(inv->dwPrimaryWeaponGUID == -1);
    Inv::FreeInventory(inv);
    free(right);
    free(left);
}

// UpdatePrimaryWeapon: an intact arm weapon becomes primary when none is; a broken one gives
// the role up; items not in an arm are ignored.
TEST_CASE("d2common: an equipped weapon claims the primary role when it is free") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * axe = MakeItemByCode(kHandAxe, 21);
    TestItem * other = MakeItemByCode(kHandAxe, 22);
    TestItem * cap = MakeItemByCode(kCap, 23);
    Equip(inv, axe, kRightArm);
    inv->dwPrimaryWeaponGUID = -1;
    Inv::UpdatePrimaryWeapon(inv, &axe->u);
    CHECK(inv->dwPrimaryWeaponGUID == 21);

    // The second weapon does not take over an intact primary.
    Equip(inv, other, kLeftArm);
    Inv::UpdatePrimaryWeapon(inv, &other->u);
    CHECK(inv->dwPrimaryWeaponGUID == 21);

    axe->data.dwItemFlags = (eD2ItemFlag)0x100;
    Inv::UpdatePrimaryWeapon(inv, &axe->u);
    CHECK(inv->dwPrimaryWeaponGUID == -1);

    Equip(inv, cap, kHead);
    Inv::UpdatePrimaryWeapon(inv, &cap->u);
    CHECK(inv->dwPrimaryWeaponGUID == -1);
    other->data.eBodyLoc = (eD2BodyLoc)kTorso;   // not an arm
    Inv::UpdatePrimaryWeapon(inv, &other->u);
    CHECK(inv->dwPrimaryWeaponGUID == -1);
    Inv::UpdatePrimaryWeapon(nullptr, &other->u);
    Inv::FreeInventory(inv);
    free(axe);
    free(other);
    free(cap);
}

// GetWeaponHandedness: 2 with a two-handed weapon (items.txt 2handed), -1 otherwise, for a
// non-barbarian (Amazon, class 0).
TEST_CASE("d2common: a two-handed weapon makes the hands two-handed") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pAmazon = MakePlayer(0);
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * sword = MakeItemByCode(kTwoHander, 31);
    TestItem * axe = MakeItemByCode(kHandAxe, 32);
    TestItem * buckler = MakeItemByCode(kBuckler, 33);
    CHECK(Inv::GetWeaponHandedness(pAmazon, inv) == -1);
    Equip(inv, sword, kRightArm);
    CHECK(Inv::GetWeaponHandedness(pAmazon, inv) == 2);
    CHECK(Inv::RemoveItem(inv, &sword->u) == &sword->u);
    Equip(inv, sword, kLeftArm);
    CHECK(Inv::GetWeaponHandedness(pAmazon, inv) == 2);
    Equip(inv, axe, kRightArm);
    CHECK(Inv::GetWeaponHandedness(pAmazon, inv) == 2);
    CHECK(Inv::RemoveItem(inv, &sword->u) == &sword->u);
    CHECK(Inv::GetWeaponHandedness(pAmazon, inv) == -1);
    Equip(inv, buckler, kLeftArm);
    CHECK(Inv::GetWeaponHandedness(pAmazon, inv) == -1);
    Inv::FreeInventory(inv);
    free(sword);
    free(axe);
    free(buckler);
    free(pAmazon);
}

// Body armor in the torso slot counts as armor; a helm on the head does not.
TEST_CASE("d2common: armor is equipped only with body armor on the torso") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * cap = MakeItemByCode(kCap, 41);
    TestItem * quilted = MakeItemByCode(kQuilted, 42);
    CHECK(Inv::CheckHasArmorEquipped(inv) == 0);
    Equip(inv, cap, kHead);
    CHECK(Inv::CheckHasArmorEquipped(inv) == 0);
    Equip(inv, quilted, kTorso);
    CHECK(Inv::CheckHasArmorEquipped(inv) == 1);
    CHECK(Inv::CheckHasArmorEquipped(nullptr) == 0);
    Inv::FreeInventory(inv);
    free(cap);
    free(quilted);
}

// GetEquippedItemByType and FindItemByCodeInMain walk the worn items (x < 11) in list order,
// optionally resuming after an item; the swap slots are skipped.
TEST_CASE("d2common: worn items are found by item type and by code") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * swapAxe = MakeItemByCode(kHandAxe, 50);
    TestItem * ring1 = MakeItemByCode(kRing, 51);
    TestItem * cap = MakeItemByCode(kCap, 52);
    TestItem * ring2 = MakeItemByCode(kRing, 53);
    Equip(inv, swapAxe, kSwapRight);
    Equip(inv, ring1, kRightRing);
    Equip(inv, cap, kHead);
    Equip(inv, ring2, kLeftRing);

    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Ring, nullptr) == &ring1->u);
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Helm, nullptr) == &cap->u);
    // itemtypes.txt: a helm is "Any Armor" (armo, 50) but not body armor (tors, 3).
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_AnyArmor, nullptr) == &cap->u);
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Armor, nullptr) == nullptr);
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Weapon, nullptr) == nullptr);  // swap slot only
    // Resuming starts at the given item itself.
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Ring, &cap->u) == &ring2->u);
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Ring, &ring1->u) == &ring1->u);

    CHECK(Inv::FindItemByCodeInMain(inv, kRing, nullptr) == &ring1->u);
    CHECK(Inv::FindItemByCodeInMain(inv, kRing, &cap->u) == &ring2->u);
    CHECK(Inv::FindItemByCodeInMain(inv, kCap, nullptr) == &cap->u);
    CHECK(Inv::FindItemByCodeInMain(inv, kHandAxe, nullptr) == nullptr);
    CHECK(Inv::FindItemByCodeInMain(inv, kQuilted, nullptr) == nullptr);
    CHECK(Inv::FindItemByCodeInMain(inv, 0x7a7a7a7a, nullptr) == nullptr);   // "zzzz": no item
    CHECK(Inv::FindItemByCodeInMain(nullptr, kRing, nullptr) == nullptr);
    CHECK(Inv::GetEquippedItemByType(nullptr, ITEMTYPE_Ring, nullptr) == nullptr);
    Inv::FreeInventory(inv);
    free(swapAxe);
    free(ring1);
    free(cap);
    free(ring2);
}

// CountEquippedSetItems: worn items of set quality (5) with the given sets.txt file index,
// not counting the swap slots.
TEST_CASE("d2common: worn set items are counted by set item index") {
    ENGINE_TEST_REQUIRE_DATA();
    D2InventoryStrc * inv = Inv::CreatePlayerInventory(nullptr, nullptr);
    TestItem * ring1 = MakeItemByCode(kRing, 61);
    TestItem * ring2 = MakeItemByCode(kRing, 62);
    TestItem * cap = MakeItemByCode(kCap, 63);
    TestItem * swapAxe = MakeItemByCode(kHandAxe, 64);
    TestItem * aSet[3] = { ring1, ring2, swapAxe };
    for (int i = 0; i < 3; ++i) {
        aSet[i]->data.eQuality = (eD2ItemQuality)5;
        aSet[i]->data.nFileIndex = 7;
    }
    cap->data.eQuality = (eD2ItemQuality)7;   // unique with the same index: not a set item
    cap->data.nFileIndex = 7;
    Equip(inv, ring1, kRightRing);
    Equip(inv, ring2, kLeftRing);
    Equip(inv, cap, kHead);
    Equip(inv, swapAxe, kSwapRight);
    CHECK(Inv::CountEquippedSetItems(inv, 7) == 2);
    CHECK(Inv::CountEquippedSetItems(inv, 8) == 0);
    ring2->data.nFileIndex = 8;
    CHECK(Inv::CountEquippedSetItems(inv, 7) == 1);
    CHECK(Inv::CountEquippedSetItems(inv, 8) == 1);
    CHECK(Inv::CountEquippedSetItems(nullptr, 7) == 0);
    Inv::FreeInventory(inv);
    free(ring1);
    free(ring2);
    free(cap);
    free(swapAxe);
}
