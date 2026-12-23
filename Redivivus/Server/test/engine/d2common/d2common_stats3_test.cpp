// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common stat lists, third round (Stats/StatsEx.cpp): what the unit-level readers and writers do
// for a unit with no stat list and for one whose list is not a root list (flag 0x80000000, which
// AllocStatListEx sets), the null guards of the list helpers, and ActivateItemStats /
// DeactivateItemStats on an item not yet attached, which attach it first. Values come from
// itemstatcost.txt (1.13c/1.14d; mindamage is damagerelated, strength is not).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace SE = D2Common::Stats::StatsEx;

namespace {

const uint32_t kRootList = 0x80000000u;

int gnCallbacks = 0;

void __fastcall CountCallback(UNIT *, int, uint32_t, UNIT *) {
    gnCallbacks++;
}

// Every unit-level reader and writer that needs a root list, for a unit whose list is missing or
// not a root: they read 0 / null and change nothing.
void CheckWithoutRootList(UNIT * pUnit) {
    CHECK(SE::GetStatsByState(pUnit, UNIT_STATE_POISON) == nullptr);
    CHECK(SE::GetStatsByFlags(pUnit, 0x80) == nullptr);
    CHECK(SE::GetStatListByStateOrFlagsIfNotExists(pUnit, UNIT_STATE_POISON, 0) == nullptr);
    CHECK(SE::GetStatListByStateOrFlagsIfNotExists(pUnit, UNIT_STATE_NONE, 0x80) == nullptr);
    CHECK(SE::GetStatList(pUnit, UNIT_STATE_POISON, 0) == nullptr);
    CHECK(SE::GetStateBitFlag(pUnit, UNIT_STATE_POISON) == UNIT_STATE_NONE);
    CHECK(SE::GetStateFlags(pUnit) == nullptr);
    D2StatStrc aBuf[4];
    memset(aBuf, 0, sizeof(aBuf));
    CHECK(SE::CopyStatsToBuffer2(pUnit, aBuf, 4) == 0);
    CHECK(SE::GetItemStatBonusValues(pUnit, UNITSTAT_strength, aBuf, 4) == 0);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_strength) == 0);
    gnCallbacks = 0;
    SE::DispatchUnchangedStatToCallback(pUnit, pUnit, UNITSTAT_strength, CountCallback);
    SE::IterateChangedStats(pUnit, pUnit, CountCallback);
    CHECK(gnCallbacks == 0);
    SE::SetUnitState(pUnit, UNIT_STATE_POISON, 1);
    CHECK(SE::GetStateBitFlag(pUnit, UNIT_STATE_POISON) == UNIT_STATE_NONE);
    SE::RemoveAllStatsFromOverlay(pUnit);
    SE::RemoveStatListAfterTimeout(pUnit, 1000);
    SE::RecalcAfterRemove(pUnit);
}

}  // namespace

TEST_CASE("d2common: a unit without a root stat list reads no stats and keeps none") {
    ENGINE_TEST_REQUIRE_DATA();
    // No list at all.
    D2cTestUnit * pBare = D2cMakeUnit(UNIT_MONSTER, 0, 1);
    CheckWithoutRootList(&pBare->u);
    CHECK(SE::GetUnitStat(&pBare->u, UNITSTAT_strength, 0) == 0);
    CHECK(SE::GetUnitTotalStats(&pBare->u) == 0);
    SE::SetOverlayPending(&pBare->u);
    CHECK(pBare->u.pStatsEx == nullptr);
    free(pBare);

    // A list without the root flag (the unit's own, the flag taken away for the case).
    UNIT * pUnit = D2cNewUnit(UNIT_MONSTER, 0, 2);
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 9, 0);
    REQUIRE(SE::GetUnitStat(pUnit, UNITSTAT_strength, 0) == 9);
    const uint32_t nFlags = pUnit->pStatsEx->sStatList.nFlags;
    REQUIRE((nFlags & kRootList) != 0);
    pUnit->pStatsEx->sStatList.nFlags = nFlags & ~kRootList;
    CheckWithoutRootList(pUnit);
    CHECK(SE::GetUnitGfxFlags(pUnit) == nullptr);
    // A child list is not attached to a unit whose list is not a root.
    D2StatListExStrc * pChild = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 0, UNIT_MONSTER, 2);
    SE::AttachStatListToUnit(pUnit, pChild, 1);
    pUnit->pStatsEx->sStatList.nFlags = nFlags;
    CHECK(SE::GetUnitStat(pUnit, UNITSTAT_strength, 0) == 9);
    CHECK(SE::StatsGetCurrentStat(pUnit, UNITSTAT_strength, 0) == 9);
    SE::FreeStatList(&pChild->sStatList);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: stat list helpers ignore a missing list or unit") {
    ENGINE_TEST_REQUIRE_DATA();
    CHECK(SE::GetFullListPtr(nullptr) == 0);
    SE::SetStatListTimeout(nullptr, 5);
    SE::SetExpireFunc(nullptr, nullptr);
    SE::DetachAndRecalc(nullptr);
    SE::FreeStatListEx(nullptr);
    CHECK(SE::SetStatValueInBaseArray(nullptr, UNITSTAT_strength, 3, 0, nullptr) == 0);
    CHECK(SE::GetStatFromBaseArray(nullptr, UNITSTAT_strength, 0) == 0);
    CHECK(SE::GetStatBonusFromList(nullptr, UNITSTAT_strength, 0) == 0);
    CHECK(SE::GetStateBitFlag(nullptr, UNIT_STATE_POISON) == UNIT_STATE_NONE);
    CHECK(SE::GetStateFlags(nullptr) == nullptr);
    CHECK(SE::GetUnitGfxFlags(nullptr) == nullptr);
    CHECK(SE::GetMaxManaFromUnit(nullptr) == 0);
    CHECK(SE::GetMaxStaminaFromUnit(nullptr) == 0);
    CHECK(SE::GetMaxDamageFromUnit(nullptr, 0) == 0);
    CHECK(SE::SeverItemGetOwner(nullptr, nullptr) == nullptr);
    uint32_t bNotDynamic = 7;
    CHECK(SE::SeverItemGetOwner(nullptr, &bNotDynamic) == nullptr);
    CHECK(bNotDynamic == 0);
    gnCallbacks = 0;
    SE::DispatchUnchangedStatToCallback(nullptr, nullptr, UNITSTAT_strength, CountCallback);
    SE::IterateChangedStats(nullptr, nullptr, CountCallback);
    CHECK(gnCallbacks == 0);
    SE::ClearChangedStatFlags(nullptr);
    SE::SetUnitState(nullptr, UNIT_STATE_POISON, 1);
    SE::SetOverlayPending(nullptr);
    SE::RemoveAllStatsFromOverlay(nullptr);
    SE::RecalcAfterRemove(nullptr);
    // A free list's timeout is its frame; a stat list with one keeps it.
    D2StatListExStrc * pList = (D2StatListExStrc *)SE::AllocStatList(nullptr, 0, 77, UNIT_MONSTER, 1);
    CHECK(SE::GetFullListPtr(pList) == 77);
    SE::FreeStatList(&pList->sStatList);

    // An item with no list and a unit without a callback partner.
    UNIT * pl = D2cNewUnit(UNIT_PLAYER, 1, 1);
    D2cTestUnit * pBareItem = D2cMakeUnit(UNIT_ITEM, 0, 5);
    CHECK(SE::ActivateItemStats(pl, &pBareItem->u) == 0);
    CHECK(SE::DeactivateItemStats(pl, &pBareItem->u) == 0);
    SE::ItemUpdateStatsAfterSocketing(pl, &pBareItem->u);
    SE::SetUnitStat(pl, UNITSTAT_strength, 4, 0);
    SE::IterateChangedStats(pl, nullptr, CountCallback);
    CHECK(gnCallbacks == 0);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_strength, 0) == 4);
    free(pBareItem);
    D2cFreeUnit(pl);
}

// ActivateItemStats / DeactivateItemStats (001967a9's callers): an item whose list is not attached
// to the unit is attached by SetItemStatActive - active with all its stats, or inactive without the
// damage-related ones - and the call itself reports 0.
TEST_CASE("d2common: activating or deactivating an unattached item attaches it") {
    ENGINE_TEST_REQUIRE_DATA();
    UNIT * pl = D2cNewUnit(UNIT_PLAYER, 1, 1);
    D2UnitDataItemStrc tData;
    memset(&tData, 0, sizeof(tData));
    UNIT * item = D2cNewUnit(UNIT_ITEM, 0, 2);
    item->uTypeData.pUnitDataItem = &tData;
    SE::SetUnitStat(item, UNITSTAT_strength, 5, 0);
    SE::SetUnitStat(item, UNITSTAT_mindamage, 7, 0);
    CHECK(SE::ActivateItemStats(pl, item) == 0);
    CHECK(item->pStatsEx->sStatList.pUnitAttached == pl);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_strength, 0) == 5);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 7);
    SE::RemoveFromOwnerAndRecalc(pl, item);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_strength, 0) == 0);

    UNIT * item2 = D2cNewUnit(UNIT_ITEM, 0, 3);
    item2->uTypeData.pUnitDataItem = &tData;
    SE::SetUnitStat(item2, UNITSTAT_strength, 2, 0);
    SE::SetUnitStat(item2, UNITSTAT_mindamage, 3, 0);
    CHECK(SE::DeactivateItemStats(pl, item2) == 0);
    CHECK(item2->pStatsEx->sStatList.pUnitAttached == pl);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_strength, 0) == 2);
    CHECK(SE::StatsGetCurrentStat(pl, UNITSTAT_mindamage, 0) == 0);
    SE::RemoveFromOwnerAndRecalc(pl, item2);
    item->uTypeData.pUnitDataItem = nullptr;
    item2->uTypeData.pUnitDataItem = nullptr;
    D2cFreeUnit(item2);
    D2cFreeUnit(item);
    D2cFreeUnit(pl);
}
