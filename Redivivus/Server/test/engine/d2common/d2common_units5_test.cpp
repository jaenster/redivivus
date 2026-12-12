// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common units, fifth round (Units/Units.cpp): Holy Shield's defense bonus and block speed
// (GetDefense 00191715, UpdateAnimSpeed 0018f95b), the attack and other anim rates' upper cap, a
// player's melee range and hit class from the weapon held (GetMeleeRange 00191e59,
// GetHitClassForPlayerOrMonster 00192638), and a monster's weapon-class melee range. Items are
// units built with D2Common's own CreateDataItem, as in d2common_units4; values come from
// weapons.txt, hitclass.txt and skills.txt (1.13c/1.14d) worked through the decompiled code.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

namespace Units = D2Common::Units;
namespace SE = D2Common::Stats::StatsEx;
namespace IS = D2Common::DATATBLS::ItemStats;
namespace CItems = D2Common::ITEMS::Items;
namespace Inv = D2Common::INVENTORY::Inventory;

namespace {

// items.txt codes.
const uint32_t kHandAxe = 0x20786168;   // "hax ": rangeadder 0, hit class 1hsl
const uint32_t kSpear = 0x20727073;     // "spr ": rangeadder 3, hit class 2ht
const uint32_t kBuckler = 0x20637562;   // "buc ", a shield

const int kRightArm = 4;
const int kLeftArm = 5;

const int kPaladin = 3;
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

void Wear(D2UnitStrc * pUnit, D2UnitStrc * pItem, int nLoc) {
    pItem->pUnitData.pUnitDataItem->eBodyLoc = (eD2BodyLoc)nLoc;
    pItem->eAnimMode.ePlayerMode = (eD2PlayerAnimMode)1;   // itemmodes: equip
    REQUIRE(Inv::GetItemAtBodyLoc(pUnit->pInventory, pItem, nLoc) == 1);
}

// A player of this class with a skill list and an inventory, holding pRight (GUID 20) and pLeft
// (GUID 21), either of which may be absent.
struct Hands {
    D2UnitStrc * pUnit;
    D2UnitStrc * pRight;
    D2UnitStrc * pLeft;
    Hands(int nClass, uint32_t nRight, uint32_t nLeft) {
        pUnit = D2cNewUnit(UNIT_PLAYER, nClass, 1, kD2cSkills | kD2cInventory);
        pRight = nRight ? NewItem(nRight, 20) : nullptr;
        pLeft = nLeft ? NewItem(nLeft, 21) : nullptr;
        if (pRight) {
            Wear(pUnit, pRight, kRightArm);
        }
        if (pLeft) {
            Wear(pUnit, pLeft, kLeftArm);
        }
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
    Hands(const Hands &) = delete;
    Hands & operator=(const Hands &) = delete;
};

// Puts the unit under Holy Shield at this skill level, as the server's state list does: a list
// with the state and the modifierlist skill and level, attached, and the state bit set.
void GiveHolyShield(D2UnitStrc * pUnit, int nLevel) {
    D2StatListExStrc * pList = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_PLAYER, 1);
    SE::SetState(pList, STATE_holyshield);
    SE::SetStatValue(pList, UNITSTAT_modifierlist_skill, SKILL_HolyShield, 0);
    SE::SetStatValue(pList, UNITSTAT_modifierlist_level, nLevel, 0);
    SE::AttachStatListToUnit(pUnit, pList, 1);
    IS::SetState(pUnit, STATE_holyshield, 1);
}

void SetMode(D2UnitStrc * pUnit, int nMode) {
    pUnit->eAnimMode.field_1c = nMode;
}

}  // namespace

// Holy Shield (skills.txt 117) adds calc1, ln34: Param3 25 + Param4 15 per level after the first,
// percent of defense, while a shield is worn.
TEST_CASE("d2common: Holy Shield adds its defense percent while a shield is worn") {
    ENGINE_TEST_REQUIRE_DATA();
    {
        Hands h(kPaladin, 0, kBuckler);
        SE::SetUnitStat(h.pUnit, UNITSTAT_armorclass, 100, 0);
        CHECK(Units::GetDefense(h.pUnit) == 100);
        GiveHolyShield(h.pUnit, 3);
        CHECK(Units::GetDefense(h.pUnit) == 100 + 55);
        // It adds to the other armor percents before they apply.
        SE::SetUnitStat(h.pUnit, UNITSTAT_item_armor_percent, 20, 0);
        CHECK(Units::GetDefense(h.pUnit) == 100 + 75);
    }
    {
        Hands h(kPaladin, 0, kBuckler);
        SE::SetUnitStat(h.pUnit, UNITSTAT_armorclass, 200, 0);
        GiveHolyShield(h.pUnit, 1);
        CHECK(Units::GetDefense(h.pUnit) == 200 + 50);
    }
    {
        // No shield: the state alone does nothing.
        Hands h(kPaladin, kHandAxe, 0);
        SE::SetUnitStat(h.pUnit, UNITSTAT_armorclass, 100, 0);
        GiveHolyShield(h.pUnit, 3);
        CHECK(Units::GetDefense(h.pUnit) == 100);
    }
}

// UpdateAnimSpeed in block mode: 50 + faster block rate, 100 + it under Holy Shield.
TEST_CASE("d2common: Holy Shield doubles the base block speed") {
    ENGINE_TEST_REQUIRE_DATA();
    Hands h(kPaladin, 0, kBuckler);
    SetMode(h.pUnit, 9);   // BL
    Units::UpdateAnimSpeed(h.pUnit, nullptr, 0);
    REQUIRE(h.pUnit->pAnimData != nullptr);
    const int32_t nBase = (int32_t)h.pUnit->pAnimData->nAnimSpeed;
    REQUIRE(nBase > 0);
    CHECK(h.pUnit->nAnimSpeed == 50 * nBase / 100);
    GiveHolyShield(h.pUnit, 1);
    Units::UpdateAnimSpeed(h.pUnit, nullptr, 0);
    CHECK(h.pUnit->nAnimSpeed == 100 * nBase / 100);
    // Faster block rate is diminished: 120 * 40 / (120 + 40) = 30.
    SE::SetUnitStat(h.pUnit, UNITSTAT_item_fasterblockrate, 40, 0);
    Units::UpdateAnimSpeed(h.pUnit, nullptr, 0);
    CHECK(h.pUnit->nAnimSpeed == 130 * nBase / 100);
}

// The attack rate (A1) and the other modes' rate (NU) are both capped at 175 (0xaf).
TEST_CASE("d2common: attack and other anim rates stop at 175 percent") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = D2cNewUnit(UNIT_PLAYER, kBarbarian, 1, kD2cSkills);
    SetMode(pUnit, 7);   // A1
    SE::SetUnitStat(pUnit, UNITSTAT_attackrate, 300, 0);
    Units::UpdateAnimSpeed(pUnit, nullptr, 0);
    REQUIRE(pUnit->pAnimData != nullptr);
    int32_t nBase = (int32_t)pUnit->pAnimData->nAnimSpeed;
    CHECK(pUnit->nAnimSpeed == 175 * nBase / 100);
    SE::SetUnitStat(pUnit, UNITSTAT_attackrate, 120, 0);
    Units::UpdateAnimSpeed(pUnit, nullptr, 0);
    CHECK(pUnit->nAnimSpeed == 120 * nBase / 100);

    SetMode(pUnit, 1);   // NU
    SE::SetUnitStat(pUnit, UNITSTAT_other_animrate, 500, 0);
    Units::UpdateAnimSpeed(pUnit, nullptr, 0);
    nBase = (int32_t)pUnit->pAnimData->nAnimSpeed;
    CHECK(pUnit->nAnimSpeed == 175 * nBase / 100);
    D2cFreeUnit(pUnit);
}

// GetMeleeRange for a player: the held weapon's weapons.txt rangeadder, 0 bare-handed.
// GetHitClassForPlayerOrMonster: the weapon's hitclass.txt row (1hsl 3, 2ht 7), 1 (hth) without.
TEST_CASE("d2common: a player's melee range and hit class come from the weapon held") {
    ENGINE_TEST_REQUIRE_DATA();
    {
        Hands h(kBarbarian, kSpear, 0);
        CHECK(Units::GetMeleeRange(h.pUnit) == 3);
        CHECK(Units::GetHitClassForPlayerOrMonster(h.pUnit) == 7u);
    }
    {
        Hands h(kBarbarian, kHandAxe, 0);
        CHECK(Units::GetMeleeRange(h.pUnit) == 0);
        CHECK(Units::GetHitClassForPlayerOrMonster(h.pUnit) == 3u);
    }
    {
        Hands h(kBarbarian, 0, 0);
        CHECK(Units::GetMeleeRange(h.pUnit) == 0);
        CHECK(Units::GetHitClassForPlayerOrMonster(h.pUnit) == 1u);
    }
}

namespace {

// Puts a monstats2.txt row's MeleeRng and BaseW back when the case ends.
struct MonStats2Guard {
    D2MonStats2Txt * p;
    uint8_t nMeleeRng;
    int nBaseW;
    explicit MonStats2Guard(D2MonStats2Txt * pTxt) : p(pTxt), nMeleeRng(pTxt->MeleeRng), nBaseW(pTxt->BaseW) {}
    ~MonStats2Guard() {
        p->MeleeRng = nMeleeRng;
        p->BaseW = nBaseW;
    }
};

}  // namespace

// A monster whose monstats2.txt MeleeRng is 255 reaches 2 with a two-handed thrust weapon class
// (2ht, composit index 6) and 0 otherwise (Game.exe 006228d4: cmp [ebp+8], 6; setne; dec; and 2).
// No 1.14d row has MeleeRng 255, so the case sets it on zombie1's row for its duration. The class
// index lands in the low half of the pUnit slot; on 64-bit builds only that half is compared.
TEST_CASE("d2common: a monster with melee range 255 reaches 2 with a thrusting weapon") {
    ENGINE_TEST_REQUIRE_DATA();
    const int kZombie1 = 5;
    D2MonStats2Txt * pTxt = D2Common::DATATBLS::MonsterTbls::MonStatsGetMonStats2(kZombie1);
    REQUIRE(pTxt != nullptr);
    MonStats2Guard tGuard(pTxt);
    pTxt->MeleeRng = 0xff;
    D2cTestUnit * t = D2cMakeUnit(UNIT_MONSTER, kZombie1, 1);
    SetMode(&t->u, 4);   // A1: the BaseW column applies
    pTxt->BaseW = 0x20736831;   // "1hs ", index 2
    CHECK(Units::GetMeleeRange(&t->u) == 0);
    pTxt->BaseW = 0x20746832;   // "2ht ", index 6
    CHECK(Units::GetMeleeRange(&t->u) == 2);
    free(t);
}
