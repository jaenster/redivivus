// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common stats, fifth round (Stats/StatsEx.cpp): the by-time op stats of a unit standing in the
// shared game's act (CalcCombinedStatValue 00193e18, ops 6 and 7), the stat reader's to-hit query
// (UnitsGetStatValueByType 0016f6d8) and the damage getters' refusals. Op rows are 1.14d
// itemstatcost.txt: strength (0) op 6 from item_strength_bytime (274), armorclass (31) op 7 from
// item_armorpercent_bytime (269).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"
#include "Redivivus/Server/test/engine/engine_test.h"

namespace SE = D2Common::Stats::StatsEx;

namespace {

const int kSorceress = 1;

// A by-time stat value: period in bits 0-1, min + 256 in bits 2-11, max + 256 in bits 12-21
// (GetByTimeAdjustment's unpacking).
int32_t ByTime(int nPeriod, int nMin, int nMax) {
    return nPeriod | ((nMin + 256) << 2) | ((nMax + 256) << 12);
}

// A player with a stat list standing in the shared game's act, so the by-time ops read its time
// of day.
D2UnitStrc * PlayerInAct() {
    D2UnitStrc * pUnit = D2cNewUnit(UNIT_PLAYER, kSorceress, 1);
    pUnit->pDrlgAct = D2cGetWorld()->pRoom->pDrlgAct;
    return pUnit;
}

}  // namespace

// Op 6 adds the by-time value to the target stat: a value whose min and max are equal is the same
// at every time of day.
TEST_CASE("d2common: a by-time stat adds its value to strength in an act") {
    D2C_REQUIRE_WORLD();
    D2UnitStrc * pUnit = PlayerInAct();
    SE::SetUnitStat(pUnit, UNITSTAT_strength, 50, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_item_strength_bytime, ByTime(0, 12, 12), 0);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_strength) == 62);
    SE::SetUnitStat(pUnit, UNITSTAT_item_strength_bytime, ByTime(2, -5, -5), 0);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_strength) == 45);
    // Between min and max otherwise, whatever the hour.
    SE::SetUnitStat(pUnit, UNITSTAT_item_strength_bytime, ByTime(1, 10, 40), 0);
    const int32_t nStr = SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_strength);
    CHECK(nStr >= 60);
    CHECK(nStr <= 90);
    // Outside an act the op adds nothing.
    pUnit->pDrlgAct = nullptr;
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_strength) == 50);
    D2cFreeUnit(pUnit);
}

// Op 7 adds the by-time value as a percent of the target stat.
TEST_CASE("d2common: a by-time percent raises defense by its percent in an act") {
    D2C_REQUIRE_WORLD();
    D2UnitStrc * pUnit = PlayerInAct();
    SE::SetUnitStat(pUnit, UNITSTAT_armorclass, 200, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_item_armorpercent_bytime, ByTime(3, 30, 30), 0);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_armorclass) == 200 + 60);
    SE::SetUnitStat(pUnit, UNITSTAT_item_armorpercent_bytime, ByTime(0, -50, -50), 0);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_armorclass) == 100);
    // A zero adjustment adds nothing.
    SE::SetUnitStat(pUnit, UNITSTAT_item_armorpercent_bytime, ByTime(0, 0, 0), 0);
    CHECK(SE::UnitsCalcCombinedStatValue(pUnit, UNITSTAT_armorclass) == 200);
    D2cFreeUnit(pUnit);
}

// Mode 0 of UnitsGetStatValueByType returns the attack rating for tohit, not the stat.
TEST_CASE("d2common: the stat reader answers tohit with the attack rating") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc * pUnit = D2cNewUnit(UNIT_PLAYER, kSorceress, 1);
    SE::SetUnitStat(pUnit, UNITSTAT_dexterity, 27, 0);
    SE::SetUnitStat(pUnit, UNITSTAT_tohit, 30, 0);
    D2UnitStrc * p = pUnit;
    const int32_t nRating = D2Common::Units::GetAttackRate(pUnit);
    // 5 per dexterity above 7, plus tohit, plus charstats.txt ToHitFactor (sorceress -15).
    CHECK(nRating == 5 * 20 + 30 - 15);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_tohit, 0, 0, &p) == nRating);
    CHECK(SE::UnitsGetStatValueByType(UNITSTAT_tohit, 1, 0, &p) == nRating);
    D2cFreeUnit(pUnit);
}

TEST_CASE("d2common: the stat getters give 0 for no unit or a unit without stats") {
    D2cTestUnit * t = D2cMakeUnit(UNIT_MONSTER, 0, 1);
    D2UnitStrc * aUnits[2] = {nullptr, &t->u};
    for (int i = 0; i < (int)_countof(aUnits); ++i) {
        D2UnitStrc * p = aUnits[i];
        CAPTURE(i);
        for (int b = 0; b < 2; ++b) {
            CHECK(SE::GetMinDamageFromUnit(p, b) == 0);
            CHECK(SE::GetMaxDamageFromUnit(p, b) == 0);
        }
        CHECK(SE::GetMaxLifeFromUnit(p) == 0);
        CHECK(SE::GetMaxManaFromUnit(p) == 0);
        CHECK(SE::GetMaxStaminaFromUnit(p) == 0);
        CHECK(SE::GetMinThrowDamageFromUnit(p) == 0);
        CHECK(SE::GetMaxThrowDamageFromUnit(p) == 0);
        CHECK(SE::GetDefenseFromUnit(p) == 0);
        // No stat list, so no parent list to be severed from.
        uint32_t bNotDynamic = 7;
        CHECK(SE::SeverItemGetOwner(p, &bNotDynamic) == nullptr);
        CHECK(bNotDynamic == 0u);
    }
    free(t);
}
