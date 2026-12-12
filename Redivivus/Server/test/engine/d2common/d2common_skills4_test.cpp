// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common skills, fourth round (Skills/Skills.cpp): the synergy step formula, CanUseSkill's
// weapon checks for Throw by a dual-wielding class, Left Hand Throw and Left Hand Swing (skills.txt
// rows 2, 4, 5: HasRequiredWeaponOrQuantity's cases 2, 4 and 5 and sCheckWeaponRequirements'
// active-weapon exclusion), the skill delay state, and the to-hit read of the calc stat callback.
// Items are units built with D2Common's own CreateDataItem; values come from skills.txt, items.txt
// and itemtypes.txt (1.13c/1.14d) worked through the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

namespace SK = D2Common::Skills;
namespace SE = D2Common::Stats::StatsEx;
namespace IS = D2Common::DATATBLS::ItemStats;
namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;

namespace {

// items.txt codes.
const uint32_t kKnife = 0x20666b74;     // "tkf ", Throwing Knife: tkni, throwable
const uint32_t kHandAxe = 0x20786168;   // "hax ", axe: a weapon, not throwable
const uint32_t kBuckler = 0x20637562;   // "buc ", a shield

const int kRightArm = 4;
const int kLeftArm = 5;

const int kAmazon = 0;
const int kSorceress = 1;
const int kBarbarian = 4;

// skills.txt rows.
const eD2Skills kThrow = 2;            // itypea1 thro
const eD2Skills kLeftHandThrow = 4;    // itypea1 thro
const eD2Skills kLeftHandSwing = 5;    // itypea1 weap, etypea1 38
const eD2Skills kFrozenOrb = 64;       // delay 25 frames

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

D2SkillStrc * Learn(D2UnitStrc * pUnit, eD2Skills eSkill, int nLevel) {
    SK::AddSkill(pUnit, eSkill, nLevel, 0, nullptr, 0);
    return SK::GetSkillByIdAndOwner(pUnit, eSkill, -1);
}

// A player of this class with a skill list, an inventory and mana to spare, holding pRight and
// pLeft (either may be null), with the primary weapon GUID nPrimary.
struct Hands {
    D2UnitStrc * pUnit;
    D2UnitStrc * pRight;
    D2UnitStrc * pLeft;
    Hands(int nClass, uint32_t nRight, uint32_t nLeft, int32_t nPrimary) {
        pUnit = D2cNewUnit(UNIT_PLAYER, nClass, 1, kD2cSkills | kD2cInventory);
        SE::SetUnitStat(pUnit, UNITSTAT_mana, 500 << 8, 0);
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
    int Use(eD2Skills eSkill) {
        D2SkillStrc * pSkill = Learn(pUnit, eSkill, 1);
        REQUIRE(pSkill != nullptr);
        return SK::CanUseSkill(pUnit, pSkill);
    }
    Hands(const Hands &) = delete;
    Hands & operator=(const Hands &) = delete;
};

}  // namespace

// CalcSynergyValueRecursive: v(L) = L * 110 / (L + 6) * (max - min) / 100 + min, clamped to max;
// when it is not above v'(L) = (L - 1) * 110 / (L + 5) * (max - min) / 100 + 1 + min, the value is
// one more than the level below's. Worked by hand with C's truncating division.
TEST_CASE("d2common: synergy steps grow by the level formula or by one a level") {
    // L 1, 0..100: 110 / 7 = 15 -> 15, above 0 + 1.
    CHECK(SK::CalcSynergyValueRecursive(1, 0, 100) == 15);
    CHECK(SK::CalcSynergyValueRecursive(1, 10, 110) == 25);
    // L 0: 0, not above (-110 / 5) * 100 / 100 + 1 = -21.
    CHECK(SK::CalcSynergyValueRecursive(0, 0, 100) == 0);
    // L 68, 0..1000: 7480 / 74 = 101 -> 1010, above 7370 / 73 = 100 -> 1001, clamped to 1000.
    CHECK(SK::CalcSynergyValueRecursive(68, 0, 1000) == 1000);
    // L 2, 0..2: the range is too small to grow, so it steps down to L -3 (v = -2) and adds one a
    // level: -1, 0, 1, 2, 3 - past the max, which only the formula's value is clamped to.
    CHECK(SK::CalcSynergyValueRecursive(-3, 0, 2) == -2);
    CHECK(SK::CalcSynergyValueRecursive(-2, 0, 2) == -1);
    CHECK(SK::CalcSynergyValueRecursive(2, 0, 2) == 3);
}

// Throw by a class that dual-wields (HasRequiredWeaponOrQuantity case 2, CanDualWield): the weapon
// GetEquippedWeaponInfo finds first (the right arm) is thrown when it is the primary weapon, else
// the other arm's; it must be throwable (itemtypes.txt tkni Throwable).
TEST_CASE("d2common: a barbarian throws the primary of his two weapons") {
    ENGINE_TEST_REQUIRE_DATA();
    {
        Hands h(kBarbarian, kKnife, kHandAxe, 20);   // knives right, primary
        CHECK(h.Use(kThrow) == 0);
    }
    {
        Hands h(kBarbarian, kHandAxe, kKnife, 20);   // the axe right, primary
        CHECK(h.Use(kThrow) == 2);
    }
    {
        Hands h(kBarbarian, kKnife, kHandAxe, 21);   // the axe left, primary
        CHECK(h.Use(kThrow) == 2);
    }
    {
        Hands h(kBarbarian, kHandAxe, kKnife, 21);   // the knives left, primary
        CHECK(h.Use(kThrow) == 0);
    }
    {
        Hands h(kBarbarian, 0, 0, -1);
        CHECK(h.Use(kThrow) == 2);
    }
}

// Left Hand Throw (case 4) throws the weapon that is not the primary one; sCheckWeaponRequirements
// then leaves the primary weapon out (skill 4) and needs a thro in a hand for itypea1.
TEST_CASE("d2common: Left Hand Throw throws the weapon that is not the primary") {
    ENGINE_TEST_REQUIRE_DATA();
    {
        Hands h(kAmazon, kKnife, kKnife, 20);        // primary right: the left knives fly
        CHECK(h.Use(kLeftHandThrow) == 0);
    }
    {
        Hands h(kAmazon, kKnife, kHandAxe, 20);      // primary right: the left axe cannot
        CHECK(h.Use(kLeftHandThrow) == 2);
    }
    {
        Hands h(kAmazon, kKnife, kHandAxe, 21);      // primary left: the right knives fly
        CHECK(h.Use(kLeftHandThrow) == 0);
    }
    {
        Hands h(kAmazon, kHandAxe, kKnife, 21);      // primary left: the right axe cannot
        CHECK(h.Use(kLeftHandThrow) == 2);
    }
    {
        Hands h(kAmazon, kKnife, 0, 20);             // one weapon, the primary: nothing else
        CHECK(h.Use(kLeftHandThrow) == 2);
    }
}

// Left Hand Swing (case 5) needs a class that dual-wields and a weapon (itemtypes weap) that is not
// the primary one.
TEST_CASE("d2common: Left Hand Swing swings the second weapon of a dual wielder") {
    ENGINE_TEST_REQUIRE_DATA();
    {
        Hands h(kBarbarian, kHandAxe, kHandAxe, 20);
        CHECK(h.Use(kLeftHandSwing) == 0);
    }
    {
        Hands h(kBarbarian, kHandAxe, kHandAxe, 21);
        CHECK(h.Use(kLeftHandSwing) == 0);
    }
    {
        Hands h(kBarbarian, kHandAxe, kBuckler, 20);  // a shield is no weapon
        CHECK(h.Use(kLeftHandSwing) == 2);
    }
    {
        Hands h(kAmazon, kHandAxe, kHandAxe, 20);     // an Amazon does not dual-wield
        CHECK(h.Use(kLeftHandSwing) == 2);
    }
    {
        Hands h(kBarbarian, 0, 0, -1);
        CHECK(h.Use(kLeftHandSwing) == 2);
    }
}

// sIsDelayExpired: in the skilldelay state a player can only use a skill whose delay calc is not
// positive (Frozen Orb: skills.txt delay 25 frames; Fire Bolt has none) - CanUseSkill's code 8.
TEST_CASE("d2common: the skill delay state holds back skills with a delay") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * sorc = D2cNewUnit(UNIT_PLAYER, kSorceress, 1, kD2cSkills);
    SE::SetUnitStat(sorc, UNITSTAT_mana, 500 << 8, 0);
    D2SkillStrc * pOrb = Learn(sorc, kFrozenOrb, 1);
    D2SkillStrc * pBolt = Learn(sorc, SKILL_FireBolt, 1);
    REQUIRE(pOrb != nullptr);
    REQUIRE(pBolt != nullptr);
    const D2SkillsTxt * pOrbTxt = SK::GetLine(kFrozenOrb);
    REQUIRE(pOrbTxt != nullptr);
    CHECK(SK::D2GetSkillCalc(sorc, pOrbTxt->delay, kFrozenOrb, 1) == 25);
    CHECK(SK::CanUseSkill(sorc, pOrb) == 0);
    IS::SetState(sorc, STATE_skilldelay, 1);
    CHECK(SK::CanUseSkill(sorc, pOrb) == 8);
    CHECK(SK::CanUseSkill(sorc, pBolt) == 0);
    IS::SetState(sorc, STATE_skilldelay, 0);
    CHECK(SK::CanUseSkill(sorc, pOrb) == 0);
    // Monsters have no skill delay.
    D2UnitStrc * mon = D2cNewUnit(UNIT_MONSTER, 0, 2, kD2cSkills);
    D2SkillStrc * pMonOrb = Learn(mon, kFrozenOrb, 1);
    REQUIRE(pMonOrb != nullptr);
    SE::SetUnitStat(mon, UNITSTAT_mana, 500 << 8, 0);
    IS::SetState(mon, STATE_skilldelay, 1);
    CHECK(SK::CanUseSkill(mon, pMonOrb) != 8);
    IS::SetState(mon, STATE_skilldelay, 0);
    D2cFreeUnit(mon);
    D2cFreeUnit(sorc);
}

// GetUnitStatValue (001862c4), the calc callback's stat reader: tohit is the unit's attack rating
// whatever the shift; an id outside itemstatcost.txt or no context is 0.
TEST_CASE("d2common: the calc stat callback reads tohit as the attack rating") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pl = D2cNewUnit(UNIT_PLAYER, kAmazon, 1);
    SE::SetUnitStat(pl, UNITSTAT_dexterity, 40, 0);
    SE::SetUnitStat(pl, UNITSTAT_tohit, 7, 0);
    const int32_t nRating = D2Common::Units::GetAttackRate(pl);
    CHECK(nRating != 7);
    CHECK(SK::GetUnitStatValue(UNITSTAT_tohit, 0, 0, &pl) == nRating);
    CHECK(SK::GetUnitStatValue(UNITSTAT_tohit, 1, 0, &pl) == nRating);
    CHECK(SK::GetUnitStatValue(UNITSTAT_dexterity, 0, 0, &pl) == 40);
    CHECK(SK::GetUnitStatValue((eD2UnitStat)-1, 0, 0, &pl) == 0);
    CHECK(SK::GetUnitStatValue(UNITSTAT_dexterity, 0, 0, nullptr) == 0);
    D2UnitStrc * pNone = nullptr;
    CHECK(SK::GetUnitStatValue(UNITSTAT_dexterity, 0, 0, &pNone) == 0);
    D2cFreeUnit(pl);
}
