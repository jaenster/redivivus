// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's inventory, fifth round (Inventory/Inventory.cpp): the weapon and shield readers on an
// inventory whose signature is wrong and on a weapon held only in the left hand, the other hand's
// weapon (GetPrimaryWeapon), the dual-wield rules for ammunition, quivers and two-handers
// (sCanDualWieldItems 0016a5e7 through GetEquipActionForBodySlot), and the crossbow's off-hand
// composite slot (sUpdateCompositeWeaponGfx through SaveCharAppearance). Items are units built
// with D2Common's own CreateDataItem; values come from items.txt and itemtypes.txt (1.13c/1.14d).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Inv = D2Common::INVENTORY::Inventory;
namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;

namespace {

// items.txt codes.
const uint32_t kHandAxe = 0x20786168;   // "hax ", wclass 1hs
const uint32_t kTwoHander = 0x20736832; // "2hs ", Two-Handed Sword, 2handed, 1or2handed
const uint32_t kBuckler = 0x20637562;   // "buc ", shield
const uint32_t kShortBow = 0x20776273;  // "sbw ", shoots arrows (bowq)
const uint32_t kArrows = 0x20767161;    // "aqv ", type bowq
const uint32_t kBolts = 0x20767163;     // "cqv ", type xboq, a quiver for crossbows
const uint32_t kLightXbow = 0x2062786c; // "lxb ", wclass xbw

// weapon classes (weaponclass.txt codes).
const int32_t kClass1hs = 0x20736831;
const int32_t kClassBow = 0x20776f62;

const int kRightArm = 4;
const int kLeftArm = 5;

const int kAmazon = 0;
const int kBarbarian = 4;

D2UnitStrc * NewPlayer(int32_t nClass, int32_t nGuid) {
    D2UnitStrc * p = &D2cMakeUnit(UNIT_PLAYER, nClass, (uint32_t)nGuid)->u;
    Inv::CreatePlayerInventory(nullptr, p);
    return p;
}

int Action(D2UnitStrc * pPlayer, int nLoc, D2UnitStrc * pItem) {
    return Inv::GetEquipActionForBodySlot(pPlayer, (eD2BodyLocDWORD)nLoc, pItem, 1);
}

const D2ItemsTxt * Txt(uint32_t nCode) {
    return D2Common::DATATBLS::ItemTbls::ItemsGetLine(D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode));
}

}  // namespace

// Every reader checks the 0x01020304 signature and sees no items in an inventory without it.
TEST_CASE("d2common: the weapon and shield readers see nothing in an inventory with a bad signature") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(kBarbarian, 1);
    D2UnitStrc * axe = D2cNewItemByCode(kHandAxe, 20);
    D2UnitStrc * buckler = D2cNewItemByCode(kBuckler, 21);
    D2cWear(pl, axe, kRightArm);
    D2cWear(pl, buckler, kLeftArm);
    pl->pInventory->dwPrimaryWeaponGUID = 20;
    D2InventoryStrc * pInv = pl->pInventory;
    // With the signature: the axe and the shield are seen.
    REQUIRE(Inv::HasEquippedWeaponClass(pInv, kClass1hs) == 1);
    D2UnitStrc * pShield = nullptr;
    REQUIRE(Inv::GetEquippedShield(pInv, &pShield) == 1);
    REQUIRE(pShield == buckler);

    const uint32_t nMagic = pInv->nSignatureMagic;
    pInv->nSignatureMagic = 0x04030201;
    CHECK(Inv::HasEquippedWeaponClass(pInv, kClass1hs) == 0);
    pShield = buckler;
    CHECK(Inv::GetEquippedShield(pInv, &pShield) == 0);
    CHECK(pShield == nullptr);
    D2UnitStrc * pWeapon = axe;
    int32_t nLoc = -1;
    BOOL bPrimary = 7;
    CHECK(Inv::GetEquippedWeaponInfo(pInv, &pWeapon, &nLoc, &bPrimary) == 0);
    CHECK(pWeapon == nullptr);
    CHECK(bPrimary == 0);
    CHECK(Inv::GetPrimaryWeapon(pInv) == nullptr);
    CHECK(Inv::GetEquipedWeapon(pInv) == nullptr);
    CHECK(Inv::GetWeaponHandedness(pl, pInv) == -1);   // no weapon
    char a1[16];
    char a2[16];
    memset(a1, 0x55, sizeof(a1));
    memset(a2, 0x55, sizeof(a2));
    Inv::SaveCharAppearance(pl, a1, a2);
    CHECK(a1[5] == 0x55);
    CHECK(a2[6] == 0x55);
    pInv->nSignatureMagic = nMagic;
    CHECK(Inv::HasEquippedWeaponClass(nullptr, kClass1hs) == 0);

    D2cFreeItem(buckler);
    D2cFreeItem(axe);
    D2cFreeUnit(pl);
}

// HasEquippedWeaponClass looks at the left arm, then the right one, for the items.txt wclass.
TEST_CASE("d2common: an equipped weapon class is found in either hand") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(kAmazon, 1);
    D2UnitStrc * axe = D2cNewItemByCode(kHandAxe, 20);
    CHECK(Inv::HasEquippedWeaponClass(pl->pInventory, kClass1hs) == 0);
    D2cWear(pl, axe, kRightArm);
    CHECK(Inv::HasEquippedWeaponClass(pl->pInventory, kClass1hs) == 1);
    CHECK(Inv::HasEquippedWeaponClass(pl->pInventory, kClassBow) == 0);
    D2cFreeItem(axe);
    D2cFreeUnit(pl);

    D2UnitStrc * pl2 = NewPlayer(kAmazon, 2);
    D2UnitStrc * bow = D2cNewItemByCode(kShortBow, 30);
    D2cWear(pl2, bow, kLeftArm);
    CHECK(Inv::HasEquippedWeaponClass(pl2->pInventory, kClassBow) == 1);
    CHECK(Inv::HasEquippedWeaponClass(pl2->pInventory, kClass1hs) == 0);
    D2cFreeItem(bow);
    D2cFreeUnit(pl2);
}

// GetEquippedWeaponInfo: the right arm first, else the left (body location 5); bResult says it is
// the primary weapon (GetEquipedWeapon, by dwPrimaryWeaponGUID).
TEST_CASE("d2common: a weapon held only in the left hand is reported at body location 5") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(kBarbarian, 1);
    D2UnitStrc * axe = D2cNewItemByCode(kHandAxe, 21);
    D2cWear(pl, axe, kLeftArm);
    D2UnitStrc * pWeapon = nullptr;
    int32_t nLoc = -1;
    BOOL bPrimary = 7;
    pl->pInventory->dwPrimaryWeaponGUID = -1;
    CHECK(Inv::GetEquippedWeaponInfo(pl->pInventory, &pWeapon, &nLoc, &bPrimary) == 1);
    CHECK(pWeapon == axe);
    CHECK(nLoc == 5);
    CHECK(bPrimary == 0);
    pl->pInventory->dwPrimaryWeaponGUID = 21;
    CHECK(Inv::GetEquippedWeaponInfo(pl->pInventory, &pWeapon, &nLoc, &bPrimary) == 1);
    CHECK(bPrimary == 1);
    // A shield in the left hand is no weapon.
    D2UnitStrc * pl2 = NewPlayer(kBarbarian, 2);
    D2UnitStrc * buckler = D2cNewItemByCode(kBuckler, 22);
    D2cWear(pl2, buckler, kLeftArm);
    CHECK(Inv::GetEquippedWeaponInfo(pl2->pInventory, &pWeapon, &nLoc, &bPrimary) == 0);
    CHECK(pWeapon == nullptr);
    D2cFreeItem(buckler);
    D2cFreeUnit(pl2);
    D2cFreeItem(axe);
    D2cFreeUnit(pl);
}

// GetPrimaryWeapon returns the weapon in the hand that does not hold the primary GUID's item, or
// null when that hand holds no weapon.
TEST_CASE("d2common: GetPrimaryWeapon gives the other hand's weapon") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * barb = NewPlayer(kBarbarian, 1);
    D2UnitStrc * right = D2cNewItemByCode(kHandAxe, 20);
    D2cWear(barb, right, kRightArm);
    barb->pInventory->dwPrimaryWeaponGUID = 20;
    CHECK(Inv::GetPrimaryWeapon(barb->pInventory) == nullptr);   // the left hand is empty
    D2UnitStrc * buckler = D2cNewItemByCode(kBuckler, 21);
    D2cWear(barb, buckler, kLeftArm);
    CHECK(Inv::GetPrimaryWeapon(barb->pInventory) == nullptr);   // a shield is no weapon
    D2cFreeItem(buckler);
    D2cFreeItem(right);
    D2cFreeUnit(barb);

    D2UnitStrc * dual = NewPlayer(kBarbarian, 2);
    D2UnitStrc * r = D2cNewItemByCode(kHandAxe, 30);
    D2UnitStrc * l = D2cNewItemByCode(kHandAxe, 31);
    D2cWear(dual, r, kRightArm);
    D2cWear(dual, l, kLeftArm);
    dual->pInventory->dwPrimaryWeaponGUID = 30;
    CHECK(Inv::GetPrimaryWeapon(dual->pInventory) == l);
    dual->pInventory->dwPrimaryWeaponGUID = 31;
    CHECK(Inv::GetPrimaryWeapon(dual->pInventory) == r);
    dual->pInventory->dwPrimaryWeaponGUID = 99;
    CHECK(Inv::GetPrimaryWeapon(dual->pInventory) == nullptr);
    dual->pInventory->dwPrimaryWeaponGUID = -1;
    CHECK(Inv::GetPrimaryWeapon(dual->pInventory) == nullptr);
    D2cFreeItem(l);
    D2cFreeItem(r);
    D2cFreeUnit(dual);
}

// sCanDualWieldItems through the right arm's action (1 fits beside, 2 does not): a bow's own
// ammunition (itemtypes.txt Shoots bowq) goes beside it, a crossbow quiver (Quiver xbow) does not,
// and a two-hander worn by anyone but a Barbarian (1or2handed) leaves no room for a shield.
TEST_CASE("d2common: ammunition, quivers and two-handers beside the other hand") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * ama = NewPlayer(kAmazon, 1);
    D2UnitStrc * bow = D2cNewItemByCode(kShortBow, 20);
    D2UnitStrc * arrows = D2cNewItemByCode(kArrows, 21);
    D2UnitStrc * bolts = D2cNewItemByCode(kBolts, 22);
    D2cWear(ama, bow, kRightArm);
    CHECK(Action(ama, kLeftArm, arrows) == 1);
    CHECK(Action(ama, kLeftArm, bolts) == 2);
    D2cFreeItem(bolts);
    D2cFreeItem(arrows);
    D2cFreeItem(bow);
    D2cFreeUnit(ama);

    D2UnitStrc * ama2 = NewPlayer(kAmazon, 2);
    D2UnitStrc * sword = D2cNewItemByCode(kTwoHander, 30);
    D2UnitStrc * buckler = D2cNewItemByCode(kBuckler, 31);
    D2cWear(ama2, sword, kRightArm);
    CHECK(Action(ama2, kLeftArm, buckler) == 2);
    D2cFreeItem(sword);
    D2cFreeUnit(ama2);

    D2UnitStrc * barb = NewPlayer(kBarbarian, 3);
    D2UnitStrc * sword2 = D2cNewItemByCode(kTwoHander, 40);
    D2cWear(barb, sword2, kRightArm);
    CHECK(Action(barb, kLeftArm, buckler) == 1);
    D2cFreeItem(buckler);
    D2cFreeItem(sword2);
    D2cFreeUnit(barb);
}

// A crossbow (composite weapon class xbw) held as the primary weapon draws in part RH (5), and
// sUpdateCompositeWeaponGfx gives part LH (6) the gfx slot of the primary's alternate graphics
// too: the same slot.
TEST_CASE("d2common: a crossbow fills both hand parts with its own gfx slot") {
    ENGINE_TEST_REQUIRE_DATA();
    const int nComponent = Txt(kLightXbow)->bComponent;
    REQUIRE((nComponent == 5 || nComponent == 6));
    D2UnitStrc * pl = NewPlayer(kAmazon, 1);
    pl->eAnimMode.field_1c = 1;   // NU: the weapon class follows the item
    D2UnitStrc * xbow = D2cNewItemByCode(kLightXbow, 20);
    D2cWear(pl, xbow, kRightArm);
    pl->pInventory->dwPrimaryWeaponGUID = 20;
    char a1[16];
    char a2[16];
    memset(a1, 0x55, sizeof(a1));
    memset(a2, 0x55, sizeof(a2));
    Inv::SaveCharAppearance(pl, a1, a2);
    const int nSlot = (uint8_t)a1[5];
    CHECK(nSlot > 0);
    CHECK(nSlot < 0xff);
    CHECK((uint8_t)a1[6] == nSlot);
    D2cFreeItem(xbow);
    D2cFreeUnit(pl);
}
