// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common units, fourth round (Units/Units.cpp): the expansion block formula, the weapon a dual
// wielder uses by the current skill's weapsel (GetWeaponBySkill, 00191c27), which weapon's stats
// UpdateDualWieldStats (0019061f) keeps active, and the dual wielder's S3/S4 frame bonus. Items are
// units built with D2Common's own CreateDataItem; values come from charstats.txt (BlockFactor),
// skills.txt (weapsel) and items.txt (1.13c/1.14d) worked through the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

namespace Units = D2Common::Units;
namespace SK = D2Common::Skills;
namespace SE = D2Common::Stats::StatsEx;
namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;

namespace {

// items.txt codes.
const uint32_t kHandAxe = 0x20786168;   // "hax ", wclass 1hs
const uint32_t kBuckler = 0x20637562;   // "buc ", a shield

const int kRightArm = 4;
const int kLeftArm = 5;

const int kAmazon = 0;
const int kPaladin = 3;
const int kBarbarian = 4;

// skills.txt rows and their weapsel.
const eD2Skills kKick = 1;             // weapsel 4: no weapon
const eD2Skills kLeftHandSwing = 5;    // weapsel 1: the other hand
const eD2Skills kBash = 126;           // weapsel 0: the primary, else the other
const eD2Skills kDoubleSwing = 133;    // weapsel 3: by animation frame
const eD2Skills kWhirlwind = 151;      // weapsel 2: the primary, or the other by skill flag 0x2000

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

void Wear(D2UnitStrc * pUnit, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)1;   // itemmodes: equip
    REQUIRE(Inv::GetItemAtBodyLoc(pUnit->pInventory, pItem, nLoc) == 1);
}

// A player of this class with a skill list and an inventory, holding pRight (GUID 20) and pLeft
// (GUID 21), either of which may be absent, with the primary weapon GUID nPrimary.
struct Hands {
    D2UnitStrc * pUnit;
    D2UnitStrc * pRight;
    D2UnitStrc * pLeft;
    Hands(int nClass, uint32_t nRight, uint32_t nLeft, int32_t nPrimary) {
        pUnit = D2cNewUnit(UNIT_PLAYER, nClass, 1, kD2cSkills | kD2cInventory);
        pRight = nRight ? NewItem(nRight, 20) : nullptr;
        pLeft = nLeft ? NewItem(nLeft, 21) : nullptr;
        if (pRight) {
            Wear(pUnit, pRight, kRightArm);
        }
        if (pLeft) {
            Wear(pUnit, pLeft, kLeftArm);
        }
        pUnit->pInventory->dwPrimaryWeaponGUID = nPrimary;
    }
    ~Hands() {
        if (pLeft) {
            FreeItem(pLeft);
        }
        if (pRight) {
            FreeItem(pRight);
        }
        D2cFreeUnit(pUnit);
    }
    D2SkillStrc * Select(eD2Skills eSkill) {
        SK::AddSkill(pUnit, eSkill, 1, 0, nullptr, 0);
        D2SkillStrc * pSkill = SK::GetSkillByIdAndOwner(pUnit, eSkill, -1);
        REQUIRE(pSkill != nullptr);
        Units::SetCurrentSkill(pUnit, pSkill);
        return pSkill;
    }
    Hands(const Hands &) = delete;
    Hands & operator=(const Hands &) = delete;
};

}  // namespace

// GetBlockRate with a shield: toblock plus charstats.txt BlockFactor (Paladin 30); in the expansion
// (dexterity - 15) * that / (2 * level), the level at least 1; capped at 75.
TEST_CASE("d2common: expansion block scales by dexterity and level") {
    ENGINE_TEST_REQUIRE_DATA();
    Hands h(kPaladin, 0, kBuckler, -1);
    SE::SetUnitStat(h.pUnit, UNITSTAT_toblock, 25, 0);
    SE::SetUnitStat(h.pUnit, UNITSTAT_dexterity, 40, 0);
    SE::SetUnitStat(h.pUnit, UNITSTAT_level, 25, 0);
    CHECK(Units::GetBlockRate(h.pUnit, 0) == 55);
    CHECK(Units::GetBlockRate(h.pUnit, 1) == 25 * 55 / 50);
    SE::SetUnitStat(h.pUnit, UNITSTAT_level, 0, 0);
    SE::SetUnitStat(h.pUnit, UNITSTAT_dexterity, 17, 0);
    CHECK(Units::GetBlockRate(h.pUnit, 1) == 2 * 55 / 2);
    SE::SetUnitStat(h.pUnit, UNITSTAT_dexterity, 15, 0);
    CHECK(Units::GetBlockRate(h.pUnit, 1) == 0);
    SE::SetUnitStat(h.pUnit, UNITSTAT_dexterity, 200, 0);
    CHECK(Units::GetBlockRate(h.pUnit, 1) == 75);
}

// weapsel 0 and no skill: the primary weapon (FindWornItemByType 5), else the arm weapon found
// first; weapsel 1: the weapon that is not the primary; 4: none.
TEST_CASE("d2common: a dual wielder's weapon follows the skill's weapsel") {
    ENGINE_TEST_REQUIRE_DATA();
    Hands h(kBarbarian, kHandAxe, kHandAxe, 20);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pRight);   // no current skill
    h.Select(kBash);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pRight);
    h.pUnit->pInventory->dwPrimaryWeaponGUID = 21;
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pLeft);
    h.pUnit->pInventory->dwPrimaryWeaponGUID = -1;            // no primary: the right arm
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pRight);
    h.pUnit->pInventory->dwPrimaryWeaponGUID = 20;
    h.Select(kLeftHandSwing);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pLeft);
    h.Select(kKick);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == nullptr);
    // A class that does not dual-wield uses the arm weapon whatever the skill.
    Hands a(kAmazon, kHandAxe, kHandAxe, 21);
    a.Select(kLeftHandSwing);
    CHECK(Units::GetWeaponBySkill(a.pUnit, 0) == a.pRight);
}

// weapsel 2 (Whirlwind): the primary, or the other weapon when the skill has flag 0x2000; weapsel 3
// (Double Swing): by the sequence frame (>> 8) - frame 0 the primary; otherwise the other weapon
// when nParam is 0 or, for a client unit, past frame 5.
TEST_CASE("d2common: Whirlwind and Double Swing pick a hand by flag and by frame") {
    ENGINE_TEST_REQUIRE_DATA();
    Hands h(kBarbarian, kHandAxe, kHandAxe, 20);
    D2SkillStrc * pWhirl = h.Select(kWhirlwind);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pRight);
    SK::SetFlags(pWhirl, 0x2000);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pLeft);
    SK::SetFlags(pWhirl, 0);

    h.Select(kDoubleSwing);
    h.pUnit->nSeqFrame = 0;
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pRight);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 1) == h.pRight);
    h.pUnit->nSeqFrame = 3 << 8;
    CHECK(Units::GetWeaponBySkill(h.pUnit, 0) == h.pLeft);
    CHECK(Units::GetWeaponBySkill(h.pUnit, 1) == h.pRight);
    h.pUnit->nSeqFrame = 7 << 8;
    CHECK(Units::GetWeaponBySkill(h.pUnit, 1) == h.pLeft);
    h.pUnit->nSeqFrame = 0;
}

// UpdateDualWieldStats: the weapon the skill uses has its stats active, the other inactive
// (SetItemStatActive: an inactive list keeps out its damage-related stats, mindamage among them).
// With weapsel 4 there is no weapon, and only the equipped one is made active.
TEST_CASE("d2common: a dual wielder's damage comes from the weapon the skill swings") {
    ENGINE_TEST_REQUIRE_DATA();
    Hands h(kBarbarian, kHandAxe, kHandAxe, 20);
    SE::AllocStatListEx(h.pRight, 0, nullptr, nullptr);
    SE::AllocStatListEx(h.pLeft, 0, nullptr, nullptr);
    SE::SetUnitStat(h.pRight, UNITSTAT_mindamage, 3, 0);
    SE::SetUnitStat(h.pLeft, UNITSTAT_mindamage, 5, 0);
    SE::SetItemStatActive(h.pUnit, h.pRight, 1);
    SE::SetItemStatActive(h.pUnit, h.pLeft, 1);
    REQUIRE(SE::StatsGetCurrentStat(h.pUnit, UNITSTAT_mindamage, 0) == 8);

    h.Select(kLeftHandSwing);
    Units::UpdateDualWieldStats(h.pUnit, 0);
    CHECK(SE::StatsGetCurrentStat(h.pUnit, UNITSTAT_mindamage, 0) == 5);
    h.Select(kBash);
    Units::UpdateDualWieldStats(h.pUnit, 0);
    CHECK(SE::StatsGetCurrentStat(h.pUnit, UNITSTAT_mindamage, 0) == 3);
    h.Select(kLeftHandSwing);
    Units::UpdateDualWieldStats(h.pUnit, 0);
    h.Select(kKick);
    Units::UpdateDualWieldStats(h.pUnit, 0);   // the right one back on, the left left alone
    CHECK(SE::StatsGetCurrentStat(h.pUnit, UNITSTAT_mindamage, 0) == 8);

    SE::RemoveFromOwnerAndRecalc(h.pUnit, h.pLeft);
    SE::RemoveFromOwnerAndRecalc(h.pUnit, h.pRight);
}

// GetFrameBonus in S3/S4 (modes 15, 16) counts only for a class that dual-wields, from the weapon
// GetWeaponBySkill gives: gaClassWeaponFrameBonus row 2 (1hs) is 2, 2, 0, 0, 0, 0, 0, so 0 for a
// Barbarian; in A1 an Amazon with the same axe has 2.
TEST_CASE("d2common: the frame bonus by weapon class for skills and attacks") {
    ENGINE_TEST_REQUIRE_DATA();
    Hands b(kBarbarian, kHandAxe, kHandAxe, 20);
    b.pUnit->eAnimMode.field_1c = 15;
    CHECK(Units::GetFrameBonus(b.pUnit) == 0);
    Hands a(kAmazon, kHandAxe, 0, 20);
    a.pUnit->eAnimMode.field_1c = 7;
    CHECK(Units::GetFrameBonus(a.pUnit) == 2);
    a.pUnit->eAnimMode.field_1c = 15;
    CHECK(Units::GetFrameBonus(a.pUnit) == 0);
}
