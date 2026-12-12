// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's inventory, third round (Inventory/Inventory.cpp): the character appearance arrays
// (SaveCharAppearance and the item-type gfx table InitItemTypeTable builds), the equip action of a
// body slot, the trade fit check over copied backpack grids, and the backpack searches by type,
// stack and tome. Items are units built here with D2Common's own CreateDataItem; values come from
// items.txt, armtype.txt, itemtypes.txt and inventory.txt (1.13c/1.14d) and the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Inv = D2Common::INVENTORY::Inventory;
namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;

namespace {

// items.txt codes.
const uint32_t kCap = 0x20706163;       // "cap ", helm, component 0 (HD)
const uint32_t kWarHat = 0x20706178;    // "xap ", alternategfx "cap"
const uint32_t kSkullCap = 0x20706b73;  // "skp ", its own gfx
const uint32_t kQuilted = 0x20697571;   // "qui ", body armor
const uint32_t kCirclet = 0x20306963;   // "ci0 ", type circ
const uint32_t kHandAxe = 0x20786168;   // "hax ", 1hs
const uint32_t kTwoHander = 0x20736832; // "2hs ", Two-Handed Sword, 2handed, 1or2handed
const uint32_t kBuckler = 0x20637562;   // "buc ", shield
const uint32_t kKnife = 0x20666b74;     // "tkf ", Throwing Knife, stackable
const uint32_t kKatar = 0x2072746b;     // "ktr ", h2h
const uint32_t kShortBow = 0x20776273;  // "sbw ", shoots arrows
const uint32_t kArrows = 0x20767161;    // "aqv ", arrow quiver
const uint32_t kTomeTP = 0x206b6274;    // "tbk ", type book
const uint32_t kScrollTP = 0x20637374;  // "tsc ", type scro
const uint32_t kRing = 0x206e6972;      // "rin "

// bodylocs.txt.
const int kHead = 1;
const int kTorso = 3;
const int kRightArm = 4;
const int kLeftArm = 5;
const int kSwapRight = 11;
const int kSwapLeft = 12;

const int kModeEquipment = 1;  // itemmodes: 0 stored, 1 equip

struct Item {
    D2UnitStrc u;
    D2StaticPathStrc path;
};

D2UnitStrc * NewItem(uint32_t nCode, int32_t nGuid, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    Item * t = (Item *)calloc(1, sizeof(Item));
    t->u.eUnitType = UNIT_ITEM;
    t->u.nClassId = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode);
    t->u.nUnitGUID = nGuid;
    t->u.pPath.pStaticPath = &t->path;
    CItems::CreateDataItem(nullptr, &t->u);
    CItems::SetItemQuality(&t->u, eQuality);
    return &t->u;
}

void FreeItem(D2UnitStrc * pItem) {
    if (pItem->pStatsEx) {
        SE::FreeStatListMemory(pItem);
    }
    CItems::Free(nullptr, pItem);   // out of its inventory, item data freed
    free(pItem);
}

void SetQuantity(D2UnitStrc * pItem, int32_t nQuantity) {
    if (!pItem->pStatsEx) {
        SE::AllocStatListEx(pItem, 0, nullptr, nullptr);
    }
    SE::SetUnitStat(pItem, UNITSTAT_quantity, nQuantity, 0);
}

D2UnitStrc * NewPlayer(int32_t nClass, int32_t nGuid) {
    D2UnitStrc * p = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));
    p->eUnitType = UNIT_PLAYER;
    p->nClassId = nClass;
    p->nUnitGUID = nGuid;
    Inv::CreatePlayerInventory(nullptr, p);
    return p;
}

void FreePlayer(D2UnitStrc * p) {
    Inv::FreeInventory(p->pInventory);
    free(p);
}

// Worn at a body location, in equipment mode, as the game records it.
void Wear(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)kModeEquipment;
    REQUIRE(Inv::GetItemAtBodyLoc(pPlayer->pInventory, pItem, nLoc) == 1);
}

// In the 10x4 backpack (grid 2, inventory.txt row 0 for an Amazon) at (x, y).
void Stow(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nX, int nY) {
    REQUIRE(Inv::PlaceItemAtCoords(pPlayer->pInventory, pItem, nX, nY, 0, 0, 0) == 1);
}

// On the player's own trade grid (grid 4, inventory.txt row 7 "Trade Page 2", 10x4): placing sets
// the item's page to grid - 2, INVPAGE_TRADEGRID2.
void Offer(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nX, int nY) {
    REQUIRE(Inv::PlaceItemAtCoords(pPlayer->pInventory, pItem, nX, nY, 7, 0, 2) == 1);
}

const D2ItemsTxt * Txt(uint32_t nCode) {
    return D2Common::DATATBLS::ItemTbls::ItemsGetLine(D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(nCode));
}

int Action(D2UnitStrc * pPlayer, int nLoc, D2UnitStrc * pItem) {
    return Inv::GetEquipActionForBodySlot(pPlayer, (eD2BodyLocDWORD)nLoc, pItem, 1);
}

}  // namespace

// The torso loop (SaveCharAppearance, 001698a1) writes the composite parts that carry armour
// colours (TR 1, LG 2, RA 3, LA 4, S1 8, S2 9, DoesBodyHaveAppearanceColors) from the item's
// armtype columns: Torso, Legs, rArm, lArm, rSPad, lSPad (GetBodyPartTransform). The armtype.txt
// tokens lit, med and hvy (rows 0, 1, 2) sit at slots 1, 2 and 3 of the gfx table
// InitItemTypeTable seeds, so each part is its column plus one. A normal item has no colour (-1).
TEST_CASE("d2common: body armour sets the torso parts to its armtype columns plus one") {
    ENGINE_TEST_REQUIRE_DATA();
    Inv::InitItemTypeTable();
    D2UnitStrc * pl = NewPlayer(0, 900);
    D2UnitStrc * armour = NewItem(kQuilted, 1);
    Wear(pl, armour, kTorso);

    const D2ItemsTxt * pTxt = Txt(kQuilted);
    REQUIRE(pTxt != nullptr);
    char a1[16];
    char a2[16];
    memset(a1, 0x55, sizeof(a1));
    memset(a2, 0x55, sizeof(a2));
    Inv::SaveCharAppearance(pl, a1, a2);

    const int aParts[6] = {1, 2, 3, 4, 8, 9};
    const int aColumns[6] = {pTxt->bTorso, pTxt->bLegs, pTxt->bRArm, pTxt->bLArm, pTxt->bRSPad, pTxt->bLSPad};
    for (int i = 0; i < 6; i++) {
        CAPTURE(aParts[i]);
        REQUIRE(aColumns[i] <= 2);
        CHECK((int)(uint8_t)a1[aParts[i]] == aColumns[i] + 1);
        CHECK((uint8_t)a2[aParts[i]] == 0xff);
    }
    const int aOthers[10] = {0, 5, 6, 7, 10, 11, 12, 13, 14, 15};
    for (int i = 0; i < 10; i++) {
        CHECK(a1[aOthers[i]] == 0x55);
        CHECK(a2[aOthers[i]] == 0x55);
    }

    // Stored (mode 0) items are not worn: nothing is written.
    armour->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)0;
    memset(a1, 0x55, sizeof(a1));
    Inv::SaveCharAppearance(pl, a1, a2);
    CHECK(a1[1] == 0x55);

    FreeItem(armour);
    // No inventory, or an empty one: nothing.
    Inv::SaveCharAppearance(pl, a1, a2);
    CHECK(a1[1] == 0x55);
    FreePlayer(pl);
}

// A helm writes its own component (items.txt component 0, HD) with the gfx table slot of its
// alternategfx: helms that share the cap's graphics (War Hat, alternategfx "cap") share the slot, a
// helm with its own graphics gets another one past the three armtype slots. Circlets are skipped.
TEST_CASE("d2common: helms take the gfx slot of their alternate graphics and circlets none") {
    ENGINE_TEST_REQUIRE_DATA();
    REQUIRE(Txt(kWarHat)->dwAlternateGfx == (int)kCap);
    REQUIRE(Txt(kCap)->bComponent == 0);
    D2UnitStrc * pl = NewPlayer(0, 901);
    char a1[16];
    char a2[16];

    int aSlots[3] = {0, 0, 0};
    const uint32_t aHelms[3] = {kCap, kWarHat, kSkullCap};
    for (int i = 0; i < 3; i++) {
        D2UnitStrc * helm = NewItem(aHelms[i], 10 + i);
        Wear(pl, helm, kHead);
        memset(a1, 0x55, sizeof(a1));
        memset(a2, 0x55, sizeof(a2));
        Inv::SaveCharAppearance(pl, a1, a2);
        aSlots[i] = (uint8_t)a1[0];
        CHECK((uint8_t)a2[0] == 0xff);
        CHECK(a1[1] == 0x55);
        FreeItem(helm);
    }
    CHECK(aSlots[0] > 3);
    CHECK(aSlots[0] < 0xff);
    CHECK(aSlots[1] == aSlots[0]);
    CHECK(aSlots[2] > 3);
    CHECK(aSlots[2] < 0xff);
    CHECK(aSlots[2] != aSlots[0]);

    D2UnitStrc * circlet = NewItem(kCirclet, 20);
    Wear(pl, circlet, kHead);
    memset(a1, 0x55, sizeof(a1));
    Inv::SaveCharAppearance(pl, a1, a2);
    CHECK(a1[0] == 0x55);
    FreeItem(circlet);
    FreePlayer(pl);
}

// A one-handed weapon that is the primary weapon goes to part RH (5); without the primary GUID it
// is the off-hand weapon, part LH (6) (FindWornItemByType 5 and 6 for weapon anim classes).
TEST_CASE("d2common: a worn weapon draws as right or left hand by the primary weapon GUID") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(0, 902);
    D2UnitStrc * axe = NewItem(kHandAxe, 30);
    Wear(pl, axe, kRightArm);
    char a1[16];
    char a2[16];

    pl->pInventory->dwPrimaryWeaponGUID = 30;
    CHECK(Inv::FindWornItemByType(pl->pInventory, 5) == axe);
    CHECK(Inv::FindWornItemByType(pl->pInventory, 6) == nullptr);
    memset(a1, 0x55, sizeof(a1));
    memset(a2, 0x55, sizeof(a2));
    Inv::SaveCharAppearance(pl, a1, a2);
    const int nAxeSlot = (uint8_t)a1[5];
    CHECK(nAxeSlot > 3);
    CHECK(nAxeSlot < 0xff);
    CHECK((uint8_t)a2[5] == 0xff);
    CHECK(a1[6] == 0x55);

    pl->pInventory->dwPrimaryWeaponGUID = -1;
    CHECK(Inv::FindWornItemByType(pl->pInventory, 5) == nullptr);
    CHECK(Inv::FindWornItemByType(pl->pInventory, 6) == axe);
    memset(a1, 0x55, sizeof(a1));
    Inv::SaveCharAppearance(pl, a1, a2);
    CHECK((uint8_t)a1[6] == nAxeSlot);
    CHECK(a1[5] == 0x55);

    // Non-weapons are found by their items.txt component: the buckler's.
    D2UnitStrc * buckler = NewItem(kBuckler, 31);
    Wear(pl, buckler, kLeftArm);
    CHECK(Inv::FindWornItemByType(pl->pInventory, Txt(kBuckler)->bComponent) == buckler);
    CHECK(Inv::FindWornItemByType(nullptr, 5) == nullptr);
    FreeItem(buckler);
    FreeItem(axe);
    FreePlayer(pl);
}

// GetEquipActionForBodySlot (00169f65) outside the arms: 1 to put an item into a free slot, 5 to
// swap with the one there, 3 to take it off, 0 for nothing, an empty hand or a slot the item's
// itemtypes.txt BodyLoc1/BodyLoc2 does not name.
TEST_CASE("d2common: the equip action of a body slot outside the arms") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(0, 903);
    D2UnitStrc * cap = NewItem(kCap, 40);
    D2UnitStrc * cap2 = NewItem(kCap, 41);

    CHECK(Action(pl, kHead, nullptr) == 0);
    CHECK(Action(pl, kHead, cap) == 1);
    CHECK(Action(pl, kTorso, cap) == 0);       // a helm does not fit the torso
    CHECK(Action(pl, 0, nullptr) == 0);        // BODYLOC_NONE
    Wear(pl, cap, kHead);
    CHECK(Action(pl, kHead, cap2) == 5);
    CHECK(Action(pl, kHead, nullptr) == 3);
    CHECK(Inv::GetEquipActionForBodySlot(nullptr, (eD2BodyLocDWORD)kHead, cap2, 1) == 0);
    D2UnitStrc * bare = (D2UnitStrc *)calloc(1, sizeof(D2UnitStrc));   // no inventory
    CHECK(Inv::GetEquipActionForBodySlot(bare, (eD2BodyLocDWORD)kHead, cap2, 1) == 0);
    free(bare);
    FreeItem(cap);
    FreeItem(cap2);
    FreePlayer(pl);
}

// In the arms (sGetEquipSwapAction, 0016a093, and sCanDualWieldItems, 0016a5e7): 1 to equip beside
// a compatible item (a shield, or a bow beside its arrows), 2 when the pair cannot be wielded
// together (two weapons outside the Barbarian and the Assassin's claws), 3 to take an item off,
// 4 for an empty hand beside a two-hander, 6 for an equal stackable, 5 to swap a dual-wieldable one.
TEST_CASE("d2common: the equip action of the arms follows dual wielding by class") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * ama = NewPlayer(0, 904);   // Amazon
    D2UnitStrc * barb = NewPlayer(4, 905);  // Barbarian
    D2UnitStrc * sin = NewPlayer(6, 906);   // Assassin

    D2UnitStrc * axe = NewItem(kHandAxe, 50);
    D2UnitStrc * axe2 = NewItem(kHandAxe, 51);
    D2UnitStrc * buckler = NewItem(kBuckler, 52);
    CHECK(Action(ama, kRightArm, axe) == 1);       // both hands empty
    CHECK(Action(ama, kLeftArm, nullptr) == 0);
    CHECK(Action(ama, kSwapRight, axe) == 1);      // the swap arms fit any arm item
    CHECK(Action(ama, kSwapLeft, nullptr) == 0);
    CHECK(Action(ama, kHead, axe) == 0);

    Wear(ama, buckler, kLeftArm);
    CHECK(Action(ama, kRightArm, axe) == 1);       // a weapon beside a shield
    CHECK(Action(ama, kLeftArm, nullptr) == 3);
    D2UnitStrc * pTaken = buckler;
    CItems::Free(nullptr, pTaken);                 // off again; recreate the data for reuse
    free(pTaken);
    buckler = nullptr;

    Wear(ama, axe2, kLeftArm);
    CHECK(Action(ama, kRightArm, axe) == 2);       // two axes: not an Amazon
    Wear(barb, NewItem(kHandAxe, 53), kLeftArm);
    CHECK(Action(barb, kRightArm, axe) == 1);      // a Barbarian dual-wields
    D2UnitStrc * pBarbAxe = Inv::GetItemByGridOffset(barb->pInventory, kLeftArm);

    D2UnitStrc * katar = NewItem(kKatar, 54);
    D2UnitStrc * katar2 = NewItem(kKatar, 55);
    Wear(sin, katar2, kLeftArm);
    CHECK(Action(sin, kRightArm, katar) == 1);     // two claws for the Assassin
    CHECK(Action(sin, kRightArm, axe) == 2);       // a claw and an axe: no

    // A bow beside a quiver of arrows (itemtypes.txt bow Shoots "aqv").
    D2UnitStrc * bow = NewItem(kShortBow, 56);
    D2UnitStrc * arrows = NewItem(kArrows, 57);
    D2UnitStrc * pl = NewPlayer(0, 907);
    Wear(pl, arrows, kLeftArm);
    CHECK(Action(pl, kRightArm, bow) == 1);
    // Two-handed sword in the right hand: the empty left hand reports it (4), and removing it is 3.
    D2UnitStrc * sword = NewItem(kTwoHander, 58);
    D2UnitStrc * pl2 = NewPlayer(0, 908);
    Wear(pl2, sword, kRightArm);
    CHECK(Action(pl2, kLeftArm, nullptr) == 4);
    CHECK(Action(pl2, kRightArm, nullptr) == 3);

    // Two equal stacks of throwing knives (normal, no sockets, same stats): 6.
    D2UnitStrc * knives = NewItem(kKnife, 59);
    D2UnitStrc * knives2 = NewItem(kKnife, 60);
    D2UnitStrc * pl3 = NewPlayer(4, 909);
    Wear(pl3, knives, kRightArm);
    CHECK(Action(pl3, kRightArm, knives2) == 6);
    // A Barbarian swapping an axe for the knives with an axe in the other hand: they dual-wield, 5.
    D2UnitStrc * axe3 = NewItem(kHandAxe, 61);
    Wear(pl3, axe3, kLeftArm);
    CHECK(Action(pl3, kRightArm, axe) == 5);

    FreeItem(knives);
    FreeItem(knives2);
    FreeItem(axe3);
    FreePlayer(pl3);
    FreeItem(sword);
    FreePlayer(pl2);
    FreeItem(bow);
    FreeItem(arrows);
    FreePlayer(pl);
    FreeItem(katar);
    FreeItem(katar2);
    FreeItem(pBarbAxe);
    FreeItem(axe);
    FreeItem(axe2);
    FreePlayer(ama);
    FreePlayer(barb);
    FreePlayer(sin);
}

// GetWeaponHandedness: 2 for a two-hander; GetCurrentItemOnBodyLocation then answers the other
// arm's slot for an empty one. HasEquippedWeaponClass reads items.txt wclass of either arm.
TEST_CASE("d2common: a two-hander answers for the other arm and its weapon class") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(0, 910);
    D2UnitStrc * sword = NewItem(kTwoHander, 70);
    // weapons.txt Two-Handed Sword: wclass "1hs" (the Barbarian's one hand), 2handedwclass "2hs";
    // HasEquippedWeaponClass reads wclass.
    const uint32_t k1hs = 0x20736831;
    const uint32_t k2hs = 0x20736832;
    CHECK(Inv::HasEquippedWeaponClass(pl->pInventory, (int32_t)k1hs) == 0);
    Wear(pl, sword, kLeftArm);
    CHECK(Inv::GetWeaponHandedness(pl, pl->pInventory) == 2);
    CHECK(Inv::HasEquippedWeaponClass(pl->pInventory, (int32_t)k1hs) == 1);
    CHECK(Inv::HasEquippedWeaponClass(pl->pInventory, (int32_t)k2hs) == 0);

    D2UnitStrc * pOut = nullptr;
    Inv::GetCurrentItemOnBodyLocation(pl, pl->pInventory, &pOut, kRightArm);
    CHECK(pOut == sword);
    pOut = nullptr;
    Inv::GetCurrentItemOnBodyLocation(pl, pl->pInventory, &pOut, kHead);
    CHECK(pOut == nullptr);
    pOut = sword;   // already set: left as is
    Inv::GetCurrentItemOnBodyLocation(pl, pl->pInventory, &pOut, kLeftArm);
    CHECK(pOut == sword);

    // A Barbarian holds the 1-or-2-handed sword in one hand: handedness 1 with a second item.
    D2UnitStrc * barb = NewPlayer(4, 911);
    D2UnitStrc * sword2 = NewItem(kTwoHander, 71);
    D2UnitStrc * axe = NewItem(kHandAxe, 72);
    Wear(barb, sword2, kRightArm);
    Wear(barb, axe, kLeftArm);
    CHECK(Inv::GetWeaponHandedness(barb, barb->pInventory) == 1);
    pOut = nullptr;
    Inv::GetCurrentItemOnBodyLocation(barb, barb->pInventory, &pOut, kRightArm);
    CHECK(pOut == nullptr);
    // A broken item does not count for the weapon class.
    sword->pUnitData.pUnitDataItem->dwItemFlags = (eD2ItemFlag)0x100;
    CHECK(Inv::HasEquippedWeaponClass(pl->pInventory, (int32_t)k1hs) == 0);
    CHECK(Inv::HasEquippedWeaponClass(nullptr, (int32_t)k1hs) == 0);
    FreeItem(sword2);
    FreeItem(axe);
    FreePlayer(barb);
    FreeItem(sword);
    FreePlayer(pl);
}

// CanItemsBeTraded (0016a22d): each side's offer (the items on its trade grid, INVPAGE_TRADEGRID2)
// must fit the other side's backpack as it stands, each placed item reserving its cells;
// *pnFailedSide is 0 when the first unit's offer does not fit the second, 1 the other way round.
TEST_CASE("d2common: a trade fits when each offer fits the other backpack") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * a = NewPlayer(0, 920);
    D2UnitStrc * b = NewPlayer(0, 921);
    D2UnitStrc * offer = NewItem(kCap, 80);   // 2x2
    Offer(a, offer, 0, 0);
    REQUIRE(CItems::GetContainingInventoryPage(offer) == INVPAGE_TRADEGRID2);
    BOOL nFailed = 7;
    CHECK(Inv::CanItemsBeTraded(nullptr, a, b, &nFailed) == 1);
    CHECK(nFailed == 7);

    // Ten caps fill b's 10x4 backpack, but for the last one: one 2x2 hole is left.
    D2UnitStrc * aFill[10];
    for (int i = 0; i < 9; i++) {
        aFill[i] = NewItem(kCap, 100 + i);
        Stow(b, aFill[i], (i / 2) * 2, (i % 2) * 2);
    }
    CHECK(Inv::CanItemsBeTraded(nullptr, a, b, &nFailed) == 1);
    // A second cap in a's offer: the first takes the hole, the second no longer fits.
    D2UnitStrc * offer2 = NewItem(kCap, 81);
    Offer(a, offer2, 2, 0);
    CHECK(Inv::CanItemsBeTraded(nullptr, a, b, &nFailed) == 0);
    CHECK(nFailed == 0);
    CHECK(Inv::CanItemsBeTraded(nullptr, a, b, nullptr) == 0);
    FreeItem(offer2);
    aFill[9] = NewItem(kCap, 109);
    Stow(b, aFill[9], 8, 2);
    CHECK(Inv::CanItemsBeTraded(nullptr, a, b, &nFailed) == 0);
    CHECK(nFailed == 0);

    // b offers a ring, which fits a's empty backpack; with the units swapped a's cap fails second.
    D2UnitStrc * ring = NewItem(kRing, 82);
    Offer(b, ring, 0, 0);
    nFailed = 7;
    CHECK(Inv::CanItemsBeTraded(nullptr, b, a, &nFailed) == 0);
    CHECK(nFailed == 1);
    // a withdraws its cap: the ring alone fits.
    FreeItem(offer);
    CHECK(Inv::CanItemsBeTraded(nullptr, a, b, &nFailed) == 1);
    CHECK(Inv::CanItemsBeTraded(nullptr, b, a, &nFailed) == 1);

    FreeItem(ring);
    for (int i = 0; i < 10; i++) {
        FreeItem(aFill[i]);
    }
    FreePlayer(a);
    FreePlayer(b);
}

// The backpack searches walk the page list (grid 2) in order, from the given item on (inclusive
// for the stack and tome searches, after it for FindItemByType).
TEST_CASE("d2common: backpack searches by item type, stack and tome") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(0, 930);
    D2UnitStrc * ring = NewItem(kRing, 1);
    D2UnitStrc * knives = NewItem(kKnife, 2);
    D2UnitStrc * knives2 = NewItem(kKnife, 3);
    D2UnitStrc * tome = NewItem(kTomeTP, 4);
    D2UnitStrc * scroll = NewItem(kScrollTP, 5);
    Stow(pl, ring, 0, 0);
    Stow(pl, knives, 1, 0);
    Stow(pl, knives2, 2, 0);
    Stow(pl, tome, 3, 0);
    D2InventoryStrc * inv = pl->pInventory;

    // itemtypes.txt: tkf is a throwing knife (tkni), a thrown weapon and a weapon.
    CHECK(Inv::FindItemByType(inv, ITEMTYPE_ThrowingKnife, nullptr) == knives);
    CHECK(Inv::FindItemByType(inv, ITEMTYPE_ThrowingKnife, knives) == knives2);
    CHECK(Inv::FindItemByType(inv, ITEMTYPE_ThrowingKnife, knives2) == nullptr);
    CHECK(Inv::FindItemByType(inv, ITEMTYPE_Weapon, ring) == knives);
    CHECK(Inv::FindItemByType(inv, ITEMTYPE_Book, nullptr) == tome);
    CHECK(Inv::FindItemByType(inv, ITEMTYPE_Circlet, nullptr) == nullptr);
    CHECK(Inv::FindItemByType(nullptr, ITEMTYPE_Book, nullptr) == nullptr);

    // A stack with room (quantity below items.txt maxstack) takes more knives.
    D2UnitStrc * loose = NewItem(kKnife, 6);
    SetQuantity(knives, Txt(kKnife)->dwMaxStack);
    CHECK(Inv::FindBackpackItemForStack(inv, loose, nullptr) == knives2);
    CHECK(Inv::FindBackpackItemForStack(inv, loose, knives2) == knives2);
    SetQuantity(knives, 1);
    CHECK(Inv::FindBackpackItemForStack(inv, loose, nullptr) == knives);
    CHECK(Inv::FindBackpackItemForStack(inv, ring, nullptr) == nullptr);   // rings do not stack
    // A stack of another quality does not match.
    CItems::SetItemQuality(loose, QUALITY_LOW);
    CHECK(Inv::FindBackpackItemForStack(inv, loose, nullptr) == nullptr);
    CHECK(Inv::FindBackpackItemForStack(nullptr, loose, nullptr) == nullptr);

    // The equipped grid: knives worn in the right arm are a stack target too.
    D2UnitStrc * worn = NewItem(kKnife, 7);
    Wear(pl, worn, kRightArm);
    CItems::SetItemQuality(loose, QUALITY_NORMAL);
    CHECK(Inv::FindEquippedItemForStack(inv, loose, nullptr) == worn);
    CHECK(Inv::FindEquippedItemForStack(inv, loose, worn) == worn);
    CHECK(Inv::FindEquippedItemForStack(inv, ring, nullptr) == nullptr);
    CHECK(Inv::FindEquippedItemForStack(nullptr, loose, nullptr) == nullptr);

    // The tome takes the scroll whose magic suffix is its own, while not full.
    CHECK(Inv::FindMatchingScrollBook(inv, scroll, nullptr) == tome);
    CItems::SetMagicSuffix(scroll, 1, 0);
    CHECK(Inv::FindMatchingScrollBook(inv, scroll, nullptr) == nullptr);
    CItems::SetMagicSuffix(scroll, 0, 0);
    SetQuantity(tome, Txt(kTomeTP)->dwMaxStack);
    CHECK(Inv::FindMatchingScrollBook(inv, scroll, nullptr) == nullptr);
    SetQuantity(tome, 0);
    CHECK(Inv::FindMatchingScrollBook(inv, scroll, tome) == tome);
    CHECK(Inv::FindMatchingScrollBook(nullptr, scroll, nullptr) == nullptr);

    // CanMoveEquippedToPage: the worn knives would find room in the backpack page.
    CHECK(Inv::CanMoveEquippedToPage(inv, pl, kRightArm, 0) == 1);
    CHECK(Inv::CanMoveEquippedToPage(inv, pl, kHead, 0) == 0);    // nothing worn there
    CHECK(Inv::CanMoveEquippedToPage(inv, nullptr, kRightArm, 0) == 0);
    CHECK(Inv::CanMoveEquippedToPage(inv, pl, 13, 0) == 0);

    FreeItem(worn);
    FreeItem(loose);
    FreeItem(scroll);
    FreeItem(tome);
    FreeItem(knives2);
    FreeItem(knives);
    FreeItem(ring);
    FreePlayer(pl);
}

// The worn-item searches walk the body-location grid's page list (grid 0); an item's x there is its
// body location, and only x below 11 counts (the swap arms 11 and 12 are not "main"). The search
// from a given item starts with that item.
TEST_CASE("d2common: worn items are found by code and type outside the swap arms") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = NewPlayer(4, 940);
    D2InventoryStrc * inv = pl->pInventory;
    D2UnitStrc * swapAxe = NewItem(kHandAxe, 1);
    D2UnitStrc * cap = NewItem(kCap, 2);
    D2UnitStrc * axe = NewItem(kHandAxe, 3);
    D2UnitStrc * axe2 = NewItem(kHandAxe, 4);
    Wear(pl, swapAxe, kSwapRight);
    Wear(pl, cap, kHead);
    Wear(pl, axe, kRightArm);
    Wear(pl, axe2, kLeftArm);

    CHECK(Inv::FindItemByCodeInMain(inv, kHandAxe, nullptr) == axe);
    CHECK(Inv::FindItemByCodeInMain(inv, kHandAxe, axe) == axe);
    CHECK(Inv::FindItemByCodeInMain(inv, kHandAxe, cap) == axe);
    CHECK(Inv::FindItemByCodeInMain(inv, kHandAxe, axe2) == axe2);
    CHECK(Inv::FindItemByCodeInMain(inv, kCap, nullptr) == cap);
    CHECK(Inv::FindItemByCodeInMain(inv, kRing, nullptr) == nullptr);
    CHECK(Inv::FindItemByCodeInMain(inv, 0x2a2a2a2a, nullptr) == nullptr);  // no such code
    CHECK(Inv::FindItemByCodeInMain(nullptr, kCap, nullptr) == nullptr);

    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Weapon, nullptr) == axe);
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Weapon, axe2) == axe2);
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Helm, nullptr) == cap);
    CHECK(Inv::GetEquippedItemByType(inv, ITEMTYPE_Book, nullptr) == nullptr);
    CHECK(Inv::GetEquippedItemByType(nullptr, ITEMTYPE_Helm, nullptr) == nullptr);

    // FindItemByCodeInStash sizes grid 2 as the 13x1 body grid (as 0063d010 does, matched); a
    // player's 10x4 backpack is not that size, so a stowed ring is never found there.
    D2UnitStrc * ring = NewItem(kRing, 5);
    Stow(pl, ring, 0, 0);
    CHECK(Inv::FindItemByCodeInStash(inv, kRing, nullptr) == nullptr);
    CHECK(Inv::FindItemByCodeInStash(inv, 0x2a2a2a2a, nullptr) == nullptr);
    CHECK(Inv::FindItemByCodeInStash(nullptr, kRing, nullptr) == nullptr);

    FreeItem(ring);
    FreeItem(axe2);
    FreeItem(axe);
    FreeItem(cap);
    FreeItem(swapAxe);
    FreePlayer(pl);
}
