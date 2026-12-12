// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's composite graphics names (Composit/Composit.cpp): the weapon-class token of a player
// from the weapons in its hands (the Assassin's and Barbarian's dual-wield pairs), of objects and
// unknown unit types, and the COF names GetCofPathWithTransform builds for players, monsters and
// objects. Items are built with D2Common's own CreateDataItem as in d2common_inventory3; values
// come from items.txt, plrtype/plrmode/monmode.txt, monstats.txt and the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2CharStatsTxt.h"
#include "Source/D2Common/Composit/Composit.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/TokTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Comp = D2Common::COMPOSIT::Composit;
namespace Inv = D2Common::INVENTORY::Inventory;
namespace CItems = D2Common::ITEMS::Items;
namespace SE = D2Common::Stats::StatsEx;

namespace {

// items.txt codes.
const uint32_t kHandAxe = 0x20786168;  // "hax ", wclass 1hs
const uint32_t kDagger = 0x20726764;   // "dgr ", wclass 1ht
const uint32_t kKatar = 0x2072746b;    // "ktr ", wclass ht1

// The weapon-class tokens (Composit.cpp) and their GetItemTypeIndex slots.
const uint32_t kHth = 0x20687468;  // "hth "
const uint32_t k1ss = 0x20737331;  // "1ss ", index 0xa
const uint32_t k1jt = 0x20746a31;  // "1jt ", index 0x9
const uint32_t k1js = 0x20736a31;  // "1js ", index 0x8
const uint32_t k1st = 0x20747331;  // "1st ", index 0xb
const uint32_t kHt2 = 0x20327468;  // "ht2 ", index 0xd

const int kRightArm = 4;
const int kLeftArm = 5;
const int kAssassin = 6;
const int kBarbarian = 4;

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

// Worn at a body location, in equipment mode, as the game records it.
void Wear(D2UnitStrc * pPlayer, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)1;
    REQUIRE(Inv::GetItemAtBodyLoc(pPlayer->pInventory, pItem, nLoc) == 1);
}

// The weapon class of a player of class nClass holding a and b, in neutral mode (1).
uint32_t DualClass(int nClass, uint32_t nCodeA, uint32_t nCodeB, uint32_t * pIndex) {
    D2UnitStrc * pl = D2cNewUnit(UNIT_PLAYER, nClass, 700, kD2cInventory);
    D2UnitStrc * a = NewItem(nCodeA, 701);
    D2UnitStrc * b = NewItem(nCodeB, 702);
    Wear(pl, a, kRightArm);
    Wear(pl, b, kLeftArm);
    *pIndex = 0xffff;
    const uint32_t n = Comp::GetWeaponClassWithTransform(pl, pl->pInventory, pIndex, 1, 0);
    FreeItem(a);
    FreeItem(b);
    D2cFreeUnit(pl);
    return n;
}

// Case-insensitive equality: the txt tokens are upper case, the weapon classes lower case.
bool SameName(const char * a, const char * b) {
    for (; *a && *b; ++a, ++b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
    }
    return *a == *b;
}

// The first three characters of a txt token, its padding spaces dropped, as the COF names use them.
void Token3(const char * pToken, char * szOut) {
    int n = 0;
    for (int i = 0; i < 3; ++i) {
        if (pToken[i] != ' ' && pToken[i] != 0) {
            szOut[n++] = pToken[i];
        }
    }
    szOut[n] = 0;
}

}  // namespace

// ResolveWeaponClass (00139548): with both hands holding weapons an Assassin is ht2 and a
// Barbarian pairs the anim classes of its two weapons (1hs = 2, 1ht = 3): 1ss, 1jt, and 1js or
// 1st for a mixed pair depending on which hand holds the primary weapon.
TEST_CASE("d2common: dual-wielding Assassins and Barbarians get the paired weapon classes") {
    ENGINE_TEST_REQUIRE_DATA();
    uint32_t nIndex = 0;
    CHECK(DualClass(kAssassin, kKatar, kKatar, &nIndex) == kHt2);
    CHECK(nIndex == 0xd);
    CHECK(DualClass(kBarbarian, kHandAxe, kHandAxe, &nIndex) == k1ss);
    CHECK(nIndex == 0xa);
    CHECK(DualClass(kBarbarian, kDagger, kDagger, &nIndex) == k1jt);
    CHECK(nIndex == 0x9);
    const uint32_t nMixed = DualClass(kBarbarian, kHandAxe, kDagger, &nIndex);
    CHECK((nMixed == k1js || nMixed == k1st));
    CHECK(nIndex == (nMixed == k1js ? 0x8u : 0xbu));

    // Death (0) and dead (0x11) modes take the class's base weapon class (charstats BaseWClass).
    D2UnitStrc * pl = D2cNewUnit(UNIT_PLAYER, kAssassin, 703, kD2cInventory);
    D2UnitStrc * a = NewItem(kKatar, 704);
    D2UnitStrc * b = NewItem(kKatar, 705);
    Wear(pl, a, kRightArm);
    Wear(pl, b, kLeftArm);
    const D2CharStatsTxt * pCs = CItems::sgptDataTable->pTxtCharStats + kAssassin;
    uint32_t nBase = 0;
    memcpy(&nBase, pCs->basewclass, sizeof(nBase));
    CHECK(Comp::GetWeaponClassWithTransform(pl, pl->pInventory, &nIndex, 0, 0) == nBase);
    CHECK(Comp::GetWeaponClassWithTransform(pl, pl->pInventory, &nIndex, 0x11, 0) == nBase);
    // A transformed-looking unit (flags-ex bit 3) in no shape-shift state keeps its class.
    pl->eUnitFlagsEx = (eD2UnitFlagsEx)(pl->eUnitFlagsEx | 8);
    CHECK(Comp::GetWeaponClassWithTransform(pl, pl->pInventory, &nIndex, 1, 0) == kHt2);
    CHECK(Comp::GetWeaponClassWithTransform(pl, pl->pInventory, &nIndex, 1, 1) == kHt2);
    CHECK(Comp::HasWeaponDrawn(pl) == 0);
    FreeItem(a);
    FreeItem(b);
    D2cFreeUnit(pl);
}

// ResolveWeaponClass: objects are always hth, which has no slot in the item-type map (index 0);
// unit types past objects get no class at all.
TEST_CASE("d2common: objects get hth with no slot and other unit types no weapon class") {
    ENGINE_TEST_REQUIRE_DATA();
    D2cTestUnit * o = D2cMakeUnit(UNIT_OBJECT, 0);
    uint32_t nIndex = 0x55;
    CHECK(Comp::GetWeaponClassWithTransform(&o->u, nullptr, &nIndex, 0, 0) == kHth);
    CHECK(nIndex == 0);
    free(o);
    D2cTestUnit * m = D2cMakeUnit(UNIT_MISSILE, 0);
    nIndex = 0x55;
    CHECK(Comp::GetWeaponClassWithTransform(&m->u, nullptr, &nIndex, 0, 0) == 0);
    CHECK(nIndex == 0);
    free(m);
    // No unit: hth.
    CHECK(Comp::GetWeaponClassWithTransform(nullptr, nullptr, &nIndex, 0, 0) == kHth);
}

// BuildCofPath via GetCofPathWithTransform (001399c7): type token, mode token and weapon class,
// spaces dropped; with bBuildFullPath under DATA\GLOBAL\CHARS\<type>\COF\. Modes 18 and 19 use
// the "gh" override; death modes are always hth.
TEST_CASE("d2common: player COF names join the class, mode and weapon tokens") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = D2cNewUnit(UNIT_PLAYER, 0, 710, 0);  // Amazon, nothing in hand
    char sz[260];
    int nWeapon = 0;
    // AMNUHTH.COF: the unarmed Amazon standing (plrtype AM, plrmode NU, charstats hth).
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 1, nullptr, 1);
    CHECK(SameName(sz, "AMNUHTH"));
    CHECK(nWeapon == (int)kHth);
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 1, 1, nullptr, 1);
    CHECK(SameName(sz, "DATA\\GLOBAL\\CHARS\\AM\\COF\\AMNUHTH.COF"));
    // Modes 18 and 19 are drawn with the get-hit animation.
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 1, nullptr, 18);
    CHECK(SameName(sz, "AMGHHTH"));
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 1, nullptr, 19);
    CHECK(SameName(sz, "AMGHHTH"));
    // Without special handling the weapon class passed in is used; death forces hth, and a
    // throw with anything but a one-handed class is drawn hth.
    nWeapon = (int)k1ss;
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 0, nullptr, 1);
    CHECK(SameName(sz, "AMNU1SS"));
    nWeapon = (int)k1ss;
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 1, nullptr, 0);
    CHECK(SameName(sz, "AMDTHTH"));
    nWeapon = 0x20736832;  // "2hs "
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 0, nullptr, 11);
    CHECK(SameName(sz, "AMTHHTH"));
    nWeapon = (int)k1ss;
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 0, nullptr, 11);
    CHECK(SameName(sz, "AMTH1SS"));
    // The mode override -1 takes the unit's own mode (walk, 2).
    pl->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)2;
    Comp::GetCofPathWithTransform(pl, sz, &nWeapon, 0, 1, nullptr, (uint32_t)-1);
    CHECK(SameName(sz, "AMWLHTH"));
    D2cFreeUnit(pl);
}

// Monsters: monstats Code + monmode token + weapon; knockback (13) is drawn with "gh", and the
// death modes of a monster without compositeDeath are hth.
TEST_CASE("d2common: monster and object COF names") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * z = D2cNewUnit(UNIT_MONSTER, 7, 720, 0);  // zombie1, Code ZM
    char sz[260];
    int nWeapon = 0;
    Comp::GetCofPathWithTransform(z, sz, &nWeapon, 0, 0, nullptr, 1);
    CHECK(SameName(sz, "ZMNUHTH"));
    CHECK(nWeapon == (int)kHth);
    Comp::GetCofPathWithTransform(z, sz, &nWeapon, 0, 0, nullptr, 13);
    CHECK(SameName(sz, "ZMGHHTH"));
    Comp::GetCofPathWithTransform(z, sz, &nWeapon, 1, 0, nullptr, 0);
    CHECK(SameName(sz, "DATA\\GLOBAL\\MONSTERS\\ZM\\COF\\ZMDTHTH.COF"));
    D2cFreeUnit(z);

    // Objects: objtype.txt and objmode.txt tokens, always hth, under DATA\GLOBAL\OBJECTS.
    const D2ObjTypeTxt * pType = D2Common::DATATBLS::TokTbls::TxtGetObjTypeModeLine(0, 0);
    const D2ObjTypeTxt * pMode = D2Common::DATATBLS::TokTbls::TxtGetObjTypeModeLine(0, 1);
    REQUIRE(pType != nullptr);
    REQUIRE(pMode != nullptr);
    char szType[4];
    char szMode[4];
    Token3(pType->token, szType);
    Token3(pMode->token, szMode);
    REQUIRE(szType[0] != 0);
    char szExpected[260];
    snprintf(szExpected, sizeof(szExpected), "DATA\\GLOBAL\\OBJECTS\\%s\\COF\\%s%shth.COF", szType, szType, szMode);
    D2cTestUnit * o = D2cMakeUnit(UNIT_OBJECT, 0);
    nWeapon = 0;
    Comp::GetCofPathWithTransform(&o->u, sz, &nWeapon, 1, 0, nullptr, 0);
    CHECK(SameName(sz, szExpected));
    CHECK(nWeapon == (int)kHth);
    free(o);
}
